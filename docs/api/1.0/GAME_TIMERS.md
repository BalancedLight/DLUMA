# Pause-aware Lua timers (Player)

`dluma.timer.after_game(seconds, callback)` runs once;
`dluma.timer.every_game(seconds, callback)` repeats. Both return the normal
timer token or `nil, error`. Both use the same callback shape (`callback(ctx)`),
cancellation functions (`dluma.timer.cancel` and `mod:off`), and shared timer
limit as ordinary timers. Add `game.read` to your mod manifest and schedule
while an active map is available in Dying Light Player.

```lua
local mod = dluma.mod()
local timer

mod:on_map_load(function()
    local err
    timer, err = dluma.timer.every_game(15, function(ctx)
        -- Choose one ambient line here. This does not run while paused.
        dluma.log("info", "Ambient cue timer fired on " .. ctx.map)
    end)
    if not timer then dluma.log("warn", err.message) end
end)

mod:on_map_unload(function()
    -- DLUMA already retires game timers before this callback.
    timer = nil
end)
return mod
```

- Seconds must be finite, from 0.01 to 86,400. Pause freezes the current
  countdown, including a timer started while paused. Unknown pause state
  also freezes it; there is no wall-clock fallback. The first running
  sample, including after pause/unknown, starts a baseline, not a countdown
  tick. Only intervals between two running samples on the same map count.
- Counting uses frame elapsed time, capped at 250 ms per observed update,
  and never charges time from before the timer was scheduled. This is
  pause-gated frame time, not simulation time scaled by slow motion.
  A repeating timer runs at most once per eligible frame and starts its
  next full interval when it fires; it doesn't accumulate missed runs.
- Map exit, a subsequent map load (including another visit to the same
  named map), a generation change, or script unload retires the token.
  A fresh script already configured for the incoming map may also
  schedule during chunk initialization or `on_load`: the first
  matching `on_map_load` announces that scope and does not erase those
  timers. Their countdown still waits for running updates. You can
  schedule a new timer on the next map. Scheduling without an
  active map returns retryable `not_ready`. A non-Player context returns
  `unsupported_context`; denied access returns `permission_denied`.
- Ordinary `after`, `every` and rule timers still use wall time. This
  addition does not change authored boss periodic choices or migrate map
  scripts automatically. It requires the gameplay pause sampler described
  in [Pause events](GAME_PAUSE_EVENTS.md); an unsupported runtime without a
  pause sample leaves the timer waiting.
