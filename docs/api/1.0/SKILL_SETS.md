# Reusable skill sets (Lua)

Use a namespaced tree ID for each distinct progression track. A tree can
declare inline `skills` and reusable `skill_sets`, or consist entirely of sets.

```lua
local basics = {
  id = "my_mod:basics",
  skills = {{ id = "focus", label = "Focus" }},
}
local ranks = dluma.std.new_skill_registry()
local arcane = assert(ranks.register({
  id = "my_mod:arcane",
  label = "Arcane Rank",
  skill_sets = {
    basics,
    { id = "my_mod:warding", skills = {
      { id = "ward", label = "Ward", requires = {"focus"} },
    }},
  },
}, {100, 200}))
local survival = assert(ranks.register({
  id = "my_mod:survival",
  label = "Survival Rank",
  skill_sets = {basics},
}, {50, 100}))
```

The registry copies declarations. Sharing the same authored set does not
share XP, points, enabled state, or learned ranks. Inline skills come first,
then sets in declaration order. Skill IDs are unique within a tree, and
prerequisites may cross set boundaries only within that tree. Set IDs must
be namespaced and unique within the tree. Up to 32 sets and 128 total skills
are accepted. Compiled output and saves still use the existing flattened
tree shape.

These declarations are independent of display. The handles already work as
providers for `dluma.std.new_project_rank_registry()`. This does not register
a tab or handle Enter or Back in the native Player Skills menu.
