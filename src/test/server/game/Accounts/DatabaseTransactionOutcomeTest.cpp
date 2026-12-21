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

#include <errmsg.h>
#include <gtest/gtest.h>
#include <mysqld_error.h>

#include <functional>
#include <future>
#include <map>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "MySQLConnection.h"
#include "Transaction.h"

namespace
{
    MySQLConnectionInfo& ConnectionInfo()
    {
        static MySQLConnectionInfo info("localhost;3306;test;unused;unused");
        return info;
    }

    class FaultConnection : public MySQLConnection
    {
    public:
        FaultConnection() : MySQLConnection(ConnectionInfo()) {}

        std::map<std::string, uint32> Errors;
        std::vector<std::string> Commands;
        bool GuardQuerySucceeds = true;
        uint32 Reconnects = 0;
        std::function<void(std::string_view)> AfterExecute;

        bool Execute(std::string_view sql) override
        {
            Commands.emplace_back(sql);
            _lastQuerySucceeded = false;
            auto error = Errors.find(std::string(sql));
            _lastStatementError = error == Errors.end() ? 0 : error->second;
            if (_lastStatementError == CR_SERVER_LOST)
            {
                m_lostTransactionError = _lastStatementError;
                m_inTransaction = false;
                ++Reconnects;
            }

            if (AfterExecute)
                AfterExecute(sql);

            return _lastStatementError == 0;
        }

        ResultSet* Query(std::string_view sql) override
        {
            Commands.emplace_back(sql);
            _lastQuerySucceeded = GuardQuerySucceeds;
            _lastStatementError = GuardQuerySucceeds ? 0 : ER_LOCK_WAIT_TIMEOUT;
            return nullptr;
        }

    protected:
        void DoPrepareStatements() override {}
        uint64 GetTransactionConnectionId() const override { return 73 + Reconnects; }
        bool _HandleMySQLErrno(uint32 error, char const*, uint8) override
        {
            ++Reconnects;
            m_lostTransactionError = error;
            m_inTransaction = false;
            return false;
        }
    };

    class ScriptedTransactionConnection : public FaultConnection
    {
    public:
        std::vector<TransactionExecutionResult> Replies;
        std::size_t Calls = 0;

        int ExecuteTransaction(std::shared_ptr<TransactionBase>, TransactionExecutionResult* result) override
        {
            if (Calls >= Replies.size())
            {
                ADD_FAILURE() << "Unexpected transaction replay";
                *result = {};
                result->ErrorCode = CR_UNKNOWN_ERROR;
                return CR_UNKNOWN_ERROR;
            }

            *result = Replies[Calls++];
            return result->IsCommitted() ? 0 : static_cast<int>(result->ErrorCode);
        }
    };

    class ExecutableResultTask : public TransactionWithResultTask
    {
    public:
        using TransactionWithResultTask::TransactionWithResultTask;
        bool Run(MySQLConnection& connection)
        {
            SetConnection(&connection);
            return Execute();
        }
    };

    class ExecutableTask : public TransactionTask
    {
    public:
        using TransactionTask::TransactionTask;
        bool Run(MySQLConnection& connection)
        {
            SetConnection(&connection);
            return Execute();
        }
    };

    std::shared_ptr<TransactionBase> WriteTransaction()
    {
        auto transaction = std::make_shared<TransactionBase>();
        transaction->Append("UPDATE fixture SET value=1");
        return transaction;
    }

    std::vector<TransactionExecutionResult> DeadlockThenUncertain()
    {
        TransactionExecutionResult deadlock;
        deadlock.Outcome = TransactionOutcome::NotCommitted;
        deadlock.Phase = TransactionPhase::Statement;
        deadlock.Failure = TransactionFailure::StatementFailed;
        deadlock.ErrorCode = ER_LOCK_DEADLOCK;
        deadlock.Attempts = 1;
        TransactionExecutionResult uncertain;
        uncertain.Phase = TransactionPhase::Commit;
        uncertain.Failure = TransactionFailure::CommitFailed;
        uncertain.ErrorCode = CR_SERVER_LOST;
        uncertain.Attempts = 1;
        return {deadlock, uncertain};
    }

