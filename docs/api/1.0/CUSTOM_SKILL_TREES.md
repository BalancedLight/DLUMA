
# Custom skill tree definitions (Lua)

## Register an independent skill tree

`dluma.std.new_skill_registry()` groups the skill trees owned by a Lua mod.
Register each namespaced tree ID once per registry. Registration, prerequisites,
XP, points, unlocks and skill uses work without a UI. A view can read the same
tree and call its actions when it is present.

```lua
local std = dluma.std
local definitions = {
    id = "arena:training",
    label = "Arena Training",
    skills = {
        { id = "practice", label = "Practice", icon = "arena_practice" },
        { id = "focus", label = "Focus", requires = { "practice" },
          action = "arena:learn_focus" },
    },
}
local costs = {100, 150}
local registry = std.new_skill_registry()
local training = assert(registry.register(definitions, costs, {
    ranks = {practice = 1},
    points_per_level = 1,
}))

assert(training.bind_action("arena:learn_focus", function(event)
    assert(event.skill_id == "focus" and event.rank == 1)
end))
assert(training.set_use_handler("practice", function()
    return 125
end))

-- Call these from your mod's gameplay and purchase actions.
assert(training.use_skill("practice"))
assert(training.unlock("focus"))
local state = assert(training.snapshot())
-- Level 2, 25 carried XP, zero unspent points, and Focus rank 1.
```

The registry copies the authored definition and XP curve. `ranks` and
`points` default to an empty rank map and zero. `points_per_level` defaults
to one and can be zero. The registry awards these points for each level
gained when a mod calls `grant_xp(amount)` or when an accepted use returns XP.
Use handlers may return an integer XP amount, `true` or `nil` to use the
skill without awarding XP, or `false` to decline. Failed XP or point-limit
checks leave progression and ranks intact. A failed or declined callback can
leave gameplay effects it already performed, so check those effects before
retrying an action.

`preview_unlock(id)` checks eligibility with the same prerequisites, cost,
rank cap, and handler requirements as `unlock(id)`. `set_enabled(id, false)`
blocks the skill's use and purchase while preserving its learned rank.
`set_unlock_handler` and `set_use_handler` can change one skill's callback.
`registry.get(tree_id)` retrieves a registered handle. Close a handle to
release that entry or close the registry to release all its entries.

### Observe and save the same state

`training.on_change(callback)` returns a token for `off_change(token)`.
The callback receives `kind`, `tree_id`, an optional `skill_id`, and a
copied `snapshot` after an XP award, accepted use, purchase, or enable-state
change. An `enabled` event also includes the skill's new boolean `enabled`
value. The snapshot contains `progression`, `skills`, and `next_level`.
A listener can read and save the committed state. Mutating actions return
`skill_registry_busy` during an action or listener callback.
Skill callbacks run synchronously. An attempted yield fails the action or
view update and releases its guard. A change listener stops at the attempted
yield, and the remaining listeners still receive the committed update.
DLUMA logs `skill_change_listener_failed` on the first failure in each
consecutive series for that listener. Successful delivery clears the
warning state. The skill operation still returns its committed result.

`training.save()` encodes level, carried XP, points, and learned ranks into
one versioned payload with a 1,024-byte limit. Store it through your mod's
authorized storage, for example as the `data` field of a
`dluma.std.progress_save` record. Pass the payload
as `{saved = payload}` when registering the same tree on a later run. Supply
the same authored definition, XP curve, and point-award policy, and bind
callbacks for the new session.

### Add a view when needed

Use `describe_tree()` for authored labels, icons, rank and purchase
availability. A view can use `snapshot()` to draw its own XP meter or
call `bind_xp_visibility(paths, setter)` to drive authored segments. Attach
the binding when the view opens, then refresh it after gameplay updates
outside the change callback. Each view consumes the same registered skills,
XP and points. The API Lab's first F4 press earns and saves with no custom
view attached. Its second press attaches a HUD meter to that same handle.

## Register a project rank for a view

`dluma.std.new_project_rank_registry()` exposes authored ranks and routes
purchases by stable ID. The registry is local to the calling Lua state.
With static visibility a rank starts hidden unless its registration sets
`visible = true`.

```lua
local ranks = dluma.std.new_project_rank_registry()
local rank = assert(ranks.register({
    id = "arena:training",
    label = "Arena Rank",
    visible = false,
}, training)) -- a skill registry handle

-- Run after the authored reveal.
assert(rank.set_visible(true))
local cards = assert(ranks.list())
local state = assert(rank.snapshot())
local preview, problem = rank.preview_purchase("focus")
-- The view calls ranks.purchase(state.id, "focus") on confirmation.
```

