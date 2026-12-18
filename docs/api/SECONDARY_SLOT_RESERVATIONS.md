# Secondary equipment slot reservations

## Project-owned inventory

`dluma.std.new_owned_secondary_inventory(session, capacity)` creates four
secondary slots and a backpack in Lua for one project session. Pass a session
ID and an optional capacity of 1–256 item instances (default 256). Equipped,
carried and displaced items all count toward that limit. A project can use
this store when it owns every operation that changes those items.

```lua
local inventory = assert(dluma.std.new_owned_secondary_inventory("training"))
local original = assert(inventory.give("knife", 2, "condition=137"))
assert(inventory.equip(4, original))
local owner = inventory.new_owner()
local slot = assert(owner.controller(4))
assert(slot.claim("training_wand", {use_policy = "unlimited"}))

local moved, issue = inventory.move(4, 1)
assert(moved == nil and issue.code == "secondary_slot_reserved")
assert(inventory.use(4).consumed == false)
assert(slot.release())
assert(inventory.snapshot().slots[4].instance_id == original)
assert(owner.close())
```

| Operation | Behavior in this store |
| --- | --- |
| `give(id, quantity, payload)` | Returns a new instance ID in the backpack. The optional payload is an opaque byte string for item-specific data. |
| `equip(slot, instance_id)` | Equips a backpack instance and returns any previous occupant to the backpack. |
| `move(from, to)`, `unequip(slot)`, `drop(slot)` | Move swaps the two slots. Unequip returns the item to the backpack. Drop removes it. Each rejects a reserved source or destination before changing either item or the inventory revision. Equip also checks its destination. |
| `use(slot)` | Returns the item's ID, instance ID, remaining quantity and whether the use consumed one. Unlimited use applies to the reserved instance. Ordinary copies of the same item still consume a charge. |
| `snapshot()` | Copies the session, revision, equipped slots and backpack. Item records contain `id`, `instance_id`, `quantity` and `payload`. |

Keep the owner handle for the lifetime of its reservations. Its controller
retains the displaced instance, including its quantity and payload, across
replacements. Releasing twice restores it once. Call `owner.close()` on
teardown to return everything that owner still holds.

`inventory.checkpoint(id)` captures equipment, backpack and reservations
together and returns an opaque token. Only the most recent capture is
available. For a Continue implemented by the project host, supply that token
and a positive, increasing sequence to `inventory.continue_from(token, sequence)`.
A new sequence restores the captured records and returns `true, nil, true`.
Replaying the same receipt returns `true, nil, false` and preserves subsequent
actions. Restoration issues no new item. Closing an owner invalidates any
capture that retains its reservation. These tokens live in the current Lua
session. Revisiting a named checkpoint after capturing another creates a new
token, even when both visits have identical equipment. Run the same store and
controller in the [interactive example](../../examples/owned-secondary-inventory/README.md).

## Stock Player Inventory

The public Player service exposes no pre-change decision for moving a
secondary between slots, dropping it, unequipping it, or equipping a
replacement over it. It also lacks an equipped-instance ID, an atomic
reserve/release operation and a same-map checkpoint restoration receipt.
The authored Workshop `give weapon` action grants an item by definition.
`move_inventory` transfers a whole inventory. Neither supplies a slot,
an exact equipped instance, or a per-action veto.

In a separate Player check, the equipment wheel showed different item names
and quantities after normal Inventory actions. The supported XUI property
reader returned zero for the sampled wheel and selected-ammo digit children
and the authored placeholder for the name. While Inventory was open, named
Inventory document and quick-slot row lookups returned `not_found`. Those
reads do not currently provide an equipped-slot snapshot.

### Authored item-equip restriction

The stock `player control` quest action can block equipping a named item
from the backpack. Player verified this with stock Firecrackers and a
project-authored Trial Wand. While the wand rule was active, pressing Enter
could neither equip the wand into empty slot 4 nor swap it into occupied
slot 4. Five ordinary knives could still be unequipped and re-equipped.
Clearing the rule restored the wand's Equip and Swap actions.

The rule checks the incoming item definition. An already-equipped wand
could still be unequipped, dropped or displaced by ordinary knives.
Stock Inventory exposes no reservation handle or block-status query.

Generate one quest per item rule. For example, from the checkout root run

```powershell
python tools/generate_item_equip_rule.py --map example --quest Quest_ItemRule --item MyThrowable --output item_rule_quest.xml
```

Place the generated XML in the Workshop project's quest directory. Start
`Quest_ItemRule` at `ReadyItemEquip` using the project's normal Workshop
quest stage mechanism. Once the quest is active, a project- or map-scoped
Lua mod with `quest.write` can select either stage through the existing
quest API.

