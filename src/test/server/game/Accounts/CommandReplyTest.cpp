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

#include "Chat.h"
#include "CommandReplyFormatting.h"
#include "CommandReply.h"
#include "gtest/gtest.h"

TEST(CommandReplyTest, CompletesExactlyOnceWithOriginalResult)
{
    int calls = 0;
    std::string observed;
    bool succeeded = false;
    CommandReply reply(
        [&](std::string const& text, bool success)
        {
            ++calls;
            observed = text;
            succeeded = success;
        });
    EXPECT_TRUE(reply.Complete("persisted", true));
    EXPECT_FALSE(reply.Complete("late callback", false));
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(observed, "persisted");
    EXPECT_TRUE(succeeded);
}

TEST(CommandReplyTest, LegacyNullSessionHasNoAuthorityAndDefersSafely)
{
    ChatHandler handler(nullptr);
    EXPECT_FALSE(handler.GetExecutionContext().IsTrusted());
    EXPECT_FALSE(handler.IsReplyDeferred());
    auto reply = handler.DeferReply();
    ASSERT_NE(nullptr, reply);
    EXPECT_TRUE(handler.IsReplyDeferred());
    EXPECT_TRUE(reply->Complete("denied"));
    EXPECT_FALSE(reply->Complete("late response"));
}

TEST(CommandReplyTest, ClientLinesPreserveUtf8AndRespectByteLimit)
{
    std::string prefix(239, 'a');
    EXPECT_EQ((std::vector<std::string>{prefix, "őXYZ", "next"}), CommandReplyFormatting::ClientLines(prefix + "őXYZ\nnext"));
    EXPECT_EQ((std::vector<std::string>{std::string(240, 'b'), "c"}),
              CommandReplyFormatting::ClientLines(std::string(240, 'b') + "c"));
    EXPECT_EQ((std::vector<std::string>{"", "line"}), CommandReplyFormatting::ClientLines("\nline\n"));
    EXPECT_TRUE(CommandReplyFormatting::ClientLines("").empty());
}
