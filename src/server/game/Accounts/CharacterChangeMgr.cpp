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

#include "CharacterChangeMgr.h"

#include <algorithm>
#include <limits>
#include <set>
#include <utility>

#include "CharacterCache.h"
#include "DatabaseEnv.h"
#include "Log.h"
#include "ObjectGuid.h"
#include "Realm.h"
#include "World.h"

namespace
{
    constexpr uint64 RETRY_INTERVAL_MS = 1000;
    constexpr uint32 MAX_PENDING_QUERIES = 8;

    TransactionCallback RejectedNotification()
    {
        TransactionPromise promise;
        promise.set_value(false);
        return TransactionCallback(promise.get_future());
    }
}  // namespace

struct CharacterChangeMgr::Pending
{
    Operation Change;
    CharacterChangeSnapshot Snapshot;
    std::shared_ptr<TransactionPromise> Notification;
    TransactionExecutionResult LastResult;
    bool RecountRequired = false;
    bool Notified = false;
    bool QueryPending = false;
    uint64 NextQuery = 0;
};

struct CharacterChangeMgr::Recount
{
    uint32 AccountId = 0;
    uint64 Generation = 0;
    uint64 NextQuery = 0;
    CharacterAdmissionMgr::Ticket Admission;
    std::set<uint64> Waiters;
    bool QueryPending = false;
    bool WritePending = false;
    bool Dirty = true;
    bool ErrorReported = false;
    bool UncertainWriter = false;
};

CharacterChangeOperation::~CharacterChangeOperation()
{
    ReleaseEphemeralProtection();
}

void CharacterChangeOperation::ReleaseGuidProtection()
{
    if (_protectedGuid)
    {
        CharacterAdmissionMgr::Instance().UnprotectCharacter(GetGuid(), GetOwner());
        _protectedGuid = false;
    }
}

void CharacterChangeOperation::ReleaseEphemeralProtection()
{
    ReleaseGuidProtection();
    if (!_reservedName.empty())
    {
        sCharacterCache->ReleaseCharacterName(_reservedName);
        _reservedName.clear();
    }
}

CharacterChangeMgr& CharacterChangeMgr::Instance()
{
    // Reservation stores must also outlive the coordinator during static destruction.
    CharacterAdmissionMgr::Instance();
    CharacterCache::instance();
    static CharacterChangeMgr instance;
    return instance;
}

CharacterChangeMgr::Operation CharacterChangeMgr::Begin(uint32 account, uint32 guid, std::string const& name)
{
    auto& admission = CharacterAdmissionMgr::Instance();
    if (_stopping || IsDegraded() || (account && !admission.CanChangeAccount(account)) ||
        (guid && !admission.CanChange(guid)))
        return nullptr;

    if (guid && account)
    {
        auto current = sCharacterCache->GetCharacterCacheByGuid(ObjectGuid::Create<HighGuid::Player>(guid));
        if (current && current->AccountId != account)
            return nullptr;
    }

    std::string reserved;
    if (!name.empty())
    {
        ObjectGuid const current = sCharacterCache->GetCharacterGuidByName(name);
        if (current && current.GetCounter() != guid)
            return nullptr;

        if (!current)
        {
            if (!sCharacterCache->ReserveCharacterName(name))
                return nullptr;

            reserved = name;
        }
    }

    auto lease = _registry.Begin(account, guid, name);
    if (!lease)
    {
        if (!reserved.empty())
            sCharacterCache->ReleaseCharacterName(reserved);

        return nullptr;
    }

    auto ticket = account && admission.IsActive() ? admission.BeginAccountChange(account) : nullptr;
    if (account && admission.IsActive() && !ticket)
    {
        if (!reserved.empty())
            sCharacterCache->ReleaseCharacterName(reserved);

        return nullptr;
    }

    Operation operation(new CharacterChangeOperation(std::move(lease), std::move(ticket), std::move(reserved)));
    if (guid && admission.IsActive())
    {
        if (!admission.ProtectCharacter(guid, operation->GetOwner()))
            return nullptr;

        operation->_protectedGuid = true;
    }

    if (account)
    {
        _accountOperations[account] = operation;
        if (auto existing = _recounts.find(account); existing != _recounts.end())
        {
            existing->second->Generation = ++_countGeneration;
            existing->second->Dirty = true;
        }
    }

    if (guid)
        _guidOperations[guid] = operation;

    return operation;
}

