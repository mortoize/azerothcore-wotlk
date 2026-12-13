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

#ifndef AC_COMMAND_REPLY_H
#define AC_COMMAND_REPLY_H

#include <atomic>
#include <functional>
#include <string>
#include <utility>

// Complete on the world thread; a sink owns its transport or resolves a session
// epoch.
class CommandReply
{
public:
    using Deliver = std::function<void(std::string const&, bool)>;
    explicit CommandReply(Deliver deliver) : _deliver(std::move(deliver)) {}
    bool Complete(std::string const& result, bool success = true)
    {
        if (_completed.exchange(true))
            return false;

        _deliver(result, success);
        return true;
    }

private:
    Deliver _deliver;
    std::atomic<bool> _completed{false};
};

#endif
