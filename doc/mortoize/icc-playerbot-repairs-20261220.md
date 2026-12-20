# ICC and persistence repair candidate

This change addresses the reported missing Rampart trash, unreliable Gunship Rocket Pack setup,
Blood Prince Council bot duties, and the associated server-log errors. It is an unaccepted development
candidate on `fix/icc-playerbot-repairs-20261220`; no release or deployment is implied.

The paired Playerbots and profession module revisions are in [paired-modules.json](paired-modules.json).
The source bases were core `57cb2dc51d0b7575d939ad42a2439838714bf415`, Playerbots
`61f6a5f99c4cdc56a8f77a6f7f2b007991d64ece`, and profession services
`71a804d5e23162b4d1cf0377c3e826996658dade`.

## Behavior

- Rampart ambient fighters use their original spawn identity and geometry. Map-owned respawn events
  survive corpse inactivity, preserve the original spawn, and ignore callbacks for replaced corpses.
  Player kills retain their normal respawn rules.
- Gunship setup checks the native encounter state, a friendly Zafod on the same transport, and an
  actually equipped Rocket Pack before cannon and jump duties.
- BPC roles and bomb assignments share a 200 ms snapshot. Bomb ownership survives normal ticks and
  yields to a clear shooter after a blocked line of sight. Survival and support actions remain available.
  The MT controls Valanar/Taldaram; the Keleseth collector uses native direct damage to tag nuclei.
  Normal target selection and offensive area actions protect nuclei and unrelated bombs.
- Pet parent/spell/aura/cooldown saves share one transaction. Resource-keyed asynchronous transactions
  order overlapping owner, pet, item, loot and respawn writes without serializing unrelated resources.
  Direct commits and separate module pools do not acquire a universal ordering guarantee.
- The characters migration adds an independent quest acceptance key, microsecond timestamps, and a
  nonunique loot-container index. Bot quest acceptance and discarding use the same eligibility policy.
- MySQL error 4031 follows connection-loss recovery. Profession pools receive keepalive calls, and
  failed pre-mutation login reads retry with bounded backoff and session validation. Uncertain writes
  or commits are never automatically repeated by that login scheduler.
- Captain death text groups, two SmartAI TALK speakers, and pet movement initialization are corrected.

## Verification on 2026-12-20

An isolated Clang 21 build compiled and linked `authserver`, `worldserver`, static scripts/modules and
`unit_tests`, including the paired modules and the existing runtime module set. It used a separate
out-of-source build volume with a copy of an earlier build as a cache. Exact source archives and hashes
were retained outside the repositories. This was not a cache-free build. Archived source metadata in the
verification binaries is not a release identifier.

- Native regression run: 7,130 passed, zero failed, 5,479 skipped and one disabled. All 134 required
  regressions passed without skips, including the new ordering, clone, BPC and login-retry cases.
- Native profession run: all 55 passed without skips, including nine real MySQL tests and four real-data
  catalog tests. Its database was the disposable `profession_services_test`, with no production records.
- Portable profession tests: 42 passed with ASan leak detection and UBSan. BPC policy: nine passed with
  the same sanitizers. Changed C++ translation units passed separate native `-Werror` checks.
- C++ codestyle, changed-range formatting and whitespace checks passed in all three repositories.
  Untouched `mod-fastforward` and `mod-instance-tools` still emit existing build warnings.
- Both new SQL migrations passed targeted style checks and isolated MySQL migration checks, including
  preservation of existing quest/loot rows and repeated world import. The complete SQL style run still
  reports pre-existing diagnostics in `rev_1797151222092399402.sql` and `rev_1797152957685820041.sql`.

The first build found a missing Lady Deathwhisper spacing declaration; it was restored before the
successful build. The first profession catalog setup lacked two empty DBC override tables; their canonical
schema was loaded before the successful rerun. Neither failed attempt is counted as a pass.

## Acceptance and deployment boundaries

Normal-client ICC 10 normal acceptance remains necessary for both reported MT/Keleseth role arrangements,
real bomb hits and elevation changes, reassignment after death/LOS loss, overlapping vortex/flame/bomb duties,
Rocket Pack preparation and Rampart persistence after unload/reload. Measure bot performance before and
after through the normal `playerbot pmon` path; no measured performance improvement is claimed here.

A newly spawned nucleus may stand until directly damaged. The user's successful nearby direct hit does
not establish what happens after a distant hit. No speculative forced movement was added to the core;
successful distant damage followed by native chase still needs a targeted runtime check.

Already persisted long Rampart respawn timers are not cleared by the source fix. Any later repair must
target the affected instance/spawns after backup, preserving player kills. The new binary's quest tracker
statements require the new characters schema, so migration and binary deployment must be coordinated.
User acceptance precedes own-base integration and versioned releases. Deployment is a separate action.
