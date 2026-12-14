# Convert world points to and from an authored anchor

`dluma.std.anchor_frame(name_or_handle[, expected_class])` copies an
authored world object's current position and horizontal forward direction,
then provides two mathematical conversions. This lets a map author put a
checkpoint's arrival marker relative to a placed object instead of
hard-coding one global X/Y/Z destination. It also works for measuring
an approach or ordering encounter points around an anchor.

```lua
local checkpoint, err = dluma.std.anchor_frame("BridgeCheckpoint")
if not checkpoint then
    dluma.log("warn", "Checkpoint reference unavailable: " .. err.code)
    return
end

local destination, problem = checkpoint:to_world {
    forward = 3.0,
    lateral = -0.75,
    up = 0.15,
}
if not destination then
    dluma.log("warn", "Invalid checkpoint offset: " .. problem.code)
    return
end

-- destination now contains X/Y/Z for a destination or proximity check.
-- No player or game state has been moved by these calls.
local offset = assert(checkpoint:to_local(destination))
```

- Pass the exact object name or an opaque handle from `dluma.world.find`.
  The optional expected class is used only for named lookup, with that
  existing operation's class matching rules. Declare `world.query`.
  Name lookup needs `world.find`; either input must support live
  `object:position()` and `object:forward_direction()` on the current build.
  Not every authored object exposes both. An unsupported read returns
  its error, not a guessed heading. A near-vertical orientation has
  no usable horizontal heading and reports `anchor_horizontal_forward_unavailable`.
- Inputs and destination use bounded finite coordinates in world units.
  World points use `{x,y,z}` (each within ±1,000,000). Offsets use
  `{forward,lateral,up}` (each within ±3,000,000); an out-of-range
  converted world point is rejected.
- The horizontal X/Z heading is normalized and Y is preserved as a
  separate up/down offset. For forward `{x=fx,z=fz}`, positive lateral
  is `{x=fz,z=-fx}`: a +Z-facing anchor gives positive lateral toward +X.
  This is a yaw-only basis, not a camera, skeletal, pitch, roll or
  collision transform.
- The returned table includes copied `name`, `class_name`, `id`,
  `map_generation`, `origin`, `forward` and `lateral`. The two methods
  use their own captured copy. Changing the public table does not
  alter their results. The underlying reads use the same tracked handle
  and revalidate identity, but are not an atomic transform capture. The
  frame stays a mathematical sample; recapture when the anchor moves or
  the map reloads, even if its name is unchanged.

This does not look up the player position, move the player, settle an
arrival, or change quest or save state. Use a qualified map/player API
or authored portal separately. Treat absent/wrong-class candidates and
stale results as local errors rather than stopping unrelated logic.
