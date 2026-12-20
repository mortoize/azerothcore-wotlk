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

#include "DatabaseEnv.h"
#include "IntegrationTestFixture.h"
#include "Player.h"
#include "WorldSession.h"

class PersistenceQuarantineTest : public IntegrationTestFixture
{
};

TEST_F(PersistenceQuarantineTest, UnresolvedDurableStateCannotBeOverwrittenByCharacterOrGoldSaves)
{
    auto* player = CreateTestPlayer(971);
    auto* other = CreateTestPlayer(972);
    auto* session = player->GetSession();
    ASSERT_TRUE(session->CanPersistPlayer());
    session->DisconnectWithoutSaving("isolated persistence recovery test");
    EXPECT_FALSE(session->CanPersistPlayer());
    EXPECT_TRUE(other->GetSession()->CanPersistPlayer());
    EXPECT_EQ(session->GetPlayer(), player);

    auto transaction = CharacterDatabase.BeginTransaction();
    player->Player::SaveToDB(transaction, false, false, true);
    player->SaveInventoryAndGoldToDB(transaction);
    player->SaveGoldToDB(transaction);
    EXPECT_EQ(transaction->GetSize(), 0u);
}