    struct CompletionProbe
    {
        explicit CompletionProbe(std::function<void()> onDestroy) : OnDestroy(std::move(onDestroy)) {}
        ~CompletionProbe() { OnDestroy(); }
        std::function<void()> OnDestroy;
    };
}  // namespace

static_assert(std::is_same_v<TransactionFuture, std::future<bool>>);

TEST(DatabaseTransactionOutcomeTest, StartFailurePreventsDml)
{
    FaultConnection connection;
    connection.Errors["START TRANSACTION"] = ER_LOCK_WAIT_TIMEOUT;
    TransactionExecutionResult result;
    EXPECT_EQ(connection.ExecuteTransaction(WriteTransaction(), &result), ER_LOCK_WAIT_TIMEOUT);
    EXPECT_EQ(connection.Commands, (std::vector<std::string>{"START TRANSACTION", "ROLLBACK"}));
    EXPECT_EQ(result.Outcome, TransactionOutcome::NotCommitted);
    EXPECT_EQ(result.Phase, TransactionPhase::Start);
    EXPECT_EQ(result.ErrorCode, ER_LOCK_WAIT_TIMEOUT);
    EXPECT_EQ(result.ConnectionId, 73u);
}

TEST(DatabaseTransactionOutcomeTest, GuardZeroDiffersFromQueryError)
{
    for (bool querySucceeds : {true, false})
    {
        FaultConnection connection;
        connection.GuardQuerySucceeds = querySucceeds;
        auto transaction = std::make_shared<TransactionBase>();
        transaction->AppendGuard("SELECT id FROM fixture WHERE 0");
        transaction->Append("UPDATE fixture SET value=1");
        TransactionExecutionResult result;
        EXPECT_NE(connection.ExecuteTransaction(transaction, &result), 0);
        EXPECT_EQ(result.Outcome, TransactionOutcome::NotCommitted);
        EXPECT_EQ(result.Failure,
                  querySucceeds ? TransactionFailure::GuardRejected : TransactionFailure::GuardQueryFailed);
        EXPECT_EQ(result.ErrorCode, querySucceeds ? 0u : ER_LOCK_WAIT_TIMEOUT);
        EXPECT_EQ(connection.Commands.back(), "ROLLBACK");
        EXPECT_EQ(connection.Commands.size(), 3u);
    }
}

TEST(DatabaseTransactionOutcomeTest, CommitAndRollbackRetainOriginalOutcome)
{
    FaultConnection connection;
    connection.Errors["COMMIT"] = ER_LOCK_WAIT_TIMEOUT;
    connection.Errors["ROLLBACK"] = CR_COMMANDS_OUT_OF_SYNC;
    TransactionExecutionResult result;
    EXPECT_EQ(connection.ExecuteTransaction(WriteTransaction(), &result), ER_LOCK_WAIT_TIMEOUT);
    EXPECT_EQ(result.Outcome, TransactionOutcome::Indeterminate);
    EXPECT_EQ(result.Phase, TransactionPhase::Commit);
    EXPECT_EQ(result.ErrorCode, ER_LOCK_WAIT_TIMEOUT);
    EXPECT_EQ(result.RollbackErrorCode, CR_COMMANDS_OUT_OF_SYNC);
    EXPECT_EQ(result.ConnectionId, 73u);
    EXPECT_EQ(connection.Reconnects, 1u);
    EXPECT_FALSE(result.CanRetryDeadlock());
}

