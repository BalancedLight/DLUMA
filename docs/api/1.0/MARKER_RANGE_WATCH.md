# Watch player entry and exit at an exact authored marker

`dluma.std.watch_marker_range(options)` uses one pause-aware map timer and
the same copied player and marker positions as
[`player_within_marker`](PLAYER_MARKER_PROXIMITY.md). It is for map or project
Lua in Player. Declare `game.read`, `player.read` and `world.query`. This is
an opt-in proximity check, not a native sensor, a line-of-sight test,
or a game-state change.

```lua
local mod = dluma.mod()
local bridge_watch

mod:on_map_load(function()
    local err
    bridge_watch, err = dluma.std.watch_marker_range {
        name = "BridgeCheckpoint",
        expected_class = "ModelObject",
        interval = 0.2,
        enter_radius = 4,
        exit_radius = 5,
        enter_vertical_tolerance = 1.25,
        exit_vertical_tolerance = 1.75,
        on_enter = function(ctx, marker)
            dluma.log("info", "Entered " .. marker .. " on " .. ctx.map)
        end,
        on_exit = function(ctx, marker)
            dluma.log("info", "Left " .. marker .. " on " .. ctx.map)
        end,
    }
    if not bridge_watch then dluma.log("warn", err.code) end
end)

-- Call this from an authored quest callback when the watch is no longer needed.
local function stop_bridge_watch()
    if bridge_watch then bridge_watch:cancel(); bridge_watch = nil end
end
mod:on_map_unload(stop_bridge_watch)
return mod
```

- The marker is one exact name, with optional exact class passed to the
  existing reader. Four explicit finite bounds, each 0–1,000,000 world
  units, define two X/Z radii and two independent Y tolerances. The two
  exit bounds must be at least as large as their corresponding enter
  bounds. Use larger exit bounds where position jitter would otherwise
  retrigger a callback. Equality is inside the bounds.
- The initial confirmed outside sample is silent; the first confirmed
  inside sample emits enter even if the player starts there. Once inside,
  a sample must be outside the outer bounds to emit exit. Once outside,
  the inner bounds must be reached before another enter. Between the
  bounds, the last confirmed state holds.
- Each watch uses one normal map timer slot with a finite interval of
  0.1–5 seconds (default 0.2). Pause and unknown pause state freeze that
  timer, so nothing accumulates to replay when the player resumes.
  This tests samples only; very brief crossings between samples can
  be missed. It does not guarantee a crossing will be observed.
- Missing player/marker and stale-generation results that are marked
  retryable do not reset the state, emit edges, or log each sample.
  When the read recovers, the next confirmed sample applies the same
  prior-state thresholds. No sample ever carries over to a new map.
- Provide at least one of `on_enter(ctx, name)` or `on_exit(ctx, name)`.
  The handle's `cancel()` returns true only if it stops an active watch.
  You can cancel from within an edge callback. Map/script unload and
  same-name reload retire the watch without emitting an exit; schedule
  a fresh one for the next map.
- A terminal read error, thrown edge callback, or edge callback returning
  `nil/false, error` stops just the watch and calls optional
  `on_error(ctx, error)` once. Otherwise the helper logs one warning.
  A throwing reporter also logs once. Bare false/no return is not an
  error. Runtime Lua budgets still apply. Initial admission failures
  return `nil, error` instead.
- This uses the published [map identity API](MAP_CONTEXT.md), but still
  returns `unsupported_capability` at admission without both integrated
  position readers. This helper introduces no new native binding.
