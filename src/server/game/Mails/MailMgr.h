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

#ifndef _MAILMGR_H
#define _MAILMGR_H

#include "Define.h"
#include "ObjectGuid.h"

#include <atomic>
#include <memory>
#include <unordered_map>
#include <vector>

class MailDelivery;

// Shared by the query holder and its session. Cancellation is safe even if the
// last holder reference is released by a database worker; only the world cycle
// destroys queued deliveries. No Player/WorldSession pointer is retained.
class MailLoginTicket
{
public:
    enum class State : uint8 { Loading, Complete, Cancelled, Overflow };
    explicit MailLoginTicket(ObjectGuid::LowType receiver) : Receiver(receiver) { }
    bool IsLoading() const { return _state.load() == State::Loading; }
    void Cancel()
    {
        State expected = State::Loading;
        _state.compare_exchange_strong(expected, State::Cancelled);
    }
    ObjectGuid::LowType const Receiver;
private:
    template<class> friend class MailLoginDeliveryQueue;
    std::atomic<State> _state{State::Loading};
};

// Ownership/state policy shared by production and deterministic regression tests.
// All queue operations run on the world thread; Ticket::Cancel alone is atomic.
template<class Delivery>
class MailLoginDeliveryQueue
{
public:
    explicit MailLoginDeliveryQueue(std::size_t maxLogins = 256, std::size_t maxDeliveries = 4096,
        std::size_t maxPerLogin = 256)
        : _maxLogins(maxLogins), _maxDeliveries(maxDeliveries), _maxPerLogin(maxPerLogin) { }

    std::shared_ptr<MailLoginTicket> Begin(ObjectGuid::LowType receiver)
    {
        SweepCancelled();
        if (!receiver || _pending.contains(receiver) || _pending.size() >= _maxLogins)
            return {};

        auto ticket = std::make_shared<MailLoginTicket>(receiver);
        _pending.emplace(receiver, Pending{ticket, {}});
        return ticket;
    }

    bool IsLoading(ObjectGuid::LowType receiver) const
    {
        auto found = _pending.find(receiver);
        return found != _pending.end() && found->second.Ticket->IsLoading();
    }

    bool Enqueue(ObjectGuid::LowType receiver, std::unique_ptr<Delivery> delivery)
    {
        auto found = _pending.find(receiver);
        if (!delivery || found == _pending.end() || !found->second.Ticket->IsLoading())
            return false;

        if (_deliveries >= _maxDeliveries || found->second.Deliveries.size() >= _maxPerLogin)
        {
            found->second.Ticket->_state.store(MailLoginTicket::State::Overflow);
            return false;
        }
        found->second.Deliveries.push_back(std::move(delivery));
        ++_deliveries;
        return true;
    }

    std::vector<std::unique_ptr<Delivery>> Finish(std::shared_ptr<MailLoginTicket> const& ticket)
    {
        if (!ticket)
            return {};

        auto found = _pending.find(ticket->Receiver);
        if (found == _pending.end() || found->second.Ticket != ticket)
            return {};

        auto deliveries = std::move(found->second.Deliveries);
        _deliveries -= deliveries.size();
        _pending.erase(found);
        auto expected = MailLoginTicket::State::Loading;
        if (!ticket->_state.compare_exchange_strong(expected, MailLoginTicket::State::Complete))
            deliveries.clear();

        return deliveries;
    }

    void SweepCancelled()
    {
        for (auto current = _pending.begin(); current != _pending.end();)
        {
            if (current->second.Ticket->IsLoading())
            {
                ++current;
                continue;
            }
            _deliveries -= current->second.Deliveries.size();
            current = _pending.erase(current);
        }
    }

    void Clear()
    {
        for (auto const& entry : _pending)
            entry.second.Ticket->Cancel();

        _pending.clear();
        _deliveries = 0;
    }

    std::size_t PendingLogins() const { return _pending.size(); }
    std::size_t PendingDeliveries() const { return _deliveries; }
private:
    struct Pending
    {
        std::shared_ptr<MailLoginTicket> Ticket;
        std::vector<std::unique_ptr<Delivery>> Deliveries;
    };
    std::unordered_map<ObjectGuid::LowType, Pending> _pending;
    std::size_t _deliveries = 0;
    std::size_t _maxLogins;
    std::size_t _maxDeliveries;
    std::size_t _maxPerLogin;
};

/**
 * @brief Owns the mail lifecycle bookkeeping that lives outside a single player
 * session: the per-character mail count mirrored in CharacterCache and the
 * cleanup of expired mail.
 *
 * Every code path that inserts or deletes a row in the characters `mail` table
 * must report it here, otherwise the cached count drifts until the next recount.
 */
class AC_GAME_API MailMgr
{
public:
    static MailMgr* instance();

    std::shared_ptr<MailLoginTicket> BeginLogin(ObjectGuid::LowType receiver);
    void CompleteLogin(std::shared_ptr<MailLoginTicket> const& ticket);
    bool QueueForLoadingPlayer(MailDelivery& delivery);
    void UpdatePendingDeliveries();
    void ClearPendingDeliveries();

    /**
     * @brief Reports a mail row inserted for a character.
     * @param receiverLow Low GUID of the mail receiver
     */
    void OnMailSent(ObjectGuid::LowType receiverLow);

    /**
     * @brief Reports a mail row deleted from a character's mailbox.
     * @param receiverLow Low GUID of the mail receiver
     */
    void OnMailDeleted(ObjectGuid::LowType receiverLow);

    /**
     * @brief Reports a mail row handed to a new receiver (return to sender).
     * @param oldReceiverLow Low GUID of the previous receiver
     * @param newReceiverLow Low GUID of the new receiver
     */
    void OnMailReturned(ObjectGuid::LowType oldReceiverLow, ObjectGuid::LowType newReceiverLow);

    /**
     * @brief Recounts the mail of all characters from the database.
     * Called once at startup after the character cache is filled.
     */
    void LoadMailCounts();

    /**
     * @brief Recounts one character's mail from the database, overwriting the
     * cached value.
     * @param receiverLow Low GUID of the character to recount
     */
    void RecountMailCount(ObjectGuid::LowType receiverLow);

    /**
     * @brief Deletes an expired mail row that has no items, money or COD
     * attached. Used at login for mail that would otherwise stay invisible in
     * the DB until ReturnOrDeleteOldMails catches the receiver offline.
     * @param mailId Id of the mail row to delete
     * @param receiverLow Low GUID of the mail receiver
     */
    void DeleteEmptyExpiredMail(uint32 mailId, ObjectGuid::LowType receiverLow);

    /**
     * @brief Returns expired mail with items to the sender and deletes the rest.
     * @param serverUp When true, receivers that are currently online are skipped.
     */
    void ReturnOrDeleteOldMails(bool serverUp);
};

#define sMailMgr MailMgr::instance()

#endif
