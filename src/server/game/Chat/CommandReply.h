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

#include <algorithm>
#include <atomic>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Complete on the world thread; a sink owns its transport or resolves a session
// epoch.
class CommandReply
{
public:
    // Keep deferred in-game output within a chat line without splitting UTF-8 code points.
    static std::vector<std::string> ClientLines(std::string_view text)
    {
        std::vector<std::string> lines;
        while (!text.empty())
        {
            size_t end = std::min<size_t>(240, text.find('\n'));
            end = std::min(end, text.size());
            if (end < text.size() && text[end] != '\n')
            {
                while (end && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80)
                    --end;
                if (!end)
                    end = std::min<size_t>(240, text.size());
            }
            lines.emplace_back(text.substr(0, end));
            text.remove_prefix(end);
            if (!text.empty() && text.front() == '\n')
                text.remove_prefix(1);
        }
        return lines;
    }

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
