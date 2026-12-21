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

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "CharacterCache.h"
#include "CharacterChangeMgr.h"
#include "DatabaseEnv.h"
#include "DatabaseResultFixture.h"
#include "MySQLConnection.h"
#include "ObjectGuid.h"
#include "PreparedStatement.h"
#include "QueryCallback.h"

namespace
{
    class OutcomeConnection : public MySQLConnection
    {
    public:
        OutcomeConnection() : MySQLConnection(Info()) {}
        TransactionExecutionResult Reply;

        int ExecuteTransaction(std::shared_ptr<TransactionBase>, TransactionExecutionResult* result) override
        {
            *result = Reply;
            return Reply.IsCommitted() ? 0 : 1;
        }

    protected:
        void DoPrepareStatements() override {}

    private:
        static MySQLConnectionInfo& Info()
        {
            static MySQLConnectionInfo info("localhost;3306;test;unused;unused");
            return info;
        }
    };

    template <class T>
    void Drain(DatabaseWorkerPool<T>& pool)
    {
        while (auto* operation = pool.PopQueuedOperationForTest())
            delete operation;
    }

    template <class T>
    void CompleteWrite(DatabaseWorkerPool<T>& pool, TransactionOutcome outcome)
    {
        std::unique_ptr<SQLOperation> task(pool.PopQueuedOperationForTest());
        ASSERT_NE(dynamic_cast<TransactionWithResultTask*>(task.get()), nullptr);
        OutcomeConnection connection;
        connection.Reply.Outcome = outcome;
        connection.Reply.Phase = TransactionPhase::Commit;
        connection.Reply.Failure =
            outcome == TransactionOutcome::Committed ? TransactionFailure::None : TransactionFailure::CommitFailed;
        task->SetConnection(&connection);
        task->call();
    }

    void CompleteRead(PreparedQueryResult rows, uint32 expected = CHAR_SEL_SUM_CHARS)
    {
        std::unique_ptr<SQLOperation> operation(CharacterDatabase.PopQueuedOperationForTest());
        auto* task = dynamic_cast<PreparedStatementTask*>(operation.get());
        ASSERT_NE(task, nullptr);
        EXPECT_EQ(task->GetStatementForTest()->GetIndex(), expected);
        task->SetResultForTest(std::move(rows));
    }
}  // namespace

class CharacterChangeMgrTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        CharacterDatabase.InitPreparedStatementSizesForTest(MAX_CHARACTERDATABASE_STATEMENTS, 32);
        LoginDatabase.InitPreparedStatementSizesForTest(MAX_LOGINDATABASE_STATEMENTS, 32);
        Drain(CharacterDatabase);
        Drain(LoginDatabase);
        Manager.reset(new CharacterChangeMgr());
    }

    void TearDown() override
    {
        Manager->Shutdown();
        Manager.reset();
        Drain(CharacterDatabase);
        Drain(LoginDatabase);
        for (uint32 guid : Cached)
            if (auto* entry = sCharacterCache->GetCharacterCacheByGuid(Guid(guid)))
            {
                std::string name = entry->Name;
                sCharacterCache->DeleteCharacterCacheEntry(Guid(guid), name);
            }
    }

    static ObjectGuid Guid(uint32 guid = 989001) { return ObjectGuid::Create<HighGuid::Player>(guid); }

    CharacterChangeSnapshot Snapshot(uint32 guid = 989001, uint32 account = 989001, std::string name = "Outcometest")
    {
        Cached.push_back(guid);
        CharacterChangeSnapshot snapshot;
        snapshot.Guid = guid;
        snapshot.AccountId = account;
        snapshot.Name = std::move(name);
        snapshot.Race = 1;
        snapshot.Class = 1;
        snapshot.Level = 1;
        snapshot.Witness = CharacterChangeWitness::FreshGuid;
        return snapshot;
    }

    TransactionCallback Enqueue(CharacterChangeMgr::Operation const& operation, CharacterChangeSnapshot snapshot,
                                bool recount = true)
    {
        auto transaction = CharacterDatabase.BeginTransaction();
        transaction->Append("INSERT INTO fixture VALUES (1)");
        return Manager->Commit(operation, transaction, std::move(snapshot), recount);
    }

    std::unique_ptr<CharacterChangeMgr> Manager;
    std::vector<uint32> Cached;
};

