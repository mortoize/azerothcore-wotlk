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

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstring>
#include <iomanip>
#include <sstream>

#include "Chat.h"
#include "FeatureAccessMgr.h"
#include "FeatureAccessMgrImpl.h"
#include "QueryResult.h"
#include "Random.h"
#include "Realm.h"
#include "StringFormat.h"

struct FeatureAccessMgr::Impl::Command : std::enable_shared_from_this<Command>
{
    enum class Stage
    {
        Actor,
        Request,
        Target,
        Read,
        Create,
        Verify,
        Apply,
        Reload,
        Waiting,
        ErrorPending,
        ErrorRetry,
        Done
    };
    CommandExecutionContext Actor;
    uint32 Permission = 0;
    uint32 Target = 0;
    std::string Action;
    std::string TargetText;
    std::string RequestId;
    std::string OperationId;
    std::string Payload;
    std::shared_ptr<CommandReply> Reply;
    std::vector<std::pair<std::shared_ptr<CommandReply>, bool>> Followers;
    Stage Phase = Stage::Actor;
    uint64 Started = 0;
    uint64 ActorGeneration = 0;
    bool Json = false;
    bool Mutating = false;
    bool ExplicitTarget = false;
    bool Accepted = false;
    bool TimedOut = false;
    bool WriteIssued = false;
    bool OldAllowed = false;
    bool OldGrant = false;
    std::string LastErrorCode, LastErrorMessage;
    uint64 ErrorRetryAt = 0;

    void Send(std::string const& data, std::string const& text)
    {
        Reply->Complete(Json ? FeatureAccessMgr::Envelope(true, data) : text);
        for (auto const& follower : Followers)
            follower.first->Complete(follower.second ? FeatureAccessMgr::Envelope(true, data) : text);
        Followers.clear();
    }

    void Finish(Impl& state)
    {
        auto owner = state.AccountWriters.find(Target);
        if (owner != state.AccountWriters.end() && owner->second == OperationId)
            state.AccountWriters.erase(owner);

        Phase = Stage::Done;
    }

    void Error(Impl& state, std::string const& code, std::string const& message)
    {
        LastErrorCode = code;
        LastErrorMessage = message;
        std::string error = FeatureAccessMgr::Envelope(false, message, code);
        Reply->Complete(Json ? error : code + ": " + message);
        for (auto const& follower : Followers)
            follower.first->Complete(follower.second ? error : code + ": " + message);
        Followers.clear();
        if (OperationId.empty())
        {
            Finish(state);
            return;
        }
        if (std::none_of(state.Commands.begin(), state.Commands.end(),
                         [this](auto const& item) { return item.get() == this; }))
            state.Commands.push_back(shared_from_this());
        auto transaction = LoginDatabase.BeginTransaction();
        auto* update = LoginDatabase.GetPreparedStatement(LOGIN_UPD_FEATURE_OPERATION);
        update->SetData(0, std::string(TimedOut || WriteIssued ? "interrupted" : "failed"));
        update->SetData(1, error);
        update->SetData(2, OperationId);
        transaction->Append(update);
        Phase = Stage::ErrorPending;
        auto command = shared_from_this();
        state.Transactions.AddCallback(LoginDatabase.AsyncCommitTransaction(transaction))
            .AfterComplete(
                [command, &state](bool ok)
                {
                    if (ok)
                        command->Finish(state);
                    else
                    {
                        command->Phase = Stage::ErrorRetry;
                        command->ErrorRetryAt = state.Clock + 5000;
                    }
                });
    }