std::shared_ptr<CharacterChangeMgr::Pending> CharacterChangeMgr::Prepare(Operation const& operation,
                                                                         CharacterChangeSnapshot snapshot, bool recount)
{
    if (_stopping || !operation || operation->_phase != CharacterChangeOperation::Phase::Validation ||
        (snapshot.CacheAction == CharacterChangeCacheAction::Store &&
         (snapshot.AccountId != operation->GetAccountId() || snapshot.Name != operation->_lease->Name ||
          !snapshot.Race || !snapshot.Class || !snapshot.Level)) ||
        !_registry.BindGuid(operation->_lease, snapshot.Guid))
        return nullptr;

    auto& admission = CharacterAdmissionMgr::Instance();
    if (admission.IsActive() && !operation->_protectedGuid)
    {
        if (!admission.CanChange(snapshot.Guid, operation->GetOwner()) ||
            !admission.ProtectCharacter(snapshot.Guid, operation->GetOwner()))
            return nullptr;

        operation->_protectedGuid = true;
    }

    if (operation->_admission && !operation->_admission->Valid())
        return nullptr;

    auto pending = std::make_shared<Pending>();
    pending->Change = operation;
    pending->Snapshot = std::move(snapshot);
    pending->RecountRequired = recount && operation->GetAccountId();
    operation->_phase = CharacterChangeOperation::Phase::Pending;
    _guidOperations[operation->GetGuid()] = operation;
    _pending.emplace(operation->GetId(), pending);
    return pending;
}

TransactionCallback CharacterChangeMgr::Commit(Operation const& operation, CharacterDatabaseTransaction transaction,
                                               CharacterChangeSnapshot snapshot, bool recount)
{
    auto pending = Prepare(operation, std::move(snapshot), recount);
    if (!pending)
        return RejectedNotification();

    pending->Notification = std::make_shared<TransactionPromise>();
    auto notification = pending->Notification->get_future();
    transaction->KeepAlive(operation);
    if (operation->_admission)
        transaction->AddExecutionGuard([ticket = operation->_admission] { return ticket->Valid(); });

    transaction->AddOrderingKey(operation->GetAccountId());
    auto callback = CharacterDatabase.AsyncCommitTransaction(transaction);
    callback.AfterCompleteDetailed([this, pending](TransactionExecutionResult const& result)
                                   { Complete(pending, result); });
    _transactions.AddCallback(std::move(callback));
    return TransactionCallback(std::move(notification));
}

TransactionExecutionResult CharacterChangeMgr::CommitDirect(Operation const& operation,
                                                            CharacterDatabaseTransaction& transaction,
                                                            CharacterChangeSnapshot snapshot, bool recount)
{
    auto pending = Prepare(operation, std::move(snapshot), recount);
    if (!pending)
    {
        TransactionExecutionResult result;
        result.Outcome = TransactionOutcome::NotCommitted;
        result.Failure = TransactionFailure::Cancelled;
        return result;
    }

    transaction->KeepAlive(operation);
    if (operation->_admission)
        transaction->AddExecutionGuard([ticket = operation->_admission] { return ticket->Valid(); });

    // Legacy synchronous callers must still follow queued saves for the same GUID/account.
    transaction->AddOrderingKey(operation->GetAccountId());
    TransactionExecutionResult result;
    auto callback = CharacterDatabase.AsyncCommitTransaction(transaction);
    callback.AfterCompleteDetailed([&result](auto const& completed) { result = completed; });
    callback.m_future.wait();
    callback.InvokeIfReady();
    Complete(pending, result);
    if (result.IsCommitted() && pending->RecountRequired)
        if (auto count = _recounts.find(operation->GetAccountId()); count != _recounts.end())
            RecountAndWait(count->second);

    return result;
}

