# Inspect the last sensor music decision in Player

`dluma.audio.music.sensor_status()` is a read-only Lua call for a current
Project or Map script with `audio.play`. Call from a normal Player game
frame, for example from your registered diagnostics action:

```lua
local function report_sensor_music()
    local result, err = dluma.audio.music.sensor_status()
    if not result then
        dluma.log("info", "Sensor music unavailable: " .. err.code)
        return
    end
    dluma.log("info", ("%s; selected=%s; sequence=%s; cue=%s; MAIN probes=%d"):format(
        result.reason, result.selected_preset or "(none)",
        result.sequence_preset or "(none)", result.cue or "(none)",
        result.main_probe_attempts))
end
```

This reports the last completed stock-sensor decision of the current map
generation, not a fresh engine call. `selected_preset` is the validated
current stock selection; `sequence_preset` can still be the audio finishing
from an earlier selection. `cue` is the current phase's resolved name when
there is one. `phase`, `playback`, `main_probe_attempts` and `map_generation`
are numbers. Phase: 0 idle, 1 INTRO, 2 MAIN, 3 END. Playback: 0 stopped,
1 acquiring, 2 pending, 3 playing, 4 loop delay, 5 releasing.
Preset and cue fields are nil when not available.

| Reason | What the sensor observed |
| --- | --- |
| `idle` | No enhanced sensor sequence is active for the observed selection. |
| `active` | The sensor sequence controller has a lease, with phase and playback describing its state. |
| `main_cue_unavailable` | The selected enhanced preset's MAIN did not resolve on an existing native probe. This does not distinguish an absent asset from a temporarily unavailable engine receiver. |
| `api_music_owned` | The existing API music path takes precedence. No other mod's identity is exposed. |
| `selector_pending` | A sensor was occupied but the stock preset had not been validated. |
| `waiting_for_stock` | Stock selection does not currently permit ambient playback. |
| `waiting_for_ambient_hold` | The existing sensor sequence requested ambient ownership, which the selector has not acknowledged yet. |
| `manager_unavailable`, `transition_pending`, `sequence_failed` | The existing sensor path could not sample the owner, complete a transition, or continue playback. |

No current qualified sample gives `nil, error`. `not_ready` is retryable:
wait for another ordinary frame; do not automatically restart music.
Permission failures are not retryable. Older hosts report
`host_adapter_unavailable` for the new operation only. Same-name reloads
cannot expose the old sample. After map retirement, the next map must
observe a new sample. The isolated copied table is not a playback receipt.

This API does not claim audio was audible, mount a bank, alter the selector,
or expose controls for other mods' sequences. Existing
`audio.music.sequence_state()` and all request paths are unchanged.
