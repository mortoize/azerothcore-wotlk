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

#include "GameTime.h"
#include "Mail.h"
#include "Opcodes.h"
#include "ScopedWorldMock.h"
#include "ScriptDefines/ServerScript.h"
#include "ScriptMgr.h"
#include "TestMap.h"
#include "TestPlayer.h"
#include "WorldPacket.h"
#include "WorldSession.h"
#include "gtest/gtest.h"

#include <memory>
#include <stdexcept>
#include <vector>

namespace
{
    class MailListCapture : public ServerScript
    {
    public:
        MailListCapture() : ServerScript("MailListRefillTestCapture", {SERVERHOOK_ON_PACKET_SENT}) {}
        void OnPacketSent(WorldSession* session, WorldPacket const& packet) override
        {
            if (session == Target && packet.GetOpcode() == SMSG_MAIL_LIST_RESULT)
                Packets.push_back(packet);
        }
        inline static WorldSession* Target = nullptr;
        inline static std::vector<WorldPacket> Packets;
    };
}  // namespace

class MailListRefillTest : public ::testing::Test
{
protected:
    std::unique_ptr<ScopedWorldMock> World;
    std::unique_ptr<TestMap> Map;
    std::unique_ptr<WorldSession> Session;
    std::unique_ptr<TestPlayer> Player;
    ScriptRegistry<ServerScript>::ScriptMap PreviousScripts;
    ScriptRegistry<ServerScript>::ScriptVector PreviousAfterLoadScripts;
    ScriptRegistry<ServerScript>::EnabledHooksVector PreviousHooks;

    void SetUp() override
    {
        World = std::make_unique<ScopedWorldMock>();
        TestMap::EnsureDBC();
        PreviousScripts.swap(ScriptRegistry<ServerScript>::ScriptPointerList);
        PreviousAfterLoadScripts.swap(ScriptRegistry<ServerScript>::ALScripts);
        PreviousHooks.swap(ScriptRegistry<ServerScript>::EnabledHooks);
        ScriptRegistry<ServerScript>::InitEnabledHooksIfNeeded(SERVERHOOK_END);
        new MailListCapture();
        Map = std::make_unique<TestMap>();
        Session = std::make_unique<WorldSession>(93000001, "Mailfixture", 0, nullptr, SEC_PLAYER,
                                                 EXPANSION_WRATH_OF_THE_LICH_KING, 0, LOCALE_enUS, 0, false, false, 0);
        Session->InitRBACDataForTest();
        Player = std::make_unique<TestPlayer>(Session.get());
        Player->ForceInitValues(93000001);
        Player->SetMap(Map.get());
        Session->SetPlayer(Player.get());
        Player->AddToWorld();
        MailListCapture::Packets.clear();
        MailListCapture::Target = Session.get();
    }

    void TearDown() override
    {
        MailListCapture::Target = nullptr;
        if (Player && Player->IsInWorld())
            Player->RemoveFromWorld();
        if (Session)
            Session->SetPlayer(nullptr);
        Player.reset();
        Session.reset();
        Map.reset();
        MailListCapture::Packets.clear();
        ScriptRegistry<ServerScript>::Unload();
        PreviousScripts.swap(ScriptRegistry<ServerScript>::ScriptPointerList);
        PreviousAfterLoadScripts.swap(ScriptRegistry<ServerScript>::ALScripts);
        PreviousHooks.swap(ScriptRegistry<ServerScript>::EnabledHooks);
        World.reset();
    }