TEST_F(CharacterChangeMgrTest, GlobalCacheCompletesAfterNotificationOwnerDisconnects)
{
    auto operation = Manager->Begin(989001, 0, "Outcometest");
    ASSERT_TRUE(operation);
    {
        auto disconnectedNotification = Enqueue(operation, Snapshot(), false);
    }
    operation.reset();
    EXPECT_TRUE(Manager->IsAccountBusy(989001));
    EXPECT_FALSE(sCharacterCache->HasCharacterCacheEntry(Guid()));
    CompleteWrite(CharacterDatabase, TransactionOutcome::Committed);
    Manager->Update(0);
    EXPECT_TRUE(sCharacterCache->HasCharacterCacheEntry(Guid()));
    EXPECT_FALSE(Manager->IsAccountBusy(989001));
}

TEST_F(CharacterChangeMgrTest, NegativeCommitReleasesReservationsWithoutPublishingCache)
{
    auto operation = Manager->Begin(989001, 0, "Outcometest");
    auto notification = Enqueue(operation, Snapshot());
    operation.reset();
    bool committed = true;
    notification.AfterComplete([&committed](bool result) { committed = result; });
    CompleteWrite(CharacterDatabase, TransactionOutcome::NotCommitted);
    Manager->Update(0);
    ASSERT_TRUE(notification.InvokeIfReady());
    EXPECT_FALSE(committed);
    EXPECT_FALSE(sCharacterCache->HasCharacterCacheEntry(Guid()));
    EXPECT_FALSE(Manager->IsNameBusy("Outcometest"));
    EXPECT_FALSE(Manager->IsAccountBusy(989001));
    EXPECT_EQ(LoginDatabase.QueueSize(), 0u);
}

TEST_F(CharacterChangeMgrTest, AbsoluteCountAndAuthAcknowledgementRetainTheAccountFence)
{
    auto operation = Manager->Begin(989001, 0, "Outcometest");
    auto notification = Enqueue(operation, Snapshot());
    auto observer = operation;
    operation.reset();
    CompleteWrite(CharacterDatabase, TransactionOutcome::Committed);
    Manager->Update(0);
    EXPECT_TRUE(sCharacterCache->HasCharacterCacheEntry(Guid()));
    EXPECT_FALSE(observer->IsComplete());
    EXPECT_FALSE(Manager->IsLoadBlocked(989001));
    EXPECT_TRUE(Manager->IsAccountBusy(989001));
    CompleteRead(DatabaseResultFixture::Count(7));
    Manager->Update(0);
    std::unique_ptr<SQLOperation> write(LoginDatabase.PopQueuedOperationForTest());
    auto* transaction = dynamic_cast<TransactionWithResultTask*>(write.get());
    ASSERT_NE(transaction, nullptr);
    auto const& queries = transaction->GetTransactionForTest()->GetQueriesForTest();
    ASSERT_EQ(queries.size(), 2u);
    EXPECT_EQ(queries[0].type, SQL_ELEMENT_GUARD);
    auto* statement = std::get<PreparedStatementBase*>(queries[1].element);
    EXPECT_EQ(statement->GetIndex(), uint32(LOGIN_REP_REALM_CHARACTERS));
    EXPECT_EQ(std::get<uint8>(statement->GetParameters()[0].data), 7u);
    EXPECT_TRUE(Manager->IsAccountBusy(989001));
    OutcomeConnection connection;
    connection.Reply.Outcome = TransactionOutcome::Committed;
    write->SetConnection(&connection);
    write->call();
    write.reset();
    Manager->Update(0);
    EXPECT_TRUE(observer->IsComplete());
    observer.reset();
    EXPECT_FALSE(Manager->IsAccountBusy(989001));
}

TEST_F(CharacterChangeMgrTest, FailedCountQueryNeverWritesZeroOrReleasesFence)
{
    auto operation = Manager->Begin(989001, 0, "Outcometest");
    auto notification = Enqueue(operation, Snapshot());
    operation.reset();
    CompleteWrite(CharacterDatabase, TransactionOutcome::Committed);
    Manager->Update(0);
    CompleteRead(nullptr);
    Manager->Update(0);
    EXPECT_EQ(LoginDatabase.QueueSize(), 0u);
    EXPECT_TRUE(Manager->IsAccountBusy(989001));
    Manager->Update(1000);
    CompleteRead(DatabaseResultFixture::Count(1));
    Manager->Update(0);
    CompleteWrite(LoginDatabase, TransactionOutcome::Committed);
    Manager->Update(0);
    EXPECT_FALSE(Manager->IsAccountBusy(989001));
}

