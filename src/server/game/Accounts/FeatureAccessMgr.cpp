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

#include "FeatureAccessMgr.h"

#include <ctime>
#include <iomanip>
#include <sstream>

#include "AccountMgr.h"
#include "FeatureAccessMgrImpl.h"
#include "Log.h"
#include "QueryResult.h"
#include "RBAC.h"
#include "Realm.h"
#include "StringFormat.h"
#include "WorldSession.h"
#include "WorldSessionMgr.h"

bool FeatureAccessSnapshot::HasLocalGrant(uint32 permission) const
{
    for (auto const& row : Rows)
        if (row.PermissionId == permission && row.RealmId == static_cast<int32>(RealmId) && row.Granted)
            return true;

    return false;
}

bool FeatureAccessSnapshot::HasLocalDeny(uint32 permission) const
{
    for (auto const& row : Rows)
        if (row.PermissionId == permission && row.RealmId == static_cast<int32>(RealmId) && !row.Granted)
            return true;

    return false;
}

FeatureAccessMgr& FeatureAccessMgr::Instance()
{
    static FeatureAccessMgr instance;
    return instance;
}

FeatureAccessMgr::FeatureAccessMgr() : _impl(std::make_unique<Impl>()) {}
FeatureAccessMgr::~FeatureAccessMgr() = default;

void FeatureAccessMgr::Register(uint32 permission, std::string name, bool enabled, ExtraStatus extra)
{
    auto const* definition = sAccountMgr->GetRBACPermission(permission);
    bool ready = definition && definition->GetName() == name;
    if (!ready)
    {
        LOG_ERROR("rbac",
                  "Feature permission {} must be registered as '{}'; access "
                  "remains unavailable",
                  permission, name);
    }
    std::lock_guard<std::mutex> lock(_impl->Mutex);
    _impl->Features[permission] = {std::move(name), enabled, std::move(extra), ready};
    _impl->Active = true;
}

void FeatureAccessMgr::SetEnabled(uint32 permission, bool enabled)
{
    std::lock_guard<std::mutex> lock(_impl->Mutex);
    auto found = _impl->Features.find(permission);
    if (found != _impl->Features.end())
        found->second.Enabled = enabled;
}

bool FeatureAccessMgr::IsReady(uint32 permission) const
{
    std::lock_guard<std::mutex> lock(_impl->Mutex);
    auto found = _impl->Features.find(permission);
    return found != _impl->Features.end() && found->second.Ready;
}

void FeatureAccessMgr::AddListener(Listener listener) { _impl->Listeners.push_back(std::move(listener)); }

FeatureAccessMgr::Snapshot FeatureAccessMgr::Get(uint32 accountId)
{
    if (!_impl->Active || !accountId)
        return {};

    std::lock_guard<std::mutex> lock(_impl->Mutex);
    auto& entry = _impl->Entries[accountId];
    if (!entry.Current && !entry.Loading && !entry.PendingWrites && entry.RetryAfter <= _impl->Clock)
        _impl->Requested.insert(accountId);

    return entry.Current;
}

void FeatureAccessMgr::Invalidate(uint32 accountId)
{
    if (!_impl->Active || !accountId)
        return;

    std::lock_guard<std::mutex> lock(_impl->Mutex);
    auto& entry = _impl->Entries[accountId];
    if (entry.Current)
        entry.Previous = entry.Current;

    entry.Current.reset();
    ++entry.Generation;
    entry.Loading = false;
    entry.RetryAfter = 0;
    _impl->Requested.insert(accountId);
}

void FeatureAccessMgr::InvalidateAll()
{
    if (!_impl->Active)
        return;

    std::lock_guard<std::mutex> lock(_impl->Mutex);
    for (auto& [permission, feature] : _impl->Features)
    {
        auto const* definition = sAccountMgr->GetRBACPermission(permission);
        feature.Ready = definition && definition->GetName() == feature.Name;
    }
    for (auto& [accountId, entry] : _impl->Entries)
    {
        if (entry.Current)
            entry.Previous = entry.Current;

        entry.Current.reset();
        ++entry.Generation;
        entry.Loading = false;
        entry.RetryAfter = 0;
        _impl->Requested.insert(accountId);
    }
}