    bool SendOperation(Field* fields, Impl& state, bool events = false)
    {
        if (!Actor.IsLocalConsole())
        {
            auto actor = FeatureAccessMgr::Instance().Get(Actor.AccountId);
            if (!actor)
            {
                Phase = Stage::Actor;
                return false;
            }
            if (!actor->Exists || actor->Security < 2)
            {
                Error(state, "ACCESS_DENIED", "Current game master rank is required.");
                return false;
            }
        }
        std::string id = fields[0].Get<std::string>(), status = fields[3].Get<std::string>(),
                    result = fields[4].Get<std::string>();
        auto timestamp = [](std::string value)
        {
            std::replace(value.begin(), value.end(), ' ', 'T');
            return value + "Z";
        };
        std::string data = "{\"operationId\":" + FeatureAccessMgr::Escape(id) +
                           ",\"status\":" + FeatureAccessMgr::Escape(status) +
                           ",\"accountId\":" + FeatureAccessMgr::Escape(std::to_string(fields[2].Get<uint32>())) +
                           ",\"request\":" + FeatureAccessMgr::Escape(fields[1].Get<std::string>()) +
                           ",\"payload\":" + FeatureAccessMgr::Escape(fields[1].Get<std::string>()) +
                           ",\"requestId\":" + FeatureAccessMgr::Escape(fields[8].Get<std::string>()) +
                           ",\"action\":" + FeatureAccessMgr::Escape(fields[9].Get<std::string>()) +
                           ",\"createdAt\":" + FeatureAccessMgr::Escape(timestamp(fields[5].Get<std::string>())) +
                           ",\"updatedAt\":" + FeatureAccessMgr::Escape(timestamp(fields[6].Get<std::string>())) +
                           ",\"actor\":" + FeatureAccessMgr::Escape(fields[7].Get<std::string>()) +
                           ",\"result\":" + (result.empty() ? "null" : result) + "}";
        std::string text = "Operation " + id + ": " + status + (result.empty() ? "" : "\n" + result);
        if (!events)
        {
            Send(data, text);
            return true;
        }
        Phase = Stage::Waiting;
        auto stmt = LoginDatabase.GetPreparedStatement(LOGIN_SEL_FEATURE_EVENTS);
        stmt->SetData(0, id);
        auto command = shared_from_this();
        state.Queries.AddCallback(LoginDatabase.AsyncQuery(stmt))
            .WithPreparedCallback(
                [command, &state, data, text](PreparedQueryResult rows) mutable
                {
                    if (command->Phase == Stage::Done)
                        return;
                    if (!rows)
                    {
                        command->Error(state, "DATABASE_ERROR", "Cannot read operation events.");
                        return;
                    }
                    if (!command->Actor.IsLocalConsole())
                    {
                        auto actor = FeatureAccessMgr::Instance().Get(command->Actor.AccountId);
                        if (!actor)
                        {
                            command->Phase = Stage::Actor;
                            return;
                        }
                        if (!actor->Exists || actor->Security < 2)
                        {
                            command->Error(state, "ACCESS_DENIED", "Current game master rank is required.");
                            return;
                        }
                    }
                    std::string entries;
                    uint32 count = 0;
                    bool truncated = false;
                    do
                    {
                        Field* f = rows->Fetch();
                        if (f[0].IsNull())
                            continue;
                        if (count++ >= 100)
                        {
                            truncated = true;
                            break;
                        }
                        std::string created = f[3].Get<std::string>();
                        std::replace(created.begin(), created.end(), ' ', 'T');
                        std::string value = f[2].Get<std::string>();
                        std::string entry =
                            "{\"eventId\":" + FeatureAccessMgr::Escape(std::to_string(f[0].Get<uint64>())) +
                            ",\"status\":" + FeatureAccessMgr::Escape(f[1].Get<std::string>()) +
                            ",\"previousStatus\":" + FeatureAccessMgr::Escape(f[4].Get<std::string>()) +
                            ",\"createdAt\":" + FeatureAccessMgr::Escape(created + "Z") +
                            ",\"data\":" + (value.empty() ? "null" : value) + "}";
                        if (data.size() + entries.size() + entry.size() > 120000)
                        {
                            truncated = true;
                            break;
                        }
                        if (!entries.empty())
                            entries += ",";
                        entries += entry;
                    } while (rows->NextRow());
                    data.pop_back();
                    data += ",\"events\":[" + entries + "],\"eventsTruncated\":" + (truncated ? "true" : "false") + "}";
                    command->Send(data, text);
                    command->Finish(state);
                });
        return false;
    }

