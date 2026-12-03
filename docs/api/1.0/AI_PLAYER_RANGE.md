# Track a moving actor's range to the local player

`dluma.std.watch_ai_player_range(options)` gives project or map Lua the
distance checks and callbacks for an authored encounter. Use it around a
moving actor, not a fixed map marker. It does **not** spawn, move, or set
the target of an NPC. For now, give the actor its usual chase behavior in
the editor. Later, a movement command can use the sampled destination in
`on_approach` without changing how the reach action works.

- `entity` is an opaque `world.find` handle to a named, indexed `AI` or
  `HumanAI` on this map. Reacquire it on each load. This does not check
  the actor's health, its line of sight, or whether a path to the player
  is open. Use a clear test arena; proximity alone is not a hit check.
- `reach_radius` and `release_radius` are horizontal X/Z distances.
  `vertical_tolerance` is the maximum absolute Y difference. Bounds
  are inclusive. Use a larger release radius than reach radius so a
  player hovering at the threshold doesn't repeat the reach action.
- `on_reach(ctx, sample)` fires once when the actor comes into range
  (or is already in range at the first sample). Successfully handling
  it disarms it until the actor leaves the release bounds. Optional
  `on_approach(ctx, sample)` runs on each valid sample while not in
  reach or after leaving the release bounds. It is a place for script
  logic, not an engine movement order.
- Optional `reach_samples` (integer 1-64, default 1) makes `on_reach`
  wait for consecutive valid in-range samples. At the default interval,
  three samples require two more running timer checks after the first
  contact. Separate floors, leaving the inner radius, or an unreadable
  sample before reach reset the count. Time spent paused adds no samples.
  `on_approach` can still run while contact is being confirmed.
- Optional `on_exit(ctx, sample)` delivers one notification after a
  successful reach when the actor leaves the release bounds. This is
  useful for clearing a chase or wind-up effect. It runs before
  `on_approach` on that sample and is not fired by missing data, stale map
  handles, or cancellation. A retryable callback error does not replay
  this edge. Other callback errors retire only that watcher.
- Samples contain the original `entity`, fresh copied `actor` and
  `player` XYZ tables, `horizontal_distance`, `vertical_offset`
  (player Y minus actor Y), and `map_generation`.
- `interval` defaults to 0.2 seconds (range 0.1–5). Missed or unready
  samples do not count as leaving range. A callback may return
  `nil, error` with `retryable=true` to defer until the next sample;
  don't return that after doing a one-time action. Other callback
  errors stop only this watcher and call optional `on_error(ctx, error)`
  or log once. The watcher uses the pause-aware game timer, ends on
  map or script unload, and can be stopped with `handle:cancel()`.
  A stale map ends it silently.
- Declare `world.query`, `player.read`, and `game.read` in the mod
  manifest. Returns a watcher or `nil, error` if setup fails.

## Arena smoke test

Place a named `HumanAI` called `ArenaChaser` with a stock chase
behavior in the editor. Run this Lua function from the encounter's start
callback, once the actor is indexed. On a late spawn, retry the setup
from a subsequent gameplay callback rather than caching a failed lookup.

```lua
local function start_arena_chaser()
    local actor, err = dluma.world.find("ArenaChaser", "HumanAI")
    if not actor then return nil, err end

    return dluma.std.watch_ai_player_range({
        entity = actor,
        reach_radius = 1.5,
        release_radius = 2.5,
        vertical_tolerance = 1.0,
        reach_samples = 3, -- optional wind-up; defaults to immediate reach
        on_reach = function(ctx, sample)
            dluma.log("info", ("Arena chaser reached the player (%.1f units)")
                :format(sample.horizontal_distance))
            -- Fire an authored encounter action here, such as a scare cue.
        end,
    })
end
```

Verify one callback as the actor reaches the player, none on an upper
platform beyond the Y tolerance, none while paused, and no extra
callback until it leaves the outer bounds and reaches the player again.
Reload the same map and start with a fresh handle. The offline fixture
exercises the Lua callback logic; it does not test Player navigation.
