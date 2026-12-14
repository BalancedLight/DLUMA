# Named world marker position

`dluma.world.marker_position(exact_name[, expected_class])` gives a copied,
read-only `{x, y, z, map_generation}` from the active map's fully
published index. It requires `world.query`, the existing qualified
world/position adapters, and a game-frame callback. It does not allocate
an object handle or change the map.

Names are matched exactly, including case. If several indexed objects have
the same name, the result is `nil, err` with `err.code == "ambiguous"`.
The optional inheritance filter is applied only after the name is unique.
It does not choose one duplicate. An indexed object must expose the existing
qualified `IControlObject` receiver (for example an authored model object).
Editor-only gizmos, quest labels, and objects without the receiver are not
readable by this API. A stock LocalPortal's destination field is not
validated by this read: author a separate named model marker at the
target if you need a coordinate sample. These XYZ values are not a
teleport or a guarantee of safe landing.

```lua
local marker, err = dluma.world.marker_position("FinaleArrival", "ModelObject")
if not marker then return nil, err end
if not dluma.map.is_current(marker.map_generation) then return nil end
return marker.x, marker.y, marker.z
```

`not_ready`, `world_index_not_ready`, `not_found`,
`world_position_unavailable`, and `stale_map_generation` can be retried
on a later gameplay callback; don't repeatedly log expected misses.
`ambiguous` and `wrong_object_class` call for an authoring correction,
and `unsupported_capability` means the current host lacks the exact
bindings. After a map reload, reacquire the marker even if its name
didn't change.

[Example](../../../examples/named-marker-position/) uses a bounded wait and
logs a result once per map. Without an authored `FinaleArrival`, it will
report that the marker was not resolved. Future Player smoke: use a unique
named model object, two deliberate duplicates with different classes,
and a same-name map reload. Check the returned XYZ against the authored
object and verify the old map generation is no longer current.

For a player-relative distance or arrival, see [marker recipes](PLAYER_MARKER_DISTANCE.md).

Run the compiled Windows fixtures with `tests\run_world_marker_position_offline.bat`.
