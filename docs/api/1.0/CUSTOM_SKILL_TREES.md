
# Custom skill tree definitions (Lua)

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
