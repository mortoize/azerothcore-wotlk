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

#ifndef CHARACTER_CHANGE_REGISTRY_H
#define CHARACTER_CHANGE_REGISTRY_H

#include <limits>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>

#include "Define.h"

namespace Acore
{
    // World-thread state. Pending operations retain their leases outside this weak registry.
    class CharacterChangeRegistry
    {
    public:
        class Lease
        {
        public:
            Lease(uint64 id, uint32 account, uint32 guid, std::string name)
                : Id(id),
                  AccountId(account),
                  Name(std::move(name)),
                  Owner("character-change:" + std::to_string(id)),
                  _guid(guid)
            {
            }

            uint64 const Id;
            uint32 const AccountId;
            std::string const Name;
            std::string const Owner;
            [[nodiscard]] uint32 GetGuid() const { return _guid; }

        private:
            friend class CharacterChangeRegistry;
            uint32 _guid;
        };

        using Ticket = std::shared_ptr<Lease>;

        // Names must already be normalized. Account zero is only valid for an existing GUID.
        Ticket Begin(uint32 account, uint32 guid, std::string name)
        {
            if ((!account && !guid) || IsDegraded() || IsAccountBusy(account) || IsGuidBusy(guid) || IsNameBusy(name) ||
                _nextId == std::numeric_limits<uint64>::max())
                return nullptr;

            auto lease = std::make_shared<Lease>(++_nextId, account, guid, std::move(name));
            if (account)
                _accounts[account] = lease;

            if (guid)
                _guids[guid] = lease;

            if (!lease->Name.empty())
                _names[lease->Name] = lease;

            return lease;
        }

        bool BindGuid(Ticket const& lease, uint32 guid)
        {
            if (!Owns(lease) || !guid || (lease->GetGuid() && lease->GetGuid() != guid) ||
                IsGuidBusy(guid, lease->Owner))
                return false;

            lease->_guid = guid;
            _guids[guid] = lease;
            return true;
        }

        [[nodiscard]] bool IsAccountBusy(uint32 account, std::string_view owner = {}) const
        {
            auto entry = _accounts.find(account);
            return entry != _accounts.end() && Busy(entry->second, owner);
        }

        [[nodiscard]] bool IsGuidBusy(uint32 guid, std::string_view owner = {}) const
        {
            auto entry = _guids.find(guid);
            return entry != _guids.end() && Busy(entry->second, owner);
        }

        [[nodiscard]] bool IsNameBusy(std::string_view name, std::string_view owner = {}) const
        {
            auto entry = _names.find(name);
            return entry != _names.end() && Busy(entry->second, owner);
        }

        bool MarkIndeterminate(Ticket const& lease)
        {
            if (!Owns(lease))
                return false;

            _uncertain.insert(lease->Id);
            return true;
        }

        // Invoke only after a positive durable witness or an independently proved closed-writer resolution.
        bool ResolveIndeterminate(Ticket const& lease) { return Owns(lease) && _uncertain.erase(lease->Id) != 0; }

        [[nodiscard]] bool IsDegraded() const { return !_uncertain.empty(); }
        [[nodiscard]] std::size_t TrackedKeys() const { return _accounts.size() + _guids.size() + _names.size(); }

        void Sweep()
        {
            auto expired = [](auto const& entry) { return entry.second.expired(); };
            std::erase_if(_accounts, expired);
            std::erase_if(_guids, expired);
            std::erase_if(_names, expired);
        }

    private:
        static bool Busy(std::weak_ptr<Lease> const& weak, std::string_view owner)
        {
            auto lease = weak.lock();
            return lease && lease->Owner != owner;
        }

        bool Owns(Ticket const& lease) const
        {
            if (!lease)
                return false;

            if (lease->AccountId)
            {
                auto entry = _accounts.find(lease->AccountId);
                return entry != _accounts.end() && entry->second.lock() == lease;
            }

            auto entry = _guids.find(lease->GetGuid());
            return entry != _guids.end() && entry->second.lock() == lease;
        }

        uint64 _nextId = 0;
        std::map<uint32, std::weak_ptr<Lease>> _accounts;
        std::map<uint32, std::weak_ptr<Lease>> _guids;
        std::map<std::string, std::weak_ptr<Lease>, std::less<>> _names;
        std::set<uint64> _uncertain;
    };
}  // namespace Acore

#endif
