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

#ifndef AC_FEATURE_ACCESS_MGR_H
#define AC_FEATURE_ACCESS_MGR_H

#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "CommandExecutionContext.h"
#include "DatabaseEnvFwd.h"
#include "Define.h"

class ChatHandler;
class Player;

struct FeaturePermissionRow
{
    uint32 PermissionId = 0;
    int32 RealmId = 0;
    bool Granted = false;
};

struct AC_GAME_API FeatureAccessSnapshot
{
    uint32 AccountId = 0;
    uint32 RealmId = 0;
    uint64 Generation = 0;
    uint8 Security = 0;
    uint8 GlobalSecurity = 0;
    uint8 ProtectionSecurity() const { return GlobalSecurity > Security ? GlobalSecurity : Security; }
    bool Exists = false;
    bool Ready = false;
    std::string AccountName;
    std::set<uint32> Permissions;
    std::set<uint32> BlockedPermissions;
    std::vector<FeaturePermissionRow> Rows;

    bool HasAccess(uint32 permission) const
    {
        return Ready && Exists && (Security >= 2 || Permissions.count(permission));
    }
    bool HasLocalGrant(uint32 permission) const;
    bool HasLocalDeny(uint32 permission) const;
};

// Register on the world thread. Snapshot reads/request scheduling are
// map-thread safe.
class AC_GAME_API FeatureAccessMgr
{
public:
    using Snapshot = std::shared_ptr<FeatureAccessSnapshot const>;
    using Listener = std::function<void(uint32, Snapshot, Snapshot)>;
    using ExtraStatus = std::function<std::pair<std::string, std::string>(CommandExecutionContext const&)>;

    static FeatureAccessMgr& Instance();
    void Register(uint32 permission, std::string name, bool enabled, ExtraStatus extra = {});
    void SetEnabled(uint32 permission, bool enabled);
    bool IsReady(uint32 permission) const;
    void AddListener(Listener listener);
    // Optional modules may settle a managed companion before its controller
    // releases it.
    void RegisterCompanionExit(std::function<bool(Player*)> handler);
    bool PrepareCompanionExit(Player* player);
    Snapshot Get(uint32 accountId);
    void Invalidate(uint32 accountId);
    void InvalidateAll();
    void Commit(uint32 accountId, LoginDatabaseTransaction transaction, std::function<void(bool)> complete = {});
    void Update(uint32 diff);
    void Shutdown();
    bool HandleCommand(ChatHandler* handler, uint32 permission, char const* arguments);
    static std::string Escape(std::string const& text);
    static std::string Envelope(bool ok, std::string const& data, std::string const& error = {});

private:
    FeatureAccessMgr();
    ~FeatureAccessMgr();
    FeatureAccessMgr(FeatureAccessMgr const&) = delete;
    FeatureAccessMgr& operator=(FeatureAccessMgr const&) = delete;
    struct Impl;
    std::unique_ptr<Impl> _impl;
};

#endif
