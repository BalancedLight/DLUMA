# Observe actual game pause and resume in Lua

`mod:on_game_pause_changed(callback)` reports a known gameplay pause or resume
edge from the existing exact-build game-frame sampler. A mod can stop its own
repeated actions during a pause instead of guessing from input, frame rate,
menu visibility or a stalled timer.

```lua
local mod = dluma.mod()
local token, err = mod:on_game_pause_changed(function(ctx, paused)
    dluma.log("info", paused and "Gameplay paused" or "Gameplay resumed")
end)
if not token then dluma.log("warn", "No pause events: " .. err.code) end

mod:on_update(function(ctx, delta)
    -- Only run this mod's optional per-frame gameplay action on a known
    -- unpaused sample. Unknown is not the same as running.
    if ctx.game_paused ~= false then return end
    -- Do the mod's own work here.
end)
return mod
```

- Declare `game.read` in the normal manifest. Without approved read access,
  observation registration returns a structured permission denial and the
  update context does not expose a pause sample.
- `ctx.game_paused` is `true`, `false`, or absent (`nil`) on normal update
  callbacks. It is also present on the new pause-edge callback. Other
  callback types do not carry a potentially stale pause sample.
- Edges are only emitted between **consecutive known samples** on the same
  map generation. The first known value, including after an unsupported
  interval or a same-name map reload, is a baseline and does not emit an
  edge. Registering a listener is not confirmation that the current
  executable can supply a sample.
- The edge callback runs before that update's ordinary Lua timers and
  update listeners. Unregister the returned subscription with `mod:off(token)`.
  Neither this event nor reading `ctx.game_paused` changes engine state.
- Existing timer schedules remain wall-clock based; this patch does not
  convert them to game-time or queue events for missed frames. Existing
  update return/count behavior, normal context fields and delta are
  unchanged.

The loader samples once for the current authoritative Lua game-frame pump
and reuses the existing pause reader used by the boss clock and presence.
It does not add native offsets or bindings. Unsupported builds, the
frontend, and unavailable exact-frame observations yield an unknown value.
