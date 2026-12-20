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

#include "PreparedStatement.h"
#include "Transaction.h"
#include <gtest/gtest.h>

namespace
{
class InspectableTransaction : public TransactionBase
{
public:
    using TransactionBase::AppendPreparedGuard;
    using TransactionBase::AppendPreparedStatement;
    SQLElementData const& Element(std::size_t index) const { return m_queries.at(index); }
    using TransactionBase::Cleanup;
    using TransactionBase::CopyTo;
    PreparedStatementBase const* Statement() const { return std::get<PreparedStatementBase*>(m_queries.at(0).element); }
    std::string Raw() const { return std::get<std::string>(m_queries.at(1).element); }
};
} // namespace

TEST(TransactionSnapshot, DynamicSchemaGuardRetainsItsConditionAcrossClones)
{
    InspectableTransaction original;
    original.AppendGuard("SELECT guid FROM `realm_0`.`example` WHERE guid=7 FOR UPDATE");
    original.Append("DELETE FROM `realm_0`.`example` WHERE guid=7");
    original.AddOrderingKey(7);
    InspectableTransaction retry;
    original.CopyTo(retry);
    original.Cleanup();
    ASSERT_EQ(retry.GetSize(), 2u);
    EXPECT_EQ(retry.Element(0).type, SQL_ELEMENT_RAW_GUARD);
    EXPECT_EQ(std::get<std::string>(retry.Element(0).element),
              "SELECT guid FROM `realm_0`.`example` WHERE guid=7 FOR UPDATE");
    EXPECT_EQ(retry.Element(1).type, SQL_ELEMENT_RAW);
    EXPECT_EQ(retry.GetOrderingKeys(), (std::vector<uint64>{7}));
}
TEST(TransactionSnapshot, RetryKeepsOwnedBindingsAfterOriginalBatchCleanup)
{
    InspectableTransaction original;
    auto* statement = new PreparedStatementBase(42, 3);
    statement->SetData(0, uint32(123));
    statement->SetData(1, std::string("unchanged"));
    statement->SetData(2, std::vector<uint8>{1, 2, 255});
    original.AppendPreparedStatement(statement);
    original.Append("UPDATE example SET value=1");
    InspectableTransaction retry;
    original.CopyTo(retry);
    EXPECT_NE(original.Statement(), retry.Statement());
    statement->SetData(1, std::string("newer mutable state"));
    original.Cleanup();
    ASSERT_EQ(2u, retry.GetSize());
    EXPECT_EQ(42u, retry.Statement()->GetIndex());
    auto const& parameters = retry.Statement()->GetParameters();
    EXPECT_EQ(123u, std::get<uint32>(parameters.at(0).data));
    EXPECT_EQ("unchanged", std::get<std::string>(parameters.at(1).data));
    EXPECT_EQ((std::vector<uint8>{1, 2, 255}), std::get<std::vector<uint8>>(parameters.at(2).data));
    EXPECT_EQ("UPDATE example SET value=1", retry.Raw());
}

TEST(TransactionSnapshot, AdmissionLifetimeSurvivesEveryOwnedRetryAndReleasesAfterCleanup)
{
    auto lifetime = std::make_shared<int>(42);
    std::weak_ptr<int> observed = lifetime;
    InspectableTransaction original;
    original.Append("SELECT 1");
    original.KeepAlive(lifetime);
    lifetime.reset();
    InspectableTransaction retry;
    original.CopyTo(retry);
    original.Cleanup();
    EXPECT_FALSE(observed.expired());
    retry.Cleanup();
    EXPECT_TRUE(observed.expired());
}

TEST(TransactionSnapshot, RetryKeepsIdentityGuardBeforeWrites)
{
    InspectableTransaction original;
    auto* guard = new PreparedStatementBase(77, 1);
    guard->SetData(0, std::string("original-character-identity"));
    original.AppendPreparedGuard(guard);
    original.Append("UPDATE example SET value=2");
    InspectableTransaction retry;
    original.CopyTo(retry);
    original.Cleanup();
    ASSERT_EQ(2u, retry.GetSize());
    EXPECT_EQ(SQL_ELEMENT_GUARD, retry.Element(0).type);
    EXPECT_EQ(77u, retry.Statement()->GetIndex());
    EXPECT_EQ("original-character-identity", std::get<std::string>(retry.Statement()->GetParameters().at(0).data));
    EXPECT_EQ(SQL_ELEMENT_RAW, retry.Element(1).type);
    EXPECT_EQ("UPDATE example SET value=2", retry.Raw());
}

TEST(TransactionSnapshot, RetryPreservesEveryOrderingResourceWithoutDuplicates)
{
    InspectableTransaction original;
    original.AddOrderingKey(100);
    original.AddOrderingKey(200);
    original.AddOrderingKey(100);
    original.AddOrderingKey(0);
    InspectableTransaction retry;
    original.CopyTo(retry);
    EXPECT_EQ(retry.GetOrderingKeys(), (std::vector<uint64>{100, 200}));
}
