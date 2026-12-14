# Check whether the player is near an authored map marker

`dluma.std.player_within_marker(name, radius, vertical_tolerance[, expected_class])`
reads the current local player and one exact named marker. It returns
`true` if the X/Z distance is within `radius` **and** the absolute Y
difference is within `vertical_tolerance`. Both boundaries are inclusive.
It returns `false` if the positions were read and the player is outside
either bound. Distances are measured in game world units; both bounds must
be finite numbers from 0 through 1,000,000 (zero requires an exact match
along the corresponding axes).

Unlike a single 3D distance, a larger horizontal radius need not include
the floor above. This is an instantaneous position check, not geometry
or collision testing, and it creates no sensor, polling, or movement.

Use it in a project or map Lua gameplay callback with `player.read` and
`world.query`. The marker name is exact, case-sensitive UTF-8 (1–95 bytes,
no controls). The optional expected class is passed unchanged to the same
qualified named-marker reader. It does not fall back to a different object.

```lua
-- At a quest callback: allow a 6-unit horizontal radius, but only 1.25 up/down.
local inside, err = dluma.std.player_within_marker(
    "BridgeCheckpoint", 6, 1.25, "ModelObject")
if inside == nil then
    -- Do not confuse unavailable endpoints with being outside the area.
    -- Retry at a later authored callback if err.retryable; don't log every frame.
    return nil, err
end
if inside then
    -- The local player is within both authored bounds.
end
```

A failure returns `nil, error`, not `false`. Known absence returns
retryable `local_player_unavailable` or `marker_not_found`, and no active
map returns retryable `not_ready`. A map change during either read, or a
returned marker with a different/missing generation, returns retryable
`stale_map_generation` even when the map name matches. The player stamp
is checked when provided; the active generation is checked before and after
both reads. Permission, ambiguity and wrong-class errors are passed through
without reclassifying them as proximity or retry results. Invalid inputs
or copied points are not treated as missing positions.

This Lua helper uses [`dluma.map.current` and `dluma.map.is_current`](MAP_CONTEXT.md)
for lifecycle, and the integrated [player](PLAYER_POSITION.md) and
[named marker](WORLD_MARKER_POSITION.md) readers. For a distance or nearest
marker with those readers, see [marker recipes](PLAYER_MARKER_DISTANCE.md).
For a one-shot observation of arrival after a stock portal, see
[Await marker arrival](AWAIT_MARKER_ARRIVAL.md). A preview without either position
reader reports `unsupported_capability`. The compiled offline tests use
controlled position samples and do not qualify the Windows game bindings.
