# Apply changes to watched mod options

`dluma.std.bind_options(keys, on_change[, on_error])` makes it easier for
a global Lua mod to apply a group of its own player-editable settings.
It reads the initial values and uses one existing configuration event
subscription. No polling or restart is required for the Lua script to
hear changes to settings already editable by the game's mod UI.

Declare `"configuration.read"` and the locked configuration schema in the
package manifest. Pass a dense list of one to 16 distinct schema keys.
Key names are exact. The binding uses the same loader-owned preference
read as `dluma.configuration.get`: a missing, invalid or unreadable key
returns `nil, error` without publishing a partial binding or leaving a
subscription behind.

```lua
local mod = dluma.mod()
local binding, options

mod:on_load(function()
    local err
    binding, err = dluma.std.bind_options(
        {"show_overlay", "overlay_percent"},
        function(_, updated, change)
            options = updated
            dluma.log("info", "Applied option: " .. change.key)
        end,
        function(_, problem)
            dluma.log("warn", "Option read failed: " .. problem.code)
        end
    )
    if not binding then
        dluma.log("warn", "Could not bind options: " .. err.code)
        return
    end
    options = binding:snapshot()
end)

-- Your mod's callbacks use options.show_overlay and options.overlay_percent.
mod:on_unload(function()
    if binding then binding:cancel() end
end)
return mod
```

- `binding:snapshot()` returns a detached copy of all watched values;
  the initial copy includes normal Boolean, integer and string values,
  including false, zero and empty text. Registration does not invoke
  `on_change`.
- On a watched key's event, the binding re-reads **that key only**.
  A queued event older than the current saved value cannot restore the
  older value. If the resolved value did not change, the callback does
  not run. Unrelated keys do not trigger a read.
- `on_change(ctx, values, change)` receives a fresh full copy plus
  `{key, old_value, value}` describing what actually changed for this
  binding. These values are independent of the engine event's queued
  before/after fields. The callback must apply whatever behavior the
  mod needs; receiving an event is not proof that a resource changed.
- If the read fails later, the last accepted values are preserved.
  The optional `on_error(ctx, error)` receives the original failure;
  it can be handled without canceling other option updates.
- `binding:cancel()` unregisters the callback. It returns false if
  already canceled, and an old binding retains its last snapshot.

The preview's Lua UI/event delivery currently targets **global Lua
mods**. Project and map scopes cannot use this helper for live changes;
this does not change their existing configuration reads. This adds no
settings UI or new key-binding authoring, does not decide whether a
specific game change needs a restart, and does not hotload mods.
