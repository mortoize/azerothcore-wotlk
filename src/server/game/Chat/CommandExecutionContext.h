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

#ifndef AC_COMMAND_EXECUTION_CONTEXT_H
#define AC_COMMAND_EXECUTION_CONTEXT_H

#include <string>

#include "Define.h"

enum class CommandSource : uint8
{
    Unknown,
    Ingame,
    Console,
    Soap,
    RemoteAccess
};

struct CommandExecutionContext
{
    CommandSource Source = CommandSource::Unknown;
    uint32 AccountId = 0;
    uint32 RealmId = 0;
    uint8 Security = 0;

    bool IsTrusted() const
    {
        return RealmId != 0 &&
               ((Source == CommandSource::Console && AccountId == 0) ||
                (Source != CommandSource::Unknown && Source != CommandSource::Console && AccountId != 0));
    }

    bool IsLocalConsole() const { return IsTrusted() && Source == CommandSource::Console; }
    bool CanUse(uint8 minimumSecurity) const
    {
        return IsTrusted() && (IsLocalConsole() || Security >= minimumSecurity);
    }
    bool CanModify(uint8 targetSecurity) const { return IsLocalConsole() || (CanUse(2) && Security > targetSecurity); }
    std::string Principal() const
    {
        return IsLocalConsole() ? "console:realm:" + std::to_string(RealmId) : "account:" + std::to_string(AccountId);
    }
};

#endif
