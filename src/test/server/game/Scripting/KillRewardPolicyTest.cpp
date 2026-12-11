/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KillRewardPolicy.h"
#include "ScriptDefines/LootScript.h"
#include "ScriptDefines/UnitScript.h"
#include "ScriptMgr.h"
#include "gtest/gtest.h"

namespace
{
class ScopedKillPolicyScript : public UnitScript
{
public:
    ScopedKillPolicyScript() : UnitScript("ScopedKillPolicyScript", true, { UNITHOOK_ON_BEFORE_KILL_REWARD }) { }

    void OnBeforeKillReward(Unit* victim, Unit* /*killer*/, KillRewardPolicy& policy) override
    {
        if (victim)
            return;
        policy.Loot = policy.Honor = policy.Reputation = policy.Credit = policy.Bind = false;
    }
};

class HarvestPolicyScript : public LootScript
{
public:
    HarvestPolicyScript() : LootScript("HarvestPolicyScript", { LOOTHOOK_CAN_GENERATE_CREATURE_LOOT }) { }

    bool CanGenerateCreatureLoot(Creature const* /*creature*/, LootType type) override
    {
        return type != LOOT_SKINNING && type != LOOT_PICKPOCKETING;
    }
};
}

TEST(KillRewardPolicyTest, HarvestVetoIsIndependentFromCorpseLootAndDefaultsToAllowed)
{
    new HarvestPolicyScript();
    EXPECT_FALSE(sScriptMgr->CanGenerateCreatureLoot(nullptr, LOOT_SKINNING));
    EXPECT_FALSE(sScriptMgr->CanGenerateCreatureLoot(nullptr, LOOT_PICKPOCKETING));
    EXPECT_TRUE(sScriptMgr->CanGenerateCreatureLoot(nullptr, LOOT_CORPSE));
    ScriptRegistry<LootScript>::Unload();
    EXPECT_TRUE(sScriptMgr->CanGenerateCreatureLoot(nullptr, LOOT_SKINNING));
    EXPECT_TRUE(sScriptMgr->CanGenerateCreatureLoot(nullptr, LOOT_PICKPOCKETING));
    EXPECT_TRUE(sScriptMgr->CanGenerateCreatureLoot(nullptr, LOOT_CORPSE));
}

TEST(KillRewardPolicyTest, ScopedHookSuppressesNativeCreditWithoutSuppressingExperience)
{
    new ScopedKillPolicyScript();
    KillRewardPolicy generated;
    sScriptMgr->OnBeforeKillReward(nullptr, nullptr, generated);
    EXPECT_TRUE(generated.Experience);
    EXPECT_FALSE(generated.Loot);
    EXPECT_FALSE(generated.Honor);
    EXPECT_FALSE(generated.Reputation);
    EXPECT_FALSE(generated.Credit);
    EXPECT_FALSE(generated.Bind);

    ScriptRegistry<UnitScript>::Unload();
    KillRewardPolicy native;
    sScriptMgr->OnBeforeKillReward(nullptr, nullptr, native);
    EXPECT_TRUE(native.Experience);
    EXPECT_TRUE(native.Loot);
    EXPECT_TRUE(native.Honor);
    EXPECT_TRUE(native.Reputation);
    EXPECT_TRUE(native.Credit);
    EXPECT_TRUE(native.Bind);
}
