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

#include "AbstractFollower.h"
#include "IntegrationTestFixture.h"
#include "MotionMaster.h"
#include "MovementGenerator.h"
#include "Northrend/IcecrownCitadel/DarkNucleusAI.h"
#include "Northrend/IcecrownCitadel/icecrown_citadel.h"
#include "ObjectAccessor.h"
#include "SpellAuraEffects.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include <array>
#include <vector>

namespace
{
class DarkNucleusLifecycleTest : public IntegrationTestFixture
{
protected:
    static constexpr uint32 Resonance = 71822;
    static constexpr uint32 Decay = 72980;
    static constexpr uint32 Display = 99102;
    static std::array<bool, 2> Injected;

    static void TearDownTestSuite()
    {
        for (std::size_t i = 0; i < Injected.size(); ++i)
            if (Injected[i])
                sSpellMgr->SetSpellInfoForTest(i == 0 ? Resonance : Decay, nullptr);
    }

    void SetUp() override
    {
        IntegrationTestFixture::SetUp();
        GetTestMap()->SetIsRaid(true);
        EnsureSpellData();
        if (!sMovementGeneratorRegistry->GetRegistryItem(IDLE_MOTION_TYPE))
            (new IdleMovementFactory())->RegisterSelf();

        if (!sCreatureModelDataStore.LookupEntry(Display))
        {
            auto* model = new CreatureModelDataEntry{};
            model->Id = Display;
            model->Scale = 1.0f;
            model->CollisionWidth = 1.0f;
            model->CollisionHeight = 2.0f;
            sCreatureModelDataStore.SetEntry(Display, model);
        }

        if (!sCreatureDisplayInfoStore.LookupEntry(Display))
        {
            auto* display = new CreatureDisplayInfoEntry{};
            display->Displayid = Display;
            display->ModelId = Display;
            display->scale = 1.0f;
            sCreatureDisplayInfoStore.SetEntry(Display, display);
        }

        First = AddPlayer(701, 30.0f);
        Second = AddPlayer(702, 40.0f);
        Boss = AddCreature(710, NPC_PRINCE_KELESETH);
        Boss->SetAI(new ScriptedAI(Boss));
        Boss->IsAIEnabled = true;
        Boss->EngageWithTarget(First);
        ASSERT_TRUE(Boss->IsEngaged());

        Nucleus = AddCreature(711, NPC_DARK_NUCLEUS);
        Ai = new DarkNucleusAI(Nucleus);
        Nucleus->SetAI(Ai);
        Nucleus->IsAIEnabled = true;
        Ai->Reset();
    }

    void TearDown() override
    {
        for (TestCreature* creature : Actors)
            if (creature)
            {
                creature->CombatStop(true);
                creature->InterruptNonMeleeSpells(true);
                creature->RemoveAllAuras();
                creature->CleanupCombatState();
                CreatureAI* ai = creature->AI();
                creature->IsAIEnabled = false;
                creature->SetAI(nullptr);
                delete ai;
                GetTestMap()->GetObjectsStore().Remove<Creature>(creature->GetGUID());
            }

        for (TestPlayer* player : Players)
            if (player)
            {
                player->RemoveAllAuras();
                player->GetMapRef().unlink();
                ObjectAccessor::RemoveObject<Player>(player);
            }

        IntegrationTestFixture::TearDown();
    }

    TestPlayer* AddPlayer(uint32 guid, float x)
    {
        auto* player = CreateTestPlayer(guid, "Nucleus" + std::to_string(guid));
        player->SetName("Nucleus" + std::to_string(guid));
        player->SetFaction(TEST_FACTION_HOSTILE_TO_MONSTERS);
        player->SetNativeDisplayId(Display);
        player->SetLevel(80);
        player->SetMaxHealth(200000);
        player->SetHealth(200000);
        player->SetPhaseMask(1, false);
        player->Relocate(x, 0.0f, 0.0f);
        player->GetMapRef().link(GetTestMap(), player);
        ObjectAccessor::AddObject<Player>(player);
        Players.push_back(player);
        return player;
    }

    TestCreature* AddCreature(uint32 guid, uint32 entry)
    {
        auto* creature = CreateTestCreature(guid, entry, TEST_FACTION_HOSTILE_TO_ALL);
        creature->SetEntry(entry);
        creature->SetNativeDisplayId(Display);
        creature->SetIsCombatDisallowed(false);
        creature->SetMaxHealth(200000);
        creature->SetHealth(200000);
        creature->Relocate(0.0f, 0.0f, 0.0f);
        creature->GetMotionMaster()->Initialize();
        GetTestMap()->GetObjectsStore().Insert<Creature>(creature->GetGUID(), creature);
        Actors.push_back(creature);
        return creature;
    }

    void Spawn()
    {
        Ai->IsSummonedBy(Boss);
        Nucleus->Unit::Update(1);
        Ai->UpdateAI(1);
    }

