/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef ACORE_PUBLIC_ENCOUNTER_HAZARDS_H
#define ACORE_PUBLIC_ENCOUNTER_HAZARDS_H

#include "Define.h"
#include <vector>

namespace PublicEncounter
{
enum class Shape { Circle, Cone };

// Only publish mechanics already telegraphed to players. All times use uint64(GetTimeMS().count()).
// Values are snapshots: consumers never receive encounter seeds or future spell choices.
struct Hazard
{
    uint64 Id = 0;
    uint64 CasterGuid = 0;
    uint64 RunId = 0;
    uint32 MapId = 0;
    uint32 InstanceId = 0;
    uint32 EncounterId = 0;
    uint32 SpellId = 0;
    float X = 0;
    float Y = 0;
    float Z = 0;
    float Orientation = 0;
    float Radius = 0;
    float HalfAngle = 0;
    float HeightTolerance = 5;
    uint64 ActivatesAtMs = 0;
    uint64 ExpiresAtMs = 0;
    Shape Geometry = Shape::Circle;
};

// Thread-safe and bounded. Invalid/expired hazards are ignored. Publishers remove their
// hazards on reset/death/despawn; expiry also removes abandoned state automatically.
// Scope overrides to one owned instance. Clearing the mode also removes its hazards.
AC_GAME_API void SetCustomEncounterMode(uint32 mapId, uint32 instanceId, bool active);
AC_GAME_API bool IsCustomEncounterMode(uint32 mapId, uint32 instanceId);
AC_GAME_API void Publish(Hazard const& hazard);
AC_GAME_API void Remove(uint32 mapId, uint32 instanceId, uint64 id);
AC_GAME_API void RemoveCaster(uint32 mapId, uint32 instanceId, uint64 casterGuid);
AC_GAME_API std::vector<Hazard> Active(uint32 mapId, uint32 instanceId, uint64 nowMs);
AC_GAME_API bool Contains(Hazard const& hazard, float x, float y, float z, float margin = 0);
}

#endif
