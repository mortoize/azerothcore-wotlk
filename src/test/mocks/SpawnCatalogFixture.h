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

#ifndef SPAWN_CATALOG_FIXTURE_H
#define SPAWN_CATALOG_FIXTURE_H

#include "LootMgr.h"
#include "MapMgr.h"
#include "ObjectMgr.h"
#include "QuestDef.h"
#include "ScopedWorldMock.h"
#include "gtest/gtest.h"

#include <array>
#include <cstddef>
#include <stdexcept>
#include <utility>

// Installs only this fixture's IDs; unrelated singleton state is preserved.
class SpawnCatalogFixture : public ::testing::Test
{
protected:
    static constexpr uint32 Spawn = 16000001;
    static constexpr uint32 Group = 16000001;
    static constexpr uint32 Entry = 160001;
    std::array<std::size_t, 3> fastSizes{};
    bool Installed = false;
    std::unique_ptr<ScopedWorldMock> World;

    bool RegisterBaseTestMap(Map& map) { return sMapMgr->i_maps.emplace(map.GetId(), &map).second; }

    void UnregisterBaseTestMap(Map& map)
    {
        auto& maps = sMapMgr->i_maps;
        auto const found = maps.find(map.GetId());
        if (found != maps.end() && found->second == &map)
            maps.erase(found);
    }

    void SetUp() override
    {
        auto* mgr = sObjectMgr;
        fastSizes = {mgr->_creatureTemplateStoreFast.size(), mgr->_itemTemplateStoreFast.size(),
                     mgr->_questTemplatesFast.size()};
        for (uint32 i = 0; i != 4; ++i)
        {
            ASSERT_FALSE(mgr->_creatureDataStore.contains(Spawn + i));
            ASSERT_FALSE(mgr->_gameObjectDataStore.contains(Spawn + i));
            ASSERT_FALSE(mgr->_spawnGroupDataStore.contains(Group + i));
            ASSERT_FALSE(mgr->_creatureTemplateStore.contains(Entry + i));
            ASSERT_FALSE(mgr->_itemTemplateStore.contains(Entry + i));
            ASSERT_FALSE(mgr->_gameObjectTemplateStore.contains(Entry + i));
            ASSERT_FALSE(mgr->_questTemplates.contains(Entry + i));
            ASSERT_FALSE(LootTemplates_Gameobject.m_LootTemplates.contains(Entry + i));
            ASSERT_EQ(mgr->GetQuestTemplate(Entry + i), nullptr);
            ASSERT_EQ(mgr->_creatureQuestRelations.count(Entry + i), 0u);
            ASSERT_FALSE(mgr->_cacheVendorItemStore.contains(Entry + i));
            ASSERT_EQ(mgr->GetCreatureTemplate(Entry + i), nullptr);
            ASSERT_EQ(mgr->GetItemTemplate(Entry + i), nullptr);
            for (auto const& entries : mgr->_spawnEntryStore)
                ASSERT_FALSE(entries.contains(Spawn + i));
        }
        World = std::make_unique<ScopedWorldMock>();
        Installed = true;
    }

    void TearDown() override
    {
        if (!Installed)
            return;
        auto* mgr = sObjectMgr;
        for (uint32 i = 0; i != 4; ++i)
        {
            mgr->_spawnGroupMapStore.erase(Group + i);
            mgr->_spawnGroupRollStore.erase(Group + i);
            mgr->_spawnGroupDataStore.erase(Group + i);
            mgr->_creatureDataStore.erase(Spawn + i);
            mgr->_gameObjectDataStore.erase(Spawn + i);
            for (auto& entries : mgr->_spawnEntryStore)
                entries.erase(Spawn + i);
            if (Entry + i < mgr->_creatureTemplateStoreFast.size())
                mgr->_creatureTemplateStoreFast[Entry + i] = nullptr;
            if (Entry + i < mgr->_itemTemplateStoreFast.size())
                mgr->_itemTemplateStoreFast[Entry + i] = nullptr;
            mgr->_creatureTemplateStore.erase(Entry + i);
            mgr->_itemTemplateStore.erase(Entry + i);
            mgr->_gameObjectTemplateStore.erase(Entry + i);
            mgr->_creatureQuestRelations.erase(Entry + i);
            if (auto quest = mgr->_questTemplates.find(Entry + i); quest != mgr->_questTemplates.end())
            {
                delete quest->second;
                mgr->_questTemplates.erase(quest);
                mgr->_questTemplatesFast[Entry + i] = nullptr;
            }
            if (auto loot = LootTemplates_Gameobject.m_LootTemplates.find(Entry + i);
                loot != LootTemplates_Gameobject.m_LootTemplates.end())
            {
                delete loot->second;
                LootTemplates_Gameobject.m_LootTemplates.erase(loot);
            }
            if (auto vendor = mgr->_cacheVendorItemStore.find(Entry + i); vendor != mgr->_cacheVendorItemStore.end())
            {
                vendor->second.Clear();
                mgr->_cacheVendorItemStore.erase(vendor);
            }
        }
        mgr->_creatureTemplateStoreFast.resize(fastSizes[0]);
        mgr->_itemTemplateStoreFast.resize(fastSizes[1]);
        mgr->_questTemplatesFast.resize(fastSizes[2]);
        mgr->NotifySpawnDataChanged();
    }

