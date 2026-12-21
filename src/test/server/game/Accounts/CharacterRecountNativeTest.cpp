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

#include "CharacterChangeMgr.h"
#include "DatabaseEnv.h"
#include "MySQLConnection.h"
#include "MySQLThreading.h"
#include "QueryResult.h"
#include "Realm.h"
#include "World.h"
#include "gtest/gtest.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <limits>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace
{
    class VerificationConnection : public MySQLConnection
    {
    public:
        explicit VerificationConnection(MySQLConnectionInfo& info) : MySQLConnection(info) {}

    protected:
        void DoPrepareStatements() override {}
    };

    bool Identifier(std::string const& value)
    {
        return !value.empty() && std::all_of(value.begin(), value.end(),
                                             [](unsigned char ch)
                                             {
                                                 return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                                                        (ch >= '0' && ch <= '9') || ch == '_';
                                             });
    }

    class CharacterRecountNativeTest : public ::testing::Test
    {
    protected:
        void SetUp() override
        {
            char const* auth = std::getenv("CHARACTER_RECOUNT_AUTH_DB");
            char const* characters = std::getenv("CHARACTER_RECOUNT_CHARACTER_DB");
            char const* expectedUuid = std::getenv("CHARACTER_RECOUNT_DISPOSABLE_SERVER_UUID");
            if (!auth || !characters || !expectedUuid || !*expectedUuid)
                GTEST_SKIP() << "Disposable complete-schema snapshot fixture is not selected";
            MySQLConnectionInfo authInfo(auth);
            MySQLConnectionInfo characterInfo(characters);
            ASSERT_TRUE(Identifier(authInfo.database) && Identifier(characterInfo.database));
            ASSERT_EQ(authInfo.host, characterInfo.host);
            ASSERT_EQ(authInfo.port_or_socket, characterInfo.port_or_socket);
            MySQL::Library_Init();
            VerificationConnection verification(authInfo);
            ASSERT_EQ(verification.Open(), 0u);
            std::unique_ptr<ResultSet> identity(verification.Query("SELECT @@server_uuid"));
            ASSERT_TRUE(identity);
            ASSERT_TRUE(identity->NextRow());
            // The driver obtains this UUID from its newly created local disposable container.
            // Check before opening prepared pools or enqueueing any write.
            ASSERT_EQ(identity->Fetch()[0].Get<std::string>(), expectedUuid);
            AuthSchema = authInfo.database;
            CharacterSchema = characterInfo.database;
            LoginDatabase.SetConnectionInfo(auth, 1, 1);
            ASSERT_EQ(LoginDatabase.Open(), 0u);
            AuthOpened = true;
            ASSERT_TRUE(LoginDatabase.PrepareStatements());
            CharacterDatabase.SetConnectionInfo(characters, 1, 1);
            ASSERT_EQ(CharacterDatabase.Open(), 0u);
            CharactersOpened = true;
            ASSERT_TRUE(CharacterDatabase.PrepareStatements());
            PreviousRealm = realm.Id.Realm;
            realm.Id.Realm = 1;
            RealmChanged = true;
        }

        void TearDown() override
        {
            if (RealmChanged)
            {
                CharacterChangeMgr::Instance().Shutdown();
                realm.Id.Realm = PreviousRealm;
            }
            if (CharactersOpened)
                CharacterDatabase.Close();
            if (AuthOpened)
                LoginDatabase.Close();
        }

        std::vector<uint32> Mismatches()
        {
            auto rows = LoginDatabase.Query(
                "SELECT COALESCE(mismatches.id,0) FROM (SELECT a.id FROM `" + AuthSchema + "`.account a LEFT JOIN `" +
                CharacterSchema + "`.characters c ON c.account=a.id LEFT JOIN `" + AuthSchema +
                "`.realmcharacters rc ON rc.acctid=a.id AND rc.realmid=1 "
                "GROUP BY a.id,rc.numchars HAVING COUNT(c.guid)<>COALESCE(rc.numchars,0)) AS mismatches "
                "RIGHT JOIN (SELECT 1) AS anchor ON TRUE ORDER BY 1");
            std::vector<uint32> result;
            if (!rows)
            {
                ADD_FAILURE() << "Always-row mismatch query failed";
                return {std::numeric_limits<uint32>::max()};
            }
            do
            {
                if (uint32 id = rows->Fetch()[0].Get<uint32>())
                    result.push_back(id);
            } while (rows->NextRow());
            return result;
        }

        std::vector<std::pair<uint32, uint32>> CharacterOwners()
        {
            auto rows = CharacterDatabase.Query("SELECT guid,account FROM characters ORDER BY guid");
            std::vector<std::pair<uint32, uint32>> result;
            if (rows)
                do
                {
                    result.emplace_back(rows->Fetch()[0].Get<uint32>(), rows->Fetch()[1].Get<uint32>());
                } while (rows->NextRow());
            return result;
        }

        std::string AuthSchema, CharacterSchema;
        bool AuthOpened = false, CharactersOpened = false, RealmChanged = false;
        uint32 PreviousRealm = 0;
    };
}  // namespace

TEST_F(CharacterRecountNativeTest, ExistingDriftUsesNativeAbsoluteRecountWithoutChangingCharacterOwnership)
{
    char const* expected = std::getenv("CHARACTER_RECOUNT_EXPECTED_DRIFT");
    ASSERT_TRUE(expected && *expected);
    auto const before = Mismatches();
    ASSERT_EQ(before.size(), std::stoul(expected));
    auto const owners = CharacterOwners();
    ASSERT_FALSE(owners.empty());
    for (uint32 account : before)
        CharacterChangeMgr::Instance().RequestRecount(account);
    auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    do
    {
        CharacterChangeMgr::Instance().Update(10);
        if (Mismatches().empty())
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    } while (std::chrono::steady_clock::now() < deadline);
    EXPECT_TRUE(Mismatches().empty());
    for (uint32 i = 0; i != 10; ++i)
    {
        CharacterChangeMgr::Instance().Update(10);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    EXPECT_TRUE(CharacterOwners() == owners);
    EXPECT_FALSE(CharacterChangeMgr::Instance().IsDegraded());
    RecordProperty("reconciled_accounts", std::to_string(before.size()));
}
