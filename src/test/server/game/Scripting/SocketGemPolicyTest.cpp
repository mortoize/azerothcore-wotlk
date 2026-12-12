/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "ScriptDefines/PlayerScript.h"
#include "ScriptMgr.h"

#include <gtest/gtest.h>

namespace
{
class IsolatedPlayers
{
public:
    IsolatedPlayers()
    {
        _scripts.swap(ScriptRegistry<PlayerScript>::ScriptPointerList);
        _pending.swap(ScriptRegistry<PlayerScript>::ALScripts);
        _hooks.swap(ScriptRegistry<PlayerScript>::EnabledHooks);
        ScriptRegistry<PlayerScript>::InitEnabledHooksIfNeeded(PLAYERHOOK_END);
    }
    ~IsolatedPlayers()
    {
        ScriptRegistry<PlayerScript>::Unload();
        _scripts.swap(ScriptRegistry<PlayerScript>::ScriptPointerList);
        _pending.swap(ScriptRegistry<PlayerScript>::ALScripts);
        _hooks.swap(ScriptRegistry<PlayerScript>::EnabledHooks);
    }
private:
    ScriptRegistry<PlayerScript>::ScriptMap _scripts;
    ScriptRegistry<PlayerScript>::ScriptVector _pending;
    ScriptRegistry<PlayerScript>::EnabledHooksVector _hooks;
};
class SocketVeto : public PlayerScript
{
public:
    SocketVeto(uint32& calls, bool enabled)
        : PlayerScript("SocketVeto", {uint16(enabled ? PLAYERHOOK_CAN_SOCKET_GEMS : PLAYERHOOK_ON_LOGIN)}),
          _calls(calls) { }
    bool OnPlayerCanSocketGems(Player*, Item const*) override
    {
        ++_calls;
        return false;
    }
private:
    uint32& _calls;
};
}

TEST(SocketGemPolicyTest, NoRegisteredPolicyKeepsNativeSocketingAllowed)
{
    IsolatedPlayers isolated;
    EXPECT_TRUE(sScriptMgr->OnPlayerCanSocketGems(nullptr, nullptr));
}

TEST(SocketGemPolicyTest, EnabledVetoCancelsSocketOperationAndDisabledHookDoesNotRun)
{
    IsolatedPlayers isolated;
    uint32 calls = 0;
    new SocketVeto(calls, false);
    EXPECT_TRUE(sScriptMgr->OnPlayerCanSocketGems(nullptr, nullptr));
    EXPECT_EQ(calls, 0u);
    ScriptRegistry<PlayerScript>::Unload();
    ScriptRegistry<PlayerScript>::InitEnabledHooksIfNeeded(PLAYERHOOK_END);
    new SocketVeto(calls, true);
    EXPECT_FALSE(sScriptMgr->OnPlayerCanSocketGems(nullptr, nullptr));
    EXPECT_EQ(calls, 1u);
}
