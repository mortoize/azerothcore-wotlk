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

#include "DatabaseTransactionQueue.h"
#include "Errors.h"
#include "PCQueue.h"
#include "Transaction.h"
#include <algorithm>

void DatabaseTransactionQueue::Push(std::unique_ptr<TransactionTask> task, std::vector<uint64> keys)
{
    std::erase(keys, uint64(0));
    std::sort(keys.begin(), keys.end());
    keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
    if (keys.empty())
    {
        _workers.Push(task.release());
        return;
    }

    auto job = std::make_shared<Job>(Job{std::move(keys), std::move(task)});
    std::lock_guard lock(_mutex);
    if (_cancelled)
        return;

    for (uint64 key : job->Keys)
        _lanes[key].push_back(job);

    ++_waiting;
    DispatchIfReady(job);
}

void DatabaseTransactionQueue::DispatchIfReady(std::shared_ptr<Job> const& job)
{
    if (job->Running || _cancelled)
        return;

    for (uint64 key : job->Keys)
        if (_lanes.at(key).front() != job)
            return;

    job->Running = true;
    --_waiting;
    job->Task->_onFinished = [self = shared_from_this(), job] { self->Complete(job); };
    _workers.Push(job->Task.release());
}

void DatabaseTransactionQueue::Complete(std::shared_ptr<Job> const& job)
{
    std::lock_guard lock(_mutex);
    if (_cancelled)
        return;

    std::vector<std::shared_ptr<Job>> candidates;
    for (uint64 key : job->Keys)
    {
        auto lane = _lanes.find(key);
        ASSERT(lane != _lanes.end() && lane->second.front() == job);
        lane->second.pop_front();
        if (lane->second.empty())
            _lanes.erase(lane);
        else if (std::find(candidates.begin(), candidates.end(), lane->second.front()) == candidates.end())
            candidates.push_back(lane->second.front());
    }

    for (auto const& candidate : candidates)
        DispatchIfReady(candidate);
}

void DatabaseTransactionQueue::Cancel()
{
    std::lock_guard lock(_mutex);
    _cancelled = true;
    _lanes.clear();
    _waiting = 0;
}

std::size_t DatabaseTransactionQueue::Waiting() const
{
    std::lock_guard lock(_mutex);
    return _waiting;
}