```lua
local function block_item()
    return dluma.quests.advance_to_phase("Quest_ItemRule", "BlockItemEquip")
end

local function allow_item()
    return dluma.quests.advance_to_phase("Quest_ItemRule", "AllowItemEquip")
end
```

A successful return means the transition was queued. The action has no
public confirmation or readback of the block state. The initial stage and
each action end at a semaphore so an author can request the next transition
when appropriate. The generator refuses to overwrite an existing file.

In the disposable Lab, normal Inventory moved two wands into slot 4 in one
swap, allowed Unequip, and allowed dropping one after re-equipping them. Two wand casts kept
the count at two before that drop. One ordinary throwable use reduced its
stack from three to two. After death-menu Continue in the same map, the log
contained one Ward equipment grant. In a separate run a manual swap returned
one seeded knife to slot 4 with its displayed damage and value intact. The
menu exposed the counts and stats. Automatic return and immutable native
instance identity remain unverified.

## Reusable Lua controller

`dluma.std.new_secondary_slot_controller(adapter, slot)` binds one of the
four secondary slots to a caller-scoped inventory adapter. The controller
uses fresh reads for `snapshot`, `claim`, `replace`, and `release`. A repeated
claim of the same owned item and policies succeeds without a write. A
foreign reservation yields a conflict. `close()` retires the Lua controller.
Call `release()` while the inventory is still live to restore displaced gear.

Pass the revision returned by `snapshot()` when an action depends on the
observed item or reservation. The conditional forms are
`claim(item_id, options, revision)`, `replace(item_id, revision)`, and
`release(revision)`. A changed revision returns `secondary_slot_revision_changed`
before writing. The adapter still compares the session and revision at commit.

| Adapter method | Contract |
| --- | --- |
| `read_secondary_slot(slot)` | Returns copied `session`, `revision`, optional `item` and optional `reservation`. The item gives `id`, `instance_id`, and `quantity`. A reservation gives `id`, `owned`, `use_policy`, `count_display`, and the optional `displaced_instance_id`. |
| `apply_secondary_slot(slot, session, revision, request)` | Atomically compare the observed session and revision, then apply `claim`, `replace`, `release`, or `restore`. Return `true` after commit or `nil, error`. The inventory that owns the records checks ownership and exact item identity before mutation. |

After a confirmed claim, replacement, or release, the controller reads a
newer slot revision in the same session. It checks custody of the previous
instance on claim, reservation continuity on replacement, and return of the
displaced instance on release. The slot must be empty after releasing a
reservation that displaced nothing. A contradictory view returns
`secondary_slot_mutation_unverified`. The inventory adapter remains
responsible for retaining condition, modifiers, and quantity in escrow.

On an authoritative checkpoint capture, the adapter may include `checkpoint`,
an immutable identity for that captured state. `capture_checkpoint()` returns
an opaque local token for the latest such checkpoint. A repeated identity
with different equipment is rejected. On native Retry, the adapter must
publish `restored_checkpoint` and a positive, session-scoped `retry_sequence`
that increases for each confirmed restoration. `restore_checkpoint(token)`
requires both to match the captured checkpoint and loaded session. After an
adapter reports a successful restore, the controller re-reads that same
receipt and compares the item instance, quantity, reservation and displaced
instance with the capture. Only a matching result consumes the sequence.
Duplicate notifications leave later changes alone. A fresh sequence can
restore the captured tier through one guarded transaction.

Adapters that reuse authored checkpoint names can supply a positive
`checkpoint_capture` number for each capture and the matching
`restored_capture` on Continue. The project-owned store supplies both, so
returning to the same named location cannot apply an earlier visit's
progression.

Pass `capture_checkpoint(checkpoint_id)` when a project has an authored
checkpoint ID. Both controllers require that exact ID in the trusted slot
snapshot before capturing. A mismatched ID leaves the previous token in place.
An authored phase argument can select the expected ID, and the adapter still
supplies the capture and Retry evidence.

When the host supplies a Retry sequence, pass it as the second argument to
`restore_checkpoint(token, retry_sequence)`. The slot and project controllers
check it against the adapter. The project coordinator also pins the sequence
it passes to the slot restore and verification reads. A newer receipt cannot
be substituted for the one already being handled.

The backend must retain exact displaced items, enforce locks and use policies,
and validate captured escrow during a restore. An uncertain return can follow
a native commit. The backend must make Retry idempotent for the same session,
checkpoint, and Retry sequence. Read the slot again before deciding what is
still needed. Lua memory or a sampled alive flag cannot attest checkpoint
identity or item custody.

## Restore project progression with the same Retry

`dluma.std.new_project_retry_controller(slot, progression)` binds the
secondary-slot controller to an author-owned progression snapshot. At the
host's confirmed checkpoint, `capture_checkpoint()` returns an opaque token
for both snapshots. It stays in Lua memory for the loaded map session.
Pass that token to `restore_checkpoint(token)` after the adapter confirms
native Retry of the same checkpoint.

