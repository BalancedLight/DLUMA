# Nearby named AI actors

`dluma.ai.nearby_indexed(radius [, exact_class [, limit]])` returns
`{map_generation, items}` or `nil, error`. It measures three-dimensional
distance from the current local player, in world units. The function
needs `world.query` and `player.read` in a DevTools Player project or map
script. Call on demand in a gameplay callback after the map and player
are ready, not every frame.

- Radius is finite, greater than zero and at most 200. The radius
  boundary is inclusive.
- Class is optional. Pass `AI` or `HumanAI` for an exact, case-sensitive
  runtime-class match, or omit the filter for both. This is not an
  inheritance query or a gameplay preset filter.
- Limit is an integer from 1 to 16, default 8. Rows sort by closest
  first, then by numerical engine object ID if distances match.
- Each item contains copied `{name, class_name, id, position={x,y,z},
  distance}`. Result metadata, items and positions are snapshots.
  Treat `id` as diagnostic only. Distinct objects with the same name
  can both appear; independently look up an entity with `world.find`
  only if its exact name resolves unambiguously.
- An empty `items` array means no eligible **indexed** actor in range,
  not that the area has no NPCs. The query reads only named actors in
  the already-published index whose owner is the exact active root
  level. Unnamed, unindexed, late-spawned and child-level actors may be
  absent. The call does not rescan the engine, allocate handles, or
  report source, preset, hostility, health or whether anyone is alive.
  Rows can include actors spawned on behalf of a Workshop project.

`ai_index_query_limit` means more than 128 indexed actors matched the
class and level before position reads. The result is never silently
truncated at the inspection budget. An exact class can reduce the
number checked; simply reducing the result limit or radius cannot.
An unreadable position or changed indexed identity returns a retryable
error instead of claiming a partial nearest result. The current map
generation is checked across the query; do not use an old snapshot as
live state after map change. A missing build adapter and an unready
player/index also return errors, not successful empty results.

For example, invoke this from an authored phase callback or a local
debug key after the actor index is ready:

```lua
local result, err = dluma.ai.nearby_indexed(25, "HumanAI", 3)
if not result then
    if err and not err.retryable then dluma.log("warn", err.code) end
    return
end

local nearest = result.items[1]
if nearest then
    dluma.log("info", ("%s is %.1f units away"):format(nearest.name, nearest.distance))
end
```

## Get a handle for the nearest indexed actor

`dluma.std.nearest_indexed_ai(radius [, exact_class])` returns
`{entity, name, class_name, id, position, distance, map_generation}`
or `nil, error`. `entity` is an ordinary opaque `world.find`
handle owned by the calling script. The helper queries only the closest
row, looks up its exact name and class, then verifies that the handle's
current name, class, numeric ID and map generation match that row. The
returned position and distance are from the initial query, not live fields.

```lua
local hit, err = dluma.std.nearest_indexed_ai(25, "HumanAI")
if hit then
    local position = hit.entity:position()  -- A fresh read if you need it.
    if position then
        dluma.log("info", ("Tracking %s at %.1f units"):format(hit.name, hit.distance))
    end
elseif err and not err.retryable then
    dluma.log("warn", "Nearest indexed AI: " .. err.code)
end
```

`nil, nil` means the indexed query found nobody in range. Duplicate
exact names or a lost actor return the underlying lookup/inspection
error; the helper never switches to a farther or ambiguously named
actor. A name that resolves to a different ID or class returns
retryable `indexed_ai_identity_changed`. Resolve again after a
map reload. Run this on demand: it makes one handle lookup subject to
the existing owner quota. For frequent inspection of a known actor,
keep its current handle and use `ai.inspect`. A match says nothing
about health, death, hostility, or spawn origin.

If you already know your candidate handles, use
[nearest tracked class](NEAREST_TRACKED_CLASS.md) for a smaller query or
a custom origin. For metadata only, use [world index pages](INDEXED_WORLD.md).

Offline: run `tests\run_ai_nearby_indexed_offline.bat` and the native
gameplay fake harness. Later in Player, try two indexed HumanAI actors at
equal distance, a nearer actor of a different class, and a same-name
map reload. That checks known authored actors, not ambient coverage.
