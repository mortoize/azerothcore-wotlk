/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "MailMgr.h"
#include "gtest/gtest.h"

#include <memory>
#include <thread>

namespace
{
struct DestructionLog
{
    uint32 Count = 0;
    std::thread::id LastThread;
};

struct CommittedDelivery
{
    CommittedDelivery(uint32 id, DestructionLog& log) : Id(id), Log(log) { }
    ~CommittedDelivery()
    {
        ++Log.Count;
        Log.LastThread = std::this_thread::get_id();
    }
    uint32 Id;
    DestructionLog& Log;
};
using Queue = MailLoginDeliveryQueue<CommittedDelivery>;
}

TEST(MailLoginDeliveryQueueTest, CommitDuringLoginIsHeldUntilSnapshotHasFinished)
{
    DestructionLog log;
    Queue queue;
    auto ticket = queue.Begin(42);
    ASSERT_TRUE(ticket);
    EXPECT_TRUE(queue.Enqueue(42, std::make_unique<CommittedDelivery>(1001, log)));
    EXPECT_EQ(log.Count, 0u);
    EXPECT_EQ(queue.PendingDeliveries(), 1u);
    auto publish = queue.Finish(ticket);
    ASSERT_EQ(publish.size(), 1u);
    EXPECT_EQ(publish[0]->Id, 1001u);
    EXPECT_FALSE(ticket->IsLoading());
    EXPECT_EQ(queue.PendingLogins(), 0u);
    EXPECT_EQ(queue.PendingDeliveries(), 0u);
    EXPECT_TRUE(queue.Finish(ticket).empty());
    EXPECT_EQ(log.Count, 0u);
    publish.clear();
    EXPECT_EQ(log.Count, 1u);
}

TEST(MailLoginDeliveryQueueTest, CommitAfterLoginOrForOfflineRecipientIsNotRetained)
{
    DestructionLog log;
    Queue queue;
    EXPECT_FALSE(queue.Enqueue(42, std::make_unique<CommittedDelivery>(1001, log)));
    EXPECT_EQ(log.Count, 1u);
    auto ticket = queue.Begin(42);
    ASSERT_TRUE(ticket);
    EXPECT_TRUE(queue.Finish(ticket).empty());
    EXPECT_FALSE(queue.Enqueue(42, std::make_unique<CommittedDelivery>(1002, log)));
    EXPECT_EQ(log.Count, 2u);
    EXPECT_EQ(queue.PendingDeliveries(), 0u);
}

TEST(MailLoginDeliveryQueueTest, WorkerCancellationDefersObjectDestructionToWorldSweep)
{
    DestructionLog log;
    Queue queue;
    auto ticket = queue.Begin(42);
    ASSERT_TRUE(ticket);
    ASSERT_TRUE(queue.Enqueue(42, std::make_unique<CommittedDelivery>(1001, log)));
    std::thread worker([ticket] { ticket->Cancel(); });
    worker.join();
    EXPECT_FALSE(ticket->IsLoading());
    EXPECT_EQ(log.Count, 0u);
    EXPECT_EQ(queue.PendingDeliveries(), 1u);
    queue.SweepCancelled();
    EXPECT_EQ(log.Count, 1u);
    EXPECT_EQ(log.LastThread, std::this_thread::get_id());
    EXPECT_EQ(queue.PendingLogins(), 0u);
    EXPECT_EQ(queue.PendingDeliveries(), 0u);
    EXPECT_TRUE(queue.Finish(ticket).empty());
}

TEST(MailLoginDeliveryQueueTest, StaleCancelledTicketCannotConsumeANewerLogin)
{
    DestructionLog log;
    Queue queue;
    auto old = queue.Begin(42);
    ASSERT_TRUE(old);
    ASSERT_TRUE(queue.Enqueue(42, std::make_unique<CommittedDelivery>(1001, log)));
    old->Cancel();
    auto current = queue.Begin(42);
    ASSERT_TRUE(current);
    ASSERT_NE(old, current);
    EXPECT_EQ(log.Count, 1u);
    ASSERT_TRUE(queue.Enqueue(42, std::make_unique<CommittedDelivery>(1002, log)));
    EXPECT_TRUE(queue.Finish(old).empty());
    EXPECT_TRUE(current->IsLoading());
    auto publish = queue.Finish(current);
    ASSERT_EQ(publish.size(), 1u);
    EXPECT_EQ(publish[0]->Id, 1002u);
    EXPECT_EQ(log.Count, 1u);
}

