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

#include "ScriptMgr.h"
#include "Spell.h"
#include "SpellInfoTestHelper.h"
#include "SpellScript.h"
#include "SpellScriptLoader.h"
#include "TestCreature.h"
#include "TestMap.h"
#include "WorldMock.h"

void AddSC_boss_omor_the_unscarred();

namespace
{
class OmorOrbitalTargetingTest : public testing::Test
{
protected:
    void SetUp() override
    {
        PreviousWorld = std::move(sWorld);
        auto* world = new testing::NiceMock<WorldMock>();
        sWorld.reset(world);
        static std::string empty;
        ON_CALL(*world, GetDataPath()).WillByDefault(testing::ReturnRef(empty));
        ON_CALL(*world, GetRealmName()).WillByDefault(testing::ReturnRef(empty));
        TestMap::EnsureDBC();
        Map = std::make_unique<TestMap>();
    }

    void TearDown() override
    {
        for (auto& actor : Actors)
            actor->CleanupCombatState();
        Actors.clear();
        Map.reset();
        sWorld = std::move(PreviousWorld);
    }

    TestCreature* AddCreature(uint32 guid, uint32 entry)
    {
        auto creature = std::make_unique<TestCreature>();
        creature->SetupForCombatTest(Map.get(), guid, entry);
        Actors.push_back(std::move(creature));
        return Actors.back().get();
    }

    std::list<WorldObject*> Filter(std::initializer_list<Position> positions)
    {
        SpellScriptLoader const* loader = nullptr;
        auto findLoader = [&loader]
        {
            for (auto const& entry : ScriptRegistry<SpellScriptLoader>::ALScripts)
                if (entry.first->GetName() == "spell_omor_the_unscarred_orbital_strike_target")
                    loader = entry.first;
        };
        findLoader();
        if (!loader)
        {
            AddSC_boss_omor_the_unscarred();
            findLoader();
        }
        EXPECT_NE(loader, nullptr);
        if (!loader)
            return {};

        auto* caster = AddCreature(700, 17308);
        caster->Relocate(0.0f, 0.0f, 0.0f);
        std::list<WorldObject*> targets;
        uint32 guid = 701;
        for (Position const& position : positions)
        {
            auto* target = AddCreature(guid++, 1);
            target->Relocate(position);
            targets.push_back(target);
        }

        auto info = SpellInfoBuilder().WithId(35642).WithEffect(EFFECT_0, SPELL_EFFECT_DUMMY)
            .WithEffectImplicitTargets(EFFECT_0, TARGET_UNIT_SRC_AREA_ENEMY).BuildUnique();
        Spell spell(caster, info.get(), TRIGGERED_NONE);
        std::unique_ptr<SpellScript> script(loader->GetSpellScript());
        EXPECT_NE(script, nullptr);
        if (!script)
            return {};
        script->_Init(&loader->GetName(), 35642);
        script->_Register();
        EXPECT_TRUE(script->_Load(&spell));
        script->_PrepareScriptCall(SPELL_SCRIPT_HOOK_OBJECT_AREA_TARGET_SELECT);
        for (auto& hook : script->OnObjectAreaTargetSelect)
            hook.Call(script.get(), targets);
        script->_FinishScriptCall();
        return targets;
    }

    std::unique_ptr<IWorld> PreviousWorld;
    std::unique_ptr<TestMap> Map;
    std::vector<std::unique_ptr<TestCreature>> Actors;
};

TEST_F(OmorOrbitalTargetingTest, EmptyAndSingleTargetDoNotStartMultiTargetSelection)
{
    EXPECT_TRUE(Filter({}).empty());
    EXPECT_EQ(Filter({Position(30.0f, 0.0f, 0.0f)}).size(), 1u);
}

TEST_F(OmorOrbitalTargetingTest, OutsidePlayersAreRemovedBeforeRandomSelection)
{
    std::list<WorldObject*> const targets = Filter({Position(10.0f, 0.0f, 0.0f), Position(30.0f, 0.0f, 0.0f)});
    ASSERT_EQ(targets.size(), 1u);
    EXPECT_FLOAT_EQ(targets.front()->GetPositionX(), 10.0f);
}

TEST_F(OmorOrbitalTargetingTest, NoInRangeCandidateLeavesNoTarget)
{
    EXPECT_TRUE(Filter({Position(30.0f, 0.0f, 0.0f), Position(40.0f, 0.0f, 0.0f)}).empty());
}

TEST_F(OmorOrbitalTargetingTest, TwentyYardBoundaryIsInclusive)
{
    std::list<WorldObject*> const targets = Filter({Position(20.0f, 0.0f, 0.0f), Position(20.1f, 0.0f, 0.0f)});
    ASSERT_EQ(targets.size(), 1u);
    EXPECT_FLOAT_EQ(targets.front()->GetPositionX(), 20.0f);
}

TEST_F(OmorOrbitalTargetingTest, MultipleCandidatesProduceOneTargetAndUseHorizontalDistance)
{
    EXPECT_EQ(Filter({Position(0.0f, 0.0f, 50.0f), Position(30.0f, 0.0f, 0.0f)}).size(), 1u);
    EXPECT_EQ(Filter({Position(10.0f, 0.0f, 0.0f), Position(15.0f, 0.0f, 0.0f)}).size(), 1u);
}
}
