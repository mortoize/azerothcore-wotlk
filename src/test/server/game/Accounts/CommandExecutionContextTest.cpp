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

#include "CommandExecutionContext.h"
#include "gtest/gtest.h"

TEST(CommandExecutionContextTest, UnknownAndUnidentifiedRemoteSourcesCannotAuthorize)
{
    EXPECT_FALSE(CommandExecutionContext{}.CanUse(0));
    EXPECT_FALSE((CommandExecutionContext{CommandSource::Soap, 0, 1, 3}).CanUse(2));
    EXPECT_FALSE((CommandExecutionContext{CommandSource::Ingame, 4, 0, 3}).CanUse(2));
}

TEST(CommandExecutionContextTest, AuthenticatedRemoteOperatorKeepsItsOwnRank)
{
    CommandExecutionContext actor{CommandSource::Soap, 42, 1, 2};
    EXPECT_EQ(actor.Principal(), "account:42");
    EXPECT_TRUE(actor.CanUse(2));
    EXPECT_FALSE(actor.CanUse(3));
    EXPECT_TRUE(actor.CanModify(1));
    EXPECT_FALSE(actor.CanModify(2));
    EXPECT_FALSE(actor.CanModify(3));
}

TEST(CommandExecutionContextTest, OnlyExplicitLocalConsoleBypassesTargetRank)
{
    CommandExecutionContext actor{CommandSource::Console, 0, 1, 4};
    EXPECT_TRUE(actor.CanModify(4));
    EXPECT_EQ(actor.Principal(), "console:realm:1");
    EXPECT_FALSE((CommandExecutionContext{CommandSource::Console, 42, 1, 4}).CanModify(0));
}
