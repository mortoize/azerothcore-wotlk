/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright
 * information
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

#include "FeatureAccessMgr.h"
#include "gtest/gtest.h"

TEST(FeatureAccessSnapshotTest, UnknownAndDeletedAccountsNeverAuthorizeEvenGameMasters)
{
    FeatureAccessSnapshot access;
    access.Security = 3;
    access.Exists = true;
    EXPECT_FALSE(access.HasAccess(100001));
    access.Ready = true;
    access.Exists = false;
    EXPECT_FALSE(access.HasAccess(100001));
}

TEST(FeatureAccessSnapshotTest, IndividualPermissionsStayIndependentAndGameMasterBypassesBoth)
{
    FeatureAccessSnapshot access;
    access.Ready = true;
    access.Exists = true;
    access.Permissions.insert(100001);
    EXPECT_TRUE(access.HasAccess(100001));
    EXPECT_FALSE(access.HasAccess(100002));
    access.Security = 1;
    EXPECT_FALSE(access.HasAccess(100002));
    access.Security = 2;
    EXPECT_TRUE(access.HasAccess(100001));
    EXPECT_TRUE(access.HasAccess(100002));
}

TEST(FeatureAccessSnapshotTest, LocalGrantAndDenyIgnoreGlobalAndOtherRealmRows)
{
    FeatureAccessSnapshot access;
    access.RealmId = 1;
    access.Rows = {{100001, -1, true}, {100001, 2, true}, {100002, 1, false}};
    EXPECT_FALSE(access.HasLocalGrant(100001));
    EXPECT_TRUE(access.HasLocalDeny(100002));
    EXPECT_FALSE(access.HasLocalDeny(100001));
    access.Rows.push_back({100001, 1, true});
    EXPECT_TRUE(access.HasLocalGrant(100001));
    EXPECT_FALSE(access.HasLocalGrant(100002));
}

TEST(FeatureAccessSnapshotTest, JsonEscapePreservesDataAndEscapesControlCharacters)
{
    EXPECT_EQ(FeatureAccessMgr::Escape("a\"b\\c\n"), "\"a\\\"b\\\\c\\u000a\"");
    EXPECT_EQ(FeatureAccessMgr::Escape(""), "\"\"");
    EXPECT_EQ(FeatureAccessMgr::Escape(std::string(1, char(1))), "\"\\u0001\"");
}

TEST(FeatureAccessSnapshotTest, GlobalAdministratorRemainsProtectedWhenRealmRankIsLower)
{
    FeatureAccessSnapshot target;
    target.Security = 0;
    target.GlobalSecurity = 3;
    CommandExecutionContext moderator{CommandSource::Ingame, 7, 1, 2};
    EXPECT_EQ(3u, target.ProtectionSecurity());
    EXPECT_FALSE(moderator.CanModify(target.ProtectionSecurity()));
    CommandExecutionContext console{CommandSource::Console, 0, 1, 0};
    EXPECT_TRUE(console.CanModify(target.ProtectionSecurity()));
}
