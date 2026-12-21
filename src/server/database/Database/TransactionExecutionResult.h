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

#ifndef TRANSACTION_EXECUTION_RESULT_H
#define TRANSACTION_EXECUTION_RESULT_H

#include "Define.h"

enum class TransactionOutcome : uint8
{
    Committed,
    NotCommitted,
    Indeterminate
};

enum class TransactionPhase : uint8
{
    NotStarted,
    Start,
    Statement,
    Guard,
    Commit
};

enum class TransactionFailure : uint8
{
    None,
    Empty,
    Cancelled,
    StartFailed,
    StatementFailed,
    GuardRejected,
    GuardQueryFailed,
    CommitFailed,
    BrokenPromise,
    Unexpected
};

// NotCommitted assumes transactional DML only: no DDL or autocommit side
// effects. Indeterminate never permits replay or the release of identity
// reservations.
struct AC_DATABASE_API TransactionExecutionResult
{
    TransactionOutcome Outcome = TransactionOutcome::Indeterminate;
    TransactionPhase Phase = TransactionPhase::NotStarted;
    TransactionFailure Failure = TransactionFailure::Unexpected;
    uint32 ErrorCode = 0;
    uint32 RollbackErrorCode = 0;
    uint32 Attempts = 0;
    uint64 ConnectionId = 0;

    [[nodiscard]] bool IsCommitted() const { return Outcome == TransactionOutcome::Committed; }
    [[nodiscard]] bool CanRetryDeadlock() const;
};

enum class TransactionRetryMode : uint8
{
    Asynchronous,
    Direct
};

#endif
