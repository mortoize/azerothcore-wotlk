/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IntegrationTestFixture.h"
#include "gtest/gtest.h"

class DeferredTalentResetTest : public IntegrationTestFixture { };

TEST_F(DeferredTalentResetTest, PaidDeferredResetLeavesCharacterUnchanged)
{
    auto* player = CreateTestPlayer();
    // This fixture does not initialize achievement script hooks. Seed the
    // balance directly so setup does not invoke unrelated SetMoney hooks.
    player->SetUInt32Value(PLAYER_FIELD_COINAGE, 12345);
    player->SetAtLoginFlag(AT_LOGIN_RESET_TALENTS);
    EXPECT_FALSE(player->resetTalents(false, true));
    EXPECT_EQ(player->GetMoney(), 12345u);
    EXPECT_TRUE(player->HasAtLoginFlag(AT_LOGIN_RESET_TALENTS));
}

TEST_F(DeferredTalentResetTest, TemporarilyUnsummonedPetBlocksResetBeforeAnyFlagMutation)
{
    auto* player = CreateTestPlayer();
    player->SetTemporaryUnsummonedPetNumber(42);
    player->SetAtLoginFlag(AT_LOGIN_RESET_TALENTS);
    EXPECT_FALSE(player->resetTalents(true, true));
    EXPECT_EQ(player->GetTemporaryUnsummonedPetNumber(), 42u);
    EXPECT_TRUE(player->HasAtLoginFlag(AT_LOGIN_RESET_TALENTS));
}
