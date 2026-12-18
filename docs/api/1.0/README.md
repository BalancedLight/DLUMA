# DLUMA API 1.0

DLUMA API 1.0 is the common contract used by Lua, C#, C, and C++ mods. Its canonical source is `api/catalog/`; generated SDKs and metadata carry the catalog version and hash.

Use the [API reference](API_REFERENCE.md) for operations and the [capability matrix](CAPABILITY_MATRIX.md) for implementation status. All languages share ownership, scope, access declarations, threading rules, handle lifetimes, quotas, and structured results. An operation whose game adapter is unavailable returns `unsupported_capability`.

[Object reflection](REFLECTION.md) covers the optional read-only C, C++ and Lua metadata service for existing world handles.

## Entry points

| Language | Entry point |
| --- | --- |
| Lua | `local mod = dluma.mod()` |
| C# | Implement `IDlumaMod.OnStart` and `IDlumaMod.OnStop` |
| C and C++ | Export `DLUMANativeMod_GetApiV2` |

Native, then C#, then Lua activate in that order. Shutdown reverses it. Lua is sandboxed; native and C# code have full process access and require player approval that takes effect on the next launch.

## Packages

A mod directory contains `mod.dluma.json` and `mod.dluma.lock.json`. Configurable mods also provide `config.dluma.json`.

- Lua: `data/scripts/lua/<scope>/<mod-id>/`
- C#: `mods/csharp/<scope>/<mod-id>/`
- Native: `mods/native/<scope>/<mod-id>/`

Map packages insert `maps/<map-name>` after the language root. Folder-derived language, scope, map, and mod ID must match the manifest. The lock records package files by relative path, size, and SHA-256.

Approval is evaluated against the complete selected package, including its configuration schema and companion content. Editable player preferences are stored separately from the package schema.

See [Creating a DLUMA mod](../../MODDING.md) for examples and packaging commands, or [migration](BREAKING_CHANGES.md) for older mods.

## Player tuning

### Read the current player's vitals

In a Player gameplay callback with `player.read`, get health, computed
maximum health, and stock alive state from one sample:

```lua
local vitals, err = dluma.player.vitals()
if vitals and vitals.alive and vitals.health / vitals.max_health < 0.25 then
    -- Show an encounter hint or lower an optional effect here.
end
```

The returned table is a copy; its `map_generation` identifies the sampled
map, not a persistent player or a save slot. Query again after respawn or map
reload. `alive` is the game's acting-alive state, not derived from health:
the game can report `false` while health is above zero. `nil, err` means no
usable sample (for example an absent map, unavailable Player build, or missing
permission), not a dead player. The existing individual player-handle methods
are unchanged. To observe changes across samples, see
[watching the player's alive state](WATCH_PLAYER_ALIVE.md) or
[watching sampled health decreases](WATCH_PLAYER_HEALTH_LOSS.md). For a copied normalized
world direction from the local control object, see [control forward](PLAYER_CONTROL_FORWARD.md). To read coordinates without a handle,
see [local player position](PLAYER_POSITION.md). To read an authored object's
coordinates by exact name, see [named marker position](WORLD_MARKER_POSITION.md).
For distance, nearest choice and arrival, see [marker recipes](PLAYER_MARKER_DISTANCE.md).
For proximity among actors in the active level's named index, see
[indexed AI proximity](AI_NEARBY_INDEXED.md). To verify an existing actor
handle without a position query, see [AI identity inspection](AI_INSPECT.md).
For Lua callbacks as a moving actor approaches and reaches the player, see
[AI/player range](AI_PLAYER_RANGE.md).

[Validate custom skill trees and plan rank purchases](CUSTOM_SKILL_TREES.md).

### Player-variable overrides

Player-variable overrides support global, project and map mods with `world.write`
access. They are transient and owned by the calling mod. Player replacement
invalidates prior handles; reacquire the local player before applying new values.

## Map scripting

[Combat API and availability](COMBAT.md)

[Read and compare the current Player map identity](MAP_CONTEXT.md)

[Check player proximity to one exact marker](PLAYER_MARKER_PROXIMITY.md)

[Watch entry and exit at an authored marker](MARKER_RANGE_WATCH.md)

[Rate-limit map script events without queuing them](COOLDOWN_GAME.md)

[Coalesce bursts of map script events](DEBOUNCE_GAME.md)

[Choose project callbacks at random game-time intervals](PERIODIC_CHOICE.md)

## Positional one-shots

Use [positional audio](POSITIONAL_AUDIO.md) for a loaded stock or Workshop
cue at a fixed world point. It does not open a companion bank or expose a
playback handle.

## Companion audio

[Play and stop exact cue instances](AUDIO_CUE_INSTANCES.md)

## Configuration key bindings

Configuration schemas can declare `type: "keybind"` with an integer default Windows virtual-key code from 1 through 254. The configuration screen displays a key name and captures a replacement when the player edits the binding.

Mods receive an integer from `configuration.get`. Key bindings use the same saved-value format as integer settings; bounds and step are implicit.

Integer settings may specify `legacyDefault` in JSON schemas (or `legacy_default` in Lua schemas) to map one previously saved, now out-of-range integer to the current default. Other invalid saved values remain errors. The value is saved when the player changes the setting.

[Apply live mod options in Lua](LIVE_MOD_OPTIONS.md)

[HUD visibility and shared handlers](HUD_ACTIONS.md)