| Progression adapter method | Contract |
| --- | --- |
| `snapshot()` | Returns a copied `{revision, data}`. `revision` is a nonnegative integer and `data` is a nonempty encoded state of at most 4096 bytes. Include the rank, points, and any author-owned quest grant state that needs restoration. |
| `restore(expected_revision, data, receipt)` | Atomically restore that Lua state if the observed revision still matches. The receipt identifies the `session`, `checkpoint`, and `retry_sequence`. Return `true` after applying the data or `nil, error`. Restoring state must never call a purchase, grant an item, or advance a quest. |

The coordinator restores the slot first and checks it with
`slot.verify_restored_checkpoint(slot_token)`, a fresh read of the owned
equipment and consumed Retry receipt. It verifies the same revision again
after reading progression and before saving it. The two adapters remain
separate transactions. If one step succeeds and the next fails, a subsequent
explicit request can finish the same Retry while the verified inventory
revision and observed progression are still current.

`restore_checkpoint` returns `true, nil, true` when it completes a new Retry,
and `true, nil, false` for an already completed receipt. The repeated receipt
performs no writes, even if later actions changed Magic or equipment. This
lets an author run follow-up work only on completion. `close()` retires the
coordinator and its in-memory token.

Only the native inventory adapter can attest that Retry and the slot state
belong to the captured checkpoint. The coordinator does not use the Lab
floor-recovery callback as that signal.

The Lab supplies a progression provider through `story.retry_provider()`.
Its snapshot contains the story reveal, Ward ranks and XP, points, and the
Ward grant acknowledgment. Restore writes the same project progress record
that normal play uses. The Magic rank reads visibility from that state, and
restoring it performs no purchase, quest advancement, or grant callback.
The offline fixture exercises this path with a simulated inventory receipt.

## Proposed native Lua contract

Expose the four secondary weapon slots in the same order as the stock Inventory
screen. Mesmerized can choose slot `4`, grant a reservation from a learned-skill
callback, and map its ranks to item IDs declared in its inventory script.

| Proposed operation | Result |
| --- | --- |
| `dluma.player.get_secondary_slot(slot)` | Returns a copied slot snapshot with the item, quantity and reservation status, or a structured error. |
| `dluma.player.reserve_secondary_slot(slot, item_id, options)` | Places an instance of the declared item, preserves any displaced instance and returns an owner-bound reservation handle. The mod supplies its selected `options.progress_slot`. It may explicitly request `options.use_policy = "unlimited"`. Repeating the same request returns the existing reservation. |
| `dluma.player.replace_secondary_slot(handle, item_id)` | Upgrades the reserved item in place. A failed replacement leaves the prior item and reservation intact. |
| `dluma.player.release_secondary_slot(handle)` | Removes the mod-issued equipment and restores the displaced instance. A busy slot or restoration failure leaves the reservation recoverable. |

Use opaque handles tied to the caller, current player and map generation.
Authorize mutations through the inventory service and validate item IDs against
the active project's declarations and supported equipment class. A second mod
cannot replace or release another mod's reservation. The calling mod owns its
skill names, rank thresholds and item choice.

## Engine and save contract

- Prove the four native indices against the actual Inventory screen. Identify
  the exact item instance and establish how the game restores it after death
  and checkpoint Retry in the same map session.
- Retain a pre-existing slot item with its quantity, condition and modifiers.
  Reserve, upgrade and release each need a native transaction that preserves
  both items if a step fails. Release restores the exact displaced item and
  clears its saved reservation in the same transaction. A retry reads the
  slot again and uses a handle for the current generation. Confirmed absence
  of a reservation makes a repeated release a no-op.
- Apply the reservation at the native mutation boundary. Check move, swap,
  unequip and drop in the stock Inventory with keyboard and controller. Keep
  ordinary use available and observe how a consumable behaves at zero quantity.
- Reconcile a persisted reservation against the native inventory before it
  becomes actionable. Namespace it by project identity, project slot and mod
  owner. Treat handles as transient and return a new one after reconciliation.
  Keep pending operations recoverable after an interruption. Evidence must
  distinguish a missing item, a foreign item and an already applied upgrade.
- Play the stock denial cue only after identifying the sound used by the native
  rejection path. The stock audio definitions contain `blocked_slot` in
  `main_menu_00`. The exact secondary-slot trigger for that cue is unverified.

## Unlimited use

The default use policy is `stock`. The optional `unlimited` policy belongs to
the reservation. The engine must match the current player, project, mod owner,
slot and exact item instance before applying it to a cast. Replacing the item
transfers the policy only as part of a successful reservation transaction.
Releasing the slot restores the displaced item's stock behavior.

