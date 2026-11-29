# Observe changes in the local player's alive state

`dluma.std.watch_player_alive(options)` is a Player project/map Lua helper built
on the existing `dluma.player.vitals()` and pause-aware map timer. Declare
`game.read` and `player.read`. It accepts an options table with:

- `on_change(vitals, previous_alive)`, required. The current copied sample
  contains `health`, `max_health`, `alive` and `map_generation`.
- `interval`, optional. The default is 0.2 active gameplay seconds.
  Choose 0.1 to 5 seconds; one watch uses one timer slot and samples no
  more than ten times per second of known unpaused gameplay.
- `on_error(error)`, optional. Terminal read errors or thrown/returned
  callback errors stop just this watch and call the reporter once. If
  it is absent or throws, the helper logs a warning instead.

The first valid sample, even if it is already dead, establishes a baseline
and does not call `on_change`. An unavailable or stale sample breaks that
baseline, and the next valid sample establishes a new one. This avoids
reporting a fresh spawn as a recovery across missing data. Paused and
unknown game time does not sample or build a queue.

This is a **sampled stock alive flag**, not an exact native death or respawn
event. The game can mark the player as acting dead with positive health.
Changes that occur and reverse between samples may be missed; the API does
not prove actor identity or the cause of an observed change.

The constructor returns a handle or `nil, error`. Its `:cancel()` returns
true only when it stops an active watch; it can be called from its own
callback. Map and script unload retire the watch silently. Start a new
watch in `on_map_load`, even for a same-name reload. Pending or failed
watches do not affect other subscribers or timers.

See the [complete example](../../../examples/watch-player-alive/main.lua).
To prepare a disposable Workshop package, use its `main.lua` and manifest
under `data/scripts/lua/project/example.watch.player.alive/`, then follow
[the lock and validation commands](../../MODDING.md). The compiled Lua
regressions run via `tests/run_player_vitals_snapshot_offline.sh`.
