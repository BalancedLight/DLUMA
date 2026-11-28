# Read an option's effective value and metadata in Lua

`dluma.configuration.describe(key)` returns a detached option table, or
`nil, error`. It describes one exact option owned by the calling mod. Declare
`configuration.read` in the locked package's access list. No new config
entry, menu item, or write permission is needed.

The result always contains `key`, `type`, `label`, `description`, `value`,
`default` and `has_saved_override`. The current and default values are
typed, so false, zero, and empty text remain distinct from an error.

- **Boolean:** `type == "boolean"`; no extra fields.
- **Integer:** `type == "integer"`; `minimum`, `maximum`, and `step`.
- **Keybind:** `type == "keybind"`; bounds 1–254 and step 1. The value and
  default are Windows virtual-key integers, not localized display names.
- **Enum:** `type == "enum"`; `options` is an ordered list of
  `{value, label}` pairs, and the effective value is the option ID.
- **Text:** `type == "text"`; `max_length` is the schema's character limit,
  not its byte limit.

`value` uses the same validated resolver as `configuration.get`.
`has_saved_override` says whether there is a valid saved record. It can be
true even when the value equals the default, including legacy saved values
mapped to the current default. A stale, unsafe, or unreadable record is
an error; the call does not silently replace it with the default.

```lua
local mod = dluma.mod()
local watched = "overlay_key"

local function report()
    local option, err = dluma.configuration.describe(watched)
    if not option then
        dluma.log("warn", "Option unavailable: " .. err.code)
        return
    end
    if option.type == "keybind" then
        dluma.log("info", ("%s uses key %d (default %d)"):format(
            option.label, option.value, option.default))
    end
end

mod:on_load(report)
-- Existing configuration-change delivery from the Mods menu is for global
-- Lua mods. Read again on that event; an old table never refreshes itself.
mod:on_config_changed(function(_, change)
    if change.key == watched then report() end
end)
return mod
```

This Lua-specific read works in a supported script scope that has an
approved option schema. An activated project or map Lua owner uses its own
locked schema, so refreshing the global Mods list neither resets its schema
nor switches it to another owner's settings. This does not change event
scope, add a project/map options menu, reload mods, or say that a game
preference can be applied without a restart. Old loader hosts report
`host_adapter_unavailable` for this method while `configuration.get`
continues working.
