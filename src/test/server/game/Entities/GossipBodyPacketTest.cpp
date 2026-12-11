/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "NPCPackets.h"
#include "WorldPacket.h"
#include "gtest/gtest.h"

TEST(GossipBodyPacketTest, ExplanationsUseAllEightNativeTextRecordsWithoutActions)
{
    WorldPackets::NPC::GossipTextUpdate update;
    update.TextId = 2147483646;
    update.Text = "Party requirements\n\nLevel 15 or above.\nLocked: two members required.";
    WorldPacket packet(*update.Write());
    uint32 id;
    packet >> id;
    ASSERT_EQ(id, 2147483646u);
    for (uint32 i = 0; i < 8; ++i)
    {
        float probability;
        std::string male, female;
        uint32 language;
        packet >> probability >> male >> female >> language;
        EXPECT_FLOAT_EQ(probability, i == 0 ? 1 : 0);
        EXPECT_EQ(male, i == 0 ? update.Text : std::string{});
        EXPECT_EQ(female, i == 0 ? update.Text : std::string{});
        EXPECT_EQ(language, 0u);
        for (uint32 j = 0; j < 6; ++j)
        {
            uint32 emoteField;
            packet >> emoteField;
            EXPECT_EQ(emoteField, 0u);
        }
    }
    EXPECT_EQ(packet.rpos(), packet.size());
    EXPECT_EQ(packet.GetOpcode(), SMSG_NPC_TEXT_UPDATE);
}
