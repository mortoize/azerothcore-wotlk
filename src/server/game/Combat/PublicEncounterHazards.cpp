/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "PublicEncounterHazards.h"
#include "Timer.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

namespace PublicEncounter
{
namespace
{
using Bucket = std::unordered_map<uint64, Hazard>;
struct Registry
{
    std::mutex Mutex;
    std::unordered_map<uint64, Bucket> Hazards;
    std::unordered_set<uint64> CustomInstances;
    std::atomic<bool> HasCustomInstances = false;
    std::atomic<bool> HasHazards = false;
    uint64 LastSweep = 0;
};

Registry& State()
{
    // Maps can be destroyed during singleton teardown; keep this bounded registry alive.
    static auto* registry = new Registry;
    return *registry;
}
constexpr std::size_t MaxInstances = 256;
constexpr std::size_t MaxHazardsPerInstance = 128;
constexpr float Pi = 3.14159265358979323846f;

uint64 Key(uint32 mapId, uint32 instanceId)
{
    return uint64(mapId) << 32 | instanceId;
}

bool Valid(Hazard const& hazard, uint64 now)
{
    return hazard.Id && hazard.CasterGuid && std::isfinite(hazard.X) && std::isfinite(hazard.Y) &&
        std::isfinite(hazard.Z) && std::isfinite(hazard.Orientation) && std::isfinite(hazard.Radius) &&
        std::isfinite(hazard.HalfAngle) && std::isfinite(hazard.HeightTolerance) &&
        hazard.Radius > 0 && hazard.Radius <= 1000 && hazard.HeightTolerance >= 0 &&
        hazard.HeightTolerance <= 100 && hazard.ActivatesAtMs < hazard.ExpiresAtMs &&
        hazard.ExpiresAtMs > now && hazard.ExpiresAtMs - now <= 10 * 60 * 1000 &&
        (hazard.Geometry == Shape::Circle ||
            (hazard.Geometry == Shape::Cone && hazard.HalfAngle > 0 && hazard.HalfAngle <= Pi));
}

void Sweep(uint64 now)
{
    auto& state = State();
    if (now - state.LastSweep < 1000)
        return;
    state.LastSweep = now;
    for (auto itr = state.Hazards.begin(); itr != state.Hazards.end();)
    {
        std::erase_if(itr->second, [now](auto const& entry) { return entry.second.ExpiresAtMs <= now; });
        if (itr->second.empty())
            itr = state.Hazards.erase(itr);
        else
            ++itr;
    }
    state.HasHazards.store(!state.Hazards.empty(), std::memory_order_relaxed);
}
}

void SetCustomEncounterMode(uint32 mapId, uint32 instanceId, bool active)
{
    auto& state = State();
    std::lock_guard lock(state.Mutex);
    uint64 const key = Key(mapId, instanceId);
    if (!active)
    {
        state.CustomInstances.erase(key);
        state.Hazards.erase(key);
    }
    else if (instanceId && state.CustomInstances.size() < MaxInstances)
        state.CustomInstances.insert(key);
    state.HasCustomInstances.store(!state.CustomInstances.empty(), std::memory_order_relaxed);
    state.HasHazards.store(!state.Hazards.empty(), std::memory_order_relaxed);
}

bool IsCustomEncounterMode(uint32 mapId, uint32 instanceId)
{
    auto& state = State();
    if (!state.HasCustomInstances.load(std::memory_order_relaxed))
        return false;
    std::lock_guard lock(state.Mutex);
    return state.CustomInstances.contains(Key(mapId, instanceId));
}

void Publish(Hazard const& hazard)
{
    auto& state = State();
    uint64 const now = uint64(GetTimeMS().count());
    if (!Valid(hazard, now))
        return;
    std::lock_guard lock(state.Mutex);
    Sweep(now);
    uint64 const key = Key(hazard.MapId, hazard.InstanceId);
    auto itr = state.Hazards.find(key);
    if (itr == state.Hazards.end())
    {
        if (state.Hazards.size() >= MaxInstances)
            return;
        itr = state.Hazards.emplace(key, Bucket{}).first;
    }
    if (itr->second.size() < MaxHazardsPerInstance || itr->second.contains(hazard.Id))
        itr->second[hazard.Id] = hazard;
    state.HasHazards.store(!state.Hazards.empty(), std::memory_order_relaxed);
}

void Remove(uint32 mapId, uint32 instanceId, uint64 id)
{
    auto& state = State();
    std::lock_guard lock(state.Mutex);
    auto itr = state.Hazards.find(Key(mapId, instanceId));
    if (itr == state.Hazards.end())
        return;
    itr->second.erase(id);
    if (itr->second.empty())
        state.Hazards.erase(itr);
    state.HasHazards.store(!state.Hazards.empty(), std::memory_order_relaxed);
}

void RemoveCaster(uint32 mapId, uint32 instanceId, uint64 casterGuid)
{
    auto& state = State();
    std::lock_guard lock(state.Mutex);
    auto itr = state.Hazards.find(Key(mapId, instanceId));
    if (itr == state.Hazards.end())
        return;
    std::erase_if(itr->second, [casterGuid](auto const& entry) { return entry.second.CasterGuid == casterGuid; });
    if (itr->second.empty())
        state.Hazards.erase(itr);
    state.HasHazards.store(!state.Hazards.empty(), std::memory_order_relaxed);
}

std::vector<Hazard> Active(uint32 mapId, uint32 instanceId, uint64 nowMs)
{
    auto& state = State();
    std::vector<Hazard> result;
    if (!state.HasHazards.load(std::memory_order_relaxed))
        return result;
    std::lock_guard lock(state.Mutex);
    Sweep(nowMs);
    auto itr = state.Hazards.find(Key(mapId, instanceId));
    if (itr != state.Hazards.end())
        for (auto const& [id, hazard] : itr->second)
            if (hazard.ExpiresAtMs > nowMs)
                result.push_back(hazard);
    return result;
}

bool Contains(Hazard const& hazard, float x, float y, float z, float margin)
{
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || !std::isfinite(margin) || margin < 0 ||
        !std::isfinite(hazard.X) || !std::isfinite(hazard.Y) || !std::isfinite(hazard.Z) ||
        !std::isfinite(hazard.Radius) || hazard.Radius <= 0 || !std::isfinite(hazard.HeightTolerance) ||
        hazard.HeightTolerance < 0 || !std::isfinite(hazard.Orientation) || !std::isfinite(hazard.HalfAngle) ||
        (hazard.Geometry != Shape::Circle && hazard.Geometry != Shape::Cone) ||
        (hazard.Geometry == Shape::Cone && (hazard.HalfAngle <= 0 || hazard.HalfAngle > Pi)) ||
        std::fabs(z - hazard.Z) > hazard.HeightTolerance)
        return false;
    float const dx = x - hazard.X;
    float const dy = y - hazard.Y;
    float const distance = std::hypot(dx, dy);
    if (distance > hazard.Radius + margin)
        return false;
    if (hazard.Geometry == Shape::Circle || distance <= margin)
        return true;
    float const angle = std::remainder(std::atan2(dy, dx) - hazard.Orientation, 2 * Pi);
    float const padding = std::asin(std::min(1.0f, margin / distance));
    return std::fabs(angle) <= hazard.HalfAngle + padding;
}
}
