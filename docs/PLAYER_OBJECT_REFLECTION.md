# Player object reflection

The internal C function `dluma_native_gameplay_reflect` answers one ancestry
question and looks up one named field declaration. Call it from an active
game-thread dispatch with the host's authorized `DlumaModOwner` and an
existing `world.find` handle. See the [public metadata service](api/1.0/REFLECTION.md)
for native and Lua bindings. The value reader remains internal.

```c
#include "game/dlw_object_reflection.h"

DlumaReflectionStatus describe_actor(
    const DlumaModOwner* owner, DlumaObjectHandle handle,
    DlumaReflectionReply* reply)
{
    DlumaReflectionQuery query = {
        .ancestor = "AI",
        .field_class = "AI",
        .field_name = "m_CrowdSpawnPlaceId",
        .expected_type = "ushort"
    };
    query.handle = handle;
    return dluma_native_gameplay_reflect(owner, &query, reply);
}
```

On success, `class_name` is the rechecked gameplay class. `ancestor` and
`is_a` report the requested ancestry test. The dump does not establish a
parent chain. Leave `field_name`, `field_class` and `expected_type` empty
for class information alone. For a field query, an empty `field_class`
selects the dynamic class. Name a base explicitly to require a verified
ancestry match. Leave `expected_type` empty to discover the declared type.

`dictionary_type` comes from the Developer Tools declaration. A reply of
`ushort` says nothing about the current field value, field offset or native
type number. Even a verified nonzero value would need independent evidence of
the actor's creation in the same map generation to establish spawn origin.

All failure paths clear the reply. `UNKNOWN_FIELD` means the selected
dictionary lacks the exact class and field pair. `WRONG_CLASS` rejects an
unrelated declaration and `WRONG_TYPE` rejects a different declared type.
Reacquire a stale handle through the owner after the map is ready. An
object name can be reused after a reload, so the query never substitutes a
new object for the supplied handle.

During custom-map play, the primary active-level lookup can return null
while the session still has a valid level. In that case the Player backend
checks the session level. Its identity and map name must match the published
index. An invalid primary result or a different level fails closed.

## Reading the AI field

Use `dluma_native_gameplay_reflect_ushort` for an explicit value read. With
the same query as above, pass a `DlumaReflectionUShortReply`. Only use
`reply.value` when the status is `DLUMA_REFLECT_OK`. Zero is a valid result.
A failure clears both the word and `reply.metadata`.

The only admitted pair is `AI.m_CrowdSpawnPlaceId` on an exact `AI` or
`HumanAI` receiver. For an inherited declaration set `field_class` to `AI`.
The class dictionary alone cannot authorize a read. Missing bindings,
unsupported layouts and callback-backed descriptors return `UNAVAILABLE`.

On the supported Player build the scalar getters share a dispatcher. It
takes the object's gameplay RTTI, looks up the name and delegates the copy
to the field descriptor. The reader requires the same descriptor on the
dynamic class and AI. It checks the name, native type 4 and the engine's
type label before entering the getter. The registered implementation
selects direct 16-bit storage. The reader verifies the descriptor layout
and uses the named getter to copy the value.

The reflected base must resolve to the indexed gameplay subobject. The
reader checks the receiver's table, script-object route and descriptor
dispatch target against the exact images. Two guarded output buffers start
with different words. Both calls must return the original descriptor, leave
their guards intact and produce identical words in the same frame. The
caller receives only a copy after identity revalidation.

The evidence applies to the Player engine with SHA-256
`a18ca1103614947ae7ff956c6852f45123b440563a967d9e1e496c42fa574a3c`
and game DLL with SHA-256
`cbc7dd7923778936341cdfb755474a0c714079d910849df16ffc5ec88a103b95`.
Other members may have different receivers, widths, callbacks or lifetimes.

## Boundaries

* The cached exact Player profile and validated world bindings must both be
  available. Missing class or ancestry bindings disable the query. The
  metadata-only call does not use descriptor or value exports.
* The owner needs `world.query`. The reader checks the frame token, active
  level, map generation and published index epoch. Menu and closing contexts
  are rejected. The first implementation requires root-level ID resolution.
  A child level sharing a map name cannot establish that identity.
* The handle is resolved again after callbacks. Object identity, complete
  object, ID, name and gameplay class must agree. No engine address,
  descriptor, write operation or method dispatch crosses this API.

## Offline checks

Run `python -m pytest -q tests/test_native_gameplay_adapter.py tests/test_reflection_dictionary.py`
from the checkout root with the standard Windows build tools. The default
build includes the four public metadata declarations.

For a private offline test, set `DLUMA_RTTI_DUMP` to the Developer Tools
text dump and `DLUMA_PRIVATE_DIR` to a directory outside the checkout.
Run this in a disposable x64 developer command prompt.

```bat
python tools\generate_reflection_dictionary.py "%DLUMA_RTTI_DUMP%" "%DLUMA_PRIVATE_DIR%"
set "CL=/DDLUMA_REFLECTION_PRIVATE_DICTIONARY /I"%DLUMA_PRIVATE_DIR%""
call tools\build_native_gameplay_fake_tests.bat
build\native-fake\native_gameplay_fake_harness.exe
```

The generator pins the dump SHA-256 and selects direct identifier fields
from the Script classes section. It handles quoted display labels, ignores
aliases, excludes indexed or dotted paths and rejects conflicting types.
Keep the dump, generated include and any builds containing it private.

## Later Player verification

Keep three observations separate. PE exports describe available symbols for
the exact image. Runtime registration identifies class or proxy metadata.
Only a current, owner-bound handle with a verified receiver establishes a
live object. Neither the dictionary nor registration counts establish
proxy-to-instance linkage.

| Phase | Registration observation | Instance check |
| --- | --- | --- |
| Menu | Record baseline class and proxy keys using a qualified read-only source. | Confirm no accepted map receiver. |
| Loaded custom map | Compare keys against the baseline. Track a known named AI and a non-AI control. | Match a qualified proxy link to the independently resolved object ID, class and generation. Reject name-only matches. |
| Unload and reload | Record which keys persist or retire. | Old handles must fail at exit, after unload and on same-name reload. Require new handles and repeat the controls. |

Use the same exact Player build and record the enabled mods for each phase.
Capture only copied identifiers and outcomes. Require independent evidence
for the descriptor receiver, export ownership, type mapping and borrow
lifetime before allowing another field.
