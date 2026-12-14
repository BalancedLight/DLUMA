# Distance and arrival at authored markers

These helpers use the integrated local-player and exact-marker position
reads. No custom coordinate sampler or object handle is needed. Run them
from a Player gameplay callback with `player.read` and `world.query`.

| What you want | Call |
| --- | --- |
| Distance to one marker, or the nearest of several | `dluma.std.nearest_named_marker(names[, expected_class])` |
| Are we within reach on this floor now? | `dluma.std.player_within_marker(name, radius, vertical_tolerance[, expected_class])` |
| Notify me on entry or exit without running while paused | `dluma.std.watch_marker_range(options)`, with `game.read` for the timer |

## Distance to one or more candidates

```lua
local sample, err = dluma.std.nearest_named_marker({"BridgeCheckpoint"}, "ModelObject")
if err then return nil, err end
if not sample then return nil end  -- None of the requested names was found.
return sample.distance
```

Provide a list of 1 to 16 unique, exact, case-sensitive names. Add another
name to the list to compare candidates. The return value contains the
winner's `name`, `distance` (straight-line 3D game world units),
`player_position`, `marker_position`, and `map_generation`. Each position
is a copied XYZ table. A distance tie keeps the first marker in your list.
Missing markers are skipped; if all are missing the result is `nil`
without an error. Other errors, including duplicate names, are returned
without silently choosing an alternative. Retry only on a later gameplay
callback and within a bounded wait; expect the index and the player to
become ready separately.

## Arrival without counting a floor above

For an instantaneous arrival check use
[`player_within_marker`](PLAYER_MARKER_PROXIMITY.md). For a callback as the
player moves, use
[`watch_marker_range`](MARKER_RANGE_WATCH.md). Both check X/Z reach plus
independent Y tolerance. A positive 3D distance alone does not determine
whether the player is on the same floor. None of these reads checks
collision, writes a checkpoint, or moves the player. Reacquire coordinates
after reload, and use `dluma.map.is_current(sample.map_generation)` if
you keep a copy across callbacks.

The [example project](../../../examples/marker-distance-arrival/) logs
one nearest-marker result and, separately, the first arrival within the
bridge marker's horizontal and vertical bounds. Author unique indexed
`ModelObject`s named `BridgeCheckpoint` and `CourtyardCheckpoint` (or
adapt the names to your map). The Lua entry points and example are exercised
together in offline Windows tests with fake engine data, not a live map.

Run the fixture: `tests\run_marker_distance_integration_offline.bat`.
