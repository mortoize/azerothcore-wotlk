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

#ifndef _TRANSACTION_H
#define _TRANSACTION_H

#include <functional>
#include <memory>
#include <vector>

#include "DatabaseEnvFwd.h"
#include "Define.h"
#include "SQLOperation.h"
#include "StringFormat.h"
#include "TransactionExecutionResult.h"

/*! Transactions, high level class. */
class AC_DATABASE_API TransactionBase
{
    friend class TransactionTask;
    friend class MySQLConnection;
    friend class ModuleDatabasePool;

    template <typename T>
    friend class DatabaseWorkerPool;

public:
    TransactionBase() = default;
    virtual ~TransactionBase() { Cleanup(); }

    void Append(std::string_view sql);

    // A validated dynamic-schema SELECT must return a row or the transaction rolls back.
    // Values supplied by clients must be bound/escaped before constructing this SQL.
    void AppendGuard(std::string_view sql);

    template <typename... Args>
    void Append(std::string_view sql, Args&&... args)
    {
        Append(Acore::StringFormat(sql, std::forward<Args>(args)...));
    }

    [[nodiscard]] std::size_t GetSize() const { return m_queries.size(); }
    [[nodiscard]] std::vector<SQLElementData> const& GetQueriesForTest() const { return m_queries; }

    // Async DatabaseWorkerPool commits with an overlapping key execute in
    // submission order, without blocking map threads. Keys are pool-local resource
    // identities. Add every resource when a transaction spans several owners.
    void AddOrderingKey(uint64 key);
    // Keep an admission or other shared resource until this transaction finishes or is discarded.
    void KeepAlive(std::shared_ptr<void> lifetime);
    // Must be thread-safe, nonthrowing and free of SQL. Checked before START, every statement and COMMIT.
    void AddExecutionGuard(std::function<bool()> guard);
    [[nodiscard]] std::vector<uint64> const& GetOrderingKeys() const { return _orderingKeys; }

protected:
    void AppendPreparedStatement(PreparedStatementBase* statement);
    void AppendPreparedGuard(PreparedStatementBase* statement);
    void Cleanup();
    void CopyTo(TransactionBase& destination) const;
    std::vector<SQLElementData> m_queries;

private:
    bool _cleanedUp{false};
    bool CheckExecutionGuards() const;
    std::vector<uint64> _orderingKeys;
    std::vector<std::shared_ptr<void>> _lifetimes;
    std::vector<std::function<bool()>> _executionGuards;
};

template <typename T>
class Transaction : public TransactionBase
{
public:
    using TransactionBase::Append;
    using TransactionBase::AppendGuard;

    std::shared_ptr<Transaction<T>> Clone() const
    {
        auto copy = std::make_shared<Transaction<T>>();
        CopyTo(*copy);
        return copy;
    }

    // A prepared SELECT ... FOR UPDATE must return a row, otherwise the entire transaction rolls back.
    void AppendGuard(PreparedStatement<T>* statement) { AppendPreparedGuard(statement); }

    void Append(PreparedStatement<T>* statement) { AppendPreparedStatement(statement); }
};

/*! Low level class*/
class AC_DATABASE_API TransactionTask : public SQLOperation
{
    template <class T>
    friend class DatabaseWorkerPool;

    friend class DatabaseWorker;
    friend class TransactionCallback;
    friend class DatabaseTransactionQueue;

public:
    TransactionTask(std::shared_ptr<TransactionBase> trans) : m_trans(std::move(trans)) {}
    ~TransactionTask() override;

    [[nodiscard]] TransactionBase const* GetTransactionForTest() const { return m_trans.get(); }

protected:
    bool Execute() override;
    int TryExecute();
    void CleanupOnFailure();

    std::shared_ptr<TransactionBase> m_trans;
    TransactionExecutionResult _executionResult;
    bool _executionStarted = false;

private:
    std::function<void()> _onFinished;
};

class AC_DATABASE_API TransactionWithResultTask : public TransactionTask
{
public:
    TransactionWithResultTask(std::shared_ptr<TransactionBase> trans) : TransactionTask(trans) {}
    ~TransactionWithResultTask() override;

    TransactionFuture GetFuture() { return m_result.get_future(); }
    TransactionCallback GetCallback();

protected:
    bool Execute() override;

    TransactionPromise m_result;

private:
    void PublishResult();
    std::shared_ptr<TransactionExecutionResult> _sharedResult = std::make_shared<TransactionExecutionResult>();
    bool _completed = false;
};

class AC_DATABASE_API TransactionCallback
{
public:
    TransactionCallback(TransactionFuture&& future) : m_future(std::move(future)) {}
    TransactionCallback(TransactionFuture&& future, std::shared_ptr<TransactionExecutionResult> result)
        : m_future(std::move(future)), _executionResult(std::move(result))
    {
    }
    TransactionCallback(TransactionCallback&&) = default;

    TransactionCallback& operator=(TransactionCallback&&) = default;

    void AfterComplete(std::function<void(bool)> callback) &
    {
        _detailedCallback = {};
        m_callback = std::move(callback);
    }

    // The worker publishes the result before its bool promise. Read it only after future completion.
    void AfterCompleteDetailed(std::function<void(TransactionExecutionResult const&)> callback) &
    {
        m_callback = {};
        _detailedCallback = std::move(callback);
    }

    bool InvokeIfReady();

    TransactionFuture m_future;
    std::function<void(bool)> m_callback;

private:
    std::shared_ptr<TransactionExecutionResult> _executionResult;
    std::function<void(TransactionExecutionResult const&)> _detailedCallback;
};

// Every retry reclassifies the last attempt. An uncertain COMMIT is never replayed.
AC_DATABASE_API int ExecuteTransactionWithDeadlockRetry(MySQLConnection& connection,
                                                        std::shared_ptr<TransactionBase> const& transaction,
                                                        TransactionExecutionResult& result, TransactionRetryMode mode);

#endif
