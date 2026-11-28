# Current Player map identity in Lua

`dluma.map.current()` returns a copy of `{map, project, map_generation}`
for the current script. `map` is the internal name, `project` is the
Workshop project name (empty on stock maps), and `map_generation` is a
positive integer identifying this load. This is metadata from the Lua
lifecycle, not an engine object or a save ID.

`dluma.map.is_current(snapshot)` compares the three fields against the
script's current context. It also accepts a positive integer generation
from `snapshot.map_generation` or a lifecycle callback. An old snapshot
returns `false` from map unload onward, even if the next load has the same
map and project names. `false` is also the result for a valid snapshot when
there is no active map. Malformed input returns `nil, error`.

```lua
local map_at_start, err = dluma.map.current()
if not map_at_start then return nil, err end

-- In a later callback, check before using values copied from that map.
if dluma.map.is_current(map_at_start) then
    -- Use the prior map-local data here. Re-read any live entity state.
end
```

With no active map, including the front end and during unload, `current()`
returns `nil` and a retryable `not_ready` error. Editor and inactive-owner
calls cannot obtain an identity.
These two reads need no new manifest permission: the same script already
receives these fields in lifecycle callbacks. They do not perform position
reads or grant permissions for other operations. `dluma.current_map()` and
`dluma.current_project()` keep their existing string-only behavior.
