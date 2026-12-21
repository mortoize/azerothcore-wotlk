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

#include "IntegrationTestFixture.h"
#include "Northrend/IcecrownCitadel/FestergutTargeting.h"
#include "ObjectAccessor.h"
#include "ScriptedCreature.h"
#include <set>

namespace
{
class FestergutTargetingTest : public IntegrationTestFixture, public WithParamInterface<Difficulty>
{
protected:
    void SetUp() override
    {
        IntegrationTestFixture::SetUp();
        Boss = CreateTestCreature(901, 36626, TEST_FACTION_HOSTILE_TO_ALL);
        Boss->SetIsCombatDisallowed(false);
        Boss->Relocate(0.0f, 0.0f, 0.0f);
        Ai = new ScriptedAI(Boss);
        Boss->SetAI(Ai);
        Boss->IsAIEnabled = true;
    }

    void TearDown() override
    {
        Boss->CombatStop(true);
        Boss->CleanupCombatState();
        Boss->IsAIEnabled = false;
        Boss->SetAI(nullptr);
        delete Ai;
        for (TestPlayer* player : Players)
            ObjectAccessor::RemoveObject<Player>(player);
        IntegrationTestFixture::TearDown();
    }

    TestPlayer* AddPlayer(float distance)
    {
        auto* player = CreateTestPlayer(1000 + Players.size(), "VileGas");
        player->SetName("VileGas" + std::to_string(Players.size()));
        player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        player->SetLevel(80);
        player->SetMaxHealth(10000);
        player->SetHealth(10000);
        player->SetPhaseMask(1, false);
        player->Relocate(distance, 0.0f, 0.0f);
        ObjectAccessor::AddObject<Player>(player);
        Players.push_back(player);
        Boss->GetThreatMgr().AddThreat(player, 100.0f);
        return player;
    }

    bool Is25Player() const
    {
        return GetParam() == RAID_DIFFICULTY_25MAN_NORMAL || GetParam() == RAID_DIFFICULTY_25MAN_HEROIC;
    }

    std::list<Unit*> Select()
    {
        return SelectFestergutVileGasTargets(*Ai, Is25Player());
    }

    TestCreature* Boss = nullptr;
    ScriptedAI* Ai = nullptr;
    std::vector<TestPlayer*> Players;
};

TEST_P(FestergutTargetingTest, RangedThresholdKeepsMeleeOutAndSamplesDistinctPlayers)
{
    uint32 const threshold = Is25Player() ? 8 : 3;
    AddPlayer(1.0f);
    for (uint32 i = 0; i < threshold; ++i)
        AddPlayer(20.0f);

    for (uint32 i = 0; i < 20; ++i)
    {
        std::list<Unit*> const targets = Select();
        EXPECT_EQ(targets.size(), Is25Player() ? 3u : 1u);
        EXPECT_EQ(std::set<Unit*>(targets.begin(), targets.end()).size(), targets.size());
        for (Unit* target : targets)
            EXPECT_NE(target, Players.front());
    }
}

TEST_P(FestergutTargetingTest, UnderThresholdIncludesMeleeAndNeverDuplicatesTargets)
{
    TestPlayer* melee = AddPlayer(1.0f);
    uint32 const count = Is25Player() ? 3 : 1;
    for (uint32 i = 1; i < count; ++i)
        AddPlayer(20.0f);

    std::list<Unit*> const targets = Select();
    EXPECT_EQ(targets.size(), count);
    EXPECT_EQ(std::set<Unit*>(targets.begin(), targets.end()).size(), count);
    EXPECT_NE(std::find(targets.begin(), targets.end(), melee), targets.end());
}

TEST_P(FestergutTargetingTest, DepletedPoolReturnsOnlySurvivingEligiblePlayers)
{
    EXPECT_TRUE(Select().empty());
    TestPlayer* survivor = AddPlayer(20.0f);
    EXPECT_EQ(Select(), std::list<Unit*>({survivor}));
    auto* pet = CreateTestCreature(902, 1, TEST_FACTION_HOSTILE_TO_MONSTERS);
    Boss->GetThreatMgr().AddThreat(pet, 200.0f);
    EXPECT_EQ(Select(), std::list<Unit*>({survivor}));
    survivor->SetHealth(0);
    Boss->GetThreatMgr().ClearAllThreat();
    EXPECT_TRUE(Select().empty());
}

INSTANTIATE_TEST_SUITE_P(RaidModes, FestergutTargetingTest, Values(
    RAID_DIFFICULTY_10MAN_NORMAL, RAID_DIFFICULTY_25MAN_NORMAL,
    RAID_DIFFICULTY_10MAN_HEROIC, RAID_DIFFICULTY_25MAN_HEROIC));
}
