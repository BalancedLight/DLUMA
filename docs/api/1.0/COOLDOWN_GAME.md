# Rate-limit map events in Lua

`dluma.std.cooldown_game(seconds, callback)` creates a leading-edge rate
limit for one Player project or map Lua load. The first eligible
`handle:trigger(...)` invokes the callback synchronously with those arguments.
Further triggers during the cooldown are dropped. The timer never calls the
callback itself, queues arguments, or replays rejected events.

- Choose 0.01 to 86,400 seconds, rounded up to whole milliseconds. The
  cooldown counts known unpaused gameplay time. Pause and unknown pause
  state do not reopen the gate. The initial eligible trigger still runs
  synchronously; if you want to suppress the trigger itself in a menu,
  call it only from your gameplay event or pause-aware logic.
- Declare `game.read`. The constructor does not allocate a timer. A trigger
  reserves one timer slot before running author code. It returns `true` if
  the callback finished without signaling an error, `false` if it was
  dropped, or `nil, error` on failure. The callback's normal return values
  are not forwarded.
- A thrown exception or returned `nil/false, error` is reported to the caller.
  That attempt still consumes the cooldown, so a repeated event cannot
  keep retrying a broken callback every frame. Other timers are unchanged.
- Map or script unload retires the timer and invalidates the handle,
  including when the same map is reloaded. Make a new handle in each
  `on_map_load`. The legacy wall-clock `dluma.std.cooldown()` is unchanged.

The [minimal F8 example](../../../examples/cooldown-game/main.lua) logs
the first eligible press and drops subsequent presses until 750 ms of
gameplay has elapsed. Instead of F8, call `handle:trigger(...)` from an
authored sensor or quest callback when your effect should run.

To try the example in a disposable Workshop project, stage `main.lua` and
`mod.dluma.json` under `data/scripts/lua/project/example.cooldown.game/`
and run `python tools/validate_mod_package.py lock <package-folder>`
from the DLUMA checkout. See [the package guide](../../MODDING.md).
The compiled offline fixture is part of `tests/run_game_timer_offline.sh`.