    void Tag(Unit* attacker, DamageEffectType type = SPELL_DIRECT_DAMAGE)
    {
        uint32 damage = 1;
        Ai->DamageTaken(attacker, damage, type, SPELL_SCHOOL_MASK_SHADOW);
        Nucleus->Unit::Update(1);
        Ai->UpdateAI(1);
    }

    void ExpectChase(Unit* victim)
    {
        ASSERT_EQ(Nucleus->GetVictim(), victim);
        ASSERT_EQ(Nucleus->GetMotionMaster()->GetMotionSlotType(MOTION_SLOT_ACTIVE), CHASE_MOTION_TYPE);
        auto* movement = dynamic_cast<AbstractFollower*>(Nucleus->GetMotionMaster()->GetMotionSlot(MOTION_SLOT_ACTIVE));
        ASSERT_NE(movement, nullptr);
        EXPECT_EQ(movement->GetTarget(), victim);
    }

    void EnsureSpellData()
    {
        if (!sSpellDurationStore.LookupEntry(21))
        {
            auto* duration = new SpellDurationEntry{};
            duration->ID = 21;
            duration->Duration[0] = duration->Duration[2] = -1;
            sSpellDurationStore.SetEntry(21, duration);
        }

        if (!sSpellRangeStore.LookupEntry(11))
        {
            auto* range = new SpellRangeEntry{};
            range->ID = 11;
            range->RangeMax[0] = range->RangeMax[1] = 15.0f;
            sSpellRangeStore.SetEntry(11, range);
        }

        for (uint32 id : {Resonance, Decay})
        {
            if (sSpellMgr->GetSpellInfo(id))
                continue;

            // Spell.dbc 3.3.5a: a permanent periodic aura; Resonance is a channel
            // with a second mitigation effect.
            SpellEntry entry{};
            entry.Id = id;
            entry.EquippedItemClass = -1;
            entry.SchoolMask = SPELL_SCHOOL_MASK_SHADOW;
            entry.DurationIndex = 21;
            entry.RangeIndex = 11;
            entry.Effect[0] = SPELL_EFFECT_APPLY_AURA;
            entry.EffectApplyAuraName[0] = SPELL_AURA_PERIODIC_DAMAGE;
            entry.EffectAmplitude[0] = 3000;
            entry.EffectBasePoints[0] = id == Decay ? 3999 : 999;
            entry.EffectDieSides[0] = 1;
            entry.EffectImplicitTargetA[0] = id == Decay ? TARGET_UNIT_CASTER : TARGET_UNIT_TARGET_ENEMY;
            entry.SpellName.fill("");
            entry.Rank.fill("");
            if (id == Resonance)
            {
                entry.AttributesEx = 1028;
                entry.AttributesEx2 = 4;
                entry.AttributesEx3 = 33554688;
                entry.AttributesEx5 = 524296;
                entry.Effect[1] = SPELL_EFFECT_APPLY_AURA;
                entry.EffectApplyAuraName[1] = SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN;
                entry.EffectBasePoints[1] = -36;
                entry.EffectDieSides[1] = 1;
                entry.EffectImplicitTargetA[1] = TARGET_UNIT_TARGET_ENEMY;
                entry.EffectMiscValue[1] = SPELL_SCHOOL_MASK_SHADOW;
            }
            else
            {
                entry.Attributes = 256;
                entry.AttributesEx = 268435456;
                entry.AttributesEx3 = 67108864;
                entry.AttributesEx4 = 256;
                entry.AttributesEx6 = 536870912;
            }

            auto* info = new SpellInfo(&entry);
            info->_InitializeExplicitTargetMask();
            sSpellMgr->SetSpellInfoForTest(id, info);
            Injected[id == Resonance ? 0 : 1] = true;
        }
    }

