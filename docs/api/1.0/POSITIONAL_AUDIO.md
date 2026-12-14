# Play a fixed-world one-shot sound

`dluma.audio.play_3d(event, position[, options])` submits one stock sound
at the given world point. Use it in a Player gameplay callback with
`audio.play` in a project or map Lua manifest. It requires the qualified
Windows DevTools Player profile, an active map and local actor, and the
live game audio owner.

```lua
local function play_impact(loaded_cue, impact)
    -- Copy the fields if impact is a read-only player/marker snapshot.
    return dluma.audio.play_3d(loaded_cue, {
        x = impact.x, y = impact.y, z = impact.z,
    }, {volume = 0.75, bus = "authored"})
end
```

`loaded_cue` must be a registered stock or Workshop cue in a bank already
available in the map. It is one ASCII identifier (1–127 bytes, letters,
numbers, underscore, dash and dots; no leading/trailing dot or adjacent
dots). A suffix such as `.wav` can be part of the bank key; this call
does not open a file or load a bank. This example does not supply a cue
or detect the impact.

Provide a plain table with finite `x`, `y`, and `z` from −1,000,000 to
1,000,000 world units. Use current-map points; do not carry an old point
into another map. The submission uses the stock fixed-world spatial
route, with looping off, near distance 5, pitch 1 and default flags.
No separate mixer or 2D fallback starts. The source does not follow the
player after submission.

- `volume`: the finite per-sound gain argument, 0 to 2, default 1. This
  does not change the master/category volume.
- `bus`: omit it or choose `"authored"`. The game chooses its normal
  route; this API cannot assign a bus. An explicit `"sfx"`, `"music"`, or
  `"ui"` returns `unsupported_bus`. Author the cue for the intended
  mixer route. Specific slider behavior still needs a Player check.
- Unknown options (including looping) return `invalid_argument`.

`true` means stock dispatch returned a positive sound handle, not that
someone heard a sound. The loader retains no emitter or engine handle.
Accepted one-shots use ordinary engine playback/lifetime; the Lua call
does not force an early stop at unload. New starts are rejected while a
map or owner is retiring, and no delayed start is queued or replayed.

`audio_not_ready` and `wrong_thread` can be retried from a later
eligible callback in the same context. `stale_map_generation` and
retirement `not_ready` mean to discard the old request. For
`audio_cue_unavailable`, check the cue and bank: a nonpositive return
does not distinguish a missing key from other native rejections. Do
not automatically replay `audio_start_unconfirmed`; stock dispatch may
already have entered.

For a fresh map-marker lookup in a quest handler, see the
[Workshop marker audio example](../../../examples/workshop-marker-audio/README.md).

The stock fixed-world route has previously produced mixer coordinates
matching an authored impact. This Lua wrapper and gain/bus validation
are verified offline, not on a live map. For a later Player smoke,
compare one short registered cue at two positions; include a missing
cue, two gain arguments, normal vs. zero relevant game slider, and
an unload attempt. Run offline fixtures with
`tests\run_positional_audio_offline.bat`.