void CharacterChangeMgr::TrackCompletion(TransactionCallback callback)
{
    _transactions.AddCallback(std::move(callback));
}

void CharacterChangeMgr::Notify(std::shared_ptr<Pending> const& pending, bool committed)
{
    if (!pending->Notified && pending->Notification)
    {
        pending->Notified = true;
        pending->Notification->set_value(committed && pending->Change->IsAdmissionValid());
    }
}

void CharacterChangeMgr::PublishCache(CharacterChangeSnapshot const& snapshot)
{
    auto const guid = ObjectGuid::Create<HighGuid::Player>(snapshot.Guid);
    auto current = sCharacterCache->GetCharacterCacheByGuid(guid);
    if (snapshot.CacheAction == CharacterChangeCacheAction::Erase)
    {
        if (current)
            sCharacterCache->DeleteCharacterCacheEntry(guid, current->Name);

        return;
    }

    if (!current)
        sCharacterCache->AddCharacterCacheEntry(guid, snapshot.AccountId, snapshot.Name, snapshot.Gender, snapshot.Race,
                                                snapshot.Class, snapshot.Level);
    else
    {
        sCharacterCache->UpdateCharacterData(guid, snapshot.Name, snapshot.Gender, snapshot.Race);
        sCharacterCache->UpdateCharacterAccountId(guid, snapshot.AccountId);
        sCharacterCache->UpdateCharacterLevel(guid, snapshot.Level);
    }
}

void CharacterChangeMgr::Complete(std::shared_ptr<Pending> const& pending, TransactionExecutionResult const& result)
{
    pending->LastResult = result;
    if (result.Outcome == TransactionOutcome::Indeterminate)
    {
        pending->Change->_phase = CharacterChangeOperation::Phase::Uncertain;
        _registry.MarkIndeterminate(pending->Change->_lease);
        pending->NextQuery = _elapsed + RETRY_INTERVAL_MS;
        Notify(pending, false);
        LOG_ERROR("entities.player.character",
                  "Character change {} is uncertain: account {}, GUID {}, connection {}, error {}. "
                  "Retain all reservations; do not replay or restart without closed-writer verification.",
                  pending->Change->GetId(), pending->Change->GetAccountId(), pending->Change->GetGuid(),
                  result.ConnectionId, result.ErrorCode);
        return;
    }

    if (!result.IsCommitted())
    {
        Notify(pending, false);
        Finish(pending);
        return;
    }

    _registry.ResolveIndeterminate(pending->Change->_lease);
    PublishCache(pending->Snapshot);
    pending->Change->_phase = CharacterChangeOperation::Phase::Counting;
    pending->Change->ReleaseGuidProtection();
    Notify(pending, true);
    if (pending->RecountRequired)
    {
        auto count = TouchRecount(pending->Change->GetAccountId());
        count->Waiters.insert(pending->Change->GetId());
    }
    else
        Finish(pending);
}

void CharacterChangeMgr::Finish(std::shared_ptr<Pending> const& pending)
{
    pending->Change->_phase = CharacterChangeOperation::Phase::Done;
    pending->Change->ReleaseGuidProtection();
    _pending.erase(pending->Change->GetId());
}

std::shared_ptr<CharacterChangeMgr::Recount> CharacterChangeMgr::TouchRecount(uint32 account)
{
    auto& entry = _recounts[account];
    if (!entry)
    {
        entry = std::make_shared<Recount>();
        entry->AccountId = account;
    }

    entry->Generation = ++_countGeneration;
    entry->Dirty = true;
    return entry;
}