    bool Deduplicate(Impl& state)
    {
        for (auto const& original : state.Commands)
        {
            if (original.get() == this)
                break;
            if (original->RequestId != RequestId || original->Actor.Principal() != Actor.Principal() ||
                original->Actor.RealmId != Actor.RealmId)
                continue;
            if (original->Payload != Payload)
            {
                Error(state, "REQUEST_ID_CONFLICT", "Request ID belongs to another operation.");
                return true;
            }
            if (original->Accepted)
            {
                Send("{\"operationId\":" + FeatureAccessMgr::Escape(original->OperationId) + ",\"status\":\"queued\"}",
                     "Operation " + original->OperationId + ": queued");
                Finish(state);
            }
            else if (original->TimedOut)
                Error(state, "REQUEST_RECONCILING", "The original request is being reconciled.");
            else
            {
                original->Followers.emplace_back(Reply, Json);
                Finish(state);
            }
            return true;
        }
        return false;
    }
    void LookupRequest(Impl& state, bool verify)
    {
        Phase = Stage::Waiting;
        auto* statement = LoginDatabase.GetPreparedStatement(LOGIN_SEL_FEATURE_OPERATION_REQUEST);
        statement->SetData(0, Actor.RealmId);
        statement->SetData(1, Actor.Principal());
        statement->SetData(2, RequestId);
        std::weak_ptr<Command> weak = shared_from_this();
        auto keepAlive = verify ? shared_from_this() : nullptr;
        state.Queries.AddCallback(LoginDatabase.AsyncQuery(statement).WithPreparedCallback(
            [weak, keepAlive, &state, verify](PreparedQueryResult result)
            {
                auto command = keepAlive ? keepAlive : weak.lock();
                if (!command)
                    return;

                if (!result)
                {
                    command->Error(state, "DATABASE_ERROR", "Cannot read the access operation journal.");
                    return;
                }
                Field* fields = result->Fetch();
                if (!fields[0].IsNull())
                {
                    if (fields[1].Get<std::string>() != command->Payload)
                    {
                        command->Error(state, "REQUEST_ID_CONFLICT", "Request ID belongs to another operation.");
                        return;
                    }
                    if (verify && fields[0].Get<std::string>() == command->OperationId)
                    {
                        command->Accepted = true;
                        if (command->TimedOut)
                        {
                            command->Error(state, "OPERATION_TIMEOUT",
                                           "The committed intent expired before activation.");
                            return;
                        }
                        command->Send("{\"operationId\":" + FeatureAccessMgr::Escape(command->OperationId) +
                                          ",\"status\":\"queued\"}",
                                      "Accepted operation " + command->OperationId);
                        command->Phase = Stage::Apply;
                        return;
                    }
                    if (command->SendOperation(fields, state))
                        command->Finish(state);
                    return;
                }
                if (verify)
                    command->Error(state, "DATABASE_ERROR", "Operation was not durably accepted.");
                else
                    command->Phase = Stage::Target;
            }));
    }

