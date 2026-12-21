# Dark Nucleus: spawn engagement and target recovery

The Blood Prince Council Dark Nucleus could appear without a victim and remain stationary until a player damaged
it. The defensive AI had no initial combat/threat connection, and its victim-first update could not establish one.
The native summon callback now engages eligible nearby dungeon participants while its Keleseth owner is fighting.
It retains the existing defensive react state; the tank still collects the nucleus through a damaging attack.

The same AI also recovers a lost target and resumes chase after the target leaves Shadow Resonance range. A
same-target direct hit can restore an interrupted chase. Target selection uses native threat management without
Creature::SelectVictim's no-hostiles evade path: that path would reset the nucleus and refresh its decay aura when
its last tagged victim dies. Recovery runs on the existing one-second maintenance cadence even without a victim.
An inactive/dead/evading owner prevents acquisition. No shared creature AI, global threat or movement semantics change.

Channel interruption uses the native spell lifecycle instead of clearing UNIT_STATE_CASTING while a channel still
exists. Each nucleus retains its own caster-bound aura, and switching one nucleus cannot clear another's protection.
The existing self-damage/periodic-damage exclusion in tag handling remains; conflicting guide claims about DoT/AoE
fixation are not resolved by inventing a new rule in this scoped repair.

Keleseth's summon list, spell 71943 placement and 10–15 second event schedule remain. Spell 72980's self-damage and
the spell-data 75 second summon lifetime remain; retargeting does not reapply decay or extend its lifetime. These are
the installed 3.3.5a data/current core values, not newly claimed sniff-derived timings. Several nuclei can coexist.
No SQL migration, new configuration, Playerbots algorithm or Native Trade admission change is required.

## Source and attribution

- [ScriptDev2 original implementation](https://github.com/scriptdev2/scriptdev2/commit/7221bc4b93dff48271c9a90778850be0486aa0a2),
  michalpolko, signed off by Xfurry: Keleseth's newly summoned nucleus is put into zone combat.
- [cMaNGOS WotLK](https://github.com/cmangos/mangos-wotlk/blob/3d7766e20d9758472590646126d3b7a1fe727245/src/game/AI/ScriptDevAI/scripts/northrend/icecrown_citadel/icecrown_citadel/blood_prince_council.cpp)
  retains this initialization. This patch adapts it to the native child IsSummonedBy callback, after the owner's
  unchanged SummonList registration, so the owner GUID is also available for bounded recovery.
- [TrinityCore follow recovery](https://github.com/TrinityCore/TrinityCore/commit/27a59f3390b9af755bc36a4a951a6aaf91cd425d),
  authored by Exodius, with fix credit to Marosa and guidance by Kandera: target knockback/repeated pickup must not
  leave the nucleus permanently stopped. Existing AzerothCore-specific damage filters are preserved.
- The installed Spell.dbc, SpellDuration.dbc and SpellRange.dbc were compared by SHA256 with the decoded analysis
  snapshot; no relevant server spell override, rooted template row or linked spell was present in the read-only audit.

There is no sniff proving a unique random/nearest first-victim tie-break. Initial targeting follows native raid
combat/threat selection; it does not automatically assign every nucleus to the Keleseth tank or reuse bot MT flags.

## Validation and normal-client check

DarkNucleusLifecycleTest runs the production AI, native combat/threat/movement objects and actual Spell/Aura
processing. Its minimal spell records use the audited client data. Cases cover unhit spawn, direct tags, same-target
recovery, invalid participants, owner state, target death without decay refresh, out-of-range channel recovery,
independent caster auras and continued native periodic self-damage without a victim. These cases are mandatory in
the own-fork release regression list; they do not simulate a separate copy of the NPC policy.

Normal-client acceptance: ICC 10 normal with GM mode off, watch an unhit nucleus acquire/move, collect it from range,
move out of 15 yard range and verify resumed following, then observe HP loss, overlapping new summons and cleanup.
Repeat Mortoize MT/bot Keleseth-tank and Protection paladin MT/Mortoize Keleseth-tank. Existing Playerbots small-rank
tagging, pet/DPS protection and MT/Bomb/Vortex behavior must remain. No automatic boss/bind/save reset or live-stack
test is introduced by this repair.
