# Generated encounter integration

This fork retains the **mod-playerbots Playerbot** core as its upstream. The APIs
below support isolated generated encounters without changing shared creature or
spell templates. Existing callers keep their previous behavior by default.

## Native reward policy

`UnitScript::OnBeforeKillReward(victim, killer, policy)` is an enabled hook called
once before the native kill reward path. `KillRewardPolicy` independently controls
experience, honor, reputation, quest/achievement/encounter credit, corpse loot/gold
and permanent instance binding. All channels default to enabled. The policy is
passed through `Player::RewardPlayerAndGroupAtKill` into `KillRewarder`.

A generated encounter can retain the native group/rested/pet experience path while
delivering its own durable loot. It must not also call `GiveXP` for the same kill,
or use the broad loot/reward-disabled flag when experience should remain enabled.
Death callbacks and creature AI cleanup still run when native credit is disabled.

`LootScript::CanGenerateCreatureLoot(creature, type)` separately vetoes native
corpse generation, pickpocket and skinning. The skinning check runs before profession
credit and before the corpse receives its skinnable flag. Already filled custom
corpse loot remains accessible through the normal loot window and group rolls.

## Commit-safe mail

The final optional argument of `MailDraft::SendMailTo` accepts a
`std::unique_ptr<MailDelivery>*`. With this argument, SQL is appended to the caller's
transaction and client publication is deferred. Save newly created attachments in
that same transaction. A null result means the send was vetoed: do not mark a claim
delivered. After a confirmed successful commit, call `MailDelivery::Publish()` on
the world thread. It resolves the recipient again and transfers ownership once.
Destruction after rollback frees staged objects without touching the database.

The existing default send path remains immediate. Deferred publication avoids
phantom mailbox items and notification before a durable reward claim commits.
During an in-flight login, a bounded GUID/ticket queue retains the committed payload
until ObjectAccessor registration. Query-holder cancellation only signals atomically;
the world loop releases cancelled payloads. Both client and headless login paths use
this lifecycle. The legacy immediate send still supports an explicit loading Player,
without retaining that pointer across a callback.

## Deferred talent reset

`Player::resetTalents(true, true)` defers the login-flag write and skips pet saving
and automatic offhand relocation. It rejects paid resets and characters with an
active or temporarily unsummoned pet before mutation. The caller must stage old
equipment first, perform its own validation and persist the full character in one
transaction. The normal trainer/login reset path keeps its previous defaults.

## NPC explanations

`PlayerMenu::SendGossipMenuText(guid, text)` sends a native NPC body separately from
menu actions. Bodies are session-scoped, bounded to 8192 bytes and explicitly sent
again on every display to refresh the client NPC-text cache. Matching client text
queries receive the current body; switching conversations or clearing/closing the
menu removes it. No global `npc_text` row is modified. Add only executable choices
with the existing gossip action APIs.

## Public mechanics and player AI

`PublicEncounterHazards.h` publishes already announced circle/cone telegraphs with
map/instance/caster identity and monotonic activation/expiry timestamps from
`uint64(GetTimeMS().count())`. The registry rejects invalid geometry, is bounded to
256 instance buckets and 128 hazards per bucket, removes expired hazards and is
thread-safe. `Active` includes an announced telegraph before its damage activation.
It never exposes future phases, random seeds or unannounced ability choices.

`SetCustomEncounterMode(map, instance, true)` marks one owned instance. Clear it on
teardown; this also clears that instance's hazards. Map destruction supplies a final
cleanup path. Publishers must remove caster hazards on reset/death/despawn. The
PlayerBots companion change suppresses native map strategies in this scope and
extends the existing AoE avoidance action to react to public hazard geometry.

## Assigned levels and spell roots

`Creature::SetUseAssignedLevelForTarget(true)` scopes fixed combat levels to one
creature even when its visual/template comes from a world boss. Ordinary world bosses
retain their target-relative level rule. This does not change shared templates.

`CreatureAI::CanUseNativeSpellDifficulty` defaults to true. An encounter AI that
normalizes its own approved spell roots can return false to stop map difficulty
remapping those roots into unreviewed spells. Other creatures, players and environment
casters keep native remapping. No shared `SpellInfo` is mutated.

## Validation boundaries

The complete worldserver and core/module GoogleTests are built together in the
deployment Dockerfile's local `test` stage. New protocol tests decode every native
NPC text record; geometry tests cover scope, timing, reset, invalid data and cones.
An actual 3.3.5a client remains necessary to verify the visual NPC cache behavior,
movement and encounter feel. No production service is restarted by these changes.
