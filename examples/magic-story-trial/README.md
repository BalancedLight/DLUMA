# Magic Story Trial

This disposable project example uses the Lua skill registry and a project-owned
progress slot. It waits for the authored `MagicReveal` quest phase, then grants
125 Magic XP and one point. Ward requires Spark and costs one point per rank.
The authored first Ward lesson spends that point and requests the
`WardGranted` quest phase.

## Stage the trial

From the repository root, stage the current authored payload in a new
directory for offline validation.

```powershell
python tools/stage_magic_story_trial.py "<new staging directory>"
```

This generates the Lua package lock and checks the nine quest routes against
the supplied XML. The strings and wand declaration are under `authoring/` for
merging into the host project's scripts. The payload needs a compiled Lab map.
Generate the sidecar again at the final project path because it records the
locations and hashes of the PXSL and XML.

1. Use a disposable Developer Tools project with a compiled `dluma_api_lab`
   map listed in `data/campaign_custom_workshop.scr`.
2. Copy `main.lua`, `trial.lua`, `mod.dluma.json`, `equipment_preference.lua`,
   `magic_equipment.lua`, `equipment_tiers.lua`, `floor_recovery.lua`,
   `skills_view.lua`, and `../api-lab/magic_story.lua` into
   `data/scripts/lua/project/example.magic-story-proof/`. Generate and verify
   the package lock with `tools/validate_mod_package.py`.
3. Put the PXSL and quest XML from `quest/` in `data/quests/dluma_api_lab/`.
   Put the invoke script in that directory and in `data/maps/dluma_api_lab/`.
   Copy the trial strings into `data/texts_steam_workshop.scr` using the
   project's Workshop text encoding.
4. Copy both `Item` blocks from `inventory/trial_wand.scr` into `main()` in the
   project's `data/scripts/inventory/Inventory_Gen_workshop.scr`. Keep the
   existing import and other declarations. Both trial wands refer to stock
   assets by name and use their own item IDs.
5. Compile the quest with the `call-mod` authoring integration. For the
   supplied XML, use `tools/dluma_quest_phase_authoring.py` with `--source`,
   `--output`, `--project-root` and `--validate-existing-output` to emit the
   sidecar. Ship that sidecar beside the quest XML in the disposable project.

## Check progression

Launch `dluma_api_lab` and check the `Magic Story Trial` lines in `dluma.log`.
The primary slot registers `lab:magic-story` as a hidden project rank at level
1, with Spark learned and zero points. The Session 1 reveal makes the rank
visible in the Lua registry.
The reveal raises Magic to level 2 with 25 carried XP and one point. After the
pre-grant `MagicRespawnCheckpoint`, the authored `Session1WardLesson` phase
invokes Ward's first unlock through the saved story and skill registry. The
`WardGranted` callback acknowledges the quest transition. A semaphore holds
the quest while Lua records that acknowledgment, then Lua requests
`GrantTrialWand` from a later gameplay callback.

The native `GrantTrialWand` phase grants two Trial Wands.
`WardEquipmentGranted` records that phase and grants 100 Magic XP once,
leaving level 3 with 25 carried XP and one point. That XP and the item grant
are separate operations. After the post-grant checkpoint capture, the authored
`WardPracticeII` phase spends the earned point on Ward II through the same
project rank. This practice makes no equipment change or new grant. Once the
award request is accepted, the trial does not submit it again in the same
loaded map.

The automatic lesson and Ward II practice are disabled when an optional Skills
host subscription is supplied, so that host can control purchases. The stock Skills menu has no
Lua rank registration interface. The authored lesson does not prove a
purchase through that menu.
[Project-rank API](../../docs/api/1.0/CUSTOM_SKILL_TREES.md)

The story's optional `on_change(event)` callback runs with no view attached.
It reports a `kind` and the committed `revision` once per operation that saves
state, including a Retry restore or a save followed by deferred quest delivery.
Call `story.snapshot()` in the callback to read that state. A Ward preview
carries the same revision so a restore invalidates an older confirmation
even if the restored rank and point cost match the original preview.

