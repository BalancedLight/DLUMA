# Choose project callbacks at a random game-time interval

`dluma.std.periodic_choice(options)` runs one callback from a local Lua
list after each randomly selected interval. It uses the existing pause-aware
map timer; it is not a boss SCR opcode and has no built-in chatter, audio,
or other effect. Use it in a project or map script in Player with
`game.read`. Each callback still needs the normal permissions for its own
actions.

```lua
local mod = dluma.mod()
local sequence

local function hint_at_bridge(ctx)
    dluma.log("info", "Bridge hint in " .. ctx.map)
end
local function hint_at_tower(ctx)
    dluma.log("info", "Tower hint in " .. ctx.map)
end

mod:on_map_load(function()
    local err
    sequence, err = dluma.std.periodic_choice {
        min_seconds = 6,
        max_seconds = 18,
        choices = { hint_at_bridge, hint_at_tower },
        on_error = function(ctx, problem, choice_index)
            dluma.log("warn", problem.code .. " in " .. ctx.map)
        end,
    }
    if not sequence then dluma.log("warn", err.code) end
end)

-- From a quest callback that ends the hint sequence:
local function stop_hints()
    if sequence then sequence:cancel(); sequence = nil end
end
mod:on_map_unload(stop_hints) -- The underlying timer already retires on exit.
return mod
```

- Supply a dense array of 1–16 functions. The helper snapshots the array
  when scheduling; later changes to it do not alter the running chooser.
  A function receives `(ctx, choice_index)`, using a one-based index.
  Adjacent choices may repeat.
- Both interval bounds are finite seconds in 0.01–86,400, inclusive,
  with at least one whole millisecond between or at the bounds. Equal
  bounds give a fixed delay. The first choice also waits, the next delay
  is sampled after a completed callback, and no interval is charged
  twice. Pause and unknown pause state stop the countdown; resuming
  does not replay missed calls. This is gameplay-frame time with the
  [normal timer rules](GAME_TIMERS.md), not wall time.
- The returned handle has `handle:cancel()`, which stops the chooser
  (also from within a choice) and returns true only when it stops an
  active request. Map exit, same-name reload or script unload retires
  the underlying timer. The next map must start a fresh chooser.
- An ordinary throw or `nil/false, error` stops only this chooser.
  A structured error with a string `code` is kept; otherwise the helper
  supplies `periodic_choice_failed`. Returning nothing or bare false
  skips work and allows the chooser to continue. `on_error(ctx, error,
  choice_index)` is called once if supplied, otherwise a bounded warning
  is logged. A throwing error reporter also results in one warning.
  The index is nil if scheduling the next interval was refused, rather
  than a particular callback failing. Runtime script budgets still apply.
- A request that cannot schedule its **first** timer returns `nil, error`
  synchronously and does not call the reporter. The chooser needs at most
  one normal timer slot and does not change ordinary timer or flow behavior.