void FeatureAccessMgr::Commit(uint32 accountId, LoginDatabaseTransaction transaction,
                              std::function<void(bool)> complete)
{
    if (!_impl->Active && !complete)
    {
        LoginDatabase.CommitTransaction(transaction);
        return;
    }
    {
        std::lock_guard<std::mutex> lock(_impl->Mutex);
        ++_impl->Entries[accountId].PendingWrites;
    }
    Invalidate(accountId);
    _impl->Transactions.AddCallback(LoginDatabase.AsyncCommitTransaction(transaction))
        .AfterComplete(
            [this, accountId, complete = std::move(complete)](bool success)
            {
                {
                    std::lock_guard<std::mutex> lock(_impl->Mutex);
                    auto& entry = _impl->Entries[accountId];
                    if (entry.PendingWrites)
                        --entry.PendingWrites;
                }
                FeatureAccessMgr::Instance().Invalidate(accountId);
                if (WorldSession* session = sWorldSessionMgr->FindSession(accountId))
                    session->InvalidateRBACData();

                if (complete)
                    complete(success);
            });
}

void FeatureAccessMgr::Impl::Load(uint32 accountId, uint64 generation)
{
    auto* statement = LoginDatabase.GetPreparedStatement(LOGIN_SEL_FEATURE_ACCESS);
    statement->SetData(0, realm.Id.Realm);
    statement->SetData(1, accountId);
    statement->SetData(2, realm.Id.Realm);
    Queries.AddCallback(LoginDatabase.AsyncQuery(statement).WithPreparedCallback(
        [this, accountId, generation](PreparedQueryResult result)
        {
            auto snapshot = std::make_shared<FeatureAccessSnapshot>();
            snapshot->AccountId = accountId;
            snapshot->RealmId = realm.Id.Realm;
            snapshot->Generation = generation;
            snapshot->Ready = result != nullptr;
            if (result)
            {
                Field* first = result->Fetch();
                snapshot->Exists = !first[0].IsNull();
                if (snapshot->Exists)
                {
                    snapshot->AccountName = first[1].Get<std::string>();
                    snapshot->Security = first[2].Get<uint8>();
                    snapshot->GlobalSecurity = first[6].Get<uint8>();
                    rbac::RBACData access(accountId, snapshot->AccountName, realm.Id.Realm, snapshot->Security);
                    do
                    {
                        Field* fields = result->Fetch();
                        if (fields[3].IsNull())
                            continue;

                        FeaturePermissionRow row{fields[3].Get<uint32>(), fields[5].Get<int32>(),
                                                 fields[4].Get<bool>()};
                        snapshot->Rows.push_back(row);
                        if (row.Granted)
                            access.GrantPermission(row.PermissionId);
                        else
                            access.DenyPermission(row.PermissionId);
                    } while (result->NextRow());
                    access.LoadFromDBCallback(nullptr);
                    snapshot->Permissions = access.GetPermissions();
                    for (auto const& [permission, definition] : Features)
                    {
                        if (snapshot->Permissions.count(permission))
                            continue;

                        rbac::RBACData probe = access;
                        probe.GrantPermission(permission);
                        probe.LoadFromDBCallback(nullptr);
                        if (!probe.HasPermission(permission))
                            snapshot->BlockedPermissions.insert(permission);
                    }
                }
            }
            Snapshot previous;
            {
                std::lock_guard<std::mutex> lock(Mutex);
                auto found = Entries.find(accountId);
                if (found == Entries.end() || found->second.Generation != generation)
                    return;

                auto& entry = found->second;
                entry.Loading = false;
                entry.LoadedAt = Clock;
                if (!snapshot->Ready)
                {
                    entry.RetryAfter = Clock + 5000;
                    return;
                }
                previous = entry.Previous;
                entry.Current = snapshot;
                entry.Previous.reset();
            }
            for (auto const& listener : Listeners)
                listener(accountId, previous, snapshot);
        }));
}