The story acknowledgment, native award, and post-award callback are separate
operations. If the award request is accepted but the post-award callback is
unobserved, the trial leaves the outcome unresolved and does not assume the
wand should be granted again. The Lab binds `WardGranted` and the deferred award
to the same pending purchase in the loaded map. Restoring story progression
invalidates that purchase's pending actions. If the engine had accepted a Ward
transition, another first-rank purchase after rollback is refused before spending.
The native phase callback supplies no request identity or cancellation receipt,
so a late callback cannot safely acknowledge a later purchase.
The post-grant `WardTrainedCheckpoint` captures the story state after the
equipment acknowledgment and XP award. `ResumeWardCheckpoint` lands in a
separate block ahead of `GrantTrialWand`, followed by an intentional
`WardCheckpointReplay` and a holding semaphore. Neither landing requests
the equipment reward. Repeated or unsolicited acknowledgments are ignored.

In an earlier Player trial, an explicit Lab re-entry after normal death and Continue left
Ward at rank 1 with zero points and two Trial Wands still equipped. That test
verified the re-entry path. It did not establish automatic checkpoint-state
reconciliation.

In the nine-route trial, Player saved Ward II and zero points after
`WardPracticeII`. Following death in the same loaded map, the floor-recovery
request entered `ResumeWardCheckpoint`. The project save returned to Ward I
and one point, at level 3 with 25 carried XP. The next authored replay made
no further change. Native Inventory showed two Trial Wands before and after,
and the quest logged one equipment grant acknowledgment in that run.

### Check the authored equipment reward

To reproduce the free-slot trial, add these entries in `Items_Common()` in
the disposable project's `data/default_player_setup.scr`. Start with these
three equipment items and leave the wand out of the starting kit.

```text
    Item("DevRightHandofgloVA", 3);
    Item("Throwable_Decoy", 3);
    Item("Throwable_ExplosiveGrenade", 3);
```

In Player, first check that the bottom Equipment row is empty. After the Ward
purchase, check that the wand appears there and the three stock stacks stay
unchanged. Cast twice and compare the visible effects and wand count with
one throw of the stock gloVA item, which spends one unit. With a fourth stock
item equipped at startup, the quest reward instead appears in the backpack.
This setup exercises normal Inventory and leaves slot ownership to a future
adapter. [Equipment and checkpoint limits](../../docs/api/SECONDARY_SLOT_RESERVATIONS.md)

### Check recovery in the flat Lab

Keep `MapStart` on the walkable floor. The authored checkpoints refer to this
marker before Ward and after training. After the trial award, normal death and Continue can
leave the Player below the floor. The Lab only requests a recovery phase
after observing a zero-health death and return to life, and twice reading the player
below the recorded floor within one horizontal unit of MapStart. It checks
the marker and player again in the delayed callback. Each observed death
allows one request, and an above-floor respawn continues normally.

The authored `CheckpointReached` handler receives `MagicRespawnCheckpoint`
as its expected ID. After the reward, `WardTrainedCheckpointReached` records
the separate project story snapshot for `WardTrainedCheckpoint`. Recovery
checks that the active run and map generation still match before requesting
`ResumeWardCheckpoint`. The named authored phase must acknowledge that
request before the saved project story is compared or restored. If a read,
save, or verification fails after the primary acknowledgment, the replay
phase can retry the pending reconciliation. After reconciliation succeeds,
replayed callbacks are ignored. The landing holds before the native item
grant, preserving the one-grant fence.

The restore applies the saved Lua story state. The request and its authored
acknowledgment do not establish an engine checkpoint rollback or restore
native Inventory. In the optional inventory-adapter path, the Retry fixture
still requires the adapter to confirm both capture and same-session Retry.

## Native Skills integration

Generate the private authored variant and its insertion delta from your local
stock archive. Keep both outputs in ignored Lab staging.

```powershell
python tools/stage_magic_skills_lab.py "<Data0.pak>" --output "<Lab>/menuskills.xui" --delta "<Lab>/skills-delta.json"
```

Pass `--base-pack "<clean DLUMA dluma.pak>"` and
`--private-pack "<Lab>/dluma.pak"` together to produce a private startup pack.
It adds only `data/menu/scr/menuskills.xui` and refuses a base pack that already
contains that entry. A private marker run confirmed Player instantiated the
staged document. The added Magic entry still needs native registration.

