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

#include "Containers.h"
#include "CreatureScript.h"
#include "ObjectAccessor.h"
#include "ScriptedCreature.h"
#include "SpellAuraEffects.h"
#include "SpellInfo.h"
#include "SpellScript.h"
#include "SpellScriptLoader.h"
#include "hellfire_ramparts.h"
#include <vector>

enum Says
{
    SAY_AGGRO                   = 0,
    SAY_SUMMON                  = 1,
    SAY_CURSE                   = 2,
    SAY_KILL                    = 3,
    SAY_DIE                     = 4,
    SAY_WIPE                    = 5,
    SAY_KNOCK                   = 6
};

enum Spells
{
    SPELL_SHADOW_BOLT           = 30686,
    SPELL_SUMMON_FIENDISH_HOUND = 30707,
    SPELL_TREACHEROUS_AURA      = 30695,
    SPELL_DEMONIC_SHIELD        = 31901,
    SPELL_ORBITAL_STRIKE_TARGET = 35642,
    SPELL_ORBITAL_STRIKE_WHIP   = 32185,
    SPELL_ORBITAL_STRIKE_KNOCK  = 30637
};

struct boss_omor_the_unscarred : public BossAI
{
    boss_omor_the_unscarred(Creature* creature) : BossAI(creature, DATA_OMOR_THE_UNSCARRED)
    {
        me->SetCombatMovement(false);
    }

    void Reset() override
    {
        Talk(SAY_WIPE);
        _Reset();
        _targetGUID.Clear();
        ScheduleHealthCheckEvent(21, [&]{
            DoCastSelf(SPELL_DEMONIC_SHIELD);
            scheduler.Schedule(15s, [this](TaskContext context)
            {
                DoCastSelf(SPELL_DEMONIC_SHIELD);
                context.Repeat(15s);
            });
        });
    }

    void JustEngagedWith(Unit* who) override
    {
        Talk(SAY_AGGRO);
        _JustEngagedWith(who);
        scheduler.Schedule(6s, [this](TaskContext context)
        {
            if (roll_chance_i(33))
            {
                Talk(SAY_CURSE);
            }
            DoCastRandomTarget(SPELL_TREACHEROUS_AURA);
            context.Repeat(12s, 18s);
        }).Schedule(10s, [this](TaskContext /*context*/)
        {
            DoCastSelf(SPELL_SUMMON_FIENDISH_HOUND);
        }).Schedule(25s, [this](TaskContext context)
        {
            DoCastSelf(SPELL_SUMMON_FIENDISH_HOUND);
            context.Repeat(15s);
        }).Schedule(25s, [this](TaskContext context)
        {
            DoCastSelf(SPELL_ORBITAL_STRIKE_TARGET);
            context.Repeat(23s, 30s);
        });
    }

    void KilledUnit(Unit*) override
    {
        if (!_hasSpoken)
        {
            _hasSpoken = true;
            Talk(SAY_KILL);
        }
        scheduler.Schedule(6s, [this](TaskContext /*context*/)
        {
            _hasSpoken = false;
        });
    }

    void JustSummoned(Creature* summon) override
    {
        Talk(SAY_SUMMON);
        summons.Summon(summon);
        summon->SetInCombatWithZone();
    }

    void JustDied(Unit* /*killer*/) override
    {
        Talk(SAY_DIE);
        _JustDied();
    }

    void UpdateAI(uint32 diff) override
    {
        if (!UpdateVictim())
            return;

        scheduler.Update(diff);
        if (me->HasUnitState(UNIT_STATE_CASTING))
            return;

        if (!me->GetVictim() || !me->isAttackReady())
            return;

        if (me->IsWithinMeleeRange(me->GetVictim()))
        {
            me->GetMotionMaster()->MoveChase(me->GetVictim());
            DoMeleeAttackIfReady();
        }
        else
        {
            me->GetMotionMaster()->Clear();
            DoCastVictim(SPELL_SHADOW_BOLT);
            me->resetAttackTimer();
        }
    }

private:
    ObjectGuid _targetGUID;
    bool _hasSpoken;
};