    void LookupTarget(Impl& state)
    {
        if (!ExplicitTarget)
        {
            Target = Actor.AccountId;
            Phase = Stage::Read;
            return;
        }
        if (TargetText.rfind("ID:", 0) == 0)
        {
            auto value = TargetText.substr(3);
            auto parsed = std::from_chars(value.data(), value.data() + value.size(), Target);
            if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || !Target)
            {
                Error(state, "INVALID_ARGUMENT", "Use a valid account name or id:NUMBER.");
                return;
            }
            Phase = Stage::Read;
            return;
        }
        Phase = Stage::Waiting;
        auto* statement = LoginDatabase.GetPreparedStatement(LOGIN_SEL_FEATURE_ACCOUNT);
        statement->SetData(0, TargetText);
        std::weak_ptr<Command> weak = shared_from_this();
        state.Queries.AddCallback(LoginDatabase.AsyncQuery(statement).WithPreparedCallback(
            [weak, &state](PreparedQueryResult result)
            {
                auto command = weak.lock();
                if (!command)
                    return;

                if (!result || result->Fetch()[0].IsNull())
                {
                    command->Error(state, result ? "ACCOUNT_NOT_FOUND" : "DATABASE_ERROR",
                                   "Cannot resolve the target account.");
                    return;
                }
                command->Target = result->Fetch()[0].Get<uint32>();
                command->Phase = Stage::Read;
            }));
    }

    void Status(Impl& state, Snapshot const& snapshot)
    {
        Definition definition;
        {
            std::lock_guard<std::mutex> lock(state.Mutex);
            definition = state.Features.at(Permission);
        }
        bool allowed = snapshot->HasAccess(Permission);
        auto extra =
            definition.Extra && !ExplicitTarget ? definition.Extra(Actor) : std::pair<std::string, std::string>{};
        std::string data = "{\"module\":" + FeatureAccessMgr::Escape(definition.Name) +
                           ",\"accountId\":" + FeatureAccessMgr::Escape(std::to_string(Target)) +
                           ",\"ownAccess\":" + (allowed ? "true" : "false") +
                           ",\"gmBypass\":" + (snapshot->Security >= 2 ? "true" : "false")

                           + ",\"moduleState\":" +
                           FeatureAccessMgr::Escape(!definition.Ready    ? "not_ready"
                                                    : definition.Enabled ? "enabled"
                                                                         : "disabled");
        if (ExplicitTarget)
        {
            data += ",\"accountName\":" + FeatureAccessMgr::Escape(snapshot->AccountName) +
                    ",\"localGrant\":" + (snapshot->HasLocalGrant(Permission) ? "true" : "false") +
                    ",\"localDeny\":" + (snapshot->HasLocalDeny(Permission) ? "true" : "false");
        }

        if (!extra.first.empty())
            data += "," + extra.first;

        auto pending = state.AccountWriters.find(Target);
        if (pending != state.AccountWriters.end())
            data += ",\"pendingOperationId\":" + FeatureAccessMgr::Escape(pending->second);

        data += "}";
        Send(data, definition.Name + " - own access: " + (allowed ? "enabled" : "not enabled") +
                       (snapshot->Security >= 2 ? " (GM)" : "") +
                       "; module: " + (definition.Enabled ? "enabled" : "disabled") +
                       (extra.second.empty() ? "" : "\n" + extra.second));
        Finish(state);
    }

    void Step(Impl& state);
};

