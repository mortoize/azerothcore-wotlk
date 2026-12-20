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

#include "DatabaseTransactionQueue.h"
#include "PCQueue.h"
#include "Transaction.h"
#include <gtest/gtest.h>
#include <thread>

namespace
{
    class DatabaseTransactionQueueTest : public ::testing::Test
    {
    protected:
        ProducerConsumerQueue<SQLOperation*> Workers;
        std::shared_ptr<DatabaseTransactionQueue> Ordered = std::make_shared<DatabaseTransactionQueue>(Workers);

        void TearDown() override
        {
            Ordered->Cancel();
            Workers.Cancel();
        }

        void Submit(uint64 id, std::vector<uint64> keys)
        {
            auto transaction = std::make_shared<TransactionBase>();
            transaction->Append(std::to_string(id));
            Ordered->Push(std::make_unique<TransactionTask>(transaction), std::move(keys));
        }

        std::unique_ptr<SQLOperation> Take(uint64 expected)
        {
            SQLOperation* operation = nullptr;
            EXPECT_TRUE(Workers.Pop(operation));
            auto* task = dynamic_cast<TransactionTask*>(operation);
            if (task)
                EXPECT_EQ(std::get<std::string>(task->GetTransactionForTest()->GetQueriesForTest().front().element),
                          std::to_string(expected));
            else
                ADD_FAILURE() << "Expected a transaction task";
            return std::unique_ptr<SQLOperation>(operation);
        }
    };
} // namespace

TEST_F(DatabaseTransactionQueueTest, SamePetSnapshotsCannotOvertakeOneAnother)
{
    Submit(1, {100, 100, 0});
    Submit(2, {100});
    Submit(3, {100});
    auto first = Take(1);
    EXPECT_TRUE(Workers.Empty());
    EXPECT_EQ(Ordered->Waiting(), 2u);
    first.reset();
    auto second = Take(2);
    EXPECT_TRUE(Workers.Empty());
    second.reset();
    auto third = Take(3);
    EXPECT_EQ(Ordered->Waiting(), 0u);
}

TEST_F(DatabaseTransactionQueueTest, DifferentOwnersRemainParallel)
{
    Submit(1, {100});
    Submit(2, {100});
    Submit(3, {200});
    auto first = Take(1);
    auto independent = Take(3);
    EXPECT_TRUE(Workers.Empty());
    independent.reset();
    EXPECT_TRUE(Workers.Empty());
    first.reset();
    auto second = Take(2);
}

TEST_F(DatabaseTransactionQueueTest, TradeWaitsForBothOwnersAndBlocksLaterWritesToEither)
{
    Submit(1, {100});
    Submit(2, {200});
    Submit(3, {200, 100});
    Submit(4, {100});
    Submit(5, {200});
    auto first = Take(1);
    auto second = Take(2);
    first.reset();
    EXPECT_TRUE(Workers.Empty());
    second.reset();
    auto trade = Take(3);
    EXPECT_TRUE(Workers.Empty());
    trade.reset();
    EXPECT_EQ(Workers.Size(), 2u);
    auto fourth = Take(4);
    auto fifth = Take(5);
}

TEST_F(DatabaseTransactionQueueTest, ConcurrentCompletionsReleaseAMultiOwnerTransactionOnce)
{
    Submit(1, {100});
    Submit(2, {200});
    Submit(3, {100, 200});
    auto first = Take(1);
    auto second = Take(2);
    std::thread a([task = std::move(first)]() mutable { task.reset(); });
    std::thread b([task = std::move(second)]() mutable { task.reset(); });
    a.join();
    b.join();
    EXPECT_EQ(Workers.Size(), 1u);
    auto third = Take(3);
    EXPECT_TRUE(Workers.Empty());
}

TEST_F(DatabaseTransactionQueueTest, GracefulShutdownStillDrainsTheOrderedBacklog)
{
    Submit(1, {100});
    Submit(2, {100});
    auto first = Take(1);
    Workers.Shutdown();
    first.reset();
    SQLOperation* second = nullptr;
    Workers.WaitAndPop(second);
    ASSERT_NE(second, nullptr);
    delete second;
    EXPECT_EQ(Ordered->Waiting(), 0u);
    SQLOperation* end = nullptr;
    Workers.WaitAndPop(end);
    EXPECT_EQ(end, nullptr);
}

TEST_F(DatabaseTransactionQueueTest, CancellationDoesNotDispatchWaitingTasksOrReenterTheWorkerLock)
{
    Submit(1, {100});
    Submit(2, {100});
    Ordered->Cancel();
    Workers.Cancel();
    EXPECT_TRUE(Workers.Empty());
    EXPECT_EQ(Ordered->Waiting(), 0u);
}

TEST_F(DatabaseTransactionQueueTest, UnkeyedTransactionsUseTheExistingParallelQueue)
{
    Submit(1, {100});
    Submit(2, {});
    auto first = Take(1);
    auto second = Take(2);
    EXPECT_EQ(Ordered->Waiting(), 0u);
}
