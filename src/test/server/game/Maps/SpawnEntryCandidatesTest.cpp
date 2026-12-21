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

#include "SpawnData.h"

#include <gtest/gtest.h>

TEST(SpawnEntryCandidatesTest, BaseIsTheFallbackOnlyWhenBothListsAreEmpty)
{
    SpawnEntryList own;
    SpawnGroupRollData group;
    EXPECT_EQ(Acore::CollectSpawnEntryCandidates(100, &own, &group), (std::vector<uint32>{100}));
    EXPECT_TRUE(Acore::CollectSpawnEntryCandidates(0, nullptr, nullptr).empty());
}

TEST(SpawnEntryCandidatesTest, OwnListReplacesBaseWithoutAppendingIt)
{
    SpawnEntryList own{{200, 1.0f}, {300, 1.0f}};
    EXPECT_EQ(Acore::CollectSpawnEntryCandidates(100, &own, nullptr), (std::vector<uint32>{200, 300}));
}

TEST(SpawnEntryCandidatesTest, GroupListReplacesOwnAndBase)
{
    SpawnEntryList own{{200, 1.0f}, {300, 1.0f}};
    SpawnGroupRollData group{{{400, 0, 0, 0.0f}, {500, 1, 2, 100.0f}}, true};
    EXPECT_EQ(Acore::CollectSpawnEntryCandidates(100, &own, &group), (std::vector<uint32>{400, 500}));
}

TEST(SpawnEntryCandidatesTest, ChancedMembersWithoutGroupEntriesStillUseOwnList)
{
    SpawnEntryList own{{200, 0.0f}, {300, 0.0f}};
    SpawnGroupRollData group{{}, true};
    EXPECT_EQ(Acore::CollectSpawnEntryCandidates(100, &own, &group), (std::vector<uint32>{200, 300}));
}

TEST(SpawnEntryCandidatesTest, WeightsAndLimitsDoNotHideDeclaredPossibilities)
{
    SpawnGroupRollData group{{{400, 0, 0, 0.0f}, {500, 0, 1, 0.0f}}, false};
    EXPECT_EQ(Acore::CollectSpawnEntryCandidates(100, nullptr, &group), (std::vector<uint32>{400, 500}));
}

TEST(SpawnEntryCandidatesTest, CanonicalUniqueOwnedResultSupportsMoreThanThreeEntries)
{
    SpawnEntryList own{{900, 0.0f}, {200, 1.0f}, {600, 1.0f}, {300, 1.0f}, {400, 1.0f}, {200, 1.0f}, {0, 1.0f}};
    auto result = Acore::CollectSpawnEntryCandidates(100, &own, nullptr);
    own.clear();
    EXPECT_EQ(result, (std::vector<uint32>{200, 300, 400, 600, 900}));
}

TEST(SpawnEntryCandidatesTest, RemovingListsRevealsTheNextPriorityWithoutAccumulation)
{
    SpawnEntryList own{{200, 1.0f}, {300, 1.0f}};
    SpawnGroupRollData group{{{400, 0, 0, 0.0f}, {500, 0, 0, 0.0f}}, false};
    EXPECT_EQ(Acore::CollectSpawnEntryCandidates(100, &own, &group), (std::vector<uint32>{400, 500}));
    group.entries.clear();
    EXPECT_EQ(Acore::CollectSpawnEntryCandidates(100, &own, &group), (std::vector<uint32>{200, 300}));
    own.clear();
    EXPECT_EQ(Acore::CollectSpawnEntryCandidates(100, &own, &group), (std::vector<uint32>{100}));
}