Require a native path that creates the normal cast while leaving the reserved
instance and its quantity intact. A larger starting stack or a refill after
consumption fails that contract. Other instances of the same item definition,
ordinary throwables and other projects keep stock consumption. Reject an
unlimited reservation if the engine cannot honor the policy for the item.

The count presentation is independent. The stock HUD has ammo controls in
`HudEquipmentSelection/G_0` through `G_3` and a separate selected-equipment
indicator. Stock menu assets contain an infinity image in a group-header
template. A presentation adapter needs to identify the rendered item before
hiding its count or attaching an infinity marker. Leave the default count
visible until the adapter can make that distinction in Player. Mesmerized owns
the final Magic name and artwork.

Validate unlimited use through repeated successful Player casts, checking the
same instance and quantity after each cast. Repeat with an ordinary throwable
and a separate unreserved instance of the opted-in item. Each must consume
normally. Run the same checks after an upgrade, release, and same-session
checkpoint Retry. Verify any supported count presentation as a separate check.

## Disposable prototype

The usable stock throwable is `DevRightHandofgloVA`, item ID `423`. Its English
label is **Right ball of gloVA**. `Craftplan_DevRHofgloVA`, ID `344`, is the
blueprint for it. The item declaration is in
`Data0.pak:data/scripts/inventory/inventory_special.scr` at line 5057. An
authored custom-map starting kit can use the stock item directly.

```text
Item("DevRightHandofgloVA", 3);
```

### Authored grant and casting in Player

A Workshop throwable declared with `ItemType(ItemType_MagicWandThrowable)`
and `AnotherItemToThrow("DevRightHandofgloVA")` can use the stock projectile
definition. The disposable trial granted this launcher with a native quest
`give weapon` phase after Ward was learned. Stock Inventory filled the only
empty Equipment row, row 4, while keeping the three occupied rows. Two
separate casts produced visible effects and the launcher count stayed at two.
Throwing the stock item directly reduced its stack from three to two.

With all four rows occupied, the same authored reward went to the backpack
and left every equipped stack unchanged. A manual Inventory Swap put the
launcher in row 4 and moved the three existing knives into the backpack.
In the empty-slot trial, ordinary Unequip also moved the launcher to the
backpack. These are stock Inventory actions. Automatic reservation and
restoration, move and drop rules, and tier replacement still require an
owned-slot adapter.

### Limits of authored tier replacement

The shipped `data/quests/_underlay/questeditorconfig.scr` gives `give-weapon`
an item ID and count. Stock `bring item` phases are NPC hand-ins by item type and count.
`move_inventory` selects whole `Main`, `Storage`, or `Locked` inventories.
None of those operations identifies the equipped item instance in row 4.
Combining an item hand-in and a grant offers no verified atomic swap or slot
guarantee. In the scanned stock throwable declarations, all 298 explicit
`EquipmentSlot` values were `0`. The field has no verified row-4 mapping.

### Same-session recovery

The same trial reached an authored checkpoint before Ward. Normal death and
continuation kept the current quest completion, learned rank and equipment
in the same map generation. The checkpoint marker did not replay and the
pre-Ward state did not return. In a separate trial, the checkpoint targeted a
distinct authored spawn. Both spawn positions were readable, but Continue
placed the player at the map origin below the floor, where they began falling.
That trial used hand-authored quest XML. A separate trial used a Workshop
quest hub with `InitialAvailability()` and `Respawn()` and no quest checkpoint
phase. Continue also placed the player below the floor in that fixture. These
observations do not establish a general engine limitation or a working Retry
route for the authored destination. A public recovery adapter still needs a reliable
checkpoint-restore notification identifying the restored state. A sampled
alive transition alone cannot identify a checkpoint or authorize an item grant.

One private flat-Lab trial used that alive transition plus two copied
below-floor position samples against a recorded MapStart marker. It requested
one re-entry into `WardGranted`, whose semaphore holds before the reward.
The player recovered to the floor and could move and cast in the same map
generation without a new grant. The earliest post-request sample was still
below the floor. Later position samples confirmed the landing. This fallback
left Ward and Inventory at their current state. It established neither
native checkpoint rollback nor a general rescue rule for authored maps.
The packaged flat Lab now uses that guard once per observed death. A second
Player run verified two landings in the same map generation, one Ward award,
and a cast from slot 4 after the second recovery.

Acceptance calls for an occupied slot 4, three unchanged neighboring slots, a
successful attack, denied stock Inventory mutations, one in-place upgrade, and
one restoration on release. Check recovery after normal death and checkpoint
Retry in the loaded map, including the expected rank, quest grant, and
equipment. Save or backend failures must preserve the original item and
prevent a duplicate grant.
