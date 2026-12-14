# Music presets, sequences, and one-shots

## Author a stock music sensor

In the project's `data/scripts/audio/musicpresets.scr`, include the DLUMA
phase definitions after the stock definitions. The DLUMA content pack provides
`DLUMAMusicPhases.def`. For a standalone Editor setup, keep a copy of that file
beside the project script so the Editor can resolve it.

```text
!include("MusicPresets.def")
!include("DLUMAMusicPhases.def")

MusicPreset("Encounter")
{
    NoBlockingByEvents()
    Music(INTRO, "EncounterIntro.ogg", 1, 0, -1, 1.0,  0, 0)
    Music(MAIN,  "EncounterLoop.ogg",  0, 0,  0, 0.8, -1, 0)
    Music(END,   "EncounterEnd.ogg",   0, 4,  0, 1.0,  0, 0)
}
```

Set `m_MusicPreset` on a stock `SensorAmbientMusicArea` to `Encounter`.
Load the relevant sound bank through the project's ordinary audio script.
Author these tracks with seconds in the fade and loop-delay fields. The
sequence starts when the stock manager selects the occupied sensor's preset.
Leaving requests END. An infinite END repeats until stopped, another enhanced
entry, or map teardown. Use an ordinary finite END for a cue that should give way
automatically. An enhanced preset needs a playable MAIN. Keep its stock
day/night slots empty when the sequence should provide the ambient music.

A project- or map-scoped mod with `audio.play` can request END with
`dluma.audio.music.command(4, "", 3)` and stop the sensor sequence with
`dluma.audio.music.command(5)`. These commands target the sensor sequence
when no API-defined sequence owns music. C, C++, and managed callers use the
same command values.

The stock selector still decides when ambient music can play. When it chooses
a different category or blocks ambient playback, DLUMA saves the cue position
and waits. When the stock selector allows ambient playback again, DLUMA
reopens the cue at that position. `NoBlockingByEvents()` keeps the game's
own meaning described below.

DLUMA holds back stock ambient music while an enhanced phase is playing,
including END after sensor exit. The stock manager resumes its normal
selection when the sequence releases the ambient channel. Forced stock
music and other stock categories retain priority.

When the native `musicmanager` debug page is open, the DLUMA row shows the
active sensor phase, playback state, and cue. The stock section continues to
show the engine's wanted category, forced type, and three native music slots.

## Check the named cue in a copied bank

Run this from the DLUMA source directory with the bank files that the
project is intended to load and the exact cue strings from its Music calls:

```powershell
python tools/check_music_cue.py --bank "D:\MapCopy\Encounter.csb" --cue "EncounterLoop.ogg"
```

Repeat `--bank` or `--cue` to inspect multiple known inputs. The read-only
report gives each bank's SHA-256 and each matching cue's stored spelling
and duration metadata. It mirrors the sensor's probe order: try the
authored name first, then strip a final `.ogg` if that probe fails.
An exact candidate is not proof of an active sound; a case-only match
or duplicate across supplied banks is flagged instead of assuming
which asset Player would resolve. An unrecognized bank format is
reported as unverifiable, not as a missing cue. The tool accepts the
bounded CSB/FSB5 inventory shape used by the loader's bank validator,
not arbitrary stock bank formats.

This authoring check describes the existing `sensor-music` path: the
qualified Player music manager submits a 2D cue to the fixed music route.
It does not test positional/SFX playback, the active bank mount, matching
Player build, or audibility. In Player, **waiting for stock selector**
is distinct from a missing cue: check the selected stock preset and
wanted/forced category and whether another sequence owns music. Verify
`music_sensor_missing_main` separately from the selector state.

## Define a sequence through the API

The `audio.music_sequence` capability requires the Player's companion cue
backend and stock music ownership support. The calling mod needs `audio.play`.
Check the capability before registering tracks or starting playback.

The sequence API accepts named presets defined by a mod over an approved
companion audio bank. Each name belongs to the defining mod. Define MAIN before
starting. INTRO and END are optional. Define tracks again after a map change,
using bank handles opened for the new map.

## Lua and sensors

This example assumes `bank` is an open bank handle and its manifest contains
`EncounterIntro`, `EncounterLoop`, and `EncounterEnd`. Call it once after
opening the bank in each map. Sensor callbacks below require `events.sensor`.

