# Observe sampled local-player health loss

In a Player project/map Lua package, declare `game.read` and `player.read`.
Start `dluma.std.watch_player_health_loss(options)` inside `on_map_load`:

```lua
local watch, err = dluma.std.watch_player_health_loss {
    interval = 0.25,
    threshold = 5,
    on_loss = function(previous, current, lost_points)
        -- For example, show a brief encounter cue.
        dluma.log("info", ("Health fell by %.1f: %.1f -> %.1f")
            :format(lost_points, previous.health, current.health))
    end,
    on_error = function(problem)
        dluma.log("warn", "Health watch stopped: " .. problem.code)
    end,
}
if not watch then dluma.log("warn", err.code) end
```

- `on_loss(previous, current, lost_points)` is required. Both snapshot tables
  contain `health`, `max_health`, `alive` and `map_generation`, with copies
  independent of the next sample.
- `threshold` is a finite nonnegative number of **health points**, not a
  percentage. Omit it to report any positive net decrease. A loss equal to
  the threshold is reported. Smaller declines still update the baseline and do
  not accumulate. Healing and unchanged samples do not report.
- `interval` is 0.1 to 5 active gameplay seconds (default 0.2). Known pause
  and unknown pause state do not sample, advance the timer, or queue callbacks.
- `on_error(error)` is optional. A non-retryable read error or a failed
  callback stops just this watch and invokes its error reporter once. If no
  reporter handles it, DLUMA logs a warning. The constructor reports setup
  failures as `nil, error`.

The first living sample is silent. Retryable read gaps, dead samples and
changed maximum health break comparisons across the discontinuity. For an
author-driven player replacement that may occur entirely between samples, call
`watch:rebaseline()` once the operation takes effect, before comparing another
sample. The rebaseline call discards only this watch's old sample; it does not
read or change player state. It returns false for a stopped or retired watch.

This is **not a native damage or death event**. It observes net changes between
living samples, so it can miss brief changes, multiple hits can appear as one
loss, and the lethal decrement is not reported once the player is marked dead.
It does not know hit timing, source, cause, damage type, or actor identity.
An unobserved replacement at the same maximum health cannot be distinguished
from a decrease unless the script explicitly re-baselines. Use
[the alive-state watcher](WATCH_PLAYER_ALIVE.md) for sampled alive transitions.

`watch:cancel()` stops this watch and returns true once if it was active.
Map or script retirement silently discards it, including a same-name map
reload. Start a fresh watch for every new `on_map_load`. One watch uses one
map timer slot and leaves other watchers and timers unaffected.

Run the offline embedded-Lua cases with
`tests/run_player_vitals_snapshot_offline.sh`.
