# Screen-scoped Lua actions

A UI host can deliver native control activations to Lua on the thread that owns its Lua state. Query the exact screen before binding. The standalone Win32 example supplies events for `loadout` and `journal`. The current Player helper reports `unsupported` for stock Skills.

```lua
local status, issue = dluma.xui.action_status("loadout")
if not status then return nil, issue end
if not status.available then return end

local binding, problem = dluma.xui.bind_action("loadout", "apply", "example:preview",
  function(action, event)
    -- Preview through an existing rank menu or handle another project action.
    dluma.log("info", action .. " from " .. event.screen .. "/" .. event.control)
  end)
if not binding then return nil, problem end
-- binding.close() releases this binding early.
```

| API | Result |
| --- | --- |
| `action_status(screen)` | `{available=true, generation=n}` for a live screen owner. `{available=false, reason="unsupported"}` when the host lacks a producer for that screen. `not_ready` means the host recognizes the screen but its owner is unavailable. |
| `bind_action(screen, control, action, callback)` | Returns a binding with an idempotent `close()` method, or `nil, error`. At most one active binding per Lua state can claim the same screen and control. An unavailable host, a missing control or a conflicting binding leaves other controls usable. |

Screen and control identifiers are case-sensitive. A control may be a single authored ID or a rooted path such as `/details/Confirm`, as supported by its producer. Action names use the existing `namespace:name` format. The synchronous callback receives the action name and a copied table containing `screen`, `control`, `generation`, and `serial`. Its return value does not change the native control's behavior. The router consumes an activation before calling the handler, including when the handler raises an error. Purchase validation and spending belong to the project's existing purchase action and confirmation ticket.

Closing the screen retires its bindings. A binding created under an installed DLUMA mod also closes on map unload. Rebind when the next owner becomes ready. The same control name can appear on another screen with its own action.

## Player Settings and Skills

`MenuDLUMALoaderSettings` handles activation of its fixed loader preferences internally. The primary button changes the selected setting. A pointer double-click selects the row and requests the same change. The page has no authored registration for a project mod's own setting. The separate Mods configuration page, `MenuDLUMAModConfig`, accepts option schemas from global Lua mods. Its `on_config_changed` notification can combine successive writes to the same key and carries no screen generation, focused control or activation serial. [Settings implementation](../../../src/dlw_ui.c) · [Lua configuration delivery](../../../src/dlw_lua_runtime.c)

The Player helper has no supported subscription that delivers a Lab control's activation to its Lua state and retires it when the page closes. A producer for the character-menu Skills tab would also need access to the lifetime and focused control of the live Skills owner. The loader Settings handler receives its own page's controls. Opening a page or resolving its XUI document supplies no activation receipt.

## Implementing an owned producer

Install the private `dluma._ui_action_host` table before loading the standard library. Bootstrap captures its two functions and removes the table from the authored Lua surface.

- `status(screen)` returns a positive owner generation or `nil, "unsupported"` / `nil, "not_ready"`. Keep the generation stable for the lifetime of that owner and change it when the screen is recreated or its map scope changes.
- `subscribe(screen, control, generation, listener, retire)` checks the supplied generation and resolves an exact control the caller is allowed to bind. On success it returns a removal function specific to this subscription. On failure it leaves no native subscription installed.
- From the owner's native activation callback, validate the originating control, focus and owner. Call `listener(screen, control, generation, serial)` with a positive, increasing integer. Repeated notifications of the same activation must carry its original serial. The listener returns `true` on delivery, `false` for ignored events, or `nil, error` on failure. Leave the existing handler and default behavior of unrelated controls in place.
- Revoke native delivery and call `retire()` when the owner goes away, including on map unload and before destroying its Lua state. The removal function must tolerate repeated calls and slot reuse. A failed early removal leaves the Lua binding inert and `close()` can be retried.

The Win32 example uses the same control ID on two screens to preview and confirm a purchase through the project-rank API. Reopening one screen binds its new owner to an example setting. The example also exercises delayed delivery to the retired listener. [Win32 host and Lua example](../../../examples/ui-actions-host/README.md)
