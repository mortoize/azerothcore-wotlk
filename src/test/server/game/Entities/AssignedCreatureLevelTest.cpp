/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "IntegrationTestFixture.h"
#include "gtest/gtest.h"

class AssignedCreatureLevelTest : public IntegrationTestFixture { };

TEST_F(AssignedCreatureLevelTest, ExplicitCreatureLevelSurvivesMixedTargetsWithoutChangingNativeBosses)
{
    auto* creature = CreateTestCreature(1, 900100, TEST_FACTION_HOSTILE_TO_ALL);
    auto* target = CreateTestPlayer(2);
    auto* creatureTemplate = const_cast<CreatureTemplate*>(creature->GetCreatureTemplate());
    uint32 const originalFlags = creatureTemplate->type_flags;
    creatureTemplate->type_flags |= CREATURE_TYPE_FLAG_BOSS_MOB;
    ON_CALL(*GetWorldMock(), getIntConfig(CONFIG_WORLD_BOSS_LEVEL_DIFF)).WillByDefault(Return(3));
    creature->SetLevel(60);
    target->SetLevel(20);
    EXPECT_EQ(creature->getLevelForTarget(target), 23u);
    creature->SetUseAssignedLevelForTarget(true);
    EXPECT_EQ(creature->getLevelForTarget(target), 60u);
    target->SetLevel(80);
    EXPECT_EQ(creature->getLevelForTarget(target), 60u);
    EXPECT_EQ(creature->GetLevel(), 60u);
    creature->SetUseAssignedLevelForTarget(false);
    EXPECT_EQ(creature->getLevelForTarget(target), 83u);
    creatureTemplate->type_flags = originalFlags;
}
