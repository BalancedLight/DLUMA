# Wait for a map resource without a retry loop

`dluma.std.wait_ready(ctx, probe, on_ready[, options])` runs a small,
author-supplied readiness check until it succeeds or reaches a limit.
Pass the current map callback's context, not a retained one from a
previous map. This is useful when a resource appears a few frames after
a map or quest phase starts.

```lua
local mod = dluma.mod()
mod:on_map_load(function(ctx)
    local bridge
    local request, schedule_error = dluma.std.wait_ready(ctx, function()
        if not bridge then
            local err
            bridge, err = dluma.world.find("BridgeCheckpoint", "ModelObject")
            -- This authored object may not be registered on the first frame.
            if not bridge then
                if err and (err.code == "not_found" or err.code == "object_not_found") then
                    return nil
                end
                return nil, err
            end
        end
        return bridge:position()
    end, function(_, position)
        dluma.log("info", ("Bridge checkpoint ready at %.1f"):format(position.x))
    end, {
        interval = 0.15,
        timeout = 4,
        on_error = function(_, err)
            dluma.log("warn", "Bridge checkpoint unavailable: " .. err.code)
        end,
    })

    if not request then
        dluma.log("warn", "Could not schedule readiness check: " .. schedule_error.code)
    end
end)
return mod
```

The waiter itself needs no extra permission. Permissions still apply
to whatever the probe does (the example needs `world.query`).

- The first probe runs on the first due update, not synchronously.
  `interval` defaults to 0.1 seconds and supports 0.05 to 5 seconds.
  `timeout` defaults to 5 seconds, must be greater than the interval,
  and is at most 120 seconds.
- `probe(ctx)` returning `nil` or `false` without an error means keep
  waiting. `nil, error` with `error.retryable == true` also waits. A
  non-retryable error ends the request and is passed unchanged to the
  optional `on_error(ctx, error)`. A thrown probe error ends it with
  `readiness_probe_failed`; timeout ends it with `readiness_timeout`.
  Other non-nil, non-false values are success and are passed to
  `on_ready(ctx, value)`.
- `request:status()` returns `pending`, `ready`, `timed_out`, `failed`,
  `cancelled` or `scope_ended`. `request:cancel()` returns true
  only when it stops a pending request.
- It uses one normal timer and one map-unload subscription; both are
  released before a terminal callback runs. The waiter stops quietly on
  map unload or when its saved map generation no longer matches, even
  if the map name is unchanged. A copied context from that previous
  generation cannot start a request. If the Lua frame budget prevents
  running an unload callback, a later valid `wait_ready` call frees the
  old request's slots before reserving its own. Polling or reading the
  old request's status also retires it without invoking user callbacks.
  There are no automatic retries on a new map and no completion callback
  for cancellation or scope exit.

Time is monotonic **wall-clock time**, not game-time and not pause-aware.
Probes run only when the normal timer pump runs, and a hitch does not
replay missed probes. If the deadline expires while no updates are being
delivered, timeout is reported on the next eligible update. Use a read
or other idempotent probe, and perform the action once in `on_ready`,
rather than retrying a native mutation.
