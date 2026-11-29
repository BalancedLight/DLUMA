# Local player world position

`dluma.player.position()` returns an immutable copied table
`{x, y, z, map_generation}` from the qualified local Player actor on the
current map. Call it from a gameplay callback with `player.read`. This
Lua read needs no PlayerVariables handle and makes no engine changes.

XYZ is the stock world-space origin of the local `PlayerDI` actor's
resolved `IControlObject` base, not camera or reticle coordinates, a
marker, or an independently located input device. World origin (0,0,0)
is a valid position, not a missing-player sentinel. The engine accessor
is the same existing, fingerprinted `IControlObject::GetWorldPosition`
used for world objects, bound here specifically to the exact local actor
and guarded by matching level, frame, and map generation before and
after the copy.

```lua
local position, err = dluma.player.position()
if not position then return nil, err end
if not dluma.map.is_current(position.map_generation) then return nil end
return position.x, position.y, position.z
```

`not_ready`, `player_position_unavailable`, and `stale_map_generation`
are retryable: try again on a later gameplay callback after spawn or a
load. `unsupported_capability` is not retryable on the current host/build.
An old copy is not a new reading even within the same map; reacquire it
after player movement, replacement, or map reload. This Lua-only read does not change
the legacy player-handle method or its catalog status, provide camera/body
directions, or move the player.

[Example](../../../examples/player-position/) records one valid sample
per map with a short, pause-aware retry window (also requires
`game.read` for its timer). The Windows fixtures are part of
`tests\run_player_control_forward_offline.bat`. A future Player smoke
test should sample before and after player movement while turning the
camera separately, confirm the coordinates against the stock actor
position read, and verify the older sample is rejected after a same-name
map reload. No live session is required by the offline fixtures.
