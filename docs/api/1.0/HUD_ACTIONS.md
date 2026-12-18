# HUD visibility and mod handlers

HUD calls run on the game thread and require `ui.overlay`. Handler registration
requires `quest.phase.handle`; invoking another mod through the API requires
`world.write`. Check `hud.visibility` and `actions.mod_handlers` capabilities.

Check each capability before using XUI controls. The private position and
visual adapters have their own target restrictions. The experimental Player
animation adapter accepts local and template-defined named frames on supported leaf elements.
On the qualified standalone Player, a childless native text element accepts a localization key. DLUMA resolves the same element again and verifies that the native text object stored the key. Translation availability depends on the active locale.

For these five operations, an internal error is reported as
`xui_result_uncertain`: the UI may already have changed, so do not automatically
retry. An unavailable result before native entry remains retryable. Successful
submission does not preserve an override against later game or animation updates.
Position, opacity, and color calls write properties directly. `Reset` removes a
visibility rule; scripts must explicitly restore any property values they want
to undo before stopping an effect.

Position writes are instantaneous native relative-position changes; they do
not interpolate or add easing. The current experimental color binding requires
an `IUIElementView` target, such as an image or text view. A rectangle that does
not expose that interface is rejected; this does not establish that every XUI
type supports the same properties.

## HUD targets

`health`, `stamina`, `radar`, `weapons`, `crosshair`, and `reload` select stock HUD
groups. An authored XUI string ID selects one control in the specified screen.
Use `/` between ancestor IDs to disambiguate nested controls. The screen defaults
to `HUD.xui`; pass a screen filename separately. Duplicate IDs return an error.

Show and Hide remain active until Reset, mod cleanup, or a map change. Hide wins
when multiple mods override a control. Reset removes the caller's rule and lets
remaining rules or the game's latest requested visibility take effect. Showing a
child does not override its parent's visibility.

Lua:

```lua
dluma.hud.hide("radar")
dluma.hud.show("HudCrosshair", "HUD.xui")
dluma.hud.reset("radar")
```

C# uses `context.Hud.Hide(new DlumaHudVisibilityRequest("HUD.xui", "radar"))`,
with equivalent `Show` and `Reset` methods. C uses `DlumaHudV1.hide`, `show`, and
`reset`; C++ uses `context.hud().hide`, `show`, and `reset`. Native requests carry
`struct_size`, `struct_version = 1`, `screen`, and `target`; initialize result
record headers before calling, as with the existing SDK services.

## Reusable XUI selectors

Lua can compose an ancestry selector without holding a native element pointer:

```lua
local radar = assert(dluma.xui.element("HUD.xui", "HudRadar"))
local group = assert(radar:child("G_Group"))
local background = assert(group:child("I_BgExterior"))
local visible, err = background:get("visible")
if visible ~= nil then
    background:set("visible", not visible)
end
-- Remove this mod's override later with background:reset_visibility().
```

Selectors carry only the screen and path. Each call resolves the live tree on
the current game frame. A selector can be reused after a screen rebuild, but
it does not identify the previous instance. A bare ID searches the screen.
Use a slash-separated path for exact ancestry, such as `/HudRadar/G_Group`.
A leading slash also anchors a one-segment selector to the root's direct
children. The root selector is `screen`, and its `child(id)` method uses a
rooted path. Paths and IDs are case-sensitive. If any ancestor has duplicate
siblings with the same ID, the path is ambiguous and the call fails. An absent target returns
`not_found`. A visibility read returns the element's own flag, which can be
true even when a parent hides it.

`selector:children(offset)` returns up to 16 direct child IDs and the next
offset, or `nil` for the last page. Start at offset zero. Resolve each ID with
`selector:child(id)`. Repeated sibling IDs appear in the list and remain
ambiguous to resolve. Unnamed children and IDs that cannot form selectors
are skipped. Restart enumeration after a document rebuild. The C/C++ and C#
`list_children` / `ListChildren` results carry the newline-delimited IDs,
page count, and total.

```lua
local radar = assert(dluma.xui.element("HUD.xui", "HudRadar"))
local ids, next_offset = radar:children()
if ids then
    for _, id in ipairs(ids) do dluma.log("info", id) end
    if next_offset then
        local next_ids, err = radar:children(next_offset)
        if not next_ids then dluma.log("warn", err.code) end
    end
end
```

