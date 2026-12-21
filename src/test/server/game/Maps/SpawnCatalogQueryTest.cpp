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

class SpawnCatalogQueryTest : public SpawnCatalogFixture
{
};

TEST_F(SpawnCatalogQueryTest, ActualStorePrecedenceAndOwnedResults)
{
    Creature();
    EXPECT_EQ(sObjectMgr->GetSpawnEntryCandidates(SPAWN_TYPE_CREATURE, Spawn), std::vector<uint32>{Entry});
    Entries(SPAWN_TYPE_CREATURE, 0, {{Entry + 1, 0.0f}, {Entry + 2, 1.0f}, {Entry + 1, 9.0f}});
    EXPECT_EQ(sObjectMgr->GetSpawnEntryCandidates(SPAWN_TYPE_CREATURE, Spawn),
              (std::vector<uint32>{Entry + 1, Entry + 2}));
    GroupEntries(SPAWN_TYPE_CREATURE, 0, {{{Entry + 3, 0, 1, 100.0f}, {Entry + 2, 0, 0, 0.0f}}, false});
    auto owned = sObjectMgr->GetSpawnEntryCandidates(SPAWN_TYPE_CREATURE, Spawn);
    EXPECT_EQ(owned, (std::vector<uint32>{Entry + 2, Entry + 3}));
    sObjectMgr->DeleteCreatureData(Spawn);
    EXPECT_EQ(owned, (std::vector<uint32>{Entry + 2, Entry + 3}));
    EXPECT_TRUE(sObjectMgr->GetSpawnEntryCandidates(SPAWN_TYPE_CREATURE, Spawn).empty());
    EXPECT_EQ(GroupMembers(), 0u);
}

TEST_F(SpawnCatalogQueryTest, CreatureAndObjectWithSameSpawnIdRemainSeparate)
{
    Creature();
    GameObject(0, Entry + 1);
    Entries(SPAWN_TYPE_GAMEOBJECT, 0, {{Entry + 2, 0.0f}});
    EXPECT_EQ(sObjectMgr->GetSpawnEntryCandidates(SPAWN_TYPE_CREATURE, Spawn), std::vector<uint32>{Entry});
    EXPECT_EQ(sObjectMgr->GetSpawnEntryCandidates(SPAWN_TYPE_GAMEOBJECT, Spawn), std::vector<uint32>{Entry + 2});
    EXPECT_TRUE(sObjectMgr->GetSpawnEntryCandidates(SPAWN_TYPE_MAX, Spawn).empty());
    EXPECT_TRUE(sObjectMgr->GetSpawnEntryCandidates(SPAWN_TYPE_CREATURE, 0).empty());
    EXPECT_TRUE(sObjectMgr->GetSpawnEntryCandidates(SPAWN_TYPE_GAMEOBJECT, Spawn + 1).empty());
}

TEST_F(SpawnCatalogQueryTest, RevisionIsReadOnlyAndDeleteInvalidatesExactlyOnce)
{
    Creature();
    GameObject();
    uint64 before = sObjectMgr->GetSpawnDataRevision();
    EXPECT_FALSE(sObjectMgr->GetSpawnEntryCandidates(SPAWN_TYPE_CREATURE, Spawn).empty());
    EXPECT_EQ(sObjectMgr->GetSpawnDataRevision(), before);
    sObjectMgr->DeleteCreatureData(Spawn);
    EXPECT_GT(sObjectMgr->GetSpawnDataRevision(), before);
    before = sObjectMgr->GetSpawnDataRevision();
    sObjectMgr->DeleteCreatureData(Spawn);
    EXPECT_EQ(sObjectMgr->GetSpawnDataRevision(), before);
    sObjectMgr->DeleteGOData(Spawn);
    EXPECT_GT(sObjectMgr->GetSpawnDataRevision(), before);
    before = sObjectMgr->GetSpawnDataRevision();
    sObjectMgr->DeleteGOData(Spawn);
    EXPECT_EQ(sObjectMgr->GetSpawnDataRevision(), before);
}
