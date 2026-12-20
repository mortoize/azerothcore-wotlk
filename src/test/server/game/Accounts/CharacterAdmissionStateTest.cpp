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

#include "CharacterAdmissionState.h"
#include <atomic>
#include <barrier>
#include <gtest/gtest.h>
#include <thread>
#include <vector>

using namespace Acore;

TEST(CharacterAdmissionStateTest, EveryDelayedLoginMustFinishBeforeExclusiveAdmission)
{
    CharacterAdmissionState state;
    auto first = state.Share(42);
    auto second = state.Share(42);
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    AdmissionFailure failure;
    EXPECT_FALSE(state.Acquire(42, "operation", failure));
    EXPECT_EQ(failure, AdmissionFailure::Loading);
    state.Release(*first);
    EXPECT_FALSE(state.Acquire(42, "operation", failure));
    EXPECT_TRUE(state.Valid(*second));
    state.Release(*second);
    auto exclusive = state.Acquire(42, "operation", failure);
    ASSERT_TRUE(exclusive);
    EXPECT_FALSE(state.Share(42));
    EXPECT_FALSE(state.Valid(*first));
    state.Release(*exclusive);
    EXPECT_EQ(state.Size(), 0u);
}

TEST(CharacterAdmissionStateTest, DurableCustodySurvivesRuntimeLeaseAndAcceptsOnlyItsRecoveryOwner)
{
    CharacterAdmissionState state;
    AdmissionFailure failure;
    auto lease = state.Acquire(42, "escrow-1", failure);
    ASSERT_TRUE(lease);
    EXPECT_TRUE(state.Protect(42, "escrow-1"));
    state.Release(*lease);
    EXPECT_FALSE(state.Share(42));
    EXPECT_FALSE(state.Acquire(42, "other-operation", failure));
    EXPECT_EQ(failure, AdmissionFailure::Protected);
    EXPECT_FALSE(state.Unprotect(42, "other-operation"));
    auto recovery = state.Acquire(42, "escrow-1", failure);
    ASSERT_TRUE(recovery);
    EXPECT_TRUE(state.Unprotect(42, "escrow-1"));
    state.Release(*recovery);
    EXPECT_TRUE(state.Allowed(42));
    EXPECT_EQ(state.Size(), 0u);
}

TEST(CharacterAdmissionStateTest, LateCallbackCannotReleaseNewAdmission)
{
    CharacterAdmissionState state;
    AdmissionFailure failure;
    auto old = state.Acquire(42, "first", failure);
    ASSERT_TRUE(old);
    state.Release(*old);
    auto current = state.Acquire(42, "second", failure);
    ASSERT_TRUE(current);
    state.Release(*old);
    EXPECT_TRUE(state.Valid(*current));
    EXPECT_FALSE(state.Allowed(42));
    state.Release(*current);
}

TEST(CharacterAdmissionStateTest, AccountCapacityLeaseDoesNotStopOtherCharactersFromLoading)
{
    CharacterAdmissionState state;
    AdmissionFailure failure;
    auto capacity = state.Acquire((std::uint64_t(1) << 32) | 7, "transfer", failure);
    ASSERT_TRUE(capacity);
    auto otherCharacter = state.Share(91);
    ASSERT_TRUE(otherCharacter);
    EXPECT_TRUE(state.Valid(*otherCharacter));
    state.Release(*otherCharacter);
    state.Release(*capacity);
    EXPECT_EQ(state.Size(), 0u);
}

TEST(CharacterAdmissionStateTest, ConcurrentOperationsHaveExactlyOneWinner)
{
    CharacterAdmissionState state;
    constexpr unsigned contenders = 8;
    std::barrier start(contenders);
    std::barrier finish(contenders);
    std::atomic<unsigned> winners{0};
    std::vector<std::thread> threads;
    for (unsigned index = 0; index < contenders; ++index)
        threads.emplace_back(
            [&, index]
            {
                start.arrive_and_wait();
                AdmissionFailure failure;
                auto token = state.Acquire(42, std::to_string(index), failure);
                if (token)
                    ++winners;

                finish.arrive_and_wait();
                if (token)
                    state.Release(*token);
            });

    for (auto& thread : threads)
        thread.join();

    EXPECT_EQ(winners.load(), 1u);
    EXPECT_EQ(state.Size(), 0u);
}

TEST(CharacterAdmissionStateTest, SourceReferencesAllowPlayButSurviveUntilEveryEscrowFinishes)
{
    CharacterAdmissionState state;
    EXPECT_TRUE(state.Reference(42, "escrow-1"));
    EXPECT_TRUE(state.Reference(42, "escrow-2"));
    auto login = state.Share(42);
    ASSERT_TRUE(login);
    EXPECT_TRUE(state.Valid(*login));
    state.Release(*login);
    EXPECT_TRUE(state.Referenced(42));
    EXPECT_TRUE(state.Unreference(42, "escrow-1"));
    EXPECT_TRUE(state.Referenced(42));
    EXPECT_FALSE(state.Unreference(42, "different-escrow"));
    EXPECT_TRUE(state.Unreference(42, "escrow-2"));
    EXPECT_EQ(state.Size(), 0u);
}