`list()` returns copied IDs and labels for visible ranks in ID order.
`get(id)` looks up a rank. The owner can read its copied `snapshot()` while
hidden, including `progression`, `skills`, and `next_level`. `describe_tree()`,
`preview_purchase()`, and `purchase()` require visibility. `close()` on a rank
removes it from the registry. Closing the registry retires all of its handles.

For visibility derived from progression, register with `visible_when` in
place of `visible`. The callback reads author state and returns a boolean
synchronously. The registry evaluates it when listing, describing, or buying a
rank and when reading its snapshot. A callback that throws, yields, or returns
another type reports `project_rank_visibility_failed`. `set_visible` applies
to static ranks. The Lab binds Magic's visibility to the saved reveal state,
so the rank can disappear when that state is restored to before the reveal.

A provider can be a skill registry handle or an authored wrapper such as the
Lab's saved Magic story. It supplies `snapshot`, `describe_tree`,
`preview_unlock`, and `unlock`. Each callback finishes synchronously and
returns plain bounded data or a structured error. The provider rechecks
eligibility and owns the spend and any deferred quest delivery. The
dispatcher checks rank visibility and invokes the purchase by skill ID.
If a purchase callback throws or returns malformed data, read the current
rank state before deciding whether to retry. The callback may already have
changed the provider's state.

### Bind a Skills view to the registry

`dluma.xui.new_project_rank_menu(ranks)` supplies copied card and detail
data and a confirmation controller for a Skills host. `cards()` returns
the visible project cards with level, XP, and points, in registry order.
If a successful refresh loses the selected rank, it clears the selection and
pending confirmation. `select_rank(id)` returns the selected rank and its
skill details. `details()` reads the latest progression and skills for that
selection while retaining its pending confirmation.

To draw XP for a registered rank, use `rank.bind_xp_visibility(paths, setter)`
for whole segments or `rank.bind_xp_bar(paths, setter)` for fractional fill.
Both require the view's own setter and read the rank's current `next_level.fraction`
each time `refresh()` runs. A hidden or closed rank performs no writes.
Refresh after a progression change or restore, and call `invalidate()` when
the authored controls are recreated. The binding stays attached to the rank
when its provider replaces the saved skill state.

```lua
local menu = assert(dluma.xui.new_project_rank_menu(ranks))
local detail = assert(menu.select_rank("arena:training"))
local plan, ticket = menu.preview_purchase("focus")
-- Display the plan. The host passes ticket to menu.confirm only after confirmation.
```

`confirm(ticket)` consumes that preview once. It rechecks the registered
rank, visibility, skill, rank, cost, remaining points, and action before
dispatch. A preview plan can include a provider revision from 0 through
`9007199254740991`. Advance it on a committed change or restore so an earlier
confirmation expires even when the visible purchase terms are identical.
A changed selection or plan needs a fresh preview. Use
`clear_selection()` on Back and `close()` when the Skills host retires the
view. The controller supplies only project cards. The stock host owns its
existing cards, controls, and navigation.

`skills_sources.scr` lists skill-definition files. A skill's category selects
an existing stock tree, its tier identifies the detail button, and its
requirements name the stock level and point type used for the purchase.

| Stock rank | Example skill and category | Point balance | Overview and detail groups |
| --- | --- | --- | --- |
| Survivor | `Survival101` in `common_skills.xml`, category `status` | `SkillPointsStatus` | `G_Status`, `G_StatusSkills` |
| Driver | `CarParts1` in `common_skills.xml`, category `driver` | `SkillPointsDriver` | `G_Driver`, `G_DriverSkills` |
| Legend | `LegendSkill_UnarmedDamage` in `legend_skills.xml`, category `legend` | `SkillPointsLegend` | `G_Legend`, `G_LegendSkills` |

The three overview buttons under `MenuSkills/screen/G_Tabs` share press key
`22594`. The four- and five-card layouts explicitly position the stock groups
for Driver visibility. Adding a skill record can populate a compatible stock
detail slot. The public authored format does not register a new overview
group's native rank identity, visibility rule, point balance or purchase
handler. Those are the missing interfaces for a sixth selectable rank.

