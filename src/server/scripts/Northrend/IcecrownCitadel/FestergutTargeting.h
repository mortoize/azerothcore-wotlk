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

#ifndef AZEROTHCORE_FESTERGUT_TARGETING_H
#define AZEROTHCORE_FESTERGUT_TARGETING_H

#include "UnitAI.h"

inline std::list<Unit*> SelectFestergutVileGasTargets(UnitAI& ai, bool is25PlayerRaid)
{
    std::list<Unit*> targets;
    uint32 const rangedThreshold = is25PlayerRaid ? 8 : 3;
    ai.SelectTargetList(targets, rangedThreshold, SelectTargetMethod::Random, 0, -5.0f, true);
    float const distance = targets.size() >= rangedThreshold ? -5.0f : 0.0f;

    // SelectTargetList samples without replacement and returns fewer targets when the pool is depleted.
    ai.SelectTargetList(targets, is25PlayerRaid ? 3 : 1, SelectTargetMethod::Random, 0, distance, true);
    return targets;
}

#endif