TEST(DatabaseTransactionOutcomeTest, ConnectionLostAtCommitIsNeverReplayed)
{
    FaultConnection connection;
    connection.Errors["COMMIT"] = CR_SERVER_LOST;
    TransactionExecutionResult result;
    EXPECT_EQ(connection.ExecuteTransaction(WriteTransaction(), &result), CR_SERVER_LOST);
    EXPECT_EQ(result.Outcome, TransactionOutcome::Indeterminate);
    EXPECT_EQ(result.Attempts, 1u);
    EXPECT_EQ(result.ConnectionId, 73u);
    EXPECT_EQ(connection.Commands.size(), 3u);
}

TEST(DatabaseTransactionOutcomeTest, PrecommitDisconnectRetriesOnlyTheCompleteTransaction)
{
    FaultConnection connection;
    connection.Errors["UPDATE fixture SET value=1"] = CR_SERVER_LOST;
    TransactionExecutionResult result;
    EXPECT_EQ(connection.ExecuteTransaction(WriteTransaction(), &result), CR_SERVER_LOST);
    EXPECT_EQ(result.Outcome, TransactionOutcome::NotCommitted);
    EXPECT_EQ(result.Attempts, 3u);
    EXPECT_EQ(result.ConnectionId, 75u);
    EXPECT_EQ(connection.Commands.size(), 6u);
}

TEST(DatabaseTransactionOutcomeTest, EmptyTransactionDoesNotStart)
{
    FaultConnection connection;
    TransactionExecutionResult result;
    EXPECT_NE(connection.ExecuteTransaction(std::make_shared<TransactionBase>(), &result), 0);
    EXPECT_EQ(result.Outcome, TransactionOutcome::NotCommitted);
    EXPECT_EQ(result.Failure, TransactionFailure::Empty);
    EXPECT_EQ(result.Attempts, 0u);
    EXPECT_TRUE(connection.Commands.empty());
}

TEST(DatabaseTransactionOutcomeTest, DeadlockThenIndeterminateStopsRetry)
{
    for (TransactionRetryMode mode : {TransactionRetryMode::Asynchronous, TransactionRetryMode::Direct})
    {
        ScriptedTransactionConnection connection;
        connection.Replies = DeadlockThenUncertain();
        TransactionExecutionResult result;
        EXPECT_EQ(ExecuteTransactionWithDeadlockRetry(connection, WriteTransaction(), result, mode), CR_SERVER_LOST);
        EXPECT_EQ(connection.Calls, 2u);
        EXPECT_EQ(result.Outcome, TransactionOutcome::Indeterminate);
        EXPECT_EQ(result.Attempts, 2u);
    }
}

TEST(DatabaseTransactionOutcomeTest, BothAsyncTaskTypesStopAfterTheUncertainSecondAttempt)
{
    ScriptedTransactionConnection legacy;
    legacy.Replies = DeadlockThenUncertain();
    ExecutableTask task(WriteTransaction());
    EXPECT_FALSE(task.Run(legacy));
    EXPECT_EQ(legacy.Calls, 2u);

    ScriptedTransactionConnection detailed;
    detailed.Replies = DeadlockThenUncertain();
    ExecutableResultTask resultTask(WriteTransaction());
    auto callback = resultTask.GetCallback();
    TransactionExecutionResult result;
    callback.AfterCompleteDetailed([&](auto const& value) { result = value; });
    EXPECT_FALSE(resultTask.Run(detailed));
    EXPECT_TRUE(callback.InvokeIfReady());
    EXPECT_EQ(detailed.Calls, 2u);
    EXPECT_EQ(result.Outcome, TransactionOutcome::Indeterminate);
}

