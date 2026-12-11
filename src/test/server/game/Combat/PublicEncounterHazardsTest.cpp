/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "PublicEncounterHazards.h"
#include "Timer.h"
#include "gtest/gtest.h"
#include <limits>

namespace
{
PublicEncounter::Hazard Telegraph(uint64 id = 1)
{
    PublicEncounter::Hazard hazard;
    hazard.Id = id;
    hazard.CasterGuid = 99;
    hazard.MapId = 7001;
    hazard.InstanceId = 7002;
    hazard.Radius = 10;
    hazard.ActivatesAtMs = uint64(GetTimeMS().count()) + 5000;
    hazard.ExpiresAtMs = hazard.ActivatesAtMs + 5000;
    return hazard;
}
}

TEST(PublicEncounterHazardsTest, TelegraphIsVisibleBeforeDamageButScopedAndExpires)
{
    auto hazard = Telegraph();
    PublicEncounter::SetCustomEncounterMode(7001, 7002, true);
    PublicEncounter::Publish(hazard);
    auto active = PublicEncounter::Active(7001, 7002, hazard.ActivatesAtMs - 1);
    ASSERT_EQ(active.size(), 1u);
    EXPECT_EQ(active[0].CasterGuid, 99u);
    EXPECT_TRUE(PublicEncounter::Active(7001, 7003, hazard.ActivatesAtMs).empty());
    EXPECT_TRUE(PublicEncounter::Active(7000, 7002, hazard.ActivatesAtMs).empty());
    EXPECT_TRUE(PublicEncounter::Active(7001, 7002, hazard.ExpiresAtMs).empty());
    PublicEncounter::SetCustomEncounterMode(7001, 7002, false);
}

TEST(PublicEncounterHazardsTest, CircleAndConeRespectMarginsHeightAndWraparound)
{
    auto hazard = Telegraph();
    EXPECT_TRUE(PublicEncounter::Contains(hazard, 10, 0, 0));
    EXPECT_FALSE(PublicEncounter::Contains(hazard, 10.1f, 0, 0));
    EXPECT_TRUE(PublicEncounter::Contains(hazard, 10.5f, 0, 0, 1));
    EXPECT_FALSE(PublicEncounter::Contains(hazard, 0, 0, 6));
    EXPECT_FALSE(PublicEncounter::Contains(hazard, std::numeric_limits<float>::quiet_NaN(), 0, 0));
    hazard.Geometry = PublicEncounter::Shape::Cone;
    hazard.Orientation = 6.1831853f;
    hazard.HalfAngle = 0.3f;
    EXPECT_TRUE(PublicEncounter::Contains(hazard, 8, 0, 0));
    EXPECT_FALSE(PublicEncounter::Contains(hazard, -8, 0, 0));
    EXPECT_FALSE(PublicEncounter::Contains(hazard, 0, 8, 0));
    EXPECT_TRUE(PublicEncounter::Contains(hazard, 0, 0, 0, 1));
    hazard.Radius = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(PublicEncounter::Contains(hazard, 0, 0, 0));
}

TEST(PublicEncounterHazardsTest, InvalidPublicationsAreRejectedAndReplacementIsUnique)
{
    auto hazard = Telegraph();
    PublicEncounter::SetCustomEncounterMode(7001, 7002, false);
    hazard.Radius = std::numeric_limits<float>::infinity();
    PublicEncounter::Publish(hazard);
    EXPECT_TRUE(PublicEncounter::Active(7001, 7002, uint64(GetTimeMS().count())).empty());
    hazard = Telegraph();
    PublicEncounter::Publish(hazard);
    hazard.Radius = 20;
    PublicEncounter::Publish(hazard);
    auto active = PublicEncounter::Active(7001, 7002, uint64(GetTimeMS().count()));
    ASSERT_EQ(active.size(), 1u);
    EXPECT_FLOAT_EQ(active[0].Radius, 20);
    PublicEncounter::Remove(7001, 7002, hazard.Id);
    EXPECT_TRUE(PublicEncounter::Active(7001, 7002, uint64(GetTimeMS().count())).empty());
}

TEST(PublicEncounterHazardsTest, ResetRemovesOnlyOwnedCasterAndModeTeardownClearsInstance)
{
    auto first = Telegraph();
    auto second = Telegraph(2);
    second.CasterGuid = 100;
    PublicEncounter::SetCustomEncounterMode(7001, 7002, true);
    PublicEncounter::Publish(first);
    PublicEncounter::Publish(second);
    PublicEncounter::RemoveCaster(7001, 7002, first.CasterGuid);
    auto active = PublicEncounter::Active(7001, 7002, uint64(GetTimeMS().count()));
    ASSERT_EQ(active.size(), 1u);
    EXPECT_EQ(active[0].CasterGuid, 100u);
    EXPECT_TRUE(PublicEncounter::IsCustomEncounterMode(7001, 7002));
    EXPECT_FALSE(PublicEncounter::IsCustomEncounterMode(7001, 7003));
    PublicEncounter::SetCustomEncounterMode(7001, 7002, false);
    EXPECT_FALSE(PublicEncounter::IsCustomEncounterMode(7001, 7002));
    EXPECT_TRUE(PublicEncounter::Active(7001, 7002, uint64(GetTimeMS().count())).empty());
}
