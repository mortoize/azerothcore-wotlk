/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef ACORE_KILL_REWARD_POLICY_H
#define ACORE_KILL_REWARD_POLICY_H

// Per-death policy. Defaults preserve native rewards; scripts may suppress independent
// reward channels without changing shared creature templates or disabling pet/group XP.
struct KillRewardPolicy
{
    bool Experience = true;
    bool Honor = true;
    bool Reputation = true;
    bool Credit = true;
    bool Loot = true;
    bool Bind = true;
};

#endif
