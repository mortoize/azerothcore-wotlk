/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright
 * information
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

#ifndef AC_FEATURE_ACCESS_MGR_IMPL_H
#define AC_FEATURE_ACCESS_MGR_IMPL_H

#include <atomic>
#include <chrono>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include "AsyncCallbackProcessor.h"
#include "CommandReply.h"
#include "DatabaseEnv.h"
#include "FeatureAccessMgr.h"
#include "QueryCallback.h"
#include "Transaction.h"

struct FeatureAccessMgr::Impl
{
    struct Definition
    {
        std::string Name;
        bool Enabled = false;
        ExtraStatus Extra;
        bool Ready = false;
    };
    struct Entry
    {
        Snapshot Current;
        Snapshot Previous;
        uint64 Generation = 1;
        uint64 LoadedAt = 0;
        uint64 RetryAfter = 0;
        bool Loading = false;
        uint32 PendingWrites = 0;
    };
    struct Command;
    std::vector<std::function<bool(Player*)>> CompanionExits;
    std::mutex Mutex;
    std::atomic<bool> Active{false};
    std::unordered_map<uint32, Definition> Features;
    std::unordered_map<uint32, Entry> Entries;
    std::unordered_set<uint32> Requested;
    std::vector<Listener> Listeners;
    QueryCallbackProcessor Queries;
    AsyncCallbackProcessor<TransactionCallback> Transactions;
    std::vector<std::shared_ptr<Command>> Commands;
    std::unordered_map<uint32, std::string> AccountWriters;
    bool JournalReady = false;
    bool JournalPending = false;
    uint64 JournalRetry = 0;
    uint64 Clock = 0;
    uint32 SweepTimer = 0;

    void Load(uint32 accountId, uint64 generation);
    void UpdateCommands();
    void StopCommands();
};

#endif
