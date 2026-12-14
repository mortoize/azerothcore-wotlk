# Paired upstream synchronization candidate

The primary upstream remains `mod-playerbots/azerothcore-wotlk`, and the Mortoize
default branch remains `Playerbot`. AzerothCore is an additional fix source. The
GitHub fork relationship and Playerbots support are retained. For local Git use,
`origin` names Mortoize, `upstream` names Playerbots, and `azerothcore` names the
original project.

The core preserves the Mortoize `Playerbot` history and merges Playerbots core
staging `f4846ee9279b4635b29f55a418b176d69b8d35aa`, then AzerothCore master
`3798e338d9ca786b8af74a2a9a81dea645d936c4`.

`paired-modules.json` pins the eight reviewed module versions. Playerbots includes
the two upstream companions `fe3b7ee3800ec78de450bc0e5e1aa11aba2f4c67` and
`e8f59f399b078d6a7492f506c67f14f001058fba`, adapted to retain Mortoize inventory
listing and queued-operation authorization. The remaining modules retain their
previous release versions.

Merge resolutions retain both loot-inspection APIs, deferred talent-reset
persistence, socket-gem policy hooks, tracked logout, mail-ticket cancellation,
and the upstream quest-level hook and rejected-packet logging. Razorscale harpoon
handling moves into its existing GameObject AI so validated report-use clicks
reach it with the current lock 1635 data.

The paired Linux CI checks all eight pinned modules with Clang and GCC, including
a build without precompiled headers. GoogleTest XML must contain successful,
executed results for every name in `mortoize-required-regressions.txt`.

## Database acceptance

Apply the upstream SQL updates to an isolated copy first. The
`2026_12_08_04.sql` migration renames and converts the race/class columns in
`playercreateinfo`, `playercreateinfo_action`, and `playercreateinfo_item` to
32-bit masks. Review identifiers above 32 and zero-valued action rows beforehand;
the migration removes the latter. Keep a complete database backup: reverting only
the binary is insufficient after this schema change.

The changed auth update `2026_09_27_00.sql` must be checked with the actual updater
redundancy and rehash settings, including the four uptime columns. Preserve
upstream update filenames, bodies, authors and hashes.

Native acceptance includes trade offer versions, resurrection delay, valid loot
votes, petition/guild operations, LFG, harpoons, Oculus vehicle exit, and the
Mortoize mail/FastForward/Dungeon Master persistence and access cases. Automated
builds and a successful server startup do not establish native gameplay
acceptance. This candidate is not a deployment or a release. Neither upstream
receives a pull request.
