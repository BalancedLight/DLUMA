# Verify one arrival near an authored marker

`dluma.std.await_marker_arrival(options)` reports an observed arrival
without moving the player. For example, arm it in an authored phase
**before** a stock same-map `LocalPortal` activates. Use a unique,
stationary, runtime-visible named marker next to the landing point.
Keep normal stock activation separate from this observer.

- Required: `name`, `radius` (horizontal X/Z), `vertical_tolerance`
  (absolute Y difference), `timeout` (0.1 to 60 seconds), and
  `on_done(ctx, result)`. The horizontal and vertical bounds are inclusive
  and use [the same units and limits](PLAYER_MARKER_PROXIMITY.md) as
  `player_within_marker`. Optional: `expected_class` and
  `interval` (0.1 to 5 seconds, default 0.2).
- The synchronous first sample must establish that the player is outside
  the destination bounds. Inside returns `already_at_destination`.
  If the player, marker or adapter isn't ready, the read's error is
  returned instead. In both cases no attempt is armed.
- The timeout counts pause-aware gameplay frame time, not wall time.
  Pause and unknown pause state freeze both timers. The deadline takes
  one final sample, even if the regular poll is not due. The attempt
  stops after that sample; there is no overdue replay. Uses two ordinary
  game timer slots with no background work when not armed.
- `result.status` is `arrived` if a sample passed both bounds, including
  at the deadline; `timed_out` if the final sample was outside; or
  `unavailable` if the final read was retryable but inconclusive.
  A non-retryable read ends immediately as `failed`. The result
  includes `name`, `map_generation`, and `error` for unavailable
  or failed reads. `same_floor = true` on arrival means the observed Y
  difference was within tolerance, not a floor or collision query.
- `attempt:cancel()` stops both timers and returns true once if active.
  Cancel, map retirement (even a same-name reload), or script unload
  emits no completion callback. Retryable failures between samples
  don't log or terminate early. A completion callback that throws logs
  once and does not re-arm. No per-frame trace is enabled.

Declare `game.read`, `player.read`, and `world.query` for your
Player project or map Lua script. From a map gameplay callback, arm the
attempt and let your map's own stock action handle movement:

```lua
local attempt, err = dluma.std.await_marker_arrival {
    name = "PortalLandingWitness",
    expected_class = "ModelObject",
    radius = 2.5,
    vertical_tolerance = 0.75,
    timeout = 6,
    on_done = function(_, result)
        if result.status == "arrived" then
            dluma.log("info", result.name .. " reached within arrival bounds")
        else
            dluma.log("warn", result.name .. ": " .. result.status)
        end
    end,
}
if not attempt then dluma.log("warn", "Could not arm arrival: " .. err.code) end
```

This confirms only an outside-to-inside position observation in one map
lifetime. It does not tell you whether the portal accepted an action,
what caused movement, whether an actor respawned, or if the landing is
safe. Keep the departure and destination far apart and out of walking
reach when using it as a disposable portal test. For recurring entry
and exit, use [the marker range watcher](MARKER_RANGE_WATCH.md).

Windows offline regressions: `tests\run_marker_distance_integration_offline.bat`.
Fixtures test position samples and game timers, not a stock portal transaction.