    TestCreature* Boss = nullptr;
    TestCreature* Nucleus = nullptr;
    DarkNucleusAI* Ai = nullptr;
    TestPlayer* First = nullptr;
    TestPlayer* Second = nullptr;
    std::vector<TestCreature*> Actors;
    std::vector<TestPlayer*> Players;
};

std::array<bool, 2> DarkNucleusLifecycleTest::Injected{};

TEST_F(DarkNucleusLifecycleTest, SpawnEngagesAndChasesWithoutPlayerDamage)
{
    Spawn();
    ASSERT_TRUE(Nucleus->IsEngaged());
    ASSERT_NE(Nucleus->GetVictim(), nullptr);
    EXPECT_TRUE(Nucleus->GetVictim()->IsPlayer());
    ExpectChase(Nucleus->GetVictim());
    EXPECT_EQ(Nucleus->GetHealth(), Nucleus->GetMaxHealth());
}

TEST_F(DarkNucleusLifecycleTest, InactiveSummonerDoesNotStartANewFight)
{
    Boss->CombatStop(true);
    Boss->AI()->EngagementOver();
    Spawn();
    Ai->UpdateAI(1000);
    EXPECT_FALSE(Nucleus->IsEngaged());
    EXPECT_EQ(Nucleus->GetVictim(), nullptr);
}

TEST_F(DarkNucleusLifecycleTest, UnknownSummonerCannotActivateTheNucleus)
{
    Ai->IsSummonedBy(First);
    Ai->UpdateAI(1000);
    EXPECT_EQ(Nucleus->GetVictim(), nullptr);
}

TEST_F(DarkNucleusLifecycleTest, DirectSpellAndMeleeTagsSwitchTheNativeChaseTarget)
{
    Spawn();
    Tag(Second);
    ExpectChase(Second);
    Tag(First, DIRECT_DAMAGE);
    ExpectChase(First);
}

TEST_F(DarkNucleusLifecycleTest, SelfDamageAndPeriodicDamageDoNotStealTheNucleus)
{
    Spawn();
    Tag(First);
    Tag(Nucleus, DIRECT_DAMAGE);
    Tag(Second, DOT);
    Tag(nullptr);
    ExpectChase(First);
}

TEST_F(DarkNucleusLifecycleTest, SameVictimTagRestartsAnInterruptedChase)
{
    Spawn();
    Tag(First);
    Nucleus->GetMotionMaster()->Clear();
    Nucleus->GetMotionMaster()->MoveIdle();
    ASSERT_NE(Nucleus->GetMotionMaster()->GetCurrentMovementGeneratorType(), CHASE_MOTION_TYPE);
    Tag(First);
    ExpectChase(First);
}

TEST_F(DarkNucleusLifecycleTest, MissingVictimRecoversAndKeepsTheOriginalDecayAura)
{
    Spawn();
    Tag(Second);
    Aura* decay = Nucleus->GetAura(Decay);
    ASSERT_NE(decay, nullptr);
    Second->setDeathState(DeathState::Dead);
    Ai->UpdateAI(1000);
    ExpectChase(First);
    EXPECT_EQ(Nucleus->GetAura(Decay), decay);
}

TEST_F(DarkNucleusLifecycleTest, TargetOutsideTheChannelRangeResumesNativeMovement)
{
    Spawn();
    First->Relocate(5.0f, 0.0f, 0.0f);
    Tag(First);
    ASSERT_TRUE(First->HasAura(Resonance, Nucleus->GetGUID()));
    EXPECT_TRUE(Nucleus->HasUnitState(UNIT_STATE_CASTING));
    First->Relocate(35.0f, 0.0f, 0.0f);
    Ai->UpdateAI(1000);
    EXPECT_FALSE(Nucleus->IsMovementPreventedByCasting());
    EXPECT_FALSE(First->HasAura(Resonance, Nucleus->GetGUID()));
    ExpectChase(First);
}

TEST_F(DarkNucleusLifecycleTest, DecayContinuesWhenNoPlayerCanBeAcquired)
{
    First->GetMapRef().unlink();
    Second->GetMapRef().unlink();
    Spawn();
    ASSERT_EQ(Nucleus->GetVictim(), nullptr);
    uint32 health = Nucleus->GetHealth();
    Nucleus->Unit::Update(3000);
    EXPECT_LT(Nucleus->GetHealth(), health);
    EXPECT_EQ(Nucleus->GetVictim(), nullptr);
    EXPECT_TRUE(Nucleus->HasAura(Decay));
}
TEST_F(DarkNucleusLifecycleTest, InitialAcquisitionExcludesGmAndOtherPhasePlayers)
{
    First->SetPhaseMask(2, false);
    Second->SetGameMaster(true);
    TestPlayer* eligible = AddPlayer(703, 50.0f);
    Spawn();
    ExpectChase(eligible);
}

TEST_F(DarkNucleusLifecycleTest, InitialAcquisitionExcludesDeadPlayers)
{
    First->setDeathState(DeathState::Dead);
    Spawn();
    ExpectChase(Second);
}

TEST_F(DarkNucleusLifecycleTest, RetargetingOneNucleusPreservesTheOtherCastersChannel)
{
    First->Relocate(5.0f, 0.0f, 0.0f);
    Second->Relocate(7.0f, 0.0f, 0.0f);
    Spawn();
    Tag(First);
    ASSERT_TRUE(First->HasAura(Resonance, Nucleus->GetGUID()));

    TestCreature* other = AddCreature(712, NPC_DARK_NUCLEUS);
    auto* otherAi = new DarkNucleusAI(other);
    other->SetAI(otherAi);
    other->IsAIEnabled = true;
    otherAi->Reset();
    otherAi->IsSummonedBy(Boss);
    uint32 damage = 1;
    otherAi->DamageTaken(First, damage, SPELL_DIRECT_DAMAGE, SPELL_SCHOOL_MASK_SHADOW);
    other->Unit::Update(1);
    ASSERT_TRUE(First->HasAura(Resonance, other->GetGUID()));
    ASSERT_TRUE(First->HasAura(Resonance, Nucleus->GetGUID()));

    Tag(Second);
    EXPECT_FALSE(First->HasAura(Resonance, Nucleus->GetGUID()));
    EXPECT_TRUE(First->HasAura(Resonance, other->GetGUID()));
    EXPECT_TRUE(Second->HasAura(Resonance, Nucleus->GetGUID()));
}
}  // namespace