bool FeatureAccessMgr::HandleCommand(ChatHandler* handler, uint32 permission, char const* arguments)
{
    auto command = std::make_shared<Impl::Command>();
    command->Actor = handler->GetExecutionContext();
    command->Permission = permission;
    command->Json = command->Actor.Source != CommandSource::Ingame;
    if (arguments && std::strlen(arguments) > 4096)
    {
        handler->SendSysMessage(command->Json ? Envelope(false, "Command is too long.", "INVALID_ARGUMENT")
                                              : "Command is too long.");
        return true;
    }
    std::istringstream input(arguments ? arguments : "");
    std::vector<std::string> tokens;
    std::string parseError;
    std::string parseCode = "INVALID_ARGUMENT";
    while (input >> std::ws && input.peek() != std::char_traits<char>::eof())
    {
        std::string value;
        if (!(input >> std::quoted(value)))
        {
            parseError = "Malformed quoted argument.";
            break;
        }
        tokens.push_back(std::move(value));
    }

    command->Action = tokens.empty() ? "status" : tokens.front();
    std::unordered_set<std::string> seenOptions;
    for (size_t index = 1; index < tokens.size(); ++index)
    {
        if ((tokens[index] == "--format" || tokens[index] == "--request-id") && index + 1 < tokens.size())
        {
            std::string option = tokens[index++];
            if (!seenOptions.insert(option).second)
                parseError = "Duplicate option.";
            if (option == "--request-id")
                command->RequestId = tokens[index];
            else if (tokens[index] == "json" || tokens[index] == "text")
                command->Json = tokens[index] == "json";
            else
                parseError = "Unknown output format.";
        }
        else if (tokens[index].rfind("--", 0) == 0 || !command->TargetText.empty())
            parseError = "Unknown, duplicate or incomplete argument.";
        else
        {
            command->TargetText = tokens[index];
            command->ExplicitTarget = true;
        }
    }
    command->Mutating = command->Action == "grant" || command->Action == "revoke";
    if (command->Action != "status" && command->Action != "operation" && !command->Mutating)
        parseError =
            "Expected status [ACCOUNT], grant ACCOUNT, revoke ACCOUNT or "
            "operation ID.";

    if (!command->Actor.IsTrusted() || command->Actor.RealmId != realm.Id.Realm)
        parseError = "Untrusted command execution context.";

    if (command->Action != "status" && !command->ExplicitTarget)
        parseError = "Explicit target is required.";

    if (!command->ExplicitTarget && command->Actor.Source != CommandSource::Ingame)
    {
        parseError = "Specify an account from the console or remote interface.";
        parseCode = "TARGET_REQUIRED";
    }

    if (command->Mutating && !IsReady(permission))
        parseError = "MODULE_NOT_READY: the feature permission is missing or conflicting.";

    if (command->Mutating && command->RequestId.empty())
    {
        if (command->Actor.Source == CommandSource::Soap || command->Actor.Source == CommandSource::RemoteAccess)
        {
            parseError = "Supply --request-id for remote mutations.";
            parseCode = "REQUEST_ID_REQUIRED";
        }
        else
            command->RequestId =
                Acore::StringFormat("{:08x}{:08x}{:08x}{:08x}", rand32(), rand32(), rand32(), rand32());
    }
    if (command->RequestId.size() > 64 ||
        std::any_of(command->RequestId.begin(), command->RequestId.end(),
                    [](unsigned char ch)
                    {
                        return !((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
                                 ch == '.' || ch == '_' || ch == ':' || ch == '-');
                    }))
        parseError = "Invalid request ID.";

    if (command->Action != "operation")
        std::transform(command->TargetText.begin(), command->TargetText.end(), command->TargetText.begin(),
                       [](unsigned char ch) { return std::toupper(ch); });
    command->Payload = std::to_string(permission) + ":" + command->Action + ":" + command->TargetText;
    if (!parseError.empty())
    {
        handler->SendSysMessage(command->Json ? Envelope(false, parseError, parseCode) : parseError);
        return true;
    }
    {
        std::lock_guard<std::mutex> lock(_impl->Mutex);
        size_t actorPending = 0, realmPending = 0;
        for (auto const& pending : _impl->Commands)
        {
            size_t count = 1 + pending->Followers.size();
            realmPending += count;
            if (pending->Actor.Principal() == command->Actor.Principal())
                actorPending += count;
        }
        if (realmPending >= 256 || actorPending >= 16 || !_impl->Features.count(permission))
        {
            handler->SendSysMessage(command->Json ? Envelope(false, "Access request queue unavailable.", "QUEUE_FULL")
                                                  : "Access request queue unavailable.");
            return true;
        }
        command->Reply = handler->DeferReply();
        command->Started = _impl->Clock;
        _impl->Commands.push_back(command);
    }
    return true;
}

void FeatureAccessMgr::Impl::Command::Step(Impl& state)
{
    auto& service = FeatureAccessMgr::Instance();
    if (Phase == Stage::Done || Phase == Stage::ErrorPending)
        return;
    if (Phase == Stage::ErrorRetry)
    {
        if (state.Clock >= ErrorRetryAt)
            Error(state, LastErrorCode, LastErrorMessage);
        return;
    }

    if (!TimedOut && state.Clock - Started >= 30000)
    {
        TimedOut = true;
        if (Phase != Stage::Waiting || !Accepted)
        {
            Error(state, "OPERATION_TIMEOUT",
                  "The access request timed out; inspect its request ID before "
                  "retrying.");
            return;
        }
        Reply->Complete(
            Json ? FeatureAccessMgr::Envelope(false, "Operation outcome is being reconciled.", "OPERATION_TIMEOUT")
                 : "Operation outcome is being reconciled.");
    }
    if (Phase == Stage::Waiting || !state.JournalReady)
        return;

    if (!WriteIssued && !Actor.IsLocalConsole())
    {
        auto actor = service.Get(Actor.AccountId);
        if (!actor)
            return;

        if (!actor->Exists)
        {
            Error(state, "ACCESS_DENIED", "Operator account is unavailable.");
            return;
        }
        Actor.Security = actor->Security;
        if (!ActorGeneration)
            ActorGeneration = actor->Generation;
        else if (ActorGeneration != actor->Generation)
        {
            Error(state, "AUTHORIZATION_CHANGED", "The operator authorization changed while the request was queued.");
            return;
        }
    }
    if (!WriteIssued && (ExplicitTarget || Mutating || Action == "operation") && !Actor.CanUse(2))
    {
        Error(state, "ACCESS_DENIED", "Game master rank is required.");
        return;
    }
    if (Phase == Stage::Actor)
    {
        if (Action == "operation")
        {
            Phase = Stage::Waiting;
            auto* statement = LoginDatabase.GetPreparedStatement(LOGIN_SEL_FEATURE_OPERATION_ID);
            statement->SetData(0, TargetText);
            statement->SetData(1, Actor.RealmId);
            statement->SetData(2, Permission);
            std::weak_ptr<Command> weak = shared_from_this();
            state.Queries.AddCallback(LoginDatabase.AsyncQuery(statement).WithPreparedCallback(
                [weak, &state](PreparedQueryResult result)
                {
                    if (auto command = weak.lock())
                    {
                        if (!result || result->Fetch()[0].IsNull())
                            command->Error(state, result ? "OPERATION_NOT_FOUND" : "DATABASE_ERROR",
                                           "Cannot read the access operation.");
                        else
                        {
                            if (command->SendOperation(result->Fetch(), state, true))
                                command->Finish(state);
                        }
                    }
                }));
            return;
        }
        Phase = Mutating ? Stage::Request : Stage::Target;
    }
    if (Phase == Stage::Request)
    {
        if (!Deduplicate(state))
            LookupRequest(state, false);
        return;
    }
    if (Phase == Stage::Target)
    {
        LookupTarget(state);
        return;
    }
    if (Phase == Stage::Verify)
    {
        LookupRequest(state, true);
        return;
    }
    auto snapshot = service.Get(Target);
    if (!snapshot)
        return;

    if (!snapshot->Exists)
    {
        Error(state, "ACCOUNT_NOT_FOUND", "Target account no longer exists.");
        return;
    }
    if (Phase == Stage::Read && !Mutating)
    {
        Status(state, snapshot);
        return;
    }
    if ((Phase == Stage::Read || Phase == Stage::Apply) && !Actor.CanModify(snapshot->ProtectionSecurity()))
    {
        Error(state, "TARGET_SECURITY", "Cannot modify an account with equal or higher security.");
        return;
    }
    if (Phase == Stage::Read)
    {
        auto owner = state.AccountWriters.find(Target);
        if (owner != state.AccountWriters.end())
        {
            Error(state, "ACCOUNT_BUSY", "Another access operation is still applying to this account.");
            return;
        }
        OldAllowed = snapshot->HasAccess(Permission);
        OldGrant = snapshot->HasLocalGrant(Permission);
        OperationId = Acore::StringFormat("{:08x}{:08x}{:08x}{:08x}", rand32(), rand32(), rand32(), rand32());
        state.AccountWriters[Target] = OperationId;
        auto transaction = LoginDatabase.BeginTransaction();
        auto* insert = LoginDatabase.GetPreparedStatement(LOGIN_INS_FEATURE_OPERATION);
        insert->SetData(0, OperationId);
        insert->SetData(1, Actor.RealmId);
        insert->SetData(2, Actor.Principal());
        insert->SetData(3, RequestId);
        insert->SetData(4, Permission);
        insert->SetData(5, Target);
        insert->SetData(6, Payload);
        transaction->Append(insert);
        Phase = Stage::Waiting;
        auto command = shared_from_this();
        state.Transactions.AddCallback(LoginDatabase.AsyncCommitTransaction(transaction))
            .AfterComplete(
                [command, &state](bool success)
                {
                    if (success && !command->TimedOut)
                        command->Phase = Stage::Verify;
                    else
                    {
                        command->Accepted = success;
                        command->Error(state, success ? "OPERATION_TIMEOUT" : "DATABASE_ERROR",
                                       "The access intent was not activated.");
                    }
                });
        return;
    }
    if (Phase == Stage::Apply)
    {
        if (TimedOut)
        {
            Error(state, "OPERATION_TIMEOUT", "The operation expired before the permission write.");
            return;
        }
        if (Action == "grant" && (snapshot->HasLocalDeny(Permission) || snapshot->BlockedPermissions.count(Permission)))
        {
            Error(state, "ACCESS_CONFLICT", "An explicit deny must be resolved separately.");
            return;
        }
        auto transaction = LoginDatabase.BeginTransaction();
        auto* write =
            LoginDatabase.GetPreparedStatement(Action == "grant" ? LOGIN_INS_FEATURE_GRANT : LOGIN_DEL_FEATURE_GRANT);
        write->SetData(0, Target);
        write->SetData(1, Permission);
        write->SetData(2, Actor.RealmId);
        transaction->Append(write);
        auto* journal = LoginDatabase.GetPreparedStatement(LOGIN_UPD_FEATURE_OPERATION);
        journal->SetData(0, std::string("running"));
        journal->SetData(1, std::string("{\"phase\":\"persisted\"}"));
        journal->SetData(2, OperationId);
        transaction->Append(journal);
        Phase = Stage::Waiting;
        std::weak_ptr<Command> weak = shared_from_this();
        WriteIssued = true;
        service.Commit(Target, transaction,
                       [weak, &state](bool success)
                       {
                           if (auto command = weak.lock())
                           {
                               if (success)
                                   command->Phase = Stage::Reload;
                               else
                                   command->Error(state, "DATABASE_ERROR",
                                                  "The permission write could not be acknowledged; its effective scope "
                                                  "requires reconciliation.");
                           }
                       });
        return;
    }
    if (Phase == Stage::Reload)
    {
        bool expectedGrant = Action == "grant";
        if (snapshot->HasLocalGrant(Permission) != expectedGrant)
        {
            Error(state, "ACCESS_CONFLICT", "Persisted permission does not match the requested local grant.");
            return;
        }
        std::string result = "{\"accountId\":" + FeatureAccessMgr::Escape(std::to_string(Target)) +
                             ",\"oldAccess\":" + (OldAllowed ? "true" : "false") +
                             ",\"ownAccess\":" + (snapshot->HasAccess(Permission) ? "true" : "false") +
                             ",\"localGrant\":" + (snapshot->HasLocalGrant(Permission) ? "true" : "false") +
                             ",\"changed\":" + (OldGrant != expectedGrant ? "true" : "false") + "}";
        auto transaction = LoginDatabase.BeginTransaction();
        auto* update = LoginDatabase.GetPreparedStatement(LOGIN_UPD_FEATURE_OPERATION);
        update->SetData(0, std::string("completed"));
        update->SetData(1, result);
        update->SetData(2, OperationId);
        transaction->Append(update);
        Phase = Stage::Waiting;
        std::weak_ptr<Command> weak = shared_from_this();
        state.Transactions.AddCallback(LoginDatabase.AsyncCommitTransaction(transaction))
            .AfterComplete(
                [weak, &state](bool success)
                {
                    if (auto command = weak.lock())
                    {
                        if (!success)
                            command->Error(state, "RESULT_PENDING",
                                           "Permission was applied but its journal result "
                                           "needs reconciliation.");
                        else
                            command->Finish(state);
                    }
                });
    }
}

void FeatureAccessMgr::Impl::UpdateCommands()
{
    std::vector<std::shared_ptr<Command>> commands;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        commands = Commands;
    }
    for (auto const& command : commands)
        command->Step(*this);

    std::lock_guard<std::mutex> lock(Mutex);
    Commands.erase(std::remove_if(Commands.begin(), Commands.end(),
                                  [](auto const& command) { return command->Phase == Command::Stage::Done; }),
                   Commands.end());
}

void FeatureAccessMgr::Impl::StopCommands()
{
    for (auto const& command : Commands)
    {
        command->Reply->Complete("Server shutting down; query the request ID after restart.", false);
        for (auto const& follower : command->Followers)
            follower.first->Complete("Server shutting down; query the request ID after restart.", false);
    }

    Commands.clear();
}