`dluma.xui.bind_project_rank_host(view, owner, controls)` binds the project
view to callbacks supplied by the live Skills owner. Supply the exact authored
`entry`, `purchase`, and `return_focus` paths. The owner's `read_state()` reports
its `generation`, `driver_visible`, and current `focus`. Its `apply(generation,
projection, focus)` and `restore(generation, focus)` update only the project
entry, layout and conditional navigation it owns, and reject a stale generation.
When the host opens a project purchase confirmation, it records the exact
opaque ticket returned by `activate(purchase)` as
`read_state().confirmation_ticket`. It publishes that ticket before the next
binding call, keeps it while the native confirmation belongs to the project
view, and clears it when the prompt is dismissed or the view is left.

Call `refresh()` when the owner or progression changes. Forward Magic's
activation, Back, confirmation, and cancellation through `activate(control)`,
`back()`, `confirm(ticket)`, and `cancel(ticket)`. Stock activation and Back
outside the Magic detail return `false` so the owner continues native handling.
`confirm(ticket)` and `cancel(ticket)` accept only the current native
confirmation, including when the modal owns focus. A refresh or late reply
after dismissal retires the previous ticket permanently. A successful confirm
immediately refreshes the projection for the same owner. If the refresh fails
after commit, the first return value is still the purchase result and the
second reports the view error. Call `refresh()` to redraw the committed rank.
When Magic hides or
the binding closes while its modal owns focus, it requests `return_focus`.
`close()` retires the purchase ticket and restores navigation on the same
owner. A different owner generation cannot receive an old ticket or a
restore. The engine still has to supply the native owner callbacks.

### Route an authored purchase button

```lua
local button = assert(dluma.xui.new_project_purchase_button(ranks, {
    rank_id = "arena:training",
    skill_id = "focus",
    action_id = "arena:practice-focus",
}))
local plan, ticket = button.open()
-- Pass the ticket to button.accept(ticket) only from the host's confirmation.
-- Pass it to button.cancel(ticket) when the player cancels.
```

Opening the button previews the registered skill and checks its declared
action against `action_id`. Accepting consumes the ticket before dispatching
the registry purchase, which runs the skill's bound action. Cancel and
`button.close()` discard the ticket. A mismatched, stale, or consumed ticket
can neither spend points nor run the action. A failed action also consumes its
ticket. The host owns the button and supplies the confirmation event.

## Lower-level skill tree helpers

`dluma.std.compile_skill_tree(tree)` validates and copies a custom tree.
`dluma.std.plan_skill_unlock(tree, ranks, points, skill_id)` returns a proposed
new rank, points, and copied rank map. Neither function writes a save, runs
an action, edits the native skill manager, or adds a tab to the game menu.
These helpers need no game permissions and can run in offline tooling.

```lua
local tree = {
    id = "arena:training",
    label = "Arena Training",
    skills = {
        { id = "brace", label = "Brace", cost = 1, action = "arena:on_brace" },
        { id = "guard", label = "Guard", requires = { "brace" },
          cost = 2, max_rank = 3, action = "arena:on_guard" },
    },
}
local plan, err = dluma.std.plan_skill_unlock(tree, { brace = 1 }, 3, "guard")
-- plan.rank == 1; plan.points == 1; plan.action == "arena:on_guard".
-- Your mod owns the current point balance, saving, and dispatching that action.
```

Tree and action IDs are namespaced (`mod:local_id`). Skill IDs are local to their tree.
There are 1-128 authored skills in display order, each with up to 32 same-tree
prerequisites. Each prerequisite requires at least rank one. The per-rank cost
defaults to one (zero is allowed), and maximum rank defaults to one. Optional
`description` and `icon` are metadata, not resource loads. Unknown fields,
sparse lists, missing prerequisites, cycles, and invalid saved ranks return
`nil, error`. The helper preserves the authored order, and both results
are plain copies rather than live menu or player objects.

## Preview a custom skill purchase for XUI

`session.describe_tree()` returns a copied presentation snapshot in authored
order, including the tree ID, label, points, and each skill's description,
icon, cost, prerequisites, rank, enabled and active states. `can_unlock`
uses the same checks as `preview_unlock`; when false, `reason` contains the
corresponding error code. Use the icon identifier to select your own authored
XUI resource. The helper does not load icons or create controls. Refresh the
snapshot after progression, bindings, or enable state change, and call
`session.unlock` when the player confirms a purchase.

`session.preview_unlock(skill_id)` runs the same static checks as
`session.unlock`: enabled state, rank cap, prerequisites, point balance, and
whether the configured action has a handler. Use the proposed rank and cost
to draw a row or show the returned error code as its disabled reason. The plan
is a copy. Nothing is spent or learned, and no handler is called.