TEST(DatabaseTransactionOutcomeTest, LegacyFutureAndDetailedCallbackCompleteOnce)
{
    FaultConnection connection;
    ExecutableResultTask task(WriteTransaction());
    auto callback = task.GetCallback();
    uint32 legacyCalls = 0;
    uint32 detailedCalls = 0;
    callback.AfterComplete([&](bool) { ++legacyCalls; });
    callback.AfterCompleteDetailed(
        [&](auto const& result)
        {
            ++detailedCalls;
            EXPECT_TRUE(result.IsCommitted());
            EXPECT_EQ(result.Phase, TransactionPhase::Commit);
        });
    EXPECT_TRUE(task.Run(connection));
    EXPECT_TRUE(callback.InvokeIfReady());
    EXPECT_FALSE(callback.InvokeIfReady());
    EXPECT_EQ(legacyCalls, 0u);
    EXPECT_EQ(detailedCalls, 1u);

    ExecutableResultTask directFutureTask(WriteTransaction());
    auto future = directFutureTask.GetFuture();
    EXPECT_TRUE(directFutureTask.Run(connection));
    EXPECT_TRUE(future.get());
}

TEST(DatabaseTransactionOutcomeTest, CancellationBeforeExecutionPublishesNotCommitted)
{
    auto task = std::make_unique<ExecutableResultTask>(WriteTransaction());
    auto callback = task->GetCallback();
    task.reset();
    callback.AfterCompleteDetailed(
        [](auto const& result)
        {
            EXPECT_EQ(result.Outcome, TransactionOutcome::NotCommitted);
            EXPECT_EQ(result.Failure, TransactionFailure::Cancelled);
            EXPECT_EQ(result.Attempts, 0u);
        });
    EXPECT_TRUE(callback.InvokeIfReady());
}

TEST(DatabaseTransactionOutcomeTest, BrokenPromiseIsNotReportedAsRollback)
{
    TransactionFuture future;
    {
        TransactionPromise promise;
        future = promise.get_future();
    }

    TransactionCallback callback(std::move(future));
    callback.AfterCompleteDetailed(
        [](auto const& result)
        {
            EXPECT_EQ(result.Outcome, TransactionOutcome::Indeterminate);
            EXPECT_EQ(result.Failure, TransactionFailure::BrokenPromise);
        });
    EXPECT_TRUE(callback.InvokeIfReady());
}

TEST(DatabaseTransactionOutcomeTest, DeadlockThenOtherSqlFailureStopsRetry)
{
    for (TransactionRetryMode mode : {TransactionRetryMode::Asynchronous, TransactionRetryMode::Direct})
    {
        ScriptedTransactionConnection connection;
        connection.Replies = DeadlockThenUncertain();
        connection.Replies.back().Outcome = TransactionOutcome::NotCommitted;
        connection.Replies.back().Phase = TransactionPhase::Statement;
        connection.Replies.back().Failure = TransactionFailure::StatementFailed;
        connection.Replies.back().ErrorCode = ER_LOCK_WAIT_TIMEOUT;
        TransactionExecutionResult result;
        EXPECT_EQ(ExecuteTransactionWithDeadlockRetry(connection, WriteTransaction(), result, mode),
                  ER_LOCK_WAIT_TIMEOUT);
        EXPECT_EQ(connection.Calls, 2u);
        EXPECT_EQ(result.ErrorCode, ER_LOCK_WAIT_TIMEOUT);
        EXPECT_EQ(result.Outcome, TransactionOutcome::NotCommitted);
    }
}

TEST(DatabaseTransactionOutcomeTest, DirectDeadlockRetryIsBounded)
{
    ScriptedTransactionConnection connection;
    connection.Replies.assign(6, DeadlockThenUncertain().front());
    TransactionExecutionResult result;
    EXPECT_EQ(ExecuteTransactionWithDeadlockRetry(connection, WriteTransaction(), result, TransactionRetryMode::Direct),
              ER_LOCK_DEADLOCK);
    EXPECT_EQ(connection.Calls, 6u);
    EXPECT_EQ(result.Attempts, 6u);
}