```lua
local function bind_encounter(bank)
    local mod = dluma.mod()
    local music = dluma.audio.music
    local preset = "Encounter"

    local INTRO, MAIN, END = 1, 2, 3
    local START, ENTER, LEAVE, PHASE, STOP, CANCEL_ONE_SHOT = 1, 2, 3, 4, 5, 6

    assert(music.define_track(preset, INTRO, bank, "EncounterIntro", 250, 0, -1))
    assert(music.define_track(preset, MAIN, bank, "EncounterLoop", 0, 200, 0, 0.85, -1))
    assert(music.define_track(preset, END, bank, "EncounterEnd", 200, 500))

    local function report(ok, err)
        if not ok then
            dluma.log("warn", "Encounter music request failed: " .. tostring(err and err.code))
        end
    end

    assert(mod:on_sensor_enter("EncounterArea", function()
        report(music.command(ENTER, preset))
    end))
    assert(mod:on_sensor_leave("EncounterArea", function()
        report(music.command(LEAVE))
    end))

    return {
        start = function() return music.command(START, preset) end,
        ending = function() return music.command(PHASE, "", END) end,
        stop = function() return music.command(STOP, "", 0, 500) end,
        stinger = function() return music.one_shot(bank, "EncounterEnd", 30000) end,
        cancel_stinger = function() return music.command(CANCEL_ONE_SHOT) end,
        state = music.sequence_state,
    }
end
```

`define_track(preset, phase, bank, cue, fade_in_ms, fade_out_ms, loop_delay_ms, gain, repeats, random_start)`
uses milliseconds. Gain defaults to 1 and accepts values from 0 through 4.
Repeat count 0 plays once, a positive count adds that many repeats, and -1
repeats indefinitely. INTRO can use delay -1 to run once per entry. MAIN and END
use a nonnegative delay. An infinite END accepts an explicit stop or a fresh
sensor entry. Duplicate notifications for the current occupancy are ignored.

Use `one_shot(bank, cue, timeout_ms, gain, fade_in_ms)` outside a sensor as well.
When it interrupts the same mod's active sequence, DLUMA saves the last
reported position or the remaining loop delay and retains the music lease.
Playback resumes by reopening the cue at the saved millisecond position.
Canceling the one-shot resumes the interrupted sequence. Stopping the sequence
ends both and releases ownership. A sensor departure during the one-shot
changes the pending resume to END, or releases ownership when END is absent.

## Native and managed calls

`DlumaAudioV1` exposes `music_define_track`, `music_command`,
`music_sequence_state`, and `music_one_shot`. Managed mods can use
`IModContext.Audio.MusicDefineTrack`, `MusicCommand`, `MusicSequenceState`,
and `MusicOneShot`. Both use the phase and command values shown above.

Query state on the game thread. The state revision changes when playback
changes phase or state. Playback values are 0 stopped, 1 acquiring, 2 pending,
3 playing, 4 loop delay, and 5 releasing. Phase 4 is a one-shot.
`resumed_by_seek` indicates that the backend accepted the saved start position.
`failed` reports a playback or acquisition failure. Lua also reports
`transition_mode` as `polling`. An intro-to-main join waits for game-frame
completion detection. Fade-out on a requested phase change can overlap the
incoming cue.

For a quest, register a handler under the project mod ID `example.encounter`.
The handler also needs `quest.phase.handle`. After calling `bind_encounter`,
register the returned `ending` function through the normal handler bridge.

```lua
local encounter = bind_encounter(bank)
dluma.mod():handle("music-ending", function()
    local ok, err = encounter.ending()
    if not ok then
        dluma.log("warn", "Ending request failed: " .. tostring(err and err.code))
    end
end)
```

```text
,call-mod <<play_ending>> -mod=example.encounter -handler=music-ending -arguments={} -wait=0
```

Compile the quest through the Editor and package the XML alongside its generated
`.dlumaq.json` binding. The example uses the existing `call-mod` grammar.
Running this music handler from compiled quest data remains unverified.

## Current integration limits

The stock sensor path is gated to the exact DevTools Player build. The Lua
and native example below the authoring section uses API-defined presets.
To diagnose an existing sensor sequence from Lua, see
[Sensor music status](SENSOR_MUSIC_STATUS.md).
Starting an SCR-defined preset by name from those APIs remains pending.
The stock `NoBlockingByEvents()` flag belongs to the game's day/night selection logic.
It bypasses the selector's audio-effect, safe-zone, dialog, and threat blocking
branch. Earlier selector branches can still choose other music. DLUMA's
lease-based ownership is a separate control.

The sequence controller uses the DLUMA media adapter and game-frame polling.
A 48 kHz DevTools Player capture preserved the full reference intro and
measured a 121 ms gap before MAIN. The live stock-sensor test also reached END
on exit and restarted INTRO on re-entry. A separate run with a finite END
recorded one ending and released stock ambient after the sequence went idle.
Audio-clock scheduling,
sample-accurate resumption, and retail coverage remain unverified.