When the player confirms, call `session.unlock(skill_id)` rather than applying
the preview yourself. The live state may have changed and the handler can
still decline the purchase. This is for a mod's custom skills, not the game's
stock Skills tab.

## Bind and invoke a Lua skill action

Create a session from a tree, a saved rank map (or `{}`), and the available custom
points. Each session keeps its own state and handler bindings.

```lua
local session = assert(dluma.std.new_skill_session(tree, { brace = 1 }, 3))
assert(session.bind_action("arena:on_guard", function(event)
    -- Mod code receives the skill ID and the previous and proposed ranks.
    arena_guard_rank = event.rank
end))
local unlock, err = session.unlock("guard")
if unlock then
    local save = session.snapshot() -- { tree_id, points, ranks }; save it yourself
end
```

Bind a function with `session.bind_action(action_id, fn)` for an action named by
the tree. Duplicate bindings are rejected; use `session.unbind_action(action_id)`
before rebinding. The callback runs once per successful rank purchase and should
finish synchronously. Its event is a separate table with `tree_id`, `skill_id`,
`previous_rank`, `rank`, `cost`, and `action`. An unbound action, thrown error,
or explicit `false` leaves rank and points unchanged. Callback side effects
outside the session are the mod's responsibility and cannot be rolled back.
One session rejecting an unlock does not stop other sessions. Call `session.close()`
to discard its bindings; snapshots remain readable. A Lua session isn't a
native registry, doesn't modify stock skills, and won't add anything to XUI yet.

## Stock Skills screen integration (not implemented)

Local `DW/Data0.pak` has `data/menu/scr/menuskills.xui` using the native
`MenuSkills` class with concrete tab and tier controls. `data/skills/skills_sources.scr`
loads the stock skill definitions, and `common_skills.xml` associates a
skill tier with a menu button ID. `data/scripts/scouting/skill_add_actions.scr`
also supplies stock reward scripting keyed by skill ID. Changing the XUI
alone does not register a new native skill or wire controller navigation.

Next: verify native row selection, purchase/respec and focus dispatch in the
stock menu. Route custom rows to named Lua/native handlers with explicit owner
registration and unload cleanup; do not treat an action ID as executable code.
Persist custom progression per mod/map, not in campaign tables. Append custom
rows or tabs first. Replace stock skills only with an explicit conflict policy,
fallback to the original on mod unload, and separate Player verification.

## Reuse the stock menu

The outer gameplay pause layout is `menubackgroundgameplaytabs.xui`. Its
`MenuBackgroundTab` scene supplies numbered tab controls (`G_0`, `G_1`, etc.)
and stock controller hints. Those controls are separate from `MenuSkills`,
which owns the inner skill trees. Driver and Legend already have their own
authored groups inside `MenuSkills`; the skills catalog supplies matching
native entries, and the XML links visible entries by category and tier.

Use the read-only audit to match tier declarations to buttons on your local
assets without copying any of the game's visuals into DLUMA:

    python tools/inspect_stock_skills.py "<local Data0.pak or extracted root>"

An `authored_unclaimed` result only means that this input has a button but
none of its listed XML files claim that tier. It is a candidate, not evidence
that the game registers, displays, focuses, or purchases a new skill there.
Check effective project/DLC overrides and native registration before touching
it. Start with one such button inside an existing tree on API Lab; avoid a new
outer tab, menu, or permanent campaign skill. Verify the focus, displayed
details, accepted and cancelled purchase, single Lua dispatch and saved rank
in Player before generalizing it.

The stock PC assets inspected for the lab have six numbered outer tab slots.
The inner Runner tree has a plausible first candidate: `G_7` is not claimed
by this base catalog and already uses the normal skill-button visual and
directional links. It starts hidden and disabled, so visibility and focus
must be verified rather than assumed. Driver `G_10` explicitly opts out of
focus. All ten Legend buttons are claimed.

### Reproduce the disposable native purchase baseline

Run `tools/stage_stock_skills_lab.py <Data0.pak> <new-staging-dir>
--lab-player-setup <DLUMAApiLab/default_player_setup.scr>` as one command.
This writes a separate `lab-purchase-player-setup.scr` and records both
setup hashes. It does not alter the source setup. The disposable Player
trial showed Agility level 2 and one point; purchasing **Lab: Second Wind**
through the built-in menu spent that point, and the buy prompt disappeared.
That proves native purchase of the authored node, not stock ownership
access, Lua dispatch, or saved rank. Use only the isolated API Lab and restore
its original setup after a trial.