    void Delay(uint32 delay)
    {
        ON_CALL(World->Get(), getIntConfig(CONFIG_MAIL_AUTO_REFILL_INBOX)).WillByDefault(::testing::Return(delay));
    }
    Mail* AddMail(uint32 id)
    {
        auto mail = std::make_unique<Mail>();
        mail->messageID = id;
        mail->messageType = MAIL_NORMAL;
        mail->receiver = 93000001;
        mail->sender = 93000002;
        mail->deliver_time = GameTime::GetGameTime().count();
        mail->expire_time = mail->deliver_time + DAY;
        mail->money = id + 100;
        mail->state = MAIL_STATE_UNCHANGED;
        Mail* result = mail.get();
        Player->AddMail(mail.release());
        return result;
    }
    void Seed(uint32 count)
    {
        for (uint32 id = 1; id <= count; ++id)
            AddMail(id);
        Session->SendMailList();
    }
    void Remove(uint32 id)
    {
        Player->GetMail(id)->state = MAIL_STATE_DELETED;
        Session->ScheduleMailListRefill(id);
    }
    uint32 Timer() { return Session->_mailListRefillTimer; }
    void Tick(uint32 diff) { Session->UpdateMailListRefill(diff); }
    size_t PacketCount() { return MailListCapture::Packets.size(); }
    std::vector<uint32> PacketIds(size_t packetIndex)
    {
        WorldPacket packet = MailListCapture::Packets.at(packetIndex);
        uint32 realCount;
        uint8 count;
        packet >> realCount >> count;
        std::vector<uint32> result;
        for (uint32 index = 0; index != count; ++index)
        {
            size_t const start = packet.rpos();
            uint16 length;
            uint32 id;
            packet >> length >> id;
            if (length < 6 || start + length > packet.size())
                throw std::logic_error("Invalid native mail list packet entry length");
            result.push_back(id);
            packet.rpos(start + length);
        }
        if (packet.rpos() != packet.size())
            throw std::logic_error("Native mail list packet did not end after its declared entries");
        return result;
    }
};

TEST_F(MailListRefillTest, DisabledInboxNeverSchedulesAnUnsolicitedRefill)
{
    Delay(0);
    Seed(52);
    EXPECT_EQ(PacketIds(0).size(), 50u);
    Remove(52);
    Tick(60000);
    EXPECT_EQ(Timer(), 0u);
    EXPECT_EQ(PacketCount(), 1u);
    EXPECT_EQ(Player->GetMail(1)->money, 101u);
}

TEST_F(MailListRefillTest, MaximumDelayBatchesDeletesAndKeepsTheRemainingClientPositions)
{
    Delay(60000);
    Seed(52);
    Remove(52);
    Remove(51);
    Tick(59999);
    EXPECT_EQ(PacketCount(), 1u);
    EXPECT_EQ(Timer(), 1u);
    Tick(1);
    ASSERT_EQ(PacketCount(), 2u);
    auto ids = PacketIds(1);
    ASSERT_EQ(ids.size(), 50u);
    EXPECT_EQ(ids.front(), 50u);
    EXPECT_EQ(ids.back(), 1u);
    Tick(60000);
    EXPECT_EQ(PacketCount(), 2u);
    EXPECT_EQ(Player->GetMail(1)->money, 101u);
}

TEST_F(MailListRefillTest, UnknownAndRepeatedRemovalCannotStartOrPostponeTheTimer)
{
    Delay(100);
    Seed(52);
    Session->ScheduleMailListRefill(999999);
    EXPECT_EQ(Timer(), 0u);
    Remove(52);
    Tick(20);
    Session->ScheduleMailListRefill(52);
    EXPECT_EQ(Timer(), 80u);
    Tick(80);
    EXPECT_EQ(PacketCount(), 2u);
}

TEST_F(MailListRefillTest, NewDeliveryAppendsWithoutShiftingPreviouslyShownPositions)
{
    Delay(1);
    Seed(2);
    AddMail(3);
    Session->SendMailList(true);
    ASSERT_EQ(PacketCount(), 2u);
    EXPECT_EQ(PacketIds(1), (std::vector<uint32>{2, 1, 3}));
    EXPECT_EQ(Player->GetMail(1)->money, 101u);
}

TEST_F(MailListRefillTest, MissingShownMailRefusesAnUnsafePushUntilTheClientRequestsAFreshList)
{
    Delay(1);
    Seed(2);
    Player->GetMail(2)->state = MAIL_STATE_DELETED;
    AddMail(3);
    Session->SendMailList(true);
    EXPECT_EQ(PacketCount(), 1u);
    Session->SendMailList(false);
    ASSERT_EQ(PacketCount(), 2u);
    EXPECT_EQ(PacketIds(1), (std::vector<uint32>{3, 1}));
}

TEST_F(MailListRefillTest, DetachedPlayerCannotReceiveATimerPush)
{
    Delay(10);
    Seed(52);
    Remove(52);
    Player->RemoveFromWorld();
    Tick(10);
    EXPECT_EQ(PacketCount(), 1u);
    EXPECT_EQ(Timer(), 10u);
    Player->AddToWorld();
    Tick(10);
    EXPECT_EQ(PacketCount(), 2u);
}
