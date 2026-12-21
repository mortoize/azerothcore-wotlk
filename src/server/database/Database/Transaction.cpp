/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "Transaction.h"

#include <mysqld_error.h>

#include <algorithm>
#include <mutex>
#include <utility>

#include "Errors.h"
#include "Log.h"
#include "MySQLConnection.h"
#include "PreparedStatement.h"
#include "Timer.h"

namespace
{
    std::mutex transactionDeadlockLock;
}

bool TransactionExecutionResult::CanRetryDeadlock() const
{
    return Outcome == TransactionOutcome::NotCommitted && ErrorCode == ER_LOCK_DEADLOCK;
}

constexpr Milliseconds DEADLOCK_MAX_RETRY_TIME_MS = 1min;

//- Append a raw ad-hoc query to the transaction
void TransactionBase::Append(std::string_view sql)
{
    SQLElementData data = {};
    data.type = SQL_ELEMENT_RAW;
    data.element = std::string(sql);
    m_queries.emplace_back(data);
}

//- Append a prepared statement to the transaction
void TransactionBase::AppendPreparedStatement(PreparedStatementBase* stmt)
{
    SQLElementData data = {};
    data.type = SQL_ELEMENT_PREPARED;
    data.element = stmt;
    m_queries.emplace_back(data);
}

void TransactionBase::AppendPreparedGuard(PreparedStatementBase* statement)
{
    SQLElementData data = {};
    data.type = SQL_ELEMENT_GUARD;
    data.element = statement;
    m_queries.push_back(data);
}

void TransactionBase::AppendGuard(std::string_view sql)
{
    SQLElementData data = {};
    data.type = SQL_ELEMENT_RAW_GUARD;
    data.element = std::string(sql);
    m_queries.push_back(std::move(data));
}

void TransactionBase::CopyTo(TransactionBase& destination) const
{
    ASSERT(!_cleanedUp);
    destination._lifetimes = _lifetimes;
    destination._executionGuards = _executionGuards;
    for (uint64 key : _orderingKeys)
        destination.AddOrderingKey(key);

    for (auto const& query : m_queries)
    {
        if (query.type == SQL_ELEMENT_GUARD)
            destination.AppendPreparedGuard(std::get<PreparedStatementBase*>(query.element)->Clone().release());
        else if (query.type == SQL_ELEMENT_PREPARED)
            destination.AppendPreparedStatement(std::get<PreparedStatementBase*>(query.element)->Clone().release());
        else if (query.type == SQL_ELEMENT_RAW_GUARD)
            destination.AppendGuard(std::get<std::string>(query.element));
        else
            destination.Append(std::get<std::string>(query.element));
    }
}

void TransactionBase::KeepAlive(std::shared_ptr<void> lifetime)
{
    ASSERT(!_cleanedUp);
    if (lifetime)
        _lifetimes.push_back(std::move(lifetime));
}

void TransactionBase::AddOrderingKey(uint64 key)
{
    if (key && std::find(_orderingKeys.begin(), _orderingKeys.end(), key) == _orderingKeys.end())
        _orderingKeys.push_back(key);
}

void TransactionBase::AddExecutionGuard(std::function<bool()> guard)
{
    ASSERT(!_cleanedUp);
    if (guard)
        _executionGuards.push_back(std::move(guard));
}

bool TransactionBase::CheckExecutionGuards() const
{
    return std::all_of(_executionGuards.begin(), _executionGuards.end(), [](auto const& guard) { return guard(); });
}

TransactionTask::~TransactionTask()
{
    if (_onFinished)
        _onFinished();
}