On the supported Developer Tools Player build, `selector:get` reads
`visible` (Boolean), `opacity` (number), `position` (`{x,y,z}`, relative to
the parent), and `color` (`{r,g,b}` on elements that expose a visual view).
The color getter reads RGB. Opacity has its own getter. C# exposes the scalar
reads through `context.Hud.GetProperty` and the vector reads through
`context.Hud.GetVectorProperty`.

```lua
local root = assert(dluma.xui.element("HUD.xui", "screen"))
local radar = assert(root:child("HudRadar"))
local position, err = radar:get("position")
if position then
    dluma.log("info", ("Radar at %.1f, %.1f"):format(position.x, position.y))
end
```

For several values from one rooted path, see [XUI inspection](XUI_INSPECT.md).

Lua `selector:set` selects the existing typed operation for `visible`,
`position` (`{x,y,z}`), `opacity` (number), `color` (`{r,g,b,a}`), or
`text_key` (string). `selector:play_animation(name)` uses the named animation
operation. The position, visual, text, and animation writes each require their
own native capability.

On the qualified Developer Tools Player engine, `selector:get` also accepts
`animation_playing` (Boolean), `animation_time` (native timeline tick as a
number), and `animation_speed` (number). These reads report the element's
live timeline. Authored animation names and duration remain unsupported.
On the supported standalone Player build, `play_animation(name)`
jumps to an authored named frame and starts its timeline. The first
adapter accepts childless generic groups, images and rectangles. After the
jump it resolves the element again and checks its instance and load generation.
An instance with its own named-frame table uses that table. Otherwise the loader checks the template used by the stock Player. A failure after entry can leave the element at the requested frame.

```lua
local separator = assert(dluma.xui.element(
    "HUD.xui", "StackObjectives/HudTrackQuest/G_ContentSeparator"))
local ok, err = separator:play_animation("ShowHud")
if not ok then dluma.log("ShowHud failed: " .. tostring(err.code)) end
```

`selector:stop_animation()` stops a supported leaf at its current timeline
tick through `hud.animation` and `ui.overlay`. An already stopped element
succeeds without another native stop. A later play request or game animation
can advance the timeline again. A failed confirmation after native entry
leaves the outcome uncertain. Check `animation_playing` and `animation_time`
before deciding how to recover.

```lua
local ok, err = separator:stop_animation()
if ok then
    dluma.log("Stopped at tick " .. tostring(separator:get("animation_time")))
end
```

Use `dluma.hud.stop_animation(path, screen)` without a selector, or
`context.Hud.StopAnimation(new("HUD.xui", path))` in C#. C and C++ use
`stop_animation` with a `DlumaHudVisibilityRequest`.

`selector:set("animation_speed", rate)` sets the live timeline's forward
playback multiplier on the qualified standalone Player. It accepts positive
rates up to 16. A rate of 1 runs at ordinary speed. Read and save the original
`animation_speed` when you need to restore it. The setter confirms the
stored rate in the same frame. Playback and the game can change it later.

```lua
local original = assert(separator:get("animation_speed"))
assert(separator:set("animation_speed", 0.25))
-- Restore once the effect has finished.
assert(separator:set("animation_speed", original))
```

Lua also exposes `dluma.hud.set_animation_speed(path, rate, screen)`. C#
uses `SetAnimationSpeed`, and C and C++ use `set_animation_speed` with
`DlumaHudAnimationSpeedRequest`.

On the qualified standalone Player build, `selector:get("text")` copies the
stored text of a supported XUI text element. Use `dluma.hud.get_text(path,
screen)` for the same read without a selector. A localization key is returned
in its stored form, for example `&Time_remaining&`. An empty label returns an
empty string. A missing path, ambiguous selector, or non-text element returns
an error.

```lua
local label = assert(dluma.xui.element("HUD.xui", "EffectPanel/Label"))
local text, err = label:get("text")
if text ~= nil then dluma.log("Stored label: " .. text) end
```

C# exposes `context.Hud.GetText(new("HUD.xui", "EffectPanel/Label"))`.
C and C++ pass a caller-owned UTF-8 buffer. Supply up to 4096 bytes and use
the returned requirement, which includes the terminating NUL. The read
copies within the current frame and carries no engine pointer.

