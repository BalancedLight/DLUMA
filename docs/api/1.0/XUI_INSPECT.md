# Inspect one rooted XUI node

`dluma.xui.inspect(screen, rooted_path, properties)` returns a table of
copied live values for the requested properties. It addresses one node by
exact ancestry, not by a leaf ID that may repeat elsewhere in the HUD.

```lua
local values, err = dluma.xui.inspect(
    "HUD.xui",
    "/HudRadar/G_Group/I_BgExterior",
    { "visible", "position", "opacity", "color" }
)

if values then
    dluma.log("info", ("Radar background: x=%.1f, opacity=%.2f")
        :format(values.position.x, values.opacity))
else
    dluma.log("warn", "Radar background read unavailable: " .. err.code)
end
```

- Pass a screen name or `nil` for `HUD.xui`. The path must begin with `/`;
  `/Panel` selects a direct child of the screen, and `/Left/I_Image` and
  `/Right/I_Image` identify different nodes. A missing node or ambiguous
  ancestor returns the existing resolver error. No short-name or alternate
  screen lookup is attempted.
- Pass a dense array of one to eight **distinct** supported properties.
  Available names are `visible`, `opacity`, `position`, `color`, `text`,
  `animation_playing`, `animation_time`, and `animation_speed`. The named
  fields use the same values as `selector:get()`, including false, zero,
  and empty text where applicable. Color is RGB, not RGBA. Position is
  relative to the parent. Some properties require a visual, text, or
  timeline receiver and are not available on every node.
- This is a read-only scripting convenience. A failed requested getter
  returns `nil, error`, preserves the getter's code and retryability, and
  returns no partial table. It does not automatically retry. Call only
  when you need the values, not as a per-frame screen scan.

Declare `ui.overlay` and use a game-frame callback on a Player build where
the existing `hud.visibility` readers are ready. The helper uses
`dluma.xui.element` with `dluma.hud.get_property` (scalars),
`dluma.hud.get_vector_property` (position and color), and
`dluma.hud.get_text` (stored text). Every getter independently resolves
the exact path in the current live tree. There is no public node-instance
token, so this is **not an atomic document snapshot or a guarantee of
instance continuity** across a rebuild. If a rebuild is underway, wait for
its documented completion before inspecting.

For a disposable in-game smoke check later, add two identically named
leaf IDs under different parents with different property values. Read
each with its rooted path. Confirm that a wrong path, duplicated sibling
ID, or unsupported property/receiver returns an error without selecting
one of the other nodes. After a completed HUD replacement, inspect again
and verify the values reflect the current document.