void FeatureAccessMgr::Update(uint32 diff)
{
    if (!_impl->Active)
        return;

    {
        std::lock_guard<std::mutex> lock(_impl->Mutex);
        _impl->Clock += diff;
    }
    if (!_impl->JournalReady && !_impl->JournalPending && _impl->Clock >= _impl->JournalRetry)
    {
        _impl->JournalPending = true;
        auto tx = LoginDatabase.BeginTransaction();
        auto stmt = LoginDatabase.GetPreparedStatement(LOGIN_UPD_FEATURE_RECOVERY);
        stmt->SetData(0, realm.Id.Realm);
        tx->Append(stmt);
        _impl->Transactions.AddCallback(LoginDatabase.AsyncCommitTransaction(tx))
            .AfterComplete(
                [this](bool ok)
                {
                    _impl->JournalPending = false;
                    _impl->JournalReady = ok;
                    _impl->JournalRetry = _impl->Clock + 5000;
                });
    }
    _impl->Queries.ProcessReadyCallbacks();
    _impl->Transactions.ProcessReadyCallbacks();
    std::vector<std::pair<uint32, uint64>> requests;
    {
        std::lock_guard<std::mutex> lock(_impl->Mutex);
        for (auto it = _impl->Requested.begin(); it != _impl->Requested.end() && requests.size() < 16;)
        {
            auto& entry = _impl->Entries[*it];
            if (entry.PendingWrites)
            {
                ++it;
                continue;
            }
            if (!entry.Loading)
            {
                entry.Loading = true;
                requests.emplace_back(*it, entry.Generation);
            }
            it = _impl->Requested.erase(it);
        }
        _impl->SweepTimer += diff;
        if (_impl->SweepTimer >= 60000)
        {
            _impl->SweepTimer = 0;
            for (auto it = _impl->Entries.begin(); it != _impl->Entries.end();)
            {
                if (!it->second.Loading && _impl->Clock - it->second.LoadedAt >= 120000 &&
                    !sWorldSessionMgr->FindSession(it->first) && !_impl->AccountWriters.count(it->first))
                    it = _impl->Entries.erase(it);
                else
                    ++it;
            }
        }
    }
    for (auto const& [accountId, generation] : requests)
        _impl->Load(accountId, generation);

    _impl->UpdateCommands();
}

void FeatureAccessMgr::Shutdown() { _impl->StopCommands(); }

std::string FeatureAccessMgr::Escape(std::string const& text)
{
    std::string result = "\"";
    char const* digits = "0123456789abcdef";
    for (unsigned char character : text)
    {
        if (character == '\"' || character == '\\')
        {
            result += '\\';
            result += character;
        }
        else if (character < 32)
        {
            result += "\\u00";
            result += digits[character >> 4];
            result += digits[character & 15];
        }
        else
            result += character;
    }
    return result + "\"";
}

std::string FeatureAccessMgr::Envelope(bool ok, std::string const& data, std::string const& error)
{
    std::time_t now = std::time(nullptr);
    std::ostringstream timestamp;
    timestamp << std::put_time(std::gmtime(&now), "%Y-%m-%dT%H:%M:%SZ");
    return "{\"schemaVersion\":1,\"ok\":" + std::string(ok ? "true" : "false") +
           ",\"realmId\":" + Escape(std::to_string(realm.Id.Realm)) + ",\"evaluatedAt\":" + Escape(timestamp.str()) +
           (ok ? ",\"data\":" + data
               : ",\"error\":{\"code\":" + Escape(error) + ",\"message\":" + Escape(data) + ",\"details\":{}}") +
           "}";
}

void FeatureAccessMgr::RegisterCompanionExit(std::function<bool(Player*)> handler)
{
    std::lock_guard<std::mutex> lock(_impl->Mutex);
    _impl->CompanionExits.push_back(std::move(handler));
}

bool FeatureAccessMgr::PrepareCompanionExit(Player* player)
{
    std::vector<std::function<bool(Player*)>> handlers;
    {
        std::lock_guard<std::mutex> lock(_impl->Mutex);
        handlers = _impl->CompanionExits;
    }
    for (auto const& handler : handlers)
        if (!handler(player))
            return false;
    return true;
}
