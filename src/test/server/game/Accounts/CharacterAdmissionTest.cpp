/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or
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

#include "CharacterAdmissionMgr.h"
#include "WorldSession.h"
#include <functional>
#include <gtest/gtest.h>

namespace
{
constexpr uint32 account = 4277000;
constexpr uint32 character = 4277001;

class CharacterAdmissionTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        ASSERT_FALSE(CharacterAdmissionMgr::Instance().IsActive());
        ASSERT_TRUE(CharacterAdmissionMgr::Instance().SetActive(true));
    }
    void TearDown() override
    {
        auto& manager = CharacterAdmissionMgr::Instance();
        manager.UnregisterCheck("unit-persistence");
        manager.UnprotectCharacter(character, "escrow");
        manager.UnprotectAccount(account, "custodian");
        manager.UnprotectAccountCapacity(account, "escrow");
        manager.UnreferenceCharacter(character, "escrow");
        manager.UnreferenceAccount(account, "escrow");
        EXPECT_TRUE(manager.SetActive(false));
    }
};
}  // namespace

TEST_F(CharacterAdmissionTest, DurableCapacityFenceAllowsLoginWhileRefusingStaleAccountChanges)
{
    auto& manager = CharacterAdmissionMgr::Instance();
    {
        auto stale = manager.BeginAccountChange(account);
        ASSERT_TRUE(stale);
        EXPECT_FALSE(manager.ProtectAccountCapacity(account, "escrow"));
    }
    ASSERT_TRUE(manager.ProtectAccountCapacity(account, "escrow"));
    LoginQueryHolder holder(account, ObjectGuid::Create<HighGuid::Player>(character));
    EXPECT_TRUE(holder.AdmissionValid());
    EXPECT_FALSE(manager.BeginAccountChange(account));
    EXPECT_FALSE(manager.CanDeleteAccount(account));
    Acore::AdmissionFailure failure;
    EXPECT_FALSE(manager.AcquireAccount(account, "other", failure));
    EXPECT_TRUE(manager.AcquireAccount(account, "escrow", failure));
    EXPECT_TRUE(manager.UnprotectAccountCapacity(account, "escrow"));
    auto next = manager.BeginAccountChange(account);
    EXPECT_TRUE(next);
}

TEST_F(CharacterAdmissionTest, ActualLoginHolderKeepsAdmissionUntilDelayedCallbackIsGone)
{
    auto& manager = CharacterAdmissionMgr::Instance();
    auto holder = std::make_shared<LoginQueryHolder>(account, ObjectGuid::Create<HighGuid::Player>(character));
    ASSERT_TRUE(holder->AdmissionValid());
    std::function<bool()> callback = [holder] { return holder->AdmissionValid(); };
    holder.reset();
    Acore::AdmissionFailure failure;
    EXPECT_FALSE(manager.AcquireCharacter(character, "operation", failure));
    EXPECT_EQ(failure, Acore::AdmissionFailure::Loading);
    EXPECT_TRUE(callback());
    callback = {};
    auto lease = manager.AcquireCharacter(character, "operation", failure);
    ASSERT_TRUE(lease);
    EXPECT_TRUE(lease->Valid());
}

TEST_F(CharacterAdmissionTest, ExclusiveOperationRefusesActualLoginHolder)
{
    auto& manager = CharacterAdmissionMgr::Instance();
    Acore::AdmissionFailure failure;
    auto lease = manager.AcquireCharacter(character, "operation", failure);
    ASSERT_TRUE(lease);
    LoginQueryHolder holder(account, ObjectGuid::Create<HighGuid::Player>(character));
    EXPECT_FALSE(holder.AdmissionValid());
    EXPECT_FALSE(manager.CanLoad(character, account));
}

TEST_F(CharacterAdmissionTest, CapacityLeaseAllowsOtherCharacterLoginButStopsCreation)
{
    auto& manager = CharacterAdmissionMgr::Instance();
    Acore::AdmissionFailure failure;
    auto capacity = manager.AcquireAccount(account, "transfer", failure);
    ASSERT_TRUE(capacity);
    LoginQueryHolder holder(account, ObjectGuid::Create<HighGuid::Player>(character));
    EXPECT_TRUE(holder.AdmissionValid());
    EXPECT_FALSE(manager.BeginAccountChange(account));
}

TEST_F(CharacterAdmissionTest, PersistentCustodianAccountRefusesLoginAndAccountChanges)
{
    auto& manager = CharacterAdmissionMgr::Instance();
    ASSERT_TRUE(manager.ProtectAccount(account, "custodian"));
    LoginQueryHolder holder(account, ObjectGuid::Create<HighGuid::Player>(character));
    EXPECT_FALSE(holder.AdmissionValid());
    EXPECT_FALSE(manager.CanChangeAccount(account));
    EXPECT_FALSE(manager.CanDeleteAccount(account));
}

TEST_F(CharacterAdmissionTest, ItemSourceCanPlayAndCreateOthersButCannotLoseItsReturnIdentity)
{
    auto& manager = CharacterAdmissionMgr::Instance();
    ASSERT_TRUE(manager.ReferenceCharacter(character, "escrow"));
    ASSERT_TRUE(manager.ReferenceAccount(account, "escrow"));
    EXPECT_TRUE(manager.CanLoad(character, account));
    EXPECT_FALSE(manager.CanChange(character));
    EXPECT_FALSE(manager.CanDeleteAccount(account));
    auto creation = manager.BeginAccountChange(account);
    EXPECT_TRUE(creation);
}

TEST_F(CharacterAdmissionTest, RegisteredPersistenceParticipantMustAcknowledgeCompletion)
{
    auto& manager = CharacterAdmissionMgr::Instance();
    manager.RegisterCheck(
        "unit-persistence", [](uint32 guid)
        { return guid == character ? Acore::AdmissionFailure::Saving : Acore::AdmissionFailure::None; });
    Acore::AdmissionFailure failure;
    EXPECT_FALSE(manager.AcquireCharacter(character, "operation", failure));
    EXPECT_EQ(failure, Acore::AdmissionFailure::Saving);
    manager.UnregisterCheck("unit-persistence");
    auto admitted = manager.AcquireCharacter(character, "operation", failure);
    EXPECT_TRUE(admitted);
}

TEST_F(CharacterAdmissionTest, PendingLoginBlocksAccountDeletionButNotOtherCharacterCapacity)
{
    auto& manager = CharacterAdmissionMgr::Instance();
    auto first = std::make_shared<LoginQueryHolder>(account, ObjectGuid::Create<HighGuid::Player>(character));
    auto second = std::make_shared<LoginQueryHolder>(account, ObjectGuid::Create<HighGuid::Player>(character));
    ASSERT_TRUE(first->AdmissionValid());
    ASSERT_TRUE(second->AdmissionValid());
    EXPECT_FALSE(manager.CanDeleteAccount(account));
    EXPECT_FALSE(manager.ProtectAccount(account, "custodian"));
    Acore::AdmissionFailure failure;
    {
        auto capacity = manager.AcquireAccount(account, "transfer", failure);
        EXPECT_TRUE(capacity);
        EXPECT_TRUE(first->AdmissionValid());
    }
    first.reset();
    EXPECT_FALSE(manager.CanDeleteAccount(account));
    second.reset();
    EXPECT_TRUE(manager.CanDeleteAccount(account));
}
