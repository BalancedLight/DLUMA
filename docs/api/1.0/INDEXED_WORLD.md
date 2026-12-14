# Discover named objects in the published world index

`dluma.world.list_indexed(class_name [, cursor [, limit]])` returns
`{map_generation, items, next_cursor?}` or `nil, error`. It lists objects
already named and indexed by the loader on the active map. Use the exact,
case-sensitive runtime class that `world.find` reports for a known example.
The default and maximum page size is 16; request 1–16 entries. Requires
`world.query` and the matching published world index.

```lua
-- Run after the index is ready (e.g. from a map-local debug key).
-- Replace this example with the exact runtime class from your known actor.
local class_name = "ModelObject"
local page, err = dluma.world.list_indexed(class_name, nil, 6)
if not page then
    dluma.log("warn", err.code .. ": " .. err.message)
    return
end
for _, entry in ipairs(page.items) do
    -- Metadata is a copy, not an object handle. This is an optional live
    -- lookup using the existing exact-name/position API.
    local object = dluma.world.find(entry.name, entry.class_name)
    local position = object and object:position()
    if position then
        dluma.log("info", ("%s at %.2f, %.2f, %.2f"):format(
            entry.name, position.x, position.y, position.z))
    end
end
-- Pass page.next_cursor back with the same class to read the next page.
```

- Items contain copied `name`, `class_name`, and diagnostic `object_id`,
  in published-index order. An empty page is a successful result: nothing
  matched. Missing or unsupported index support is an error, not empty.
- `next_cursor` is an opaque Lua value. It isn't a save key, ID, or native
  pointer. Keep it only while paging the same class and published index.
  Reloading a map or rebuilding its index invalidates old cursors.
  On `world_index_stale`, start again with a nil cursor.
- This read does not allocate handles, rescan the live world, query positions,
  or confirm that an entry is still spawned/alive. Streamed or unnamed NPCs
  can be absent. Runtime class is not a gameplay archetype, hostility or
  health. Duplicate names can appear here; the existing exact-name lookup
  can reject them. Only use `object_id` for diagnostics, not to target actors.
- Use for discovery or phase setup, not every update. An older loader host
  without the optional callback reports `host_adapter_unavailable` and
  keeps its existing Lua APIs.