void CharacterChangeMgr::RequestRecount(uint32 account)
{
    if (!_stopping && account)
        TouchRecount(account);
}

bool CharacterChangeMgr::CanReadCount(uint32 account) const
{
    auto existing = _accountOperations.find(account);
    auto operation = existing == _accountOperations.end() ? nullptr : existing->second.lock();
    return !operation || operation->_phase == CharacterChangeOperation::Phase::Counting ||
           operation->_phase == CharacterChangeOperation::Phase::Done;
}

void CharacterChangeMgr::StartRecount(std::shared_ptr<Recount> const& count)
{
    if (CharacterAdmissionMgr::Instance().IsActive() && (!count->Admission || !count->Admission->Valid()))
    {
        count->Admission = CharacterAdmissionMgr::Instance().BeginAccountChange(count->AccountId);
        if (!count->Admission)
        {
            count->NextQuery = _elapsed + RETRY_INTERVAL_MS;
            return;
        }
    }

    auto statement = CharacterDatabase.GetPreparedStatement(CHAR_SEL_SUM_CHARS);
    statement->SetData(0, count->AccountId);
    uint64 const generation = count->Generation;
    count->QueryPending = true;
    ++_queryCount;
    _queries.AddCallback(CharacterDatabase.AsyncQuery(statement).WithPreparedCallback(
        [this, count, generation](PreparedQueryResult rows) { AcceptCount(count, generation, std::move(rows)); }));
}

void CharacterChangeMgr::AcceptCount(std::shared_ptr<Recount> const& count, uint64 generation, PreparedQueryResult rows)
{
    --_queryCount;
    count->QueryPending = false;
    count->NextQuery = _elapsed + RETRY_INTERVAL_MS;
    if (generation != count->Generation || !CanReadCount(count->AccountId) ||
        (count->Admission && !count->Admission->Valid()))
        return;

    auto transaction = MakeCountWrite(count, rows);
    if (!transaction)
        return;

    count->WritePending = true;
    auto callback = LoginDatabase.AsyncCommitTransaction(transaction);
    callback.AfterCompleteDetailed([this, count, generation](auto const& result)
                                   { AcceptCountWrite(count, generation, result); });
    _transactions.AddCallback(std::move(callback));
}

LoginDatabaseTransaction CharacterChangeMgr::MakeCountWrite(std::shared_ptr<Recount> const& count,
                                                            PreparedQueryResult const& rows)
{
    if (count->UncertainWriter)
        return nullptr;

    if (!rows || !rows->GetRowCount() || rows->Fetch()[0].Get<uint64>() > std::numeric_limits<uint8>::max())
    {
        if (!count->ErrorReported)
            LOG_ERROR("entities.player.character",
                      "Cannot read an exact character count for account {}; retain its fence.", count->AccountId);

        count->ErrorReported = true;
        return nullptr;
    }

    auto transaction = LoginDatabase.BeginTransaction();
    transaction->AddOrderingKey(count->AccountId);
    transaction->KeepAlive(count->Admission);
    if (count->Admission)
        transaction->AddExecutionGuard([ticket = count->Admission] { return ticket->Valid(); });
    auto guard = LoginDatabase.GetPreparedStatement(LOGIN_SEL_ACCOUNT_BY_ID);
    guard->SetData(0, count->AccountId);
    transaction->AppendGuard(guard);
    auto statement = LoginDatabase.GetPreparedStatement(LOGIN_REP_REALM_CHARACTERS);
    statement->SetData(0, uint8(rows->Fetch()[0].Get<uint64>()));
    statement->SetData(1, count->AccountId);
    statement->SetData(2, realm.Id.Realm);
    transaction->Append(statement);
    return transaction;
}

