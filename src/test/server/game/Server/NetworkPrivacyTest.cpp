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

#include "ScopedWorldMock.h"
#include "World.h"
#include "WorldSession.h"
#include "gtest/gtest.h"

namespace
{
    class NetworkPrivacyTest : public ::testing::Test
    {
    protected:
        void SetUp() override { World = std::make_unique<ScopedWorldMock>(); }
        void SetLogging(bool enabled)
        {
            ON_CALL(World->Get(), getBoolConfig(CONFIG_ALLOW_LOGGING_IP_ADDRESSES_IN_DATABASE))
                .WillByDefault(::testing::Return(enabled));
        }
        std::unique_ptr<ScopedWorldMock> World;
    };
}  // namespace

TEST_F(NetworkPrivacyTest, DatabaseRedactionDoesNotChangePeerInput)
{
    SetLogging(false);
    std::string const peer = "203.0.113.42";
    EXPECT_EQ(WorldSession::GetLoggableAddress(peer), "0.0.0.0");
    EXPECT_EQ(peer, "203.0.113.42");
    EXPECT_EQ(WorldSession::GetLoggableAddress("2001:db8::1"), "0.0.0.0");
}

TEST_F(NetworkPrivacyTest, EnabledStorageKeepsProvidedPeerAddress)
{
    SetLogging(true);
    EXPECT_EQ(WorldSession::GetLoggableAddress("203.0.113.42"), "203.0.113.42");
    EXPECT_EQ(WorldSession::GetLoggableAddress("2001:db8::1"), "2001:db8::1");
}
