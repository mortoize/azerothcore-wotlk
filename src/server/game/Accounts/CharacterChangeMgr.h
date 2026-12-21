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

#ifndef CHARACTER_CHANGE_MGR_H
#define CHARACTER_CHANGE_MGR_H

#include <map>
#include <memory>
#include <string>
#include <string_view>

#include "AsyncCallbackProcessor.h"
#include "CharacterAdmissionMgr.h"
#include "CharacterChangeRegistry.h"
#include "DatabaseEnvFwd.h"
#include "Define.h"
#include "QueryCallback.h"
#include "Transaction.h"

enum class CharacterChangeCacheAction : uint8
{
    Store,
    Erase
};

enum class CharacterChangeWitness : uint8
{
    None,
    FreshGuid,
    ChangedName,
    LoginFlagRemoved,
    Unlinked,
    Restored
};

struct CharacterChangeSnapshot
{
    uint32 Guid = 0;
    uint32 AccountId = 0;
    std::string Name;
    std::string PreviousName;
    uint8 Gender = 0;
    uint8 Race = 0;
    uint8 Class = 0;
    uint8 Level = 0;
    uint16 RemovedLoginFlags = 0;
    CharacterChangeCacheAction CacheAction = CharacterChangeCacheAction::Store;
    CharacterChangeWitness Witness = CharacterChangeWitness::None;
};

class AC_GAME_API CharacterChangeOperation
{
public:
    ~CharacterChangeOperation();
    [[nodiscard]] uint64 GetId() const { return _lease->Id; }
    [[nodiscard]] uint32 GetAccountId() const { return _lease->AccountId; }
    [[nodiscard]] uint32 GetGuid() const { return _lease->GetGuid(); }
    [[nodiscard]] std::string const& GetOwner() const { return _lease->Owner; }
    [[nodiscard]] bool IsAdmissionValid() const { return !_admission || _admission->Valid(); }
    // Includes the Auth count acknowledgement when the operation requested a recount.
    [[nodiscard]] bool IsComplete() const { return _phase == Phase::Done; }

private:
    friend class CharacterChangeMgr;
    enum class Phase : uint8
    {
        Validation,
        Pending,
        Counting,
        Uncertain,
        Done
    };
    CharacterChangeOperation(Acore::CharacterChangeRegistry::Ticket lease, CharacterAdmissionMgr::Ticket admission,
                             std::string reservedName)
        : _lease(std::move(lease)), _admission(std::move(admission)), _reservedName(std::move(reservedName))
    {
    }
    void ReleaseGuidProtection();
    void ReleaseEphemeralProtection();

    Acore::CharacterChangeRegistry::Ticket _lease;
    CharacterAdmissionMgr::Ticket _admission;
    std::string _reservedName;
    Phase _phase = Phase::Validation;
    bool _protectedGuid = false;
};

// Mutations run on the world thread; map-phase users only inspect the stable registry.
class AC_GAME_API CharacterChangeMgr
{
public:
    using Operation = std::shared_ptr<CharacterChangeOperation>;
    static CharacterChangeMgr& Instance();

    Operation Begin(uint32 account, uint32 guid, std::string const& normalizedName = {});
    TransactionCallback Commit(Operation const& operation, CharacterDatabaseTransaction transaction,
                               CharacterChangeSnapshot snapshot, bool recount);
    TransactionExecutionResult CommitDirect(Operation const& operation, CharacterDatabaseTransaction& transaction,
                                            CharacterChangeSnapshot snapshot, bool recount);
    void TrackCompletion(TransactionCallback callback);
    void RequestRecount(uint32 account);
    void Update(uint32 diff);
    void Shutdown();

    [[nodiscard]] bool IsGuidBusy(uint32 guid, std::string_view owner = {}) const;
    [[nodiscard]] bool IsAccountBusy(uint32 account, std::string_view owner = {}) const;
    [[nodiscard]] bool IsNameBusy(std::string_view name, std::string_view owner = {}) const;
    [[nodiscard]] bool IsLoadBlocked(uint32 guid) const;
    [[nodiscard]] bool IsDegraded() const;

private:
    friend class CharacterChangeMgrTest;
    CharacterChangeMgr() = default;
    struct Pending;
    struct Recount;
    std::shared_ptr<Pending> Prepare(Operation const& operation, CharacterChangeSnapshot snapshot, bool recount);
    void Complete(std::shared_ptr<Pending> const& pending, TransactionExecutionResult const& result);
    void PublishCache(CharacterChangeSnapshot const& snapshot);
    void Notify(std::shared_ptr<Pending> const& pending, bool committed);
    void Finish(std::shared_ptr<Pending> const& pending);
    std::shared_ptr<Recount> TouchRecount(uint32 account);
    bool CanReadCount(uint32 account) const;
    void StartRecount(std::shared_ptr<Recount> const& count);
    void RecountAndWait(std::shared_ptr<Recount> const& count);
    LoginDatabaseTransaction MakeCountWrite(std::shared_ptr<Recount> const& count, PreparedQueryResult const& rows);
    void AcceptCount(std::shared_ptr<Recount> const& count, uint64 generation, PreparedQueryResult rows);
    void AcceptCountWrite(std::shared_ptr<Recount> const& count, uint64 generation,
                          TransactionExecutionResult const& result);
    void StartReconciliation(std::shared_ptr<Pending> const& pending);
    bool MatchesWitness(Pending const& pending, PreparedQueryResult const& rows) const;

    Acore::CharacterChangeRegistry _registry;
    std::map<uint32, std::weak_ptr<CharacterChangeOperation>> _accountOperations;
    std::map<uint32, std::weak_ptr<CharacterChangeOperation>> _guidOperations;
    std::map<uint64, std::shared_ptr<Pending>> _pending;
    std::map<uint32, std::shared_ptr<Recount>> _recounts;
    AsyncCallbackProcessor<TransactionCallback> _transactions;
    QueryCallbackProcessor _queries;
    uint64 _elapsed = 0;
    uint64 _nextSweep = 0;
    uint64 _countGeneration = 0;
    uint32 _queryCount = 0;
    bool _stopping = false;
};

#endif
