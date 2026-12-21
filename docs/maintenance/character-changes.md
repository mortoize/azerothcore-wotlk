# Character identity changes

Native creation, deletion, rename, customization and race/faction changes share a world-thread
coordinator. Explicit GM rename, deleted-character restore and dump import also participate.
It reserves the account, character GUID and normalized destination name before enqueueing SQL.
Character admission and Portal Trade protections still apply. Manual cache commands refuse busy identities.

The coordinator retains metadata and admission tickets, without retaining a Player or WorldSession.
Only an acknowledged character commit publishes the cache. Session replies and OnPlayerCreate remain
owned by the original session; disconnecting cancels those notifications without losing global completion.
The session destroys a pending creation Player while its session members are still alive.

The final save of an online human GM-rename target and the rename execute in one transaction on the
GUID's ordering lane. Managed headless characters and retained offline sessions must finish their owning
logout lifecycle first; the command returns busy until that finishes. It does not take ownership of their sessions.
Legacy synchronous delete and dump interfaces wait for the same ordered worker queue and a real commit result.
Assigned dump IDs are consumed before enqueueing, including when a later commit fails or becomes uncertain.

Main character DML, cache publication and successful replies follow this contract. Existing pre-delete
hooks and guild/group/pet housekeeping retain their existing timing; this is not an atomic transaction
across every gameplay manager. No compensating character deletion runs after an Auth error.

## Character counts

After a committed create/delete/import/restore, the current realm's count is recomputed from an always-row
characters COUNT and written as an absolute Auth value. The account mutation/capacity reservation remains
until that write is acknowledged. Normal login of an already committed character remains available.
Query failure never becomes zero; values above the Auth column's range remain unresolved.

All native recount requests use one coordinator, monotonically increasing generations and account ordering
keys. A stale query cannot enqueue a count write. A known failed count write can be retried under its fence.
An uncertain Auth writer stops automatic repair and disables new native identity changes: an old writer
could otherwise commit an obsolete value after a later update. A subsequent matching read or successful
write alone does not establish that the old writer has closed.

Native creation capacity uses actual local character rows plus other realms' recorded counts. The current
realm's old Auth drift cannot create extra capacity. The paired Playerbot bulk bootstrap uses the same
acknowledged character save, cache publication and absolute Auth count write. It remains startup-only,
with the realm closed; running it concurrently with native character creation is unsupported.

`CommitDirect` reports the character transaction outcome. A synchronous caller which also requires the
Auth recount must check the operation's `IsComplete()` state before continuing. A committed character
with an unacknowledged count remains protected; the Playerbot bootstrap refuses startup in that case.

## Uncertain transaction recovery

A failed START, DML, guard and COMMIT have distinct detailed results. Deadlock retry stops immediately
after a non-deadlock or uncertain result. An uncertain character COMMIT retains its reservations and
disables new native identity changes. The world coordinator periodically checks only positive identity
witnesses, with bounded asynchronous work. A fresh GUID, changed name, validated removed login flag,
unlink archive or restored identity can establish the expected committed state. An absent row never proves
a hard delete or rollback, and a timeout never releases an identity fence.

Recovery requiring negative evidence is an operator procedure. Before a controlled restart:

1. Preserve the error log, operation/account/GUID, database connection ID and both original/rollback errors.
   Identify which database server and process incarnation owned the connection; an ID alone can be reused.
2. With the applicable deployment authorization, quiesce every writer to the affected databases, including
   world/auth processes, module workers and administrative connections. Prevent reconnects and new writers.
   Do not infer server-side session closure from a lost client socket or an empty client queue.
3. Verify that every old writer and open transaction has ended on the database server. Use fresh independent
   database connections after this verification. Preserve a consistent backup and the existing module journals.
4. Inspect each affected full character identity and its related transaction data. Repair Auth counts from
   the actual characters rows for the affected realm, preserving the other realms. Verify the repaired rows.
   A character which committed remains present even when its original client received a failure response.
5. Only after the closed-writer and data checks, perform a controlled restart, then verify the cache, counts,
   reservations and login before reopening admission. Existing durable module custody/protection rows are
   not stale native-operation records and must not be deleted to clear this coordinator.

There is no automatic writer KILL, timeout release, transaction replay or new durable character journal.
Source publication does not authorize applying this procedure to a running realm.
