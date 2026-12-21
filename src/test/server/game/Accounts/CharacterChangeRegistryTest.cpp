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

#include <gtest/gtest.h>

#include "CharacterChangeRegistry.h"

TEST(CharacterChangeRegistryTest, SerializesAccountGuidAndNameIndependently)
{
    Acore::CharacterChangeRegistry registry;
    auto first = registry.Begin(10, 100, "Alpha");
    ASSERT_TRUE(first);
    EXPECT_FALSE(registry.Begin(10, 200, "Beta"));
    EXPECT_FALSE(registry.Begin(20, 100, "Beta"));
    EXPECT_FALSE(registry.Begin(20, 200, "Alpha"));
    EXPECT_TRUE(registry.Begin(20, 200, "Beta"));
}

TEST(CharacterChangeRegistryTest, PreenqueueCancellationDoesNotRetainTheLease)
{
    Acore::CharacterChangeRegistry registry;
    {
        auto cancelled = registry.Begin(10, 0, "Alpha");
        ASSERT_TRUE(cancelled);
        EXPECT_TRUE(registry.IsAccountBusy(10));
    }

    EXPECT_FALSE(registry.IsAccountBusy(10));
    registry.Sweep();
    EXPECT_EQ(registry.TrackedKeys(), 0u);
    EXPECT_TRUE(registry.Begin(10, 0, "Alpha"));
}

TEST(CharacterChangeRegistryTest, PendingOwnerKeepsAllKeysAfterTheSessionReleases)
{
    Acore::CharacterChangeRegistry registry;
    auto session = registry.Begin(10, 100, "Alpha");
    auto pending = session;
    session.reset();
    registry.Sweep();
    EXPECT_TRUE(registry.IsAccountBusy(10));
    EXPECT_TRUE(registry.IsGuidBusy(100));
    EXPECT_TRUE(registry.IsNameBusy("Alpha"));
    pending.reset();
    registry.Sweep();
    EXPECT_EQ(registry.TrackedKeys(), 0u);
}

TEST(CharacterChangeRegistryTest, BindsFreshGuidOnceAndRejectsForeignTickets)
{
    Acore::CharacterChangeRegistry registry;
    auto first = registry.Begin(10, 0, "Alpha");
    ASSERT_TRUE(first);
    EXPECT_TRUE(registry.BindGuid(first, 100));
    EXPECT_TRUE(registry.BindGuid(first, 100));
    EXPECT_FALSE(registry.BindGuid(first, 101));
    auto forged = std::make_shared<Acore::CharacterChangeRegistry::Lease>(first->Id, 10, 0, "Alpha");
    EXPECT_FALSE(registry.BindGuid(forged, 200));
    auto other = registry.Begin(20, 0, "Beta");
    EXPECT_FALSE(registry.BindGuid(other, 100));
}

TEST(CharacterChangeRegistryTest, OwnerBypassCannotBypassAnotherOperation)
{
    Acore::CharacterChangeRegistry registry;
    auto first = registry.Begin(10, 100, "Alpha");
    ASSERT_TRUE(first);
    EXPECT_FALSE(registry.IsGuidBusy(100, first->Owner));
    EXPECT_FALSE(registry.IsAccountBusy(10, first->Owner));
    EXPECT_TRUE(registry.IsGuidBusy(100, "other"));
    EXPECT_TRUE(registry.IsAccountBusy(10, "other"));
}

TEST(CharacterChangeRegistryTest, UncertaintyBlocksNewRequestsUntilAnExplicitResolution)
{
    Acore::CharacterChangeRegistry registry;
    auto first = registry.Begin(10, 100, "Alpha");
    ASSERT_TRUE(registry.MarkIndeterminate(first));
    EXPECT_TRUE(registry.IsDegraded());
    EXPECT_FALSE(registry.Begin(20, 200, "Beta"));
    registry.Sweep();
    EXPECT_TRUE(registry.IsDegraded());
    EXPECT_TRUE(registry.ResolveIndeterminate(first));
    EXPECT_FALSE(registry.IsDegraded());
    EXPECT_TRUE(registry.IsGuidBusy(100));
    first.reset();
    EXPECT_TRUE(registry.Begin(10, 100, "Alpha"));
}

TEST(CharacterChangeRegistryTest, ExpiringAnUncertainLeaseCannotSilentlyClearDegradedMode)
{
    Acore::CharacterChangeRegistry registry;
    auto first = registry.Begin(10, 100, "Alpha");
    ASSERT_TRUE(registry.MarkIndeterminate(first));
    first.reset();
    registry.Sweep();
    EXPECT_TRUE(registry.IsDegraded());
    EXPECT_FALSE(registry.Begin(20, 200, "Beta"));
}