TEST(MailLoginDeliveryQueueTest, ExactLoginAndGlobalDeliveryBoundsDoNotExposeStaleSnapshots)
{
    DestructionLog log;
    Queue queue(2, 3, 2);
    auto first = queue.Begin(42);
    auto second = queue.Begin(43);
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    EXPECT_FALSE(queue.Begin(44));
    EXPECT_FALSE(queue.Begin(42));
    ASSERT_TRUE(queue.Enqueue(42, std::make_unique<CommittedDelivery>(1001, log)));
    ASSERT_TRUE(queue.Enqueue(42, std::make_unique<CommittedDelivery>(1002, log)));
    ASSERT_TRUE(queue.Enqueue(43, std::make_unique<CommittedDelivery>(1003, log)));
    EXPECT_EQ(queue.PendingDeliveries(), 3u);
    EXPECT_FALSE(queue.Enqueue(43, std::make_unique<CommittedDelivery>(1004, log)));
    EXPECT_FALSE(second->IsLoading());
    EXPECT_TRUE(first->IsLoading());
    EXPECT_TRUE(queue.Finish(second).empty());
    EXPECT_EQ(log.Count, 2u);
    auto publish = queue.Finish(first);
    ASSERT_EQ(publish.size(), 2u);
    EXPECT_EQ(publish[0]->Id, 1001u);
    EXPECT_EQ(publish[1]->Id, 1002u);
    EXPECT_EQ(queue.PendingLogins(), 0u);
    EXPECT_EQ(queue.PendingDeliveries(), 0u);
}

TEST(MailLoginDeliveryQueueTest, PerRecipientOverflowDoesNotCancelOtherRecipients)
{
    DestructionLog log;
    Queue queue(2, 10, 1);
    auto first = queue.Begin(42);
    auto second = queue.Begin(43);
    ASSERT_TRUE(queue.Enqueue(42, std::make_unique<CommittedDelivery>(1001, log)));
    EXPECT_FALSE(queue.Enqueue(42, std::make_unique<CommittedDelivery>(1002, log)));
    ASSERT_TRUE(queue.Enqueue(43, std::make_unique<CommittedDelivery>(1003, log)));
    queue.SweepCancelled();
    EXPECT_FALSE(first->IsLoading());
    EXPECT_TRUE(second->IsLoading());
    EXPECT_EQ(log.Count, 2u);
    EXPECT_EQ(queue.PendingDeliveries(), 1u);
    auto publish = queue.Finish(second);
    ASSERT_EQ(publish.size(), 1u);
    EXPECT_EQ(publish[0]->Id, 1003u);
}

TEST(MailLoginDeliveryQueueTest, NullPayloadAndInvalidReceiverDoNotConsumeCapacity)
{
    Queue queue(1, 1, 1);
    EXPECT_FALSE(queue.Begin(0));
    auto ticket = queue.Begin(42);
    ASSERT_TRUE(ticket);
    EXPECT_FALSE(queue.Enqueue(42, nullptr));
    EXPECT_TRUE(ticket->IsLoading());
    EXPECT_EQ(queue.PendingDeliveries(), 0u);
    EXPECT_EQ(queue.PendingLogins(), 1u);
    EXPECT_TRUE(queue.Finish(nullptr).empty());
    EXPECT_TRUE(ticket->IsLoading());
}

TEST(MailLoginDeliveryQueueTest, ShutdownCancelsTicketsAndReleasesEveryOwnedPayload)
{
    DestructionLog log;
    Queue queue;
    auto first = queue.Begin(42);
    auto second = queue.Begin(43);
    ASSERT_TRUE(queue.Enqueue(42, std::make_unique<CommittedDelivery>(1001, log)));
    ASSERT_TRUE(queue.Enqueue(43, std::make_unique<CommittedDelivery>(1002, log)));
    queue.Clear();
    EXPECT_FALSE(first->IsLoading());
    EXPECT_FALSE(second->IsLoading());
    EXPECT_EQ(log.Count, 2u);
    EXPECT_EQ(queue.PendingLogins(), 0u);
    EXPECT_EQ(queue.PendingDeliveries(), 0u);
    EXPECT_TRUE(queue.Finish(first).empty());
    EXPECT_TRUE(queue.Finish(second).empty());
}