void CharacterChangeMgr::RecountAndWait(std::shared_ptr<Recount> const& count)
{
    if (count->WritePending || count->UncertainWriter)
        return;

    if (CharacterAdmissionMgr::Instance().IsActive() && (!count->Admission || !count->Admission->Valid()))
    {
        count->Admission = CharacterAdmissionMgr::Instance().BeginAccountChange(count->AccountId);
        if (!count->Admission)
            return;
    }

    auto statement = CharacterDatabase.GetPreparedStatement(CHAR_SEL_SUM_CHARS);
    statement->SetData(0, count->AccountId);
    auto transaction = MakeCountWrite(count, CharacterDatabase.Query(statement));
    if (!transaction)
        return;

    count->WritePending = true;
    uint64 const generation = count->Generation;
    auto callback = LoginDatabase.AsyncCommitTransaction(transaction);
    callback.AfterCompleteDetailed([this, count, generation](auto const& result)
                                   { AcceptCountWrite(count, generation, result); });
    callback.m_future.wait();
    callback.InvokeIfReady();
}

void CharacterChangeMgr::AcceptCountWrite(std::shared_ptr<Recount> const& count, uint64 generation,
                                          TransactionExecutionResult const& result)
{
    count->WritePending = false;
    count->NextQuery = _elapsed + RETRY_INTERVAL_MS;
    if (result.Outcome == TransactionOutcome::Indeterminate)
    {
        count->UncertainWriter = true;
        LOG_ERROR(
            "entities.player.character",
            "Auth recount for account {} has an uncertain writer on connection {}, error {}. "
            "Retain its fence; new identity changes are disabled until closed-writer verification and count repair.",
            count->AccountId, result.ConnectionId, result.ErrorCode);
        return;
    }

    if (count->UncertainWriter)
        return;

    if (generation != count->Generation)
        return;

    bool const missingUnusedAccount = count->Waiters.empty() && result.Outcome == TransactionOutcome::NotCommitted &&
                                      result.Failure == TransactionFailure::GuardRejected;
    if ((!result.IsCommitted() && !missingUnusedAccount) || !CanReadCount(count->AccountId))
    {
        if (!count->ErrorReported)
            LOG_ERROR("entities.player.character",
                      "Character recount for account {} awaits repair; character data remains committed.",
                      count->AccountId);

        count->ErrorReported = true;
        return;
    }

    count->Dirty = false;
    for (uint64 id : count->Waiters)
        if (auto entry = _pending.find(id); entry != _pending.end())
            Finish(entry->second);

    _recounts.erase(count->AccountId);
}

bool CharacterChangeMgr::MatchesWitness(Pending const& pending, PreparedQueryResult const& rows) const
{
    if (!rows || !rows->GetRowCount())
        return false;

    Field const* fields = rows->Fetch();
    auto const& snapshot = pending.Snapshot;
    if (snapshot.Witness == CharacterChangeWitness::Unlinked)
        return fields[0].Get<uint32>() == 0 && fields[1].Get<std::string>().empty() &&
               fields[7].Get<uint32>() == pending.Change->GetAccountId() &&
               fields[8].Get<std::string>() == snapshot.PreviousName && fields[9].Get<uint64>() != 0;

    if (snapshot.CacheAction != CharacterChangeCacheAction::Store || fields[0].Get<uint32>() != snapshot.AccountId ||
        fields[1].Get<std::string>() != snapshot.Name || fields[2].Get<uint8>() != snapshot.Race ||
        fields[3].Get<uint8>() != snapshot.Class || fields[4].Get<uint8>() != snapshot.Gender ||
        fields[5].Get<uint8>() != snapshot.Level)
        return false;

    switch (snapshot.Witness)
    {
        case CharacterChangeWitness::FreshGuid:
            return true;
        case CharacterChangeWitness::ChangedName:
            return !snapshot.PreviousName.empty() && snapshot.PreviousName != snapshot.Name;
        case CharacterChangeWitness::LoginFlagRemoved:
            return snapshot.RemovedLoginFlags && !(fields[6].Get<uint16>() & snapshot.RemovedLoginFlags);
        case CharacterChangeWitness::Restored:
            return fields[7].Get<uint32>() == 0 && fields[9].Get<uint64>() == 0;
        default:
            return false;
    }
}