    CreatureData& Creature(uint32 offset = 0, uint32 entry = Entry)
    {
        auto& data = sObjectMgr->_creatureDataStore[Spawn + offset];
        data.spawnId = Spawn + offset;
        data.id = entry;
        data.mapid = 0;
        data.spawnMask = 1;
        sObjectMgr->NotifySpawnDataChanged();
        return data;
    }

    GameObjectData& GameObject(uint32 offset = 0, uint32 entry = Entry)
    {
        auto& data = sObjectMgr->_gameObjectDataStore[Spawn + offset];
        data.spawnId = Spawn + offset;
        data.id = entry;
        data.mapid = 0;
        data.spawnMask = 1;
        sObjectMgr->NotifySpawnDataChanged();
        return data;
    }

    void Entries(SpawnObjectType type, uint32 offset, SpawnEntryList entries)
    {
        sObjectMgr->_spawnEntryStore[type][Spawn + offset] = std::move(entries);
        sObjectMgr->NotifySpawnDataChanged();
    }

    void GroupEntries(SpawnObjectType type, uint32 offset, SpawnGroupRollData roll)
    {
        auto* mgr = sObjectMgr;
        auto* data = type == SPAWN_TYPE_CREATURE
                         ? static_cast<SpawnData*>(&mgr->_creatureDataStore.at(Spawn + offset))
                         : static_cast<SpawnData*>(&mgr->_gameObjectDataStore.at(Spawn + offset));
        data->spawnGroupId = Group + offset;
        mgr->_spawnGroupDataStore[Group + offset] = {Group + offset, "Native fixture", 0, SPAWNGROUP_FLAG_NONE};
        mgr->_spawnGroupMapStore.emplace(Group + offset, data);
        mgr->_spawnGroupRollStore[Group + offset][type] = std::move(roll);
        mgr->NotifySpawnDataChanged();
    }

    void JoinGroup(uint32 spawnOffset, uint32 groupOffset = 0)
    {
        auto* mgr = sObjectMgr;
        auto& data = mgr->_creatureDataStore.at(Spawn + spawnOffset);
        data.spawnGroupId = Group + groupOffset;
        mgr->_spawnGroupMapStore.emplace(Group + groupOffset, &data);
        mgr->NotifySpawnDataChanged();
    }

    void ReplaceRoll(SpawnGroupRollData roll)
    {
        sObjectMgr->_spawnGroupRollStore.at(Group)[SPAWN_TYPE_CREATURE] = std::move(roll);
        sObjectMgr->NotifySpawnDataChanged();
    }

    std::size_t GroupMembers(uint32 offset = 0) { return sObjectMgr->_spawnGroupMapStore.count(Group + offset); }

    CreatureTemplate& Template(uint32 offset = 0)
    {
        auto* mgr = sObjectMgr;
        auto& data = mgr->_creatureTemplateStore[Entry + offset];
        data.Entry = Entry + offset;
        if (mgr->_creatureTemplateStoreFast.size() <= Entry + offset)
            mgr->_creatureTemplateStoreFast.resize(Entry + offset + 1);
        mgr->_creatureTemplateStoreFast[Entry + offset] = &data;
        return data;
    }

    ItemTemplate& Item(uint32 offset = 0)
    {
        auto* mgr = sObjectMgr;
        auto& data = mgr->_itemTemplateStore[Entry + offset];
        data.ItemId = Entry + offset;
        if (mgr->_itemTemplateStoreFast.size() <= Entry + offset)
            mgr->_itemTemplateStoreFast.resize(Entry + offset + 1);
        mgr->_itemTemplateStoreFast[Entry + offset] = &data;
        return data;
    }

    GameObjectTemplate& ObjectTemplate(uint32 offset = 0)
    {
        auto& data = sObjectMgr->_gameObjectTemplateStore[Entry + offset];
        data.entry = Entry + offset;
        return data;
    }

    void InstallQuest(std::unique_ptr<Quest> quest, uint32 giverOffset)
    {
        auto* mgr = sObjectMgr;
        uint32 id = quest->GetQuestId();
        if (id < Entry || id >= Entry + 4 || mgr->GetQuestTemplate(id))
            throw std::logic_error("Quest fixture collision");
        if (mgr->_questTemplatesFast.size() <= id)
            mgr->_questTemplatesFast.resize(id + 1);
        mgr->_questTemplatesFast[id] = quest.get();
        mgr->_questTemplates.emplace(id, quest.release());
        mgr->_creatureQuestRelations.emplace(Entry + giverOffset, id);
    }

    void ObjectLoot(uint32 offset, bool questOnly)
    {
        auto loot = std::make_unique<LootTemplate>();
        loot->AddEntry(new LootStoreItem(Entry, 0, 100.0f, questOnly, 1, 0, 1, 1));
        LootTemplates_Gameobject.m_LootTemplates.emplace(Entry + offset, loot.release());
    }
};

#endif