Add `--action-proof` to stage an optional Lua package under `action-proof`.
The trial opens a project confirmation ticket at a readable rank-zero baseline
for `DLUMAApiLabRunnerSlot7`. It invokes `lab:second-wind-purchased` once if a
continuous observation reports rank one in that same Lab map generation.
Unchanged samples leave the action pending, and a lost read cancels the old
ticket. Teardown closes the observer and ticket. The project skill costs zero
points. This trial observes the authored control's learned rank after returning
to gameplay. The read supplies no native purchase receipt, and dispatch for
this authored ID remains to be verified in Player.

### Observe a skill rank without buying it

```lua
local watch = assert(dluma.std.new_skill_rank_watcher("brace", 3, function(event)
    dluma.log("info", ("Observed %s go from rank %d to %d")
        :format(event.skill_id, event.previous_rank, event.rank))
end))
-- Feed an independently verified rank reading and its map generation.
local observation, problem = watch.sample(map_generation, observed_rank)
-- Call watch.close() on teardown.
```

The first sample in each map generation establishes a baseline. Identical ranks,
decreases, and jumps of more than one rank do not invoke the callback. Older
generations are rejected. A callback runs only once for each observed single-rank
increase, even if it raises an error. This helper does not read the game by itself,
verify that an increase was a purchase, spend points, or register a native skill.
`generation` must be monotonic within a watcher; recreate the watcher across
a process restart.

### Earn XP for a custom tree

```lua
local progression = assert(dluma.std.new_skill_progression(tree, {100, 150, 250}))
assert(progression.grant_xp(80))       -- bank XP; leave the level unchanged
assert(progression.remove_xp(20))      -- remove banked XP without losing levels
local next = progression.next_level() -- 100 required, 40 still needed
assert(progression.grant_xp(40))
assert(progression.level_up())         -- consumes 100 XP, leaving level 2
assert(progression.grant_xp(180, true))-- opt into auto-level and carry the surplus
local save = progression.snapshot()   -- {tree_id, level, xp}
```

The list contains XP costs for successive levels, beginning at level 1. A tree
can have up to 100 levels. XP is banked and carried forward on level-up; removals
stop at zero. The grant and remove amounts are nonnegative whole numbers.
The optional third constructor argument restores a snapshot from the same tree;
use your map's save storage to persist it. This does not alter stock XP, spend
native skill points, add UI, or choose when gameplay should award XP. A map script
can grant XP when its quest, training encounter, or other authored event succeeds.

### Show XP on your own XUI bar

`progression.next_level().fraction` is a number from 0 to 1. At the level
cap the bar is full. Banked XP beyond the next threshold also displays a
full bar until the mod advances the level. For an authored segmented HUD
meter, create `Fill01` through `Fill08` under `MagicXP`, above an
always-visible track. Apply the current fill after each XP change and when
the HUD comes online:

```lua
local controls = {}
for index = 1, 8 do
    controls[index] = ("MagicXP/Fill%02d"):format(index)
end
local meter = assert(progression.bind_xp_visibility(controls))

-- Call from your authored XP award, removal, or level-up handler.
local writes, problem = meter.refresh()
-- On retryable errors, retry from a bounded HUD-ready callback, not every frame.

-- If the HUD recreates its controls, discard the old write cache and redraw.
meter.invalidate()
```

The visibility binding rounds to the nearest segment and uses HUD show/hide
by default. It only writes when a segment crosses its visibility threshold.
For another surface, pass a setter as the second argument; it receives
(path, visible) and must return success or nil and an error. Use
bind_xp_bar with a fractional fill setter for surfaces that support it.
Both bindings remember successful writes and skip unchanged segments. A
failed write does not roll back XP; a later refresh retries the unapplied
segments. Create a new binding when opening a different screen, or call
`invalidate()` then `refresh()` when the same screen is recreated. Avoid
sharing the same controls with another writer. This example rounds to the
nearest segment and uses the HUD show/hide route verified in Player.
Opacity is capability-gated. The binding does not add XUI elements or
resize a native progress bar.

For an existing design, name the bar group and each direct fill element in
Dying Light XUI Editor and save your project copy as .xui. Use **Save As**
when starting from a read-only stock document. Run this before packing:

```powershell
python tools/inspect_xp_bar_xui.py "<project HUD.xui>" --group MagicXP --fill Fill01 Fill02 Fill03 Fill04 Fill05 Fill06 Fill07 Fill08
```

