# Reflection metadata v1

Use reflection on an object returned by `world.find`. Declare `world.query`
in the mod manifest. Run these calls during the game-thread callback for
the current map. The service accepts global, project and map owners.

| Lua | C member of `DlumaReflectionV1` | Result |
| --- | --- | --- |
| `dluma.reflection.class_of(handle)` | `class_of` | Copied dynamic gameplay class name |
| `dluma.reflection.is_a(handle, class_name)` | `is_a` | Boolean for the class itself or a supported ancestor |
| `dluma.reflection.field_type(handle, field_name)` | `field_type` | Copied declaration type, including a supported inherited field |

## Discovery and compatibility

C clients request `DLUMA_SERVICE_REFLECTION_V1` (`dluma.reflection.v1`) with
minimum version 1 from `DlumaApiV1.get_service`. C++ clients use
`context.reflection()`. Query `DLUMA_CAPABILITY_REFLECTION_METADATA` through
the core capability service for current availability.

In Lua, check `dluma.reflection` exists and its `version` equals 1. Then call
`dluma.capability(dluma.reflection.capability_id)` (ID 13, `reflection.metadata`).
`configured` indicates a supported Player binding. `ready` also requires the
world index. Each call still verifies the frame and object. On an older host
or unsupported build, skip just the reflection feature.

## Names and errors

Names are exact and case-sensitive, up to 95 ASCII bytes. Pass a simple
field name without a class prefix, dot or array subscript. The public v1
dictionary contains these declarations.

| Declaring class | Field | Type |
| --- | --- | --- |
| AI | `m_CrowdSpawnPlaceId` | `ushort` |
| HumanAI | `m_Boss` | `bool` |
| ModelObject | `m_sMeshName` | `string` |
| SpawnPoint | `m_LEnableState` | `bool` |

The ancestry check recognizes those four classes, `IGSObject`, `PlayerDI`,
`SensorArea` and the handle's own dynamic class. A negative match against a
known class succeeds with `false`. An unknown class, an unsupported field or a
field unrelated to the receiver returns `not_found`. A type describes a
declaration. It gives no field value or evidence of spawn origin. This
interface accepts no addresses, method names or writes and cannot enumerate
objects. A private dictionary does not expand the public list.

Lua errors return `nil, error`. Test for `nil` explicitly so a valid `false`
is preserved. Native operations return a `DlumaStatus` and populate
`result.call`. For native text results set `text.data` and `text.capacity`.
On `DLUMA_STATUS_INSUFFICIENT_BUFFER`, `text.required` includes the terminating
zero. Retry with sufficient storage while the handle remains current.

| Native status suffix | Lua error code | Meaning |
| --- | --- | --- |
| `INVALID_ARGUMENT` | `invalid_argument` | Invalid handle kind, name or argument |
| `ACCESS_DENIED` | `permission_denied` | Missing or unapproved `world.query` |
| `UNAVAILABLE` | `unsupported_capability` | Unsupported build, missing binding or unavailable index |
| `WRONG_THREAD` | `wrong_thread` | Outside the authorized game dispatch |
| `FOREIGN_HANDLE` | `foreign_handle` | The handle belongs to another owner |
| `STALE_HANDLE` | `stale_handle` | The map, index or object identity changed |
| `NOT_FOUND` | `not_found` | No supported metadata for this name and receiver |

Only root-level receivers whose object IDs resolve back to the same object
are supported. Reacquire handles after unload, index retirement or reload,
even when the map and object names match. A copied string remains safe to
keep but cannot be used as an identity.

## Examples and verification

[Native example](../../../examples/reflection/describe.c) accepts an existing
handle and caller-owned output. [Lua example](../../../examples/reflection/main.lua)
looks up an authored object named `Actor`. Replace the name for your map.

Run `tests\run_reflection_offline.bat` on x64 Windows with MSVC and Python.
It runs both examples with fake game objects through the generated service
tables and the Lua helper. It requires no game installation or private dump.

## Release gate

Before release, run both examples on two unrelated custom Player maps.
For each map, check a named AI and a non-AI control against the authored
classes and declarations. Test a missing name, a foreign handle and an
insufficient native buffer. Keep the same Player process open through unload
and reload, including a same-name reload. Confirm each old handle is
rejected and a fresh lookup succeeds. Check existing mods built against
the earlier SDK still load with reflection available and unavailable.
Record build identities, generation changes and results for each run.
Offline checks and the earlier internal probe do not satisfy this gate.