void TransactionBase::Cleanup()
{
    // This might be called by explicit calls to Cleanup or by the auto-destructor
    if (_cleanedUp)
        return;

    for (SQLElementData& data : m_queries)
    {
        switch (data.type)
        {
            case SQL_ELEMENT_GUARD:
            case SQL_ELEMENT_PREPARED:
            {
                try
                {
                    PreparedStatementBase* stmt = std::get<PreparedStatementBase*>(data.element);
                    ASSERT(stmt);

                    delete stmt;
                }
                catch (std::bad_variant_access const& ex)
                {
                    LOG_FATAL("sql.sql", "> PreparedStatementBase not found in SQLElementData. {}", ex.what());
                    ABORT();
                }
            }
            break;
            case SQL_ELEMENT_RAW_GUARD:
            case SQL_ELEMENT_RAW:
            {
                try
                {
                    std::get<std::string>(data.element).clear();
                }
                catch (std::bad_variant_access const& ex)
                {
                    LOG_FATAL("sql.sql", "> std::string not found in SQLElementData. {}", ex.what());
                    ABORT();
                }
            }
            break;
        }
    }

    m_queries.clear();
    _cleanedUp = true;
    _executionGuards.clear();
    _lifetimes.clear();
}

int ExecuteTransactionWithDeadlockRetry(MySQLConnection& connection,
                                        std::shared_ptr<TransactionBase> const& transaction,
                                        TransactionExecutionResult& result, TransactionRetryMode mode)
{
    uint32 attempts = 0;
    auto execute = [&]
    {
        int error = connection.ExecuteTransaction(transaction, &result);
        attempts += result.Attempts;
        result.Attempts = attempts;
        return error;
    };

    int error = execute();
    if (!result.CanRetryDeadlock())
        return error;

    std::unique_lock<std::mutex> retryLock;
    if (mode == TransactionRetryMode::Asynchronous)
        retryLock = std::unique_lock(transactionDeadlockLock);

    constexpr uint8 DIRECT_MAX_RETRIES = 5;
    Milliseconds const started = GetTimeMS();
    for (uint32 retry = 0; result.CanRetryDeadlock(); ++retry)
    {
        if (mode == TransactionRetryMode::Direct ? retry >= DIRECT_MAX_RETRIES
                                                 : GetMSTimeDiffToNow(started) > DEADLOCK_MAX_RETRY_TIME_MS)
            break;

        error = execute();
    }

    return error;
}

bool TransactionTask::Execute()
{
    _executionStarted = true;
    int error = TryExecute();
    if (error)
        CleanupOnFailure();

    return !error;
}

int TransactionTask::TryExecute()
{
    return ExecuteTransactionWithDeadlockRetry(*m_conn, m_trans, _executionResult, TransactionRetryMode::Asynchronous);
}

void TransactionTask::CleanupOnFailure() { m_trans->Cleanup(); }

TransactionWithResultTask::~TransactionWithResultTask()
{
    if (!_completed)
    {
        if (!_executionStarted)
        {
            _executionResult.Outcome = TransactionOutcome::NotCommitted;
            _executionResult.Failure = TransactionFailure::Cancelled;
        }

        PublishResult();
    }
}

TransactionCallback TransactionWithResultTask::GetCallback()
{
    return TransactionCallback(GetFuture(), _sharedResult);
}

void TransactionWithResultTask::PublishResult()
{
    *_sharedResult = _executionResult;
    _completed = true;
    m_result.set_value(_executionResult.IsCommitted());
}

bool TransactionWithResultTask::Execute()
{
    _executionStarted = true;
    int error = TryExecute();
    PublishResult();
    if (error)
        CleanupOnFailure();

    return !error;
}

bool TransactionCallback::InvokeIfReady()
{
    if (!m_future.valid() || m_future.wait_for(0s) != std::future_status::ready)
        return false;

    bool committed = false;
    TransactionExecutionResult result;
    try
    {
        committed = m_future.get();
        if (_executionResult)
            result = *_executionResult;
    }
    catch (std::future_error const&)
    {
        result.Failure = TransactionFailure::BrokenPromise;
        LOG_ERROR("sql.sql",
                  "Transaction completion lost its promise; the outcome "
                  "remains uncertain.");
    }

    if (_detailedCallback)
        _detailedCallback(result);
    else if (m_callback)
        m_callback(committed);

    return true;
}
