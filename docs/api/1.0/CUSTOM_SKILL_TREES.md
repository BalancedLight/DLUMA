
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
