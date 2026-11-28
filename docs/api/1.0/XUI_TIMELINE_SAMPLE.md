# Read one live XUI timeline

`dluma.xui.timeline(screen, rooted_path)` returns
`{playing, time, speed, map_generation}` or `nil, error`. Declare
`ui.overlay` and call from the normally supported game-frame context on an
active map. Pass an exact, case-sensitive `/Parent/Child` path; a bare ID
does not search other branches. Pass nil for `HUD.xui`.

```lua
local sample, err = dluma.xui.timeline("HUD.xui", "/EffectPanel/Overlay")
if sample then
    dluma.log("info", ("Playing: %s; tick: %.2f; speed: %.2f"):format(
        tostring(sample.playing), sample.time, sample.speed))
elseif not err.retryable then
    dluma.log("warn", "Timeline unavailable: " .. err.code)
end
```

The three existing timeline getters run on the **same resolved timeline**
within one borrowed game-frame callback. This avoids resolving the element
again between fields. The table is copied, not a native transaction, lock,
handle, animation name, completion event, or duration. `time` is the
native timeline tick, not seconds. A stopped timeline still returns
`playing = false`, not an error.

A missing or ambiguous element, missing native reader, or retiring screen
can prevent a result. No partial samples, alternate path search or
three-request fallback are performed. A newly rebuilt HUD can resolve to a
new element even with the same path and generation; read again after
rebuild. The API does not start, stop, or change animation playback.
The existing individual property reads remain unchanged.
