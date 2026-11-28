# Select the nearest authored marker

`dluma.std.nearest_named_marker(names[, expected_class])` compares one local
player position against up to 16 exact, case-sensitive marker names. It
reuses the integrated General API's current-map, local-player position and
named marker readers. It is not a level-wide search, teleport, navigation
or NPC query. It does not allocate a world handle for every marker.

Declare `player.read` and `world.query` and call from a gameplay callback:

```lua
local marker, err = dluma.std.nearest_named_marker(
    {"CourtyardGate", "StorageStairs", "WatchtowerDoor"}, "ModelObject")
if err then return nil, err end
if not marker or marker.distance > 25 then return end
-- One exact authored marker, already in this map generation.
return marker.name, marker.marker_position, marker.distance
```

The returned record contains `name`, copied `marker_position` and
`player_position` with x/y/z fields, 3D Euclidean `distance` (world
units), and `map_generation`. Ties select the earlier list entry.
Pass a dense array of 1 to 16 unique, nonempty names (up to 95 UTF-8 bytes
each; no control characters). `expected_class` is optional and applies
to each name. Names the host positively reports missing are skipped; if
all are missing, the result is nil with no error. An ambiguous, stale,
wrong-class, denied or unreadable candidate returns its structured
problem instead of selecting a misleading winner from a partial scan.
Reacquire after a map reload and do not poll errors every frame.

This source increment applies to the clean preview base; apply it **with
the existing integrated General API reads** before using it in a real
mod. On the standalone older preview, the callable reports
`unsupported_capability` rather than pretending player position or map
lifecycle exists. The source operation and regression fixture build in
an isolated Linux checkout with:

```sh
bash tests/run_nearest_named_marker_offline.sh
```

This builds the actual embedded Lua 5.4.8 helper with optimization and
tests it against fake read-only adapters. It is not a Windows Release
loader or Player result.