void CharacterChangeMgr::StartReconciliation(std::shared_ptr<Pending> const& pending)
{
    pending->QueryPending = true;
    ++_queryCount;
    auto statement = CharacterDatabase.GetPreparedStatement(CHAR_SEL_CHANGE_IDENTITY);
    statement->SetData(0, pending->Change->GetGuid());
    _queries.AddCallback(CharacterDatabase.AsyncQuery(statement).WithPreparedCallback(
        [this, pending](PreparedQueryResult rows)
        {
            --_queryCount;
            pending->QueryPending = false;
            pending->NextQuery = _elapsed + RETRY_INTERVAL_MS;
            if (!MatchesWitness(*pending, rows))
                return;

            auto result = pending->LastResult;
            result.Outcome = TransactionOutcome::Committed;
            result.Failure = TransactionFailure::None;
            Complete(pending, result);
        }));
}

void CharacterChangeMgr::Update(uint32 diff)
{
    if (_stopping)
        return;

    _elapsed += diff;
    _transactions.ProcessReadyCallbacks();
    _queries.ProcessReadyCallbacks();
    if (_elapsed >= _nextSweep)
    {
        _registry.Sweep();
        std::erase_if(_accountOperations, [](auto const& entry) { return entry.second.expired(); });
        std::erase_if(_guidOperations, [](auto const& entry) { return entry.second.expired(); });
        _nextSweep = _elapsed + RETRY_INTERVAL_MS;
    }

    for (auto const& [account, count] : _recounts)
    {
        if (_queryCount >= MAX_PENDING_QUERIES)
            break;

        if (count->Dirty && !count->UncertainWriter && !count->QueryPending && !count->WritePending &&
            _elapsed >= count->NextQuery && CanReadCount(account))
            StartRecount(count);
    }

    for (auto const& [id, pending] : _pending)
    {
        if (_queryCount >= MAX_PENDING_QUERIES)
            break;

        if (pending->Change->_phase == CharacterChangeOperation::Phase::Uncertain && !pending->QueryPending &&
            _elapsed >= pending->NextQuery)
            StartReconciliation(pending);
    }
}

bool CharacterChangeMgr::IsGuidBusy(uint32 guid, std::string_view owner) const
{
    return _registry.IsGuidBusy(guid, owner);
}
bool CharacterChangeMgr::IsAccountBusy(uint32 account, std::string_view owner) const
{
    return _registry.IsAccountBusy(account, owner);
}
bool CharacterChangeMgr::IsNameBusy(std::string_view name, std::string_view owner) const
{
    return _registry.IsNameBusy(name, owner);
}

bool CharacterChangeMgr::IsDegraded() const
{
    if (_registry.IsDegraded())
        return true;

    return std::any_of(_recounts.begin(), _recounts.end(),
                       [](auto const& entry) { return entry.second->UncertainWriter; });
}

bool CharacterChangeMgr::IsLoadBlocked(uint32 guid) const
{
    auto entry = _guidOperations.find(guid);
    auto operation = entry == _guidOperations.end() ? nullptr : entry->second.lock();
    return operation && operation->_phase != CharacterChangeOperation::Phase::Counting &&
           operation->_phase != CharacterChangeOperation::Phase::Done;
}

void CharacterChangeMgr::Shutdown()
{
    _stopping = true;
    for (auto const& [guid, weak] : _guidOperations)
        if (auto operation = weak.lock())
            operation->ReleaseEphemeralProtection();

    for (auto const& [account, weak] : _accountOperations)
        if (auto operation = weak.lock())
            operation->ReleaseEphemeralProtection();

    _transactions.Clear();
    _queries.Clear();
    _pending.clear();
    _recounts.clear();
}
