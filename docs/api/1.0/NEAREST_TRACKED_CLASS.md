# Nearest tracked object of an exact runtime class

`dluma.world.nearest_tracked_class(handles, origin, exact_class, radius)`
selects the nearest matching object **from the handles you supply**.
Use it to compare authored, individually tracked NPCs in an encounter
without polling all map objects. It neither discovers ambient/spawned AI
nor substitutes for the game's AI debugger. To verify one existing AI
handle without sampling position, use [AI identity inspection](AI_INSPECT.md).
To query the named active-level AI index without supplying handles, use
[indexed AI proximity](AI_NEARBY_INDEXED.md).

- Declare `world.query` in `mod.dluma.json`; this also requires the existing
  `world.position` adapter in the current Player build. No new engine
  bindings or game permissions are used.
- Supply a dense list of 0 to 16 current, same-script `world.find` handles.
  Refresh the list after a map reload, even when the map name did not change.
- `origin` is an `{x,y,z}` table in world units. Coordinates must be finite
  with absolute value at most 1,000,000. Radius is finite and inclusive,
  from 0 to 1,000,000 world units. Distance is 3D, not planar.
- `exact_class` compares the copied engine runtime class, case-sensitively.
  It is not an inheritance check, species, faction, AI preset, health
  check or guarantee that an actor is alive. Actors that share a runtime
  class may have very different gameplay presets.
- Matching handles are all considered; a closer object of another class
  is not eligible. Equal distances pick the smaller copied engine object
  ID, then the first occurrence if IDs also tie.

Success returns a copied
`{name, class_name, id, map_generation, position={x,y,z}, distance}`
snapshot, not another handle. `nil, nil` means no candidate qualified.
A stale handle, unreadable matching position or unsupported adapter returns
`nil, error`, not a partial result or a false no-match. The winner is
revalidated immediately before returning. Do not use the snapshot as a
persistent object identity or expect its position to follow movement.

## Example

Use exact runtime names already authored in your map. Choose a runtime
class you have observed on your target objects, not a guessed preset name.

```lua
local west = assert(dluma.world.find("WatchtowerGuard"))
local east = assert(dluma.world.find("BridgeGuard"))
local center = assert(dluma.world.find("EncounterOrigin"))
local origin = assert(center:position())

local result, err = dluma.world.nearest_tracked_class(
    { west, east }, origin, "HumanAI", 25
)
if err then
    dluma.log("warn", "Encounter read unavailable: " .. err.code)
elseif result then
    dluma.log("info", ("Closest tracked guard: %s, %.1f units")
        :format(result.name, result.distance))
end
```

Call on demand from a map-ready gameplay callback; this samples each matching
handle rather than running a background or per-frame scan. For a smoke test later,
pick two known matching actors on opposite sides of the origin plus a
closer object of a different class. Compare both input orders, lower the
radius until there is no match, then reload the same map and verify that
old handles fail while freshly resolved handles work.
