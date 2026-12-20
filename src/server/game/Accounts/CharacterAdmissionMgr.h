/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or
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

#ifndef AC_CHARACTER_ADMISSION_MGR_H
#define AC_CHARACTER_ADMISSION_MGR_H

#include "CharacterAdmissionState.h"
#include "Define.h"
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>

class AC_GAME_API CharacterAdmissionTicket
{
public:
    ~CharacterAdmissionTicket();
    CharacterAdmissionTicket(CharacterAdmissionTicket const&) = delete;
    CharacterAdmissionTicket& operator=(CharacterAdmissionTicket const&) = delete;
    bool Valid() const;

private:
    friend class CharacterAdmissionMgr;
    CharacterAdmissionTicket(std::shared_ptr<Acore::CharacterAdmissionState> state,
                             Acore::CharacterAdmissionState::Token token,
                             std::optional<Acore::CharacterAdmissionState::Token> secondary = {})
        : _state(std::move(state)), _token(token), _secondary(secondary)
    {
    }
    std::shared_ptr<Acore::CharacterAdmissionState> _state;
    Acore::CharacterAdmissionState::Token _token;
    std::optional<Acore::CharacterAdmissionState::Token> _secondary;
};

class AC_GAME_API CharacterAdmissionMgr
{
public:
    using Ticket = std::shared_ptr<CharacterAdmissionTicket>;
    static CharacterAdmissionMgr& Instance();

    // Enable before character admission begins. Disable only after all tickets and protections are gone.
    bool SetActive(bool active);
    bool IsActive() const { return _active.load(); }
    // Register or replace on the world thread. Checks inspect pending work without SQL or state mutation.
    void RegisterCheck(std::string const& name, std::function<Acore::AdmissionFailure(uint32)> check);
    void UnregisterCheck(std::string const& name);
    bool HasCheck(std::string const& name) const { return _checks.contains(name); }
    Ticket BeginLoad(uint32 guid, uint32 account = 0);
    Ticket BeginAccountChange(uint32 account);
    // Acquire on the world thread after runtime sessions are checked. Ownership does not acknowledge queued SQL saves.
    Ticket AcquireCharacter(uint32 guid, std::string const& owner, Acore::AdmissionFailure& failure);
    Ticket AcquireAccount(uint32 account, std::string const& owner, Acore::AdmissionFailure& failure);
    bool CanLoad(uint32 guid, uint32 account = 0) const;
    bool CanDeleteAccount(uint32 account) const;
    bool CanChange(uint32 guid, std::string const& owner = {}) const;
    bool CanChangeAccount(uint32 account, std::string const& owner = {}) const;
    // References prevent identity changes and deletion while normal character login remains available.
    bool ReferenceCharacter(uint32 guid, std::string const& owner);
    bool ReferenceAccount(uint32 account, std::string const& owner);
    bool UnreferenceCharacter(uint32 guid, std::string const& owner);
    bool UnreferenceAccount(uint32 account, std::string const& owner);
    bool ProtectCharacter(uint32 guid, std::string const& owner);
    bool ProtectAccount(uint32 account, std::string const& owner);
    bool UnprotectCharacter(uint32 guid, std::string const& owner);
    bool UnprotectAccount(uint32 account, std::string const& owner);
    // Durable capacity finalization fence; other-character login remains available.
    bool ProtectAccountCapacity(uint32 account, std::string const& owner);
    bool UnprotectAccountCapacity(uint32 account, std::string const& owner);

private:
    friend class CharacterAdmissionTicket;
    static uint64 CharacterKey(uint32 guid) { return guid; }
    static uint64 AccountKey(uint32 account) { return (uint64(1) << 32) | account; }
    static uint64 AccountLoadingKey(uint32 account) { return (uint64(1) << 33) | account; }
    static uint64 AccountCapacityKey(uint32 account) { return (uint64(1) << 34) | account; }
    Ticket Exclusive(uint64 key, std::string const& owner, Acore::AdmissionFailure& failure);
    std::shared_ptr<Acore::CharacterAdmissionState> _state;
    std::atomic<bool> _active{false};
    std::map<std::string, std::function<Acore::AdmissionFailure(uint32)>> _checks;
};

#endif
