# Inspect an already-tracked actor

`dluma.ai.inspect(entity)` revalidates an existing `AI` or `HumanAI`
handle against the current world index. Call it with `world.query`
from a map gameplay callback. Get the handle with the exact runtime
name via `dluma.world.find`; a numeric ID, copied row from
`world.list_indexed`, or callback table is not a handle. The inspection
does not search for nearby actors or allocate a new handle. To locate and
resolve the nearest named indexed actor first, use
[indexed AI proximity and handle lookup](AI_NEARBY_INDEXED.md).

```lua
local guard, lookup_error = dluma.world.find("BridgeGuard", "HumanAI")
if not guard then return nil, lookup_error end

-- Call when a later encounter step needs to confirm this same identity.
local actor, err = dluma.ai.inspect(guard)
if not actor then return nil, err end
return actor.name, actor.class_name
```

Success gives a read-only copy of
`{tracked = true, name, class_name, id, map_generation}`. The copied
ID is the engine object ID, not the opaque handle or a persistent save
identity. An original `world.find` handle can omit that numeric metadata
until refresh; inspection returns the current verified ID and does not
rewrite the original handle.

- `stale_map_generation`: this handle is from a closing or retired map.
  Reacquire it in the new map, even if that map has the same name.
- `ai_entity_not_tracked`: the current world index could not verify this
  handle. The error's retry flag distinguishes a temporarily lost
  identity from an unknown handle. If relevant, look up a fresh handle
  on a later map callback rather than polling each frame.
- `wrong_object_class`: the verified handle is not an indexed
  `AI` or `HumanAI`. `class_name` is the exact published engine class,
  not faction, hostility or the actor's gameplay preset.

**Tracked does not mean alive.** A defeated actor can remain indexed,
and losing identity can mean streaming, retirement, or handle loss.
Do not use either result to decide whether a boss was killed. This is
not an NPC health/death API and makes no game changes. Position and
orientation still use the existing `entity:position()` and
`entity:forward_direction()` reads.

Run the compiled offline fixtures with `tests\run_ai_inspect_offline.bat`.
Use an authored, indexed actor for later Player verification, and
check a same-name reload separately from the actor streaming out.
