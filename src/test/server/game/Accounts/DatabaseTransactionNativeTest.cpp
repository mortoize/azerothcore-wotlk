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

#include "Field.h"
#include "MySQLConnection.h"
#include "MySQLThreading.h"
#include "QueryResult.h"
#include "Transaction.h"
#include "gtest/gtest.h"

#include <cstdlib>
#include <errmsg.h>
#include <memory>
#include <mysqld_error.h>
#include <string>
#include <vector>

namespace
{
    class NativeFaultConnection : public MySQLConnection
    {
    public:
        explicit NativeFaultConnection(MySQLConnectionInfo& info) : MySQLConnection(info) {}
        MySQLConnection* Control = nullptr;
        std::string FailAt;
        bool LoseCommitAcknowledgement = false;
        bool KillBeforeCommit = false;
        uint32 Commits = 0;
        uint32 Writes = 0;
        uint64 Id() const { return GetTransactionConnectionId(); }

        bool Execute(std::string_view sql) override
        {
            if (sql == "COMMIT")
            {
                ++Commits;
                if (KillBeforeCommit)
                {
                    KillBeforeCommit = false;
                    if (!Control || !Control->Execute("KILL CONNECTION " + std::to_string(Id())))
                        ADD_FAILURE() << "Could not close the private test writer";
                }
            }
            if (sql.starts_with("UPDATE transaction_outcome_test"))
                ++Writes;
            if (sql == FailAt)
            {
                FailAt.clear();
                // A real server error at this phase, without malformed SQL or schema faults.
                if (sql == "ROLLBACK")
                    return MySQLConnection::Execute("UPDATE transaction_outcome_test SET value=-1 WHERE id=1");
                return MySQLConnection::Execute("INSERT INTO transaction_outcome_test (id,value) VALUES (1,0)");
            }
            bool const success = MySQLConnection::Execute(sql);
            if (success && sql == "COMMIT" && LoseCommitAcknowledgement)
            {
                LoseCommitAcknowledgement = false;
                // The server committed; deliberately withhold its acknowledgement from the engine.
                _lastStatementError = CR_SERVER_LOST;
                _lastQuerySucceeded = false;
                return false;
            }
            return success;
        }

    protected:
        void DoPrepareStatements() override {}
    };

    class DatabaseTransactionNativeTest : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            char const* setting = std::getenv("TRANSACTION_OUTCOME_TEST_DB");
            if (!setting || !*setting)
                GTEST_SKIP() << "Private native MySQL fixture is not selected";
            Info = std::make_unique<MySQLConnectionInfo>(setting);
            ASSERT_EQ(Info->database, "transaction_native_test") << "Dedicated synthetic schema required";
            MySQL::Library_Init();
            Writer = std::make_unique<NativeFaultConnection>(*Info);
            Observer = std::make_unique<NativeFaultConnection>(*Info);
            ASSERT_EQ(Writer->Open(), 0u);
            ASSERT_EQ(Observer->Open(), 0u);
            Writer->Control = Observer.get();
            ASSERT_TRUE(
                Observer->Execute("CREATE TABLE IF NOT EXISTS transaction_outcome_test (id INT NOT NULL PRIMARY KEY, "
                                  "value INT NOT NULL CHECK (value>=0)) ENGINE=InnoDB"));
            ASSERT_TRUE(Observer->Execute("DELETE FROM transaction_outcome_test"));
            ASSERT_TRUE(Observer->Execute("INSERT INTO transaction_outcome_test (id,value) VALUES (1,0)"));
        }

        void TearDown() override
        {
            Writer.reset();
            Observer.reset();
            Info.reset();
        }

        std::shared_ptr<TransactionBase> Write()
        {
            auto result = std::make_shared<TransactionBase>();
            result->Append("UPDATE transaction_outcome_test SET value=value+1 WHERE id=1");
            return result;
        }

        uint32 StoredValue()
        {
            std::unique_ptr<ResultSet> rows(Observer->Query("SELECT value FROM transaction_outcome_test WHERE id=1"));
            if (!rows || rows->GetRowCount() != 1 || !rows->NextRow())
            {
                ADD_FAILURE() << "Observer did not return the synthetic row";
                return 999;
            }
            return rows->Fetch()[0].Get<uint32>();
        }

        std::unique_ptr<MySQLConnectionInfo> Info;
        std::unique_ptr<NativeFaultConnection> Writer;
        std::unique_ptr<NativeFaultConnection> Observer;
    };
}  // namespace

TEST_F(DatabaseTransactionNativeTest, AcknowledgedCommitIsVisibleOnIndependentConnection)
{
    TransactionExecutionResult result;
    EXPECT_EQ(Writer->ExecuteTransaction(Write(), &result), 0);
    EXPECT_EQ(result.Outcome, TransactionOutcome::Committed);
    EXPECT_EQ(StoredValue(), 1u);
    EXPECT_EQ(Writer->Writes, 1u);
    EXPECT_EQ(Writer->Commits, 1u);
}

