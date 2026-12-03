# Local Player control-object direction

`dluma.player.control_forward()` returns a read-only copy
`{x, y, z, map_generation}` on a qualified Player gameplay frame. The
XYZ direction is normalized, in world coordinates. It describes the
current local player's **control object**, not the rendered body, weapon
aim, reticle, or camera. It doesn't implement or proxy
`player:body_direction()` or `player:look_direction()`.

Calls require `player.read`, a supported Dying Light Player image
(standalone or an exact editor-to-Player handoff), a live map and local
player, and the existing qualified frame and `IControlObject` forward
adapters. It makes no engine mutations and returns no pointer or handle.

A map script can use it to bias a directional effect or a hint. For
example, in a gameplay callback, compare the new direction with a
normalized in-world reference:

```lua
local forward, err = dluma.player.control_forward()
if not forward then return nil, err end
if not dluma.map.is_current(forward.map_generation) then return nil end
local along_reference = forward.x * reference.x
    + forward.y * reference.y + forward.z * reference.z
return along_reference >= 0.7
```

For directional map hints, `dluma.std.player_facing_marker("Portal", 0.7)`
returns `{name, facing, dot, horizontal_distance, map_generation}`.
It compares the horizontal control direction with the direction to an exact
named marker. A dot of 1 is straight ahead, 0 is to either side, and -1 is
straight behind. It ignores vertical separation. Combine it with
`player_within_marker` when floors or range matter. It uses sequential
read-only samples from one map generation, not a camera or an atomic
engine query. No usable horizontal direction returns a retryable error,
not a false match. The mod needs `player.read` and `world.query`.

`not_ready` (no active map), `player_control_forward_unavailable` (no
qualified actor/frame at the instant of the call), and
`stale_map_generation` (map owner changed) are retryable. Retry on a
later gameplay callback, not a tight loop. `unsupported_capability`
means the required host/profile/adapter is unavailable; don't probe
each frame. A missing sample is not a zero vector. Acquire a new
sample after any map reload or player replacement.

[Example package](../../../examples/player-control-forward/) logs one
unit vector per map when it becomes available; it stops after a bounded
wait, at a terminal error, or at map unload. It uses `game.read` for
the pause-aware retry timer in addition to `player.read`.

The implementation reuses the existing authoritative local Player frame
borrow and the fingerprinted `IControlObject::GetForwardVector` path;
it checks actor, frame token, level, module identity and map generation
before publishing a copy. A missed sample cannot disable unrelated
APIs. The Lua bridge and borrowed-frame composition are tested offline.
Run the offline fixtures from the repository with
`tests\run_player_control_forward_offline.bat`.

A later Player smoke run should compare two clearly different control
orientations, verify length near one, and confirm that a sample from the
first load is no longer current after a same-name map reload. Do not
score the result as camera or body facing.