The variant inserts one hidden Magic overview button and a detail page with
the authored XP segments and Ward purchase control. It retains the stock
button properties, navigation links, and `Layout4` and `Layout5` frames. The
Lua view projects the saved rank, the active layout, and the Legend-to-Magic
focus link only after the reveal. The selected page's projection supplies level,
XP, points, Ward rank and purchase availability, and fill values for the eight
authored XP segments. The host applies `detail.text` and `detail.xp_segments`
by control path. Ward's icon is authored in the detail page. Keep the Ward button
focusable at maximum rank so the player can still go Back. A confirmed purchase
refreshes the page from the committed state. The offline fixture exercises
Arrow and D-pad traversal in both Driver layouts and the Ward I and II redraws.

`trial.lua` also accepts `subscribe_skills(map, open)` as its second
argument when an application already provides the active Skills owner. The
subscription calls `open(owner)` when the native scene is ready and returns
its detach callback. The returned route is scoped to that scene and loaded
map and uses the normal `bind_project_rank_host` owner contract. The owner
forwards only the authored Magic events and calls `close()` when the scene
retires. The Lab updates the mounted projection after quest changes and Retry,
including while the menu is paused. Unload retires the route and detaches
the subscription. The Page Down fixture is disabled when the Skills host
is supplied.

The character screen beside Inventory and Blueprints uses the native
`MenuSkills` scene for ranks. The XUI Editor can author controls, navigation
links, and timelines. The current DLUMA document transaction targets `HUD.xui`.
Its live screen lookup returned `not_found` for `MenuSkills.xui` even with the
Skills overview or detail open in the disposable Lab.
The stock `menu_project.xml` lists screen files and their editor expansion
state. Its screen entries supply no rank definitions or purchase bindings.

`dluma.xui.document_available` can check a screen that the existing resolver
already reaches. The missing read-only seam for Skills is a supported
registration callback from the native character menu owner that publishes the
live `MenuSkills` screen and its registered script identity to authorized mods.
The public API has no such callback. The availability helper cannot supply it.

A live host needs to mount the authored nodes in `MenuSkills`, supply Driver's
native visibility, and apply the selected frame and temporary Legend link.
It also needs to move focus back to Legend if Magic hides while selected, send
Magic selection and Back to `skills_view.lua`, and route Ward confirmation or
cancellation to the view's purchase methods. On teardown, it must remove the
temporary link and restore the appropriate stock layout. These native bindings
remain unverified. [DLUMA XUI document operations](../../docs/api/1.0/HUD_ACTIONS.md)

Stock overview `B_Btn` controls use `PressKey` and navigation properties. The
skill buttons use native `UIButton` controls whose authored tier IDs map to the
stock skill catalog. The details screen uses native `B_PurchaseDetails` and
`B_CloseDetails` buttons. Those definitions identify controls for the native
controller. The missing bridge is an owner-scoped registration for the Magic
entry and callbacks that forward that entry's focus, Ward confirmation and
cancellation into the Lua binding. A quest `call-mod` handler has no such
connection to the stock Skills buttons.

## Offline equipment controller

`trial.lua` accepts an optional `open_inventory(map)` callback from a project
that already has a supported, caller-scoped inventory adapter. The shipped
`main.lua` uses the authored native reward path. A project using an adapter
can call `require("trial")(open_inventory)` as its entry point. The adapter
then owns the single Ward equipment grant, and the quest holds at
`AwaitWardReward`. Once the slot controller confirms the reservation, the
project commits Ward's training XP. Supplying an adapter factory that cannot
open Inventory leaves the grant pending in that run.

The authored `CheckpointReached` callback captures slot 4 and the project
progression together through the existing Retry coordinator. The game update
checks newer receipts for the same captured checkpoint before applying
equipment changes. A missing or foreign receipt leaves progression alone.
Replaying a completed receipt cannot spend a point, restore the slot twice,
or run the wand grant again. The adapter and its checkpoint token are scoped
to the loaded Lab. The below-floor fallback is only used in the authored
reward mode.

`magic_equipment.lua` reconciles slot 4 from a committed story snapshot. Call
`controller.reconcile(story.snapshot())` after saving an unlock or rank change
and again after reopening the story in the loaded map. A pending quest callback
does not undo a saved rank. Create a slot 4 controller with
`dluma.std.new_secondary_slot_controller(adapter, 4)` and pass it to
`require("magic_equipment")(slot, tiers)`. The inventory adapter carries the
calling mod, project progress, and loaded map scope. The same slot controller
can be passed to the Retry coordinator.