TEST_F(DatabaseTransactionNativeTest, StartErrorRunsNoDmlAndPublishesOriginalServerError)
{
    Writer->FailAt = "START TRANSACTION";
    TransactionExecutionResult result;
    EXPECT_NE(Writer->ExecuteTransaction(Write(), &result), 0);
    EXPECT_EQ(result.Outcome, TransactionOutcome::NotCommitted);
    EXPECT_EQ(result.Phase, TransactionPhase::Start);
    EXPECT_EQ(result.ErrorCode, ER_DUP_ENTRY);
    EXPECT_EQ(Writer->Writes, 0u);
    EXPECT_EQ(StoredValue(), 0u);
}

TEST_F(DatabaseTransactionNativeTest, EmptyGuardAndRealLockErrorHaveDifferentOutcomes)
{
    auto empty = Write();
    empty->AppendGuard("SELECT id FROM transaction_outcome_test WHERE id=0 FOR UPDATE");
    TransactionExecutionResult zero;
    EXPECT_NE(Writer->ExecuteTransaction(empty, &zero), 0);
    EXPECT_EQ(zero.Failure, TransactionFailure::GuardRejected);
    EXPECT_EQ(zero.ErrorCode, 0u);
    EXPECT_EQ(StoredValue(), 0u);
    ASSERT_TRUE(Observer->Execute("START TRANSACTION"));
    ASSERT_TRUE(Observer->Execute("UPDATE transaction_outcome_test SET value=0 WHERE id=1"));
    auto blocked = std::make_shared<TransactionBase>();
    blocked->AppendGuard("SELECT id FROM transaction_outcome_test WHERE id=1 FOR UPDATE NOWAIT");
    blocked->Append("UPDATE transaction_outcome_test SET value=1 WHERE id=1");
    TransactionExecutionResult error;
    EXPECT_NE(Writer->ExecuteTransaction(blocked, &error), 0);
    EXPECT_EQ(error.Outcome, TransactionOutcome::NotCommitted);
    EXPECT_EQ(error.Failure, TransactionFailure::GuardQueryFailed);
    EXPECT_EQ(error.ErrorCode, ER_LOCK_NOWAIT);
    EXPECT_TRUE(Observer->Execute("ROLLBACK"));
    EXPECT_EQ(StoredValue(), 0u);
}

TEST_F(DatabaseTransactionNativeTest, StatementErrorRollsBackEarlierWrite)
{
    auto transaction = Write();
    transaction->Append("INSERT INTO transaction_outcome_test (id,value) VALUES (1,3)");
    TransactionExecutionResult result;
    EXPECT_NE(Writer->ExecuteTransaction(transaction, &result), 0);
    EXPECT_EQ(result.Outcome, TransactionOutcome::NotCommitted);
    EXPECT_EQ(result.ErrorCode, ER_DUP_ENTRY);
    EXPECT_EQ(result.RollbackErrorCode, 0u);
    EXPECT_EQ(StoredValue(), 0u);
}

TEST_F(DatabaseTransactionNativeTest, LostCommitAcknowledgementKeepsCommittedWriteUncertainWithoutReplay)
{
    Writer->LoseCommitAcknowledgement = true;
    TransactionExecutionResult result;
    EXPECT_NE(Writer->ExecuteTransaction(Write(), &result), 0);
    EXPECT_EQ(result.Outcome, TransactionOutcome::Indeterminate);
    EXPECT_EQ(result.Phase, TransactionPhase::Commit);
    EXPECT_EQ(result.ErrorCode, CR_SERVER_LOST);
    EXPECT_EQ(StoredValue(), 1u);
    EXPECT_EQ(Writer->Writes, 1u);
    EXPECT_EQ(Writer->Commits, 1u);
    EXPECT_FALSE(result.CanRetryDeadlock());
}

TEST_F(DatabaseTransactionNativeTest, ClosedWriterBeforeCommitStillReturnsUncertainWithoutReplay)
{
    Writer->KillBeforeCommit = true;
    TransactionExecutionResult result;
    EXPECT_NE(Writer->ExecuteTransaction(Write(), &result), 0);
    EXPECT_EQ(result.Outcome, TransactionOutcome::Indeterminate);
    EXPECT_EQ(result.Phase, TransactionPhase::Commit);
    EXPECT_EQ(StoredValue(), 0u);
    EXPECT_EQ(Writer->Writes, 1u);
    EXPECT_EQ(Writer->Commits, 1u);
    EXPECT_FALSE(result.CanRetryDeadlock());
}

TEST_F(DatabaseTransactionNativeTest, RollbackFailureClosesOldWriterAndPreservesBothErrors)
{
    auto transaction = Write();
    transaction->Append("INSERT INTO transaction_outcome_test (id,value) VALUES (1,3)");
    Writer->FailAt = "ROLLBACK";
    uint64 before = Writer->Id();
    TransactionExecutionResult result;
    EXPECT_NE(Writer->ExecuteTransaction(transaction, &result), 0);
    EXPECT_EQ(result.Outcome, TransactionOutcome::NotCommitted);
    EXPECT_EQ(result.ErrorCode, ER_DUP_ENTRY);
    EXPECT_EQ(result.RollbackErrorCode, ER_CHECK_CONSTRAINT_VIOLATED);
    EXPECT_NE(Writer->Id(), before);
    EXPECT_EQ(StoredValue(), 0u);
}
