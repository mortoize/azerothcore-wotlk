/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef ACORE_LOOT_DEFINES_H
#define ACORE_LOOT_DEFINES_H

enum LootType
{
    LOOT_NONE                           = 0,

    LOOT_CORPSE                         = 1,
    LOOT_PICKPOCKETING                  = 2,
    LOOT_FISHING                        = 3,
    LOOT_DISENCHANTING                  = 4,
    // ignored always by client
    LOOT_SKINNING                       = 6,
    LOOT_PROSPECTING                    = 7,
    LOOT_MILLING                        = 8,

    LOOT_FISHINGHOLE                    = 20,   // unsupported by client, sending LOOT_FISHING instead
    LOOT_INSIGNIA                       = 21,   // unsupported by client, sending LOOT_CORPSE instead
    LOOT_FISHING_JUNK                   = 22    // unsupported by client, sending LOOT_FISHING instead
};

#endif