## HUD documents and flashback textures

Document swaps and flashback texture replacement are gated by exact-build
capabilities `hud.document` and `hud.flashback_textures`. Check availability
before use. Document swapping is wired for the qualified Developer Tools Player
profile and its normal game-frame callback; startup or source validation failure
keeps it unavailable. The ordinary private Player build visibly swapped the
stock and compatible authored HUD documents and restored the stock layout.
Flashback texture replacement remains separately gated.
These operations apply only to the current project or map and need
`ui.overlay` permission. A returned token acknowledges a request; it does not
mean the change is visible or that restoration has completed.
The service may remain available to report or clean up an existing request
while the current screen is not ready for a new one; always check the result
of each begin call as well as the capability.

`swap_document(original, replacement)` accepts two project-relative paths under
the project's `data` directory. Both must be complete, compatible authored HUD
documents. The logical screen remains `HUD.xui`. Use `document_status(token)`
to inspect the request, and `restore_document(token)` to request restoration.
`cancel_document(token)` cancels a request that has not applied, or requests
restoration if application has begun. C# uses `SwapDocument`, `DocumentStatus`,
`RestoreDocument`, and `CancelDocument` on `context.Hud`.

Lua also accepts `dluma.xui.replace_document("HUD.xui", original, replacement)`
and the corresponding `dluma.xui.document_status`, `restore_document`, and
`cancel_document`. This entry point exposes the existing HUD document
transaction. Other screen names report unavailable until their load and
restore behavior has a native adapter.

`dluma.xui.get_registered_document("HUD.xui")` reads the active screen's
registered script name. `context.Hud.GetRegisteredDocument` is the equivalent
C# operation. The script name can stay `HUD` across swaps. Use the swap token
to track the selected replacement and its restoration. An absent screen
returns `not_found`. Live XML retrieval is unsupported.

`dluma.xui.document_available(screen[, expected_script])` checks a named,
already registered XUI document in the current game-frame callback. Pass an
explicit screen name such as `HUD.xui` or the name of a resolvable authored
screen. The optional `expected_script` must exactly match the script identity
returned by `get_registered_document`. The check uses the same `ui.overlay`
permission and registered-screen resolver as that getter.

The helper returns `true` when the document is available. An unresolved
screen or a different script returns `nil, error` with retryable `not_ready`.
A host without a usable document reader returns `unsupported_capability`.
Permission, thread, and other errors are returned unchanged. Each call queries
the current registration. The script name identifies the registered document
for comparison. Access is still checked for the calling mod, and the HUD
document transaction has its own authorization and lifetime.

The public API has no native character-menu registration callback that makes
the live `MenuSkills` screen name and script identity available to this reader.

`dluma.xui.document_source(token)` returns the project-relative path that the
loader last confirmed through a native rebuild for your transaction. After a
successful swap it returns the replacement. After a successful restoration
or rollback it returns the original. Check `document_status(token)` separately
for the outcome of the request. A failed swap can have a confirmed rollback.
The source is unavailable before the first confirmed rebuild, during a rebuild,
or after an uncertain result. Tokens are scoped to their owner and map generation.
C# uses `context.Hud.DocumentSource(new DlumaTokenRequest(token))`.

Start from a copy of the original HUD. Keep the IDs, parent paths, and effective
classes of existing elements, including `ClassOverride` values. Even a hidden
element can be required by the game. You can change the layout and colors of
existing elements and add supported generic elements that reuse the original
HUD's resources. A change to an existing element's class or a new resource
reference fails preflight before the loader replaces the live HUD.

Document status values are 1 preparing, 2 ready, 3 applying, 4 applied,
5 restoring, 6 restored, 7 failed, 8 recovery required, and 9 release pending.
An error or recovery-required state needs explicit handling; do not assume the
HUD was restored or automatically retry an uncertain native operation.

If the rebuild completed but a required Location receiver is temporarily absent,
the transaction stays applying or restoring for up to 120 qualified frame checks.
The loader re-resolves the screen and validates the same root generation, source
transaction, component roles and Location registry on each check. A pending
replacement rolls back once on failure. An unverified rollback retains recovery
state. Keep the token and poll status during this interval.

