# Generic offline character admission

CharacterAdmissionMgr is inactive by default. A native coordinator can activate it, register persistence checks,
and obtain shared load/account-change tickets or exclusive character/account leases. No product names or module
flags are part of the core API. Unknown/pending writers refuse admission rather than assuming an offline flag is safe.

LoginQueryHolder owns load tickets through asynchronous completion. Player load/reconnect and identity/capacity
handlers recheck protection. Persistent character protection denies login; source identity references deny deletion
or ownership change while permitting ordinary play and mail. Multiple outstanding references have independent owners.
Account-capacity protection denies create/delete/transfer/recount but permits another character's login. Technical
account protection denies all of its logins. Ticket generation/lifetime prevents stale callbacks releasing new work.

TransactionBase::KeepAlive retains tickets through queued execution, transaction copy and actual SQL completion.
Ordered character/item saves and a prepared locking barrier let native consumers acknowledge the real save boundary.
Separate module pools still require participating registration and retained leases; pool-local ordering is not a
cross-pool barrier. Native mail script veto is evaluated before accessing the effective transaction's ordering keys.

Read-only Item::LoadForInspection shares deserialization with ordinary Item loading but never repairs database state.
Unsupported/lossy records are refused for an offline caller to handle explicitly. Normal Item loading retains repair.
The LK script exposes its current phase read-only; encounter timing is unchanged by that accessor.

Native verification includes8 actual LoginQueryHolder admission tests,6 state tests, transaction clone lifetime,
existing mail-veto regressions and full suite 7190 passes with 158 mandatory passes.5479 cases skipped and 1 disabled
are not counted as passes. Native worldserver/unit_tests linked; runtime client acceptance remains separate.
