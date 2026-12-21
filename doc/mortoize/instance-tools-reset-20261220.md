# Personal instance reset integration

This core change supports the Mortoize Instance Tools personal lockout purchase feature.
Permission `InstanceTools.Reset.Use` is 100003. The pending auth migration adds only an unoccupied definition;
existing grants, denies, inherited permissions and conflicting definitions are preserved. FeatureAccessMgr rejects
a missing or differently named definition. No ordinary account receives an automatic grant.

## Persistence contract

The paired module uses one CharacterDatabase transaction for an exact personal bind deletion, current gold snapshot
and immutable purchase receipt. Weekly quota guards read those receipts, including purchases made while unlimited.
Only numeric values and validated realm schema identifiers reach its dynamic SQL builder.

`TransactionBase::AppendGuard(string_view)` extends prepared SELECT guards to a configured custom schema.
It requires a nonempty result and rolls back the complete transaction otherwise. Cloning retains guard type,
text, ordering keys and shared lifetime. This does not change ordinary raw statements or prepared guards.

Runtime `PlayerBindToInstance` and persisted `PlayerUnbindInstance` writes now use the same per-character ordering
key as character/gold saves. An older asynchronous bind write cannot recreate a purchased-away lock after commit.
The paired buyer waits for the ordered worker's completion inside its thread-unsafe gossip selection request.
That opcode runs before map updates and CLI commands; no later action for that player can mutate its money during
the wait. Database latency therefore delays that world update. This is a low-frequency explicit NPC operation,
not an asynchronous wallet reservation or a background tick operation.

The module publishes its exact post-purchase gold and unbinds runtime state only after a confirmed commit or a
matching durable receipt readback. It never uses the void DirectCommitTransaction method as success evidence and
never retries an uncertain economic commit blindly.

If receipt readback cannot resolve a failed completion, `WorldSession::DisconnectWithoutSaving` marks the loaded
player state unsuitable for further persistence and requests deferred disconnection. Full character, inventory/gold
and gold-only save entry points honor that flag, including logout. It does not synchronously delete a Player from
inside a script callback. The opcode loop also stops before another queued gameplay action can use the stale state.
A subsequent login reloads the committed database state. Other sessions are unaffected.

## Other characters and native instance lifecycle

The module deletes only the buyer's precise character_instance rows and does not issue global instance/respawn
deletes. Core LoadCharacterBinds loads all character binds, including offline characters, into each save's player
list. Native cleanup therefore retains a save while another loaded bind exists or its instance map remains live.
Normal core cleanup handles a genuinely unreferenced instance after the runtime unbind.

The destination-instance policy is unchanged: a still-bound leader can take a reset buyer back to the old instance.
The paired UI explains this and never removes another character's bind to compensate.

## Verification

Mandatory tests include the dynamic-schema guard clone case and the real Player save-quarantine case.
Existing transaction queue, admission, save and module regressions remain required. The module adds native policy
tests, isolated MySQL tests executing its actual SQL builder, and English/Czech gossip flows with stable private
quotes. Its native database fixture is separate from all live schemas.

The stock SQL style checker requires DELETE before any INSERT. The guarded permission-definition INSERT
intentionally preserves a preexisting/conflicting definition instead of deleting it; native migration tests verify
idempotency and both ID/name collision cases. This one stylistic exception follows the existing DM/PB migration
pattern and is documented rather than weakening the permission-preservation behavior.

Source changes do not authorize deployment, and native client UI acceptance remains separate.
