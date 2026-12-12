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

#include "LootMgr.h"

#include <gtest/gtest.h>
#include <tuple>
#include <vector>

TEST(LootTemplateInspectionTest, VisitsDirectGroupedAndReferenceDefinitionsWithoutRolling)
{
    LootTemplate loot;
    loot.AddEntry(new LootStoreItem(101, 0, 100, false, 1, 0, 1, 1));
    loot.AddEntry(new LootStoreItem(102, 0, 25, false, 2, 1, 1, 2));
    loot.AddEntry(new LootStoreItem(103, 0, 0, false, 1, 1, 1, 1));
    loot.AddEntry(new LootStoreItem(0, -34377, 100, false, 1, 3, 1, 1));
    std::vector<std::tuple<uint32, int32, uint16, uint8>> definitions;
    static_cast<LootTemplate const&>(loot).ForEachEntry([&](LootStoreItem const& entry)
    {
        definitions.emplace_back(entry.itemid, entry.reference, entry.lootmode, uint8(entry.groupid));
    });
    decltype(definitions) const expected = {{101, 0, 1, 0}, {102, 0, 2, 1},
        {103, 0, 1, 1}, {0, -34377, 1, 3}};
    EXPECT_EQ(definitions, expected);
}

TEST(LootTemplateInspectionTest, EmptyTemplateAndEmptyVisitorAreSafeAndRepeatable)
{
    LootTemplate loot;
    uint32 visits = 0;
    loot.ForEachEntry([&](LootStoreItem const&) { ++visits; });
    EXPECT_EQ(visits, 0u);
    loot.AddEntry(new LootStoreItem(101, 0, 100, false, 1, 0, 1, 1));
    loot.ForEachEntry({});
    loot.ForEachEntry([&](LootStoreItem const& entry)
    {
        EXPECT_EQ(entry.itemid, 101u);
        ++visits;
    });
    EXPECT_EQ(visits, 1u);
    loot.ForEachEntry([&](LootStoreItem const&) { ++visits; });
    EXPECT_EQ(visits, 2u);
}