The controller reads the slot before requesting a change. A matching reservation
needs no write. A newer learned rank requests a replacement at the observed
slot revision. It refuses foreign ownership and stale rank downgrades. If the
slot changes between the decision and the mutation, reconcile from a fresh read.
The adapter owns displacement, durable item identity, atomic replacement, and
the Inventory lock. `equipment_tiers.lua` maps the two saved Ward ranks to the
two authored Trial Wand items and opts into unlimited use. The offline fixture
drives the controller from the project's saved Ward progression through the
first claim, second-tier replacement, and exact displaced-item restoration.
The optional `count_display` request is independent and defaults to `stock`.

`controller.release()` reads slot 4 again and releases only the current
reservation for this progress slot and a declared tier. After a confirmed
release, the same call succeeds without another mutation. The adapter must
restore the exact displaced item and clear its saved reservation in one
operation. If the result is uncertain, retry against a fresh slot read.

For a release that should survive reload while Ward stays learned, save the
desired equipment state using the owning script's project progress, then call
`controller.reconcile(story.snapshot(), false)`. Pass the saved `false` again
on reload to finish a pending release or leave a completed release alone. The
default or `true` asks for the learned tier again.

### Persist the equipment preference

`equipment_preference.lua` keeps the desired state in a separate project
progress slot. Supply an equipment controller backed by an inventory adapter
when one is available. Use a preference slot distinct from the story slot.

```lua
local new_preference = require("equipment_preference")
local preference = assert(new_preference(dluma.std, "magic-story-primary",
    "magic-equipment-primary", controller))

-- Persist the choice before attempting to release the equipment.
local ok, problem = preference.set(false, story.snapshot())
-- On map load or after a retryable failure, use the saved choice again.
local applied, retry_problem = preference.reconcile(story.snapshot())
-- Set true to persist a later request to equip the learned tier again.
```

An absent preference defaults to enabled. An incompatible existing record is
preserved and reported as an error. If the equipment operation fails after the
preference is saved, `reconcile` reads the saved intent and retries. The story
slot and learned ranks remain separate from this preference.

After an authoritative same-session Retry, use
`preference.restore_after_retry(retry, token, story, retry_sequence)` to finish the checkpoint
restore and then apply the saved preference. A new Retry can restore an old
Ward wand even when the current preference requests release. Reapplying that
preference restores the displaced item. If it returns `true` with an error,
Retry has completed but applying the preference failed. Repeat the call with
the same coordinator, token, story and explicit Retry sequence to retry the
preference against the latest saved intent. Once it succeeds, duplicate calls
for that receipt leave later changes alone. When no sequence was supplied,
use `preference.reconcile(story.snapshot())` after a failure.
Story change listeners can read the restored state during Retry. Calls through
the preference controller that would change the preference or slot return
`magic_equipment_preference_busy` until the coordinator verifies the restore.

In the disposable Lab, F7 saves a request to release and F8 saves a request to
re-equip. The project reports the saved preference on each map load and asks
the controller to reconcile it with the saved story when the Lab map loads.
The offline fixture supplies an inventory adapter and verifies that a reload
restores the exact displaced item once. In Player, these QA keys write project
progress. A caller-scoped native adapter for secondary-slot reads and atomic
reservation changes is still required for an Inventory effect.

Run the fixture from the repository root with Lua 5.4.

```text
lua tests/fixtures/magic_equipment.lua
lua tests/fixtures/magic_equipment_preference.lua
lua tests/fixtures/magic_equipment_preference_entrypoint.lua
lua tests/fixtures/magic_trial_inventory_session.lua
lua tests/fixtures/magic_ward_award_fence.lua
lua tests/fixtures/magic_floor_recovery.lua
lua tests/fixtures/project_rank_registry.lua
lua tests/fixtures/project_rank_menu.lua
lua tests/fixtures/magic_story_retry.lua
```

This uses the DLUMA Lua registry and a fake inventory adapter. It exercises
reload with a fresh handle, exact displaced-item restoration, a failed release,
and a lost reply after restoration. The preference fixture uses the production
project progress helpers with fake host storage and a fake inventory adapter.
Native slot ownership, atomic release and restoration,
inventory locking, real casts, and count presentation still need a Player adapter.
