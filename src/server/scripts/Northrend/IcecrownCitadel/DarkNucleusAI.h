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

#ifndef AZEROTHCORE_DARK_NUCLEUS_AI_H
#define AZEROTHCORE_DARK_NUCLEUS_AI_H

#include "ScriptedCreature.h"

struct DarkNucleusAI final : public ScriptedAI
{
    explicit DarkNucleusAI(Creature* creature);

    void Reset() override;
    void IsSummonedBy(WorldObject* summoner) override;
    void AttackStart(Unit* who) override;
    void DamageTaken(Unit* attacker, uint32& damage, DamageEffectType type, SpellSchoolMask school) override;
    void JustDied(Unit* killer) override;
    void UpdateAI(uint32 diff) override;

private:
    bool IsEncounterActive() const;
    void RefreshTarget();
    void EnsureChase(Unit* victim);

    ObjectGuid _summonerGuid;
};

#endif