Use a scene-relative path such as `CustomHud/MagicXP` for a nested group.
List the fills in the order they should appear. The tool prints a Lua
`controls` table and rejects missing or ambiguous IDs. It does not edit the
XUI, package the HUD, or test that Player loaded your project copy.

### Inspect stock skill IDs (offline)

Run `python tools/inspect_stock_skills.py "<local Data0.pak>" --catalog`
to list the stock definitions from that copy of the game. The report
includes each authored ID, category and source, plus tier, maximum level
and point cost where declared. This is not a list of the player's owned
skills and does not provide live ranks or change any save.

### Read a learned stock skill rank in Player

```lua
local rank, problem = dluma.player.get_skill_rank("Dodge")
if rank ~= nil then
    dluma.log("info", ("Dodge rank: %d"):format(rank))
end
```

Use the exact, case-sensitive skill ID from the offline catalog and declare
`player.read` access. The `player.skills` capability reads the local player's
learned rank during an active game callback on the supported Player build.
Zero means the game recognizes the skill and the local player has no learned
rank. An unknown ID returns `nil, error` with code `not_found`. If there is no
validated player or the map changes while reading, handle the error and sample
again when the player is active. Read again after a purchase or load for a fresh
value.

### Inspect and toggle your custom skills

`session.list_skills()` returns the tree's custom skills and their current
rank, maximum rank, enabled state and active state. Pass `true` for owned
skills only. An entry is active when it is both learned and enabled.

`session.set_enabled("fireball", false)` disables a custom skill for this
Lua session; pass `true` to re-enable it. A disabled node cannot be unlocked,
but toggling it does not spend points, erase the learned rank, change a
prerequisite, or alter the saved snapshot. Check `active` in the map's ability
handler; this does not undo an effect already applied. These calls do not
list or change stock skills.

`session.set_unlock_handler(skill_id, callback)` replaces the unlock
callback for that custom node only. Other nodes that share the original
action still run their usual callback. Pass `nil` to restore the original.
The override does not change requirements or acquired ranks. If the
callback returns false or raises, the unlock leaves ranks and points
unchanged and does not call the original callback as a fallback. This is
an unlock hook, not a stock ability override or a gameplay input binding.


### Award spendable points when a tree levels up

Custom XP and spendable skill points are independent. Keep the same skill
session when a player earns points, so their ranks, enable switches and
registered callbacks stay intact. For example, award one point for every
level an accepted XP grant crosses:

```lua
local before = progression.snapshot().level
local after = assert(progression.grant_xp(earned_xp, true))
if after.level > before then
    assert(session.grant_points(after.level - before))
end
```

`session.grant_points(amount)` returns a copied skill-session snapshot.
It does not unlock a node, invoke a callback, grant stock points or
persist the result. Save the progression and skill-session snapshots
together with your own map save when you use them as one progression
system. If they can reach the spendable point limit, handle a rejected
point award explicitly; it does not undo the earlier XP grant.
### Save one custom tree and its purchased ranks together

`dluma.std.encode_skill_save(tree, costs, progression.snapshot(), session.snapshot())`
creates a versioned payload for one tree. Put it in the `data` field of a
map or project `progress_save` record. Check the return before writing:
the helper rejects a different tree, invalid ranks or prerequisites, and
a payload larger than the 1,024-byte record limit.

After a successful `progress_load`, use
`dluma.std.decode_skill_save(tree, costs, record.data)`. Decode validates
both parts before returning `{progression, skills}`; it never changes a
live session or storage. Restore the progression from the returned
`progression` and the session from `skills.ranks` and `skills.points`.
Rebind handlers after restoration. Temporary enable switches, callbacks
and stock skills are not saved. Keep the authored tree IDs and cost
curve stable or migrate explicitly when you update your record schema.
### Using a custom skill in gameplay

`session.set_use_handler(skill_id, callback)` attaches or replaces a gameplay
callback for a custom skill. Pass `nil` to remove it. From your mod's input or
gameplay event, call `session.use_skill(skill_id)`. It invokes the handler
only while the skill is unlocked and enabled, and passes `tree_id`,
`skill_id`, and the current `rank`. Use never spends points or changes rank.
Returning `false` rejects the use; an exception reports failure without taking
down other skills. A mod can award tree XP inside an accepted use handler and
refresh its authored XP bar using the existing progression helpers. These
calls do not hook stock input, grant native skills, or register a skill tab.
