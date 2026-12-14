# Debounce map events in Lua

`dluma.std.debounce_game(seconds, callback[, on_error])` creates a reusable
trailing-edge debounce for Player project or map Lua. Call
`handle:trigger(...)` when an event arrives. Each accepted trigger replaces
the pending call, restarts the quiet interval, and keeps only the latest
arguments, including `nil` values. The callback receives those arguments,
not a timer context. Tables are passed by reference as in ordinary Lua.

- Choose 0.01 to 86,400 seconds. The interval rounds up to whole milliseconds
  of known unpaused gameplay time. Paused or unknown state does not count
  toward it and no callbacks accumulate for resume.
- Declare `game.read` in the manifest. Creating the handle does not allocate
  a timer; `trigger` checks the existing timer permission and needs one
  timer slot. It returns `true` or `nil, error`. It accepts up to 16 arguments.
- `handle:cancel()` drops only that handle's pending call. It returns `true`
  if it canceled one, or `false` otherwise. You can trigger it again in
  the same map load, including from its own callback.
- A map or script unload drops pending work. Create a fresh handle in each
  `on_map_load`, even when re-entering the same map by name.
- A thrown error or a returned `nil/false, error` goes to optional
  `on_error(error)`; without it, one warning is logged for that delivery.
  A throwing error reporter is also logged. Nothing else is canceled, and
  later triggers in the same map are still valid.

For a complete minimal script, see
[`examples/debounce-game/main.lua`](../../../examples/debounce-game/main.lua).
It logs the latest F8 press after 300 ms of active play. Use the same
`handle:trigger(...)` call inside your existing XUI or quest handler instead
of adding a key binding for your actual mod.

When testing in a disposable Workshop project, stage the example's
`main.lua` and `mod.dluma.json` under
`data/scripts/lua/project/example.debounce.game/`. Run
`python tools/validate_mod_package.py lock <package-folder>` from the DLUMA
checkout. See [the package guide](../../MODDING.md) for validation.

The compiled offline fixture is part of `tests/run_game_timer_offline.sh`.
