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

#ifndef DATABASE_TRANSACTION_QUEUE_H
#define DATABASE_TRANSACTION_QUEUE_H

#include "Define.h"
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

template <typename T> class ProducerConsumerQueue;
class SQLOperation;
class TransactionTask;

// Keep this queue shared until its dispatched tasks finish. The worker queue
// must outlive it.
class AC_DATABASE_API DatabaseTransactionQueue : public std::enable_shared_from_this<DatabaseTransactionQueue>
{
public:
    explicit DatabaseTransactionQueue(ProducerConsumerQueue<SQLOperation*>& workers) : _workers(workers) {}

    void Push(std::unique_ptr<TransactionTask> task, std::vector<uint64> keys);
    void Cancel();
    [[nodiscard]] std::size_t Waiting() const;

private:
    struct Job
    {
        std::vector<uint64> Keys;
        std::unique_ptr<TransactionTask> Task;
        bool Running = false;
    };

    void DispatchIfReady(std::shared_ptr<Job> const& job);
    void Complete(std::shared_ptr<Job> const& job);

    ProducerConsumerQueue<SQLOperation*>& _workers;
    mutable std::mutex _mutex;
    std::map<uint64, std::deque<std::shared_ptr<Job>>> _lanes;
    std::size_t _waiting = 0;
    bool _cancelled = false;
};

#endif