TEST_F(CharacterChangeMgrTest, CountOverflowIsNotTruncatedToTheAuthColumn)
{
    Manager->RequestRecount(989001);
    Manager->Update(0);
    CompleteRead(DatabaseResultFixture::Count(256));
    Manager->Update(0);
    EXPECT_EQ(LoginDatabase.QueueSize(), 0u);
}

TEST_F(CharacterChangeMgrTest, ObsoleteCountReadCannotEnqueueAnAuthWrite)
{
    Manager->RequestRecount(989001);
    Manager->Update(0);
    Manager->RequestRecount(989001);
    CompleteRead(DatabaseResultFixture::Count(1));
    Manager->Update(0);
    EXPECT_EQ(LoginDatabase.QueueSize(), 0u);
    Manager->Update(1000);
    CompleteRead(DatabaseResultFixture::Count(2));
    Manager->Update(0);
    EXPECT_EQ(LoginDatabase.QueueSize(), 1u);
}

TEST_F(CharacterChangeMgrTest, UncertainAuthWriterCannotBeOvertakenOrAutomaticallyReleased)
{
    auto operation = Manager->Begin(989001, 0, "Outcometest");
    auto notification = Enqueue(operation, Snapshot());
    operation.reset();
    CompleteWrite(CharacterDatabase, TransactionOutcome::Committed);
    Manager->Update(0);
    CompleteRead(DatabaseResultFixture::Count(1));
    Manager->Update(0);
    CompleteWrite(LoginDatabase, TransactionOutcome::Indeterminate);
    Manager->Update(0);
    EXPECT_TRUE(Manager->IsDegraded());
    EXPECT_TRUE(Manager->IsAccountBusy(989001));
    EXPECT_FALSE(Manager->Begin(989002, 0, "Otherhero"));
    Manager->Update(5000);
    EXPECT_EQ(LoginDatabase.QueueSize(), 0u);
    EXPECT_EQ(CharacterDatabase.QueueSize(), 0u);
}

TEST_F(CharacterChangeMgrTest, UncertainHardDeleteDoesNotTreatAbsenceAsCommitProof)
{
    auto snapshot = Snapshot();
    snapshot.CacheAction = CharacterChangeCacheAction::Erase;
    snapshot.Witness = CharacterChangeWitness::None;
    auto operation = Manager->Begin(989001, 989001);
    auto notification = Enqueue(operation, std::move(snapshot));
    operation.reset();
    CompleteWrite(CharacterDatabase, TransactionOutcome::Indeterminate);
    Manager->Update(0);
    EXPECT_TRUE(Manager->IsDegraded());
    EXPECT_TRUE(Manager->IsLoadBlocked(989001));
    Manager->Update(1000);
    CompleteRead(nullptr, CHAR_SEL_CHANGE_IDENTITY);
    Manager->Update(0);
    EXPECT_TRUE(Manager->IsGuidBusy(989001));
    EXPECT_TRUE(Manager->IsDegraded());
}

TEST_F(CharacterChangeMgrTest, PositiveFreshIdentityCanReconcileWithoutASecondSuccessNotification)
{
    auto operation = Manager->Begin(989001, 0, "Outcometest");
    auto notification = Enqueue(operation, Snapshot(), false);
    operation.reset();
    uint32 notifications = 0;
    notification.AfterComplete(
        [&notifications](bool committed)
        {
            ++notifications;
            EXPECT_FALSE(committed);
        });
    CompleteWrite(CharacterDatabase, TransactionOutcome::Indeterminate);
    Manager->Update(0);
    ASSERT_TRUE(notification.InvokeIfReady());
    Manager->Update(1000);
    using Type = DatabaseFieldTypes;
    auto identity = std::make_shared<DatabaseResultFixture>(
        std::vector<std::string>{"989001", "Outcometest", "1", "1", "0", "1", "0", "0", "", "0"},
        std::vector<Type>{Type::Int32, Type::Null, Type::Int8, Type::Int8, Type::Int8, Type::Int8, Type::Int16,
                          Type::Int32, Type::Null, Type::Int64});
    CompleteRead(identity, CHAR_SEL_CHANGE_IDENTITY);
    Manager->Update(0);
    EXPECT_FALSE(Manager->IsDegraded());
    EXPECT_TRUE(sCharacterCache->HasCharacterCacheEntry(Guid()));
    EXPECT_FALSE(Manager->IsAccountBusy(989001));
    EXPECT_EQ(notifications, 1u);
}