// 35642 - Orbital Strike Target
class spell_omor_the_unscarred_orbital_strike_target : public SpellScript
{
    PrepareSpellScript(spell_omor_the_unscarred_orbital_strike_target);

    bool Validate(SpellInfo const* /*spellInfo*/) override
    {
        return ValidateSpellInfo({ SPELL_ORBITAL_STRIKE_WHIP, SPELL_ORBITAL_STRIKE_KNOCK });
    }

    void FilterTargets(std::list<WorldObject*>& targets)
    {
        if (targets.size() <= 1)
            return;

        Unit* caster = GetCaster();
        targets.remove_if([caster](WorldObject const* target)
        {
            return caster->GetExactDist2d(target) > 20.0f;
        });
        Acore::Containers::RandomResize(targets, 1);
        _canContinue = true;
    }

    void HandleDummy(SpellEffIndex /*effIndex*/)
    {
        if (!_canContinue)
            return;

        Unit* caster = GetCaster();
        Unit* target = GetHitUnit();
        ObjectGuid const targetGuid = target->GetGUID();
        caster->CastSpell(caster, SPELL_ORBITAL_STRIKE_WHIP, true);
        caster->CastSpell(target, SPELL_ORBITAL_STRIKE_KNOCK, true);

        // The knock can kill its target; resolve it again before touching threat or sending the text.
        if (Unit* victim = ObjectAccessor::GetUnit(*caster, targetGuid))
        {
            if (Creature* creature = caster->ToCreature())
                creature->AI()->Talk(SAY_KNOCK, victim);
            if (caster->CanHaveThreatList())
                caster->GetThreatMgr().ModifyThreatByPercent(victim, -100);
        }
    }

    void Register() override
    {
        OnObjectAreaTargetSelect += SpellObjectAreaTargetSelectFn(
            spell_omor_the_unscarred_orbital_strike_target::FilterTargets, EFFECT_0, TARGET_UNIT_SRC_AREA_ENEMY);
        OnEffectHitTarget += SpellEffectFn(
            spell_omor_the_unscarred_orbital_strike_target::HandleDummy, EFFECT_0, SPELL_EFFECT_DUMMY);
    }

private:
    bool _canContinue = false;
};

// 32185 - Orbital Strike: the native periodic effect pulls falling players back with Shadow Whip.
class spell_omor_the_unscarred_orbital_strike_whip : public AuraScript
{
    PrepareAuraScript(spell_omor_the_unscarred_orbital_strike_whip);

    bool Validate(SpellInfo const* spellInfo) override
    {
        return ValidateSpellInfo({ spellInfo->Effects[EFFECT_0].TriggerSpell });
    }

    void OnPeriodic(AuraEffect const* aurEff)
    {
        PreventDefaultAction();
        if (Creature* creature = GetTarget()->ToCreature())
        {
            // Pull damage can remove a threat reference; do not cast while iterating the threat container.
            std::vector<ObjectGuid> fallingPlayers;
            for (ThreatReference const* ref : creature->GetThreatMgr().GetUnsortedThreatList())
            {
                if (ref->IsOffline())
                    continue;

                Unit* victim = ref->GetVictim();
                if (victim->IsPlayer() && victim->IsFalling())
                    fallingPlayers.push_back(victim->GetGUID());
            }

            for (ObjectGuid const& guid : fallingPlayers)
            {
                if (Unit* victim = ObjectAccessor::GetUnit(*creature, guid))
                    if (victim->IsAlive() && victim->IsFalling())
                        creature->CastSpell(victim, aurEff->GetSpellInfo()->Effects[EFFECT_0].TriggerSpell, aurEff);
            }
        }
    }

    void Register() override
    {
        OnEffectPeriodic += AuraEffectPeriodicFn(
            spell_omor_the_unscarred_orbital_strike_whip::OnPeriodic, EFFECT_0, SPELL_AURA_PERIODIC_TRIGGER_SPELL);
    }
};

void AddSC_boss_omor_the_unscarred()
{
    RegisterHellfireRampartsCreatureAI(boss_omor_the_unscarred);
    RegisterSpellScript(spell_omor_the_unscarred_orbital_strike_target);
    RegisterSpellScript(spell_omor_the_unscarred_orbital_strike_whip);
}
