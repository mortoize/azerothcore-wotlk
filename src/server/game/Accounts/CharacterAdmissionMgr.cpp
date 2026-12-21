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

#include "CharacterAdmissionMgr.h"

#include "CharacterChangeMgr.h"

CharacterAdmissionMgr& CharacterAdmissionMgr::Instance()
{
    static CharacterAdmissionMgr instance;
    return instance;
}

CharacterAdmissionTicket::~CharacterAdmissionTicket()
{
    _state->Release(_token);
    if (_secondary)
        _state->Release(*_secondary);
}

bool CharacterAdmissionTicket::Valid() const
{
    return _state->Valid(_token) && (!_secondary || _state->Valid(*_secondary));
}

bool CharacterAdmissionMgr::SetActive(bool active)
{
    if (!active && _state && _state->Size())
        return false;

    if (active && !_state)
        _state = std::make_shared<Acore::CharacterAdmissionState>();

    _active.store(active);
    return true;
}

CharacterAdmissionMgr::Ticket CharacterAdmissionMgr::Exclusive(uint64 key, std::string const& owner,
                                                               Acore::AdmissionFailure& failure)
{
    if (!IsActive())
    {
        failure = Acore::AdmissionFailure::Invalid;
        return nullptr;
    }
    auto const token = _state->Acquire(key, owner, failure);
    return token ? Ticket(new CharacterAdmissionTicket(_state, *token)) : nullptr;
}

CharacterAdmissionMgr::Ticket CharacterAdmissionMgr::BeginLoad(uint32 guid, uint32 account)
{
    if (!IsActive() || !guid || !CanLoad(guid, account))
        return nullptr;

    auto const character = _state->Share(CharacterKey(guid));
    if (!character)
        return nullptr;

    std::optional<Acore::CharacterAdmissionState::Token> loading;
    if (account)
    {
        loading = _state->Share(AccountLoadingKey(account));
        if (!loading)
        {
            _state->Release(*character);
            return nullptr;
        }
    }
    return Ticket(new CharacterAdmissionTicket(_state, *character, loading));
}

CharacterAdmissionMgr::Ticket CharacterAdmissionMgr::BeginAccountChange(uint32 account)
{
    if (!IsActive() || !account)
        return nullptr;
    auto const first = _state->Share(AccountKey(account));
    if (!first)
        return nullptr;
    auto const second = _state->Share(AccountCapacityKey(account));
    if (!second)
    {
        _state->Release(*first);
        return nullptr;
    }
    return Ticket(new CharacterAdmissionTicket(_state, *first, second));
}

CharacterAdmissionMgr::Ticket CharacterAdmissionMgr::AcquireCharacter(uint32 guid, std::string const& owner,
                                                                      Acore::AdmissionFailure& failure)
{
    if (!IsActive() || !guid)
    {
        failure = Acore::AdmissionFailure::Invalid;
        return nullptr;
    }
    for (auto const& [name, check] : _checks)
    {
        failure = check(guid);
        if (failure != Acore::AdmissionFailure::None)
            return nullptr;
    }
    return Exclusive(CharacterKey(guid), owner, failure);
}

CharacterAdmissionMgr::Ticket CharacterAdmissionMgr::AcquireAccount(uint32 account, std::string const& owner,
                                                                    Acore::AdmissionFailure& failure)
{
    if (!account)
    {
        failure = Acore::AdmissionFailure::Invalid;
        return nullptr;
    }
    if (IsActive() && !_state->Allowed(AccountCapacityKey(account), owner))
    {
        failure = Acore::AdmissionFailure::Protected;
        return nullptr;
    }
    return Exclusive(AccountKey(account), owner, failure);
}

bool CharacterAdmissionMgr::CanLoad(uint32 guid, uint32 account) const
{
    return !CharacterChangeMgr::Instance().IsLoadBlocked(guid) &&
           (!IsActive() ||
            (_state->Allowed(CharacterKey(guid)) && (!account || !_state->Protected(AccountKey(account)))));
}

bool CharacterAdmissionMgr::CanChange(uint32 guid, std::string const& owner) const
{
    return !CharacterChangeMgr::Instance().IsGuidBusy(guid, owner) &&
           (!IsActive() || (_state->Allowed(CharacterKey(guid), owner) && !_state->HasReaders(CharacterKey(guid)) &&
                            !_state->Referenced(CharacterKey(guid))));
}

bool CharacterAdmissionMgr::CanChangeAccount(uint32 account, std::string const& owner) const
{
    return !CharacterChangeMgr::Instance().IsAccountBusy(account, owner) &&
           (!IsActive() ||
            (_state->Allowed(AccountKey(account), owner) && _state->Allowed(AccountCapacityKey(account), owner)));
}

bool CharacterAdmissionMgr::ProtectCharacter(uint32 guid, std::string const& owner)
{
    return IsActive() && guid && _state->Protect(CharacterKey(guid), owner);
}

bool CharacterAdmissionMgr::ProtectAccount(uint32 account, std::string const& owner)
{
    return IsActive() && account && !_state->HasReaders(AccountLoadingKey(account)) &&
           _state->Protect(AccountKey(account), owner);
}

bool CharacterAdmissionMgr::UnprotectCharacter(uint32 guid, std::string const& owner)
{
    return _state && _state->Unprotect(CharacterKey(guid), owner);
}

bool CharacterAdmissionMgr::UnprotectAccount(uint32 account, std::string const& owner)
{
    return _state && _state->Unprotect(AccountKey(account), owner);
}

bool CharacterAdmissionMgr::ProtectAccountCapacity(uint32 account, std::string const& owner)
{
    return IsActive() && account && !_state->HasReaders(AccountKey(account)) &&
           _state->Allowed(AccountKey(account), owner) && _state->Protect(AccountCapacityKey(account), owner);
}

bool CharacterAdmissionMgr::UnprotectAccountCapacity(uint32 account, std::string const& owner)
{
    return _state && _state->Unprotect(AccountCapacityKey(account), owner);
}

bool CharacterAdmissionMgr::ReferenceCharacter(uint32 guid, std::string const& owner)
{
    return IsActive() && guid && _state->Reference(CharacterKey(guid), owner);
}

bool CharacterAdmissionMgr::ReferenceAccount(uint32 account, std::string const& owner)
{
    return IsActive() && account && _state->Reference(AccountKey(account), owner);
}

bool CharacterAdmissionMgr::UnreferenceCharacter(uint32 guid, std::string const& owner)
{
    return _state && _state->Unreference(CharacterKey(guid), owner);
}

bool CharacterAdmissionMgr::UnreferenceAccount(uint32 account, std::string const& owner)
{
    return _state && _state->Unreference(AccountKey(account), owner);
}

bool CharacterAdmissionMgr::CanDeleteAccount(uint32 account) const
{
    return CanChangeAccount(account) && (!IsActive() || (!_state->HasReaders(AccountKey(account)) &&
                                                         !_state->HasReaders(AccountLoadingKey(account)) &&
                                                         !_state->Referenced(AccountKey(account))));
}

void CharacterAdmissionMgr::RegisterCheck(std::string const& name, std::function<Acore::AdmissionFailure(uint32)> check)
{
    if (!name.empty() && check)
        _checks[name] = std::move(check);
}

void CharacterAdmissionMgr::UnregisterCheck(std::string const& name) { _checks.erase(name); }