`swap_flashback_textures(pairs)` takes exactly eleven ordered tables with
`original` and `replacement` registered texture alias names. This API applies
to the boss flashback image selection path and remaps its image binding; it
does not replace the whole HUD or arbitrary UI or world textures. Use
`flashback_texture_status(token)` and `restore_flashback_textures(token)` to
observe and request cleanup. Texture states are 1 preparing, 2 ready, 3 active,
4 restoring, 5 stopped, and 6 failed. Ready means resources were prepared; it
does not establish that any pixels changed. C# uses
`SwapFlashbackTextures`, `FlashbackTextureStatus`, and
`RestoreFlashbackTextures` with two ordered lists and a count of 11.

The ordered originals are `hud_bossfight_flash_0` through
`hud_bossfight_flash_10`, defined in `data/menu/texturedefs/hudtextures.def`.
Register and compile replacement assets before requesting a swap. The backend
requires usable, fully resident backing whose dimensions match its definition;
an alias or raw source DDS alone is insufficient. Missing or partially prepared
assets must be handled through status and explicit cleanup.

General UI-image replacement and world/character-material replacement are
separate capabilities from this flashback helper. Neither general API is
currently available; do not use the flashback operation for those targets.

All tokens belong to the requesting mod and its current scope. Handle a failed
or unavailable call before using its result; neither an acknowledgment nor a
status query automatically retries a native operation. Preserve the token until
restoration is confirmed. A failed or timed-out status check does not prove that
the operation was undone; stop polling and inspect the reason before explicitly
requesting recovery.

See the [Lua and C# examples](../../../examples/hud-assets/README.md) for a
scoped restore handler, the [API reference](API_REFERENCE.md) for permissions
and availability, and the [HUD catalog](../../../api/catalog/hud.json) and
[managed SDK](../../../sdk/dotnet/Dluma.Managed.Sdk/) for generated contracts.

## Shared handlers

For phase diagnostics, see [recording phase receipts](PHASE_TRACE.md).

A handler is addressed by the owning mod's stable ID and a handler ID. Register
it when the mod activates and register it again after scope cleanup. The same
handler ID may be used by different mods: calls target the specified mod ID.
Arguments
are a JSON object. Each action triggers once per activation; re-entering a phase
can trigger it again. Calls do not wait for asynchronous work.

For a Lua mod whose manifest ID is `example.hud`:

```lua
local mod = dluma.mod()
mod:handle("hide-radar", function(_, event)
    dluma.hud.hide("radar")
end)
mod:handle("restore-radar", function(_, event)
    dluma.hud.reset("radar")
end)
```

Author the quest in PXSL:

```text
,call-mod <<hide_radar>> -mod=example.hud -handler=hide-radar -arguments={} -wait=0
,call-mod <<restore_radar>> -mod=example.hud -handler=restore-radar -arguments={} -wait=0
```

The compiler produces ordinary quest XML and an adjacent `.dlumaq.json` binding
file. Package both. Keep the binding file beside its matching compiled XML;
recompile after editing PXSL. Existing `call-lua`, `call-native`, and registered
quest aliases continue to work.

For a read-only check of the current PXSL, compiled XML and its existing
sidecar, use [the authored route checker](../PXSL_ROUTE_CHECK.md). It does not
regenerate the sidecar or prove that the handler registered in Player.

C and C++ register a callback ID through `DlumaModHandlersV1.register_handler`
and receive `DlumaModHandlerEventV1` through the optional `mod_handler_event`
export. C# registers through `context.ModHandlers.Register` and receives
`context.ModHandlers.Invoked`. Match the callback ID to the registered handler.
Events include provider, handler, arguments JSON, map generation, source kind,
phase ID, and quest/scenario ID (`quest_id` for both source kinds).

Boss scenario phase bodies use the same provider and handler IDs:

```text
Phase("Encounter")
{
    CallMod("example.hud", "hide-radar", "{}");
}
```

Add a matching `restore-radar` action to the encounter's exit phase. See
[Boss phase actions](../BOSS_PHASE_ACTIONS.md) for native lifecycle details.

Lua can invoke a handler directly:

```lua
dluma.mod_handlers.invoke("example.hud", "hide-radar", "{}")
```

HUD and native scenario capabilities depend on the loaded game build. Inspect
returned statuses before using results. Missing handlers and callback errors
are logged without holding quest or boss progression.
