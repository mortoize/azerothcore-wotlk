# Spawn catalog contract

`ObjectMgr::GetSpawnEntryCandidates(type, spawnId)` returns an owned, sorted, unique list of nonzero
template entries for an existing physical spawn. A nonempty group entry list replaces the individual
list; a nonempty individual list replaces the base entry. The base is the fallback only when both
lists are empty. Creature and gameobject identities remain separate. Probabilities, chances and
group minimum/maximum counts govern runtime rolls, without pruning the declarative candidate list.

The physical spawn data is never rewritten to impersonate an alternative. A catalog destination is
a possible navigation target. Before interaction, consumers resolve the actual actor on the current
map and check its entry, alive/spawned state, service flags and reaction. Another rolled alternative
can make a declared service unavailable at that point.

## Revision and ownership

`GetSpawnDataRevision()` is an invalidation signal, not a synchronization primitive. Metadata mutation
and module rebuilding belong to the existing stable world phase, after map updates have joined.
Supported spawn/group/single-object and dependent template, quest-relation, vendor, trainer, loot and
battlemaster reloads invalidate derived catalogs. A new caller that changes relevant fields through a
mutable spawn reference must notify after its complete change. Runtime entry rerolls do not change
the possible-entry universe and therefore do not invalidate every module index.

Modules build replacement indexes locally and publish them only after a stable revision check.
Readers reject a dirty index instead of scanning or issuing SQL from the map thread. IDs and value
DTOs can survive a tick; borrowed index spans and native template/spawn pointers cannot survive a
reload. The generic core API has no Playerbot or Dungeon Master dependency.

## Paired module behavior

Playerbots uses all candidate entries for its active travel destinations, quest givers, flightmasters,
bankers, battlemasters, gathering nodes and new-pet source checks. Physical-spawn density is counted
by spawn ID; template alternatives do not fabricate additional mobs. Flightmaster keys include both
spawn and template entry. RPG decisions carry an epoch; an accepted native taxi can finish, while
walking targets expire. Gathering keeps its own target identity until its interaction cleanup runs.

Playerbot configuration reload runs on the world thread. In-game GM reload uses the existing world
operation queue and revalidates the original actor/session. Bulk account/character creation and
deletion run only during closed-realm startup, not during configuration reload. Disabled optional
battlemaster and gather indexes are cleared. Existing legacy quest helpers are not newly activated.

Dungeon Master rebuilds source and reference caches from all creature/gameobject alternatives while
retaining its map, event, difficulty, source minimum and loot reachability filters. Stored expedition
gear high-water values remain historical anti-abuse baselines; they are not rebased by a source reload.

Rebuild diagnostics report elapsed time only when a catalog is rebuilt. Acceptance receipts must
bind the actual data, source tuple and native binaries; a small fixture timing is not a world-load claim.