TEST(DatabaseTransactionOutcomeTest, FailureIsPublishedBeforeAdmissionResourcesRelease)
{
    FaultConnection connection;
    connection.Errors["UPDATE fixture SET value=1"] = ER_LOCK_WAIT_TIMEOUT;
    auto transaction = WriteTransaction();
    auto task = std::make_unique<ExecutableResultTask>(transaction);
    auto callback = task->GetCallback();
    bool released = false;
    bool readyAtRelease = false;
    transaction->KeepAlive(std::make_shared<CompletionProbe>(
        [&]
        {
            released = true;
            readyAtRelease = callback.m_future.valid() &&
                             callback.m_future.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
        }));
    EXPECT_FALSE(task->Run(connection));
    task.reset();
    transaction.reset();
    EXPECT_TRUE(released);
    EXPECT_TRUE(readyAtRelease);
    callback.AfterCompleteDetailed(
        [](auto const& result)
        {
            EXPECT_EQ(result.Outcome, TransactionOutcome::NotCommitted);
            EXPECT_EQ(result.ErrorCode, ER_LOCK_WAIT_TIMEOUT);
        });
    EXPECT_TRUE(callback.InvokeIfReady());
}

TEST(DatabaseTransactionOutcomeTest, LegacyHandlerReplacesDetailedHandler)
{
    FaultConnection connection;
    ExecutableResultTask task(WriteTransaction());
    auto callback = task.GetCallback();
    uint32 legacyCalls = 0;
    uint32 detailedCalls = 0;
    callback.AfterCompleteDetailed([&](auto const&) { ++detailedCalls; });
    callback.AfterComplete(
        [&](bool success)
        {
            EXPECT_TRUE(success);
            ++legacyCalls;
        });
    EXPECT_TRUE(task.Run(connection));
    EXPECT_TRUE(callback.InvokeIfReady());
    EXPECT_EQ(legacyCalls, 1u);
    EXPECT_EQ(detailedCalls, 0u);
}

TEST(DatabaseTransactionOutcomeTest, InvalidAdmissionBeforeStartDoesNotWrite)
{
    FaultConnection connection;
    auto transaction = WriteTransaction();
    transaction->AddExecutionGuard([] { return false; });
    TransactionExecutionResult result;
    EXPECT_NE(connection.ExecuteTransaction(transaction, &result), 0);
    EXPECT_EQ(result.Outcome, TransactionOutcome::NotCommitted);
    EXPECT_EQ(result.Failure, TransactionFailure::GuardRejected);
    EXPECT_EQ(result.Phase, TransactionPhase::Guard);
    EXPECT_TRUE(connection.Commands.empty());
}

TEST(DatabaseTransactionOutcomeTest, AdmissionInvalidatedDuringDmlRollsBackBeforeCommit)
{
    FaultConnection connection;
    bool valid = true;
    connection.AfterExecute = [&](std::string_view sql)
    {
        if (sql == "UPDATE fixture SET value=1")
            valid = false;
    };
    auto transaction = WriteTransaction();
    transaction->AddExecutionGuard([&] { return valid; });
    TransactionExecutionResult result;
    EXPECT_NE(connection.ExecuteTransaction(transaction, &result), 0);
    EXPECT_EQ(result.Outcome, TransactionOutcome::NotCommitted);
    EXPECT_EQ(result.Failure, TransactionFailure::GuardRejected);
    EXPECT_EQ(connection.Commands,
              (std::vector<std::string>{"START TRANSACTION", "UPDATE fixture SET value=1", "ROLLBACK"}));
}

TEST(DatabaseTransactionOutcomeTest, ClonedTransactionPreservesTheAdmissionGuard)
{
    FaultConnection connection;
    auto transaction = std::make_shared<Transaction<CharacterDatabaseConnection>>();
    transaction->Append("UPDATE fixture SET value=1");
    transaction->AddExecutionGuard([] { return false; });
    auto clone = transaction->Clone();
    transaction.reset();
    TransactionExecutionResult result;
    EXPECT_NE(connection.ExecuteTransaction(clone, &result), 0);
    EXPECT_EQ(result.Failure, TransactionFailure::GuardRejected);
    EXPECT_TRUE(connection.Commands.empty());
}
