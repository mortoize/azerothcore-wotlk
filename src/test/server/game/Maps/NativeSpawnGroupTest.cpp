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

#include "SpawnCatalogFixture.h"
#include "TestCreature.h"
#include "TestMap.h"

class NativeSpawnGroupTest : public SpawnCatalogFixture
{
protected:
    void SetUp() override
    {
        SpawnCatalogFixture::SetUp();
        TestMap::EnsureDBC();
        Creature();
        Creature(1);
        GroupEntries(SPAWN_TYPE_CREATURE, 0, {{{Entry + 1, 1, 1, 0.0f}, {Entry + 2, 1, 1, 0.0f}}, false});
        JoinGroup(1);
    }
};

TEST_F(NativeSpawnGroupTest, MinimumsAndMaximumsApplyToPhysicalSpawnIdsAcrossRespawn)
{
    TestMap map;
    auto const* first = sObjectMgr->GetCreatureData(Spawn);
    auto const* second = sObjectMgr->GetCreatureData(Spawn + 1);
    uint32 a = map.ChooseSpawnEntry(first, Spawn);
    uint32 b = map.ChooseSpawnEntry(second, Spawn + 1);
    EXPECT_NE(a, b);
    EXPECT_TRUE(a == Entry + 1 || a == Entry + 2);
    EXPECT_TRUE(b == Entry + 1 || b == Entry + 2);
    for (uint32 i = 0; i != 20; ++i)
    {
        map.RerollSpawnEntry(first, Spawn);
        EXPECT_EQ(map.ChooseSpawnEntry(first, Spawn), a);
        EXPECT_EQ(map.ChooseSpawnEntry(second, Spawn + 1), b);
    }
    EXPECT_EQ(first->id, Entry);
    EXPECT_EQ(second->id, Entry);
}

TEST_F(NativeSpawnGroupTest, ExhaustedMemberStaysDownUntilAnEntryIsReleased)
{
    ReplaceRoll({{{Entry + 1, 0, 1, 0.0f}}, false});
    TestMap map;
    auto const* first = sObjectMgr->GetCreatureData(Spawn);
    auto const* second = sObjectMgr->GetCreatureData(Spawn + 1);
    uint32 a = map.ChooseSpawnEntry(first, Spawn);
    uint32 b = map.ChooseSpawnEntry(second, Spawn + 1);
    ASSERT_TRUE((a == Entry + 1 && b == 0) || (a == 0 && b == Entry + 1));
    uint32 down = a ? Spawn + 1 : Spawn;
    uint32 held = a ? Spawn : Spawn + 1;
    EXPECT_EQ(map.ChooseSpawnEntry(sObjectMgr->GetCreatureData(down), down), 0u);
    map.ForgetSpawnEntry(SPAWN_TYPE_CREATURE, held);
    EXPECT_EQ(map.ChooseSpawnEntry(sObjectMgr->GetCreatureData(down), down), Entry + 1);
}

TEST_F(NativeSpawnGroupTest, ReloadKeepsLivingEntryAndReassignsOnlyTheRespawningMember)
{
    ReplaceRoll({{{Entry + 1, 0, 0, 0.0f}}, false});
    TestMap map;
    auto const* first = sObjectMgr->GetCreatureData(Spawn);
    auto const* second = sObjectMgr->GetCreatureData(Spawn + 1);
    EXPECT_EQ(map.ChooseSpawnEntry(first, Spawn), Entry + 1);
    TestCreature living;
    living.ForceInitValues(70001, Entry + 1);
    living.SetEntry(Entry + 1);
    living.SetAlive(true);
    map.GetCreatureBySpawnIdStore().emplace(Spawn, &living);
    ReplaceRoll({{{Entry + 2, 0, 0, 0.0f}}, false});
    map.ForgetSpawnEntries();
    EXPECT_EQ(map.ChooseSpawnEntry(second, Spawn + 1), Entry + 2);
    EXPECT_EQ(map.ChooseSpawnEntry(first, Spawn), Entry + 1);
    living.SetAlive(false);
    map.RerollSpawnEntry(first, Spawn);
    EXPECT_EQ(map.ChooseSpawnEntry(first, Spawn), Entry + 2);
    EXPECT_EQ(living.GetEntry(), Entry + 1);
    map.GetCreatureBySpawnIdStore().clear();
}

TEST_F(NativeSpawnGroupTest, RecreatedMapUsesCurrentGroupUniverse)
{
    auto const* data = sObjectMgr->GetCreatureData(Spawn);
    ReplaceRoll({{{Entry + 1, 0, 0, 0.0f}}, false});
    {
        TestMap oldMap;
        EXPECT_EQ(oldMap.ChooseSpawnEntry(data, Spawn), Entry + 1);
    }
    ReplaceRoll({{{Entry + 2, 0, 0, 0.0f}}, false});
    TestMap recreated;
    EXPECT_EQ(recreated.ChooseSpawnEntry(data, Spawn), Entry + 2);
}
