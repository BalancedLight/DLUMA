# Editor Modernization Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. The requested execution model is one collaborating implementation agent working with the primary agent and user; do not create an agent swarm.

**Goal:** Give the complete Dying Light Developer Tools Editor a coherent, modern appearance that follows Windows light, dark, and High Contrast settings while preserving its editing workflows.

**Architecture:** Retain the native Editor and its existing Scintilla document control. Add an Editor-only theme controller, one shared window discovery/subclass service, adapters for each rendering family, and a small CLR4 helper for the existing WinForms tools. Use one project-owned palette for native UI and the WPF Visual Quest Editor; treat Monaco as a separately authorized follow-up.

**Tech Stack:** C, a small C++17 Windows Runtime helper with a C ABI, Win32/GDI/common controls, the existing MFC 10 runtime, .NET Framework 4.0 WinForms, the existing private .NET 10 WPF companion, Python palette generation, and the coordinated MSVC package workflow.

**Spec:** The embedded [scope and design decisions](#scope-and-design-decisions) are the complete specification for this handoff. No earlier conversation is required to understand the intended result.

## Global Constraints

- Core acceptance covers all visible Editor-owned windows and controls, including Quest source, autocomplete, Objects, logs, toolbars, menus, docked and floating panels, dialogs, WinForms tools, and the WPF companion.
- Default to Windows app theme; apply changes during the session without restarting the Editor. High Contrast takes precedence over an explicit light or dark preference.
- Keep current commands, command IDs, keyboard shortcuts, document identities, PXSL bytes/encoding, undo, save/compile behavior, graph synchronization, docking state, and saved settings.
- Keep Player and playtest frame paths free of theme initialization, hashing, polling, enumeration, reflection, and painting hooks. Initialize only after the existing Editor host classification accepts the process.
- Respect the primary agent's current dirty source, file ownership, native build lease, and native deployment lease. Do not commit, push, publish, install, or launch as part of planning.
- Use tests for core theme resolution and lifecycle contracts only. Reuse existing focused checks; verify visual work through a bounded live acceptance pass, without adding a UI automation framework.
- Keep contributor paths, private captures, extracted resources, local coordinator configuration, and issue-specific fixtures out of tracked source and packages.
- Adapt DL2 visual conventions using project-owned implementation and glyphs. Do not redistribute DL2 CSS, theme files, images, fonts, binaries, or offsets.
- Preserve the loader's current no-default-CRT build contract. Build the small Windows Runtime helper separately rather than introducing C++/WinRT or a new CRT dependency into the loader.
- Retain the existing Scintilla DLL and existing private .NET runtime versions in this scope. Do not add Qt, Chromium, Monaco, VSCodium, a second CoreCLR, or a general extension host.

## Review Focus

1. A dialog, popup, floating dock, or WinForms control created after startup receives the current theme before its first ordinary display; verify in Tasks 2, 3, 6, and 9.
2. Rapid theme changes, High Contrast, a cancelled close, and HWND reuse cannot leave stale callbacks or partially restored colors; pin core scheduling/stopping in Task 1 and exercise the window lifetime in Tasks 2 and 9.
3. Source selection, autocomplete, diagnostics, grid selection, disabled controls, and color/material previews remain readable and retain their meaning; verify in Tasks 3 through 7 and 9.
4. Mixed DPI, long localized text, keyboard navigation, and existing layouts retain visible primary actions; verify in Tasks 3 through 7 and 9.
5. An unsupported binary profile, missing helper, or shutdown cannot disturb native editing or start work in Player; inspect admission/cleanup in Tasks 2, 5, 6, and 8 and check the actual hosts in Task 9.

These focus items use the bounded checks assigned above. They are not a request for new screenshot tests or broad UI test scaffolding.

---

## Scope and design decisions

### Product behavior

- Add one short row to the existing DLUMA page in Editor options: **Theme**, with **System**, **Light**, and **Dark**. No implementation/status prose belongs in the page.
- Store only `[loader] editor_theme=system|light|dark` in the existing loader INI. Missing, empty, or invalid values resolve to `system`; writing this key preserves all other settings. Keep this preference private to the Editor theme service rather than expanding Player's configuration or update loop.
- `System` follows the Windows **app** color mode. Observe `UISettings.ColorValuesChanged`, `WM_SETTINGCHANGE`, `WM_THEMECHANGED`, and `WM_SYSCOLORCHANGE`; coalesce them into a single owner-thread update when the resolved palette changes.
- Query High Contrast through `SPI_GETHIGHCONTRAST`. In High Contrast, use system foreground/background/highlight/disabled colors, remove gradients, and retain text or glyph distinctions for severity and selection.
- Keep native document placement, dock positions, menu contents, and command routing. Modernization changes surface colors, typography, spacing, focus/hover/selection treatment, separators, borders, and interface glyphs.
- Theme viewport chrome and UI overlays through their own UI adapters. Preserve scene rendering, textures, material color swatches, image previews, and deliberately colored content.
- Apply Segoe UI at 9pt to interface controls, preserving user text scaling. Use Consolas at 10pt for the source control when no user font override exists; retain its zoom setting. Do not change process DPI awareness after windows exist.

### DL2 reference and chosen palette

Read-only inspection of the DL2 Editor found Qt5, Fusion with `CQThemedProxyStyle`, a central theme switcher, and embedded `DarkTheme.th`, `LightTheme.th`, `EditorStyle.css`, and tool-specific styles. The actual style definitions use Segoe UI 9pt, compact tab and toolbar padding, accent selection/focus, flat borders, distinct text surfaces, and separate disabled/diagnostic roles. These are shipped definitions; no DL2 application was launched for this research.

Use the following project-owned palette as the implementation specification. The selection background is slightly darker than the DL2 accent so white selected text remains readable.

| Role | Dark | Light |
| --- | --- | --- |
| Window | `#373737` | `#E1E1E1` |
| Panel | `#323232` | `#F0F0F0` |
| Surface | `#161616` | `#FAFAFA` |
| Alternate | `#1E1E1E` | `#F0F0F0` |
| Text | `#D2D2D2` | `#1E1E1E` |
| ControlText | `#DCDCDC` | `#1E1E1E` |
| MutedText | `#AAAAAA` | `#505050` |
| DisabledText | `#828282` | `#737373` |
| Border | `#232323` | `#C8C8C8` |
| Hover | `#646464` | `#E8E8E8` |
| Accent | `#2A82DA` | `#2A82DA` |
| Selection | `#236FB9` | `#236FB9` |
| SelectionText | `#FFFFFF` | `#FFFFFF` |
| InactiveSelection | `#444F5D` | `#D6DFE8` |
| Error | `#FF7777` | `#B42318` |
| Warning | `#E5A04B` | `#8A4B00` |
| Success | `#77C785` | `#167A38` |

Inactive selected text uses `Text`. Focus uses a 1-DIP accent border. Use 1-DIP separators, 4-DIP toolbar button padding, 4-by-8-DIP tab padding, 5-DIP dock-title padding, and a 3-DIP selected-tab accent edge. Treat these as logical dimensions; measure text before increasing any fixed control height. Preserve crowded legacy layout boundaries when the new spacing would hide an action.

Draw project-owned close, pin, detach, dropdown, radio, checkbox, and severity glyphs. Keep content thumbnails and meaningful existing content icons unchanged; do not blanket-invert bitmap strips or rendered windows.

### Observed host and control families

The researched DL1 profiles are:

- `DyingLightEditor.exe`: SHA-256 `cacd9c96ba5d8c35a23170dc8be8029db9aa5e6223f5e6cd5de3e61d8e72da28`.
- `QuestEditor.dll`: SHA-256 `56554e8ec993b1580e51e2e4f37b934b0e1b705d8282ba0309c1ef309cf4a3eb`.
- `MEControl_x64_rwdi.dll`: SHA-256 `5276211682ab7ba70f8f987aecfd4ae83484332fadd42c8d428524298985ec95`, mixed C++/CLI, CLR4, .NET Framework 4.0.
- `SciLexer_x64.dll` reports version `3.0.4`.

The live DL1 inventory contains MFC frames/docks/tabs, `#32770`, `Scintilla`, `ToolbarWindow32`, `Edit`, `Button`, `Static`, `ComboBox`, `SysListView32`, `SysTreeView32`, `SysHeader32`, `ScrollBar`, `msctls_trackbar32`, custom `CONTAINER_CTRL` and `CONTAINER_CTRL3`, and WinForms tools. Classify actual HWNDs by class, owning module, thread, and parent signature; titles alone are not an admission rule.

The local decompile identifies `CEditorVisualManager : CMFCVisualManagerOffice2007`, explicit `CContainerCtrl` palettes, and `CContainerCtrl3`/`CContainerStyle` palettes. Candidate research coordinates are Editor RVAs `0x29090`, `0x4B3900`, `0x4A6E40`, and `0x4CC6C0`. These are discovery seeds. Verify the installed bytes, class ownership, field widths, and calling convention before admitting a native adapter; do not implement from these numbers alone or from DL2 addresses.

### Fixed implementation choices

- Use documented Windows APIs and explicit native painting. Do not rely on `AllowDarkModeForWindow`, `SetPreferredAppMode`, undocumented UxTheme ordinals, or `DarkMode_Explorer` names for core coverage.
- Use documented DWM dark frame attributes where supported. Older Windows versions retain their system frame if the attribute is unavailable; client controls still use the selected palette. Preserve the project's existing platform support floor.
- Do not hook process-wide `GetSysColor`, GDI drawing, DirectX presentation, or image blits. Those shortcuts also recolor previews and unrelated rendering.
- Use one shared broker based on `SetWindowSubclass`/`DefSubclassProc`, with owner-thread enrollment. Migrate the overlapping main-frame callbacks for presence, quest graph, and exit observation into that broker before adding theme handlers. The small existing presence predecessor-unlink helper is not an all-window broker.
- Build a native `dluma_editor_theme_system.dll` with a small C ABI. It owns WinRT theme observation and the shared resolution core, and is loaded by the Editor theme controller and WPF companion. This avoids adding another managed runtime or changing the companion's target framework just to read Windows settings.
- Build a managed `Dluma.EditorTheme.Framework.dll` targeting .NET Framework 4.0. Load it into the existing CLR4 default AppDomain only after the supported MEControl profile is present and its AppDomain ownership has been checked. It themes existing WinForms objects; it does not load CoreCLR in the Editor.
- Synchronize the native override with the companion through the existing INI: add the private launcher argument `--theme-config <loader-ini>` and watch that single file in the companion. The native source/graph protocol, authentication, document revisions, and edit messages remain unchanged. Standalone companion launches default to System.

## File map and ownership

| New file(s) | Responsibility |
| --- | --- |
| `assets/editor-theme/palette.json` | Authoritative roles, light/dark colors, and metrics above |
| `tools/generate_editor_theme.py` | Generate native constants, managed role IDs, and initial WPF brush resources; `--check` detects stale output |
| `src/core/dlw_editor_theme_core.c/.h` | Pure resolution, palette-change scheduling, stop/generation contracts |
| `src/dlw_editor_ui.c/.h` | Shared window discovery, owner-thread dispatch, subclass/listener lifetime |
| `src/dlw_editor_theme.c/.h` | Editor-only controller, preference persistence, options row, adapter coordination |
| `src/dlw_editor_theme_controls.c/.h` | Win32/common-control colors, native menu/button/scrollbar rendering, metrics and glyphs |
| `src/dlw_editor_theme_scintilla.c/.h` | Existing Scintilla 3.0.4 styles and popup enrollment |
| `src/dlw_editor_theme_mfc.c/.h` | Exact-profile MFC visual manager, dock/tab/toolbar/caption rendering |
| `src/dlw_editor_theme_grid.c/.h` | Exact-profile container grids, row/state/diagnostic palettes |
| `src/dlw_editor_theme_framework.c/.h` | Existing CLR4 admission, helper loading and bounded calls |
| `src/dlw_editor_theme_system.h` | Fixed-width C ABI shared with the native system helper |
| `tools/editor-theme/editor_theme_system.cpp` | WinRT UISettings and High Contrast observation, C ABI exports |
| `tools/editor-theme/Dluma.EditorTheme.Framework/Dluma.EditorTheme.Framework.csproj` | Framework 4.0 helper; pinned reference assemblies are build-time only |
| `tools/editor-theme/Dluma.EditorTheme.Framework/ThemeHost.cs` | `Initialize`, `Apply`, and `Shutdown` entry points and UI-thread scheduling |
| `tools/editor-theme/Dluma.EditorTheme.Framework/WinFormsThemeAdapter.cs` | Control traversal, control-added/handle-created tracking, property-grid and ToolStrip rendering |
| `tools/build_editor_theme_helper_msvc.bat` | Build the native system helper with v145, C++17 and static CRT |
| `tests/editor_theme_core_harness.c`, `tools/build_editor_theme_core_tests.bat` | The only new automated test target; core resolution/scheduling/lifetime |
| `workbench/Dluma.QuestGraph/Services/EditorThemeService.cs` | Native helper interop, initial resolution, setting/file events and WPF Dispatcher updates |
| `workbench/Dluma.QuestGraph/Themes/EditorTheme.xaml` | Dynamic brushes, interface templates, project-owned glyphs and complete control states |
| `docs/EDITOR_APPEARANCE.md` | Short user documentation, supported behavior and appearance setting |

Generated files belong under `build/generated/editor-theme/`, not in source archives as required hand-authored inputs. Generate a native header, CLR4-compatible managed role declarations, and `ThemeDefaults.xaml`; both managed projects link those generated inputs through their build targets. Keep all rendering state outside the API catalog and public SDK.

Existing integration seams: `src/dlw_editor_host.c`, `src/dlw_editor_exit_observer.c`, `src/dlw_editor_presence.c/.h`, `src/dlw_editor_quest_graph_bridge.c`, `DLUMA.vcxproj`, `tools/build_managed_runtime.py`, `tools/verify_package_manifest.py`, `src/core/dlw_runtime_tree.c` only if its current admission contract requires a payload entry, and the companion's `App.xaml`, `App.xaml.cs`, `LaunchOptions.cs`, project file and custom views. Re-read the final owning implementation before touching each seam.

## Task 0: Establish the integration baseline and native evidence

**Files:** Read the owning files above, `AGENTS.md`, `docs/BUILDING.md`, current ignored coordination wrappers, and the current source/diff handoff. No implementation changes in this task.

**Interfaces:** Consume `dluma_dual_host_runtime_is_editor()`, the existing exact-profile snapshot, `dluma_editor_host_start()`, and `dluma_editor_host_callbacks_drained()` as currently implemented.

- [ ] Record branch, remote, HEAD, staged/unstaged/untracked changes, and the primary agent's final source/build identity. At planning time the branch is `main`, HEAD is `de05b223`, and substantial uncommitted work is authoritative. That commit alone is not the implementation baseline.
- [ ] Obtain the primary agent's completion handoff for current quest, graph, presence, runtime-tree, and Player performance work. Until then, create only the new theme-owned files; send proposed integration hunks to the file owner. Do not switch branches, reset, cherry-pick over dirty files, or copy an older whole file onto the checkout.
- [ ] Read the active ignored build wrapper to obtain the existing local coordinator and lock root. Use its `Lease.acquire` mechanism with resources `native-build` and `native-deployment`, one at a time, with an Editor-modernization task identity. Keep coordinator paths/tokens in ignored configuration. Do not launch a competing build or deployment when a lease is held.
- [ ] Inventory current frame subclasses and all consumers of main-frame teardown. Preserve the primary agent's recently repaired graph discovery, autocomplete separator handling, and child clipping behavior.
- [ ] Verify the binary identities above once per inspected artifact. Bind the MFC/grid adapter profile to exact Editor identity and reviewed bytes; bind the CLR4 adapter to MEControl identity. Store only required profile constants in public code, with no local paths or extracted assets.
- [ ] Verify MEControl's current default-AppDomain ownership and owner UI threads through a bounded read-only observation. Use the existing authorized diagnostic session only after coordination; do not attach concurrently or launch DL2. A changed profile requires a revised native evidence record before that adapter is enabled.

**Deliverable:** A concrete final baseline, file-owner handoff, and reviewed profile data. Subsequent tasks must preserve that baseline's unrelated changes.

## Task 1: Palette, core contracts, and Windows theme source

**Files:** Create the palette, generator, core files, system ABI/helper, helper build script, and single core harness from the file map. Add only their build entries to `DLUMA.vcxproj` after ownership handoff.

**Interfaces:** Define `DlumaEditorThemePreference` with `SYSTEM=0`, `LIGHT=1`, `DARK=2`; `DlumaEditorThemeKind` with `LIGHT=0`, `DARK=1`, `HIGH_CONTRAST=2`; and role IDs 0 through 16 in the palette-table order. Palette colors crossing the DLL boundary are opaque ARGB `uint32_t`, converted explicitly to COLORREF by native paint code. The C ABI version is 1, packing is 8, and reserved fields are zero:

```c
typedef struct DlumaEditorThemeSystemState {
    uint32_t size, version;
    uint64_t generation;
    uint32_t apps_mode_available, apps_dark, high_contrast, reserved;
    uint32_t system_argb[17];
    uint32_t reserved_tail;
} DlumaEditorThemeSystemState; /* 104 bytes */

typedef struct DlumaEditorThemeResolved {
    uint32_t size, version;
    uint64_t generation;
    uint32_t kind, preference;
    uint32_t argb[17];
    uint32_t reserved;
} DlumaEditorThemeResolved; /* 96 bytes */

typedef void (__stdcall *DlumaEditorThemeSystemChangedFn)(
    void *context, const DlumaEditorThemeSystemState *state);
```

Expose these C ABI functions from the helper: `int dluma_editor_theme_system_start(DlumaEditorThemeSystemChangedFn callback, void *context, DlumaEditorThemeSystemState *initial)`, `int dluma_editor_theme_system_read(DlumaEditorThemeSystemState *out)`, `int dluma_editor_theme_system_resolve(unsigned int preference, const DlumaEditorThemeSystemState *state, DlumaEditorThemeResolved *out)`, and `void dluma_editor_theme_system_stop(void)`. The int-returning helper functions return 1 for success and 0 for failure; callers initialize and validate size/version. The callback receives a copied state and never owns a UI object. Stop unregisters events and drains callbacks before returning.

The portable core also defines `DlumaEditorThemeSchedule` and `void dluma_editor_theme_schedule_initialize(DlumaEditorThemeSchedule *state)`, `int dluma_editor_theme_schedule_publish(DlumaEditorThemeSchedule *state, const DlumaEditorThemeResolved *theme)`, `int dluma_editor_theme_schedule_take(DlumaEditorThemeSchedule *state, DlumaEditorThemeResolved *out)`, and `void dluma_editor_theme_schedule_stop(DlumaEditorThemeSchedule *state)`. Publish returns 1 for a changed effective palette, 0 for no change, and -1 after stop; take returns 1 once for the latest pending palette or 0 when none is pending. Window lifetime/token ownership remains in the broker.

- [ ] Implement the generator with required-role/enum/ARGB/metric validation and deterministic output. Emit initial light brushes for WPF startup; retain one authoritative palette source.
- [ ] Add core assertions for System+light, System+dark, explicit Light/Dark, unavailable app-mode query falling back to Light, invalid preference falling back to System, and High Contrast overriding every preference. Assert at least 4.5:1 contrast for SelectionText/Selection, Text/Window, and MutedText/Window in both normal palettes, and assert the C ABI sizes/offsets.
- [ ] Add scheduling assertions in the same harness: identical resolved state creates no new repaint generation; repeated notifications coalesce; the latest pending state wins; stopping drops pending work and rejects later publication. Exercise HWND destruction/reuse in the broker's live lifetime checks rather than inventing a fake window framework.
- [ ] Run `cmd /d /c tools\build_editor_theme_core_tests.bat` and require a nonzero exit on each deliberately unimplemented contract before implementing the core, then require exit 0 when the core is complete. Do not create other test targets for palette wording or templates.
- [ ] Implement the system helper with Windows SDK ABI interfaces and explicit HRESULT handling. Use UISettings foreground brightness for app mode, ColorValuesChanged for changes, and SPI_GETHIGHCONTRAST/GetSysColor for High Contrast. Own COM initialization on its dedicated watcher thread; do not alter an existing Editor thread's apartment.
- [ ] Build with `cmd /d /c tools\build_editor_theme_helper_msvc.bat Release build\editor-theme-helper\Release`. Require x64 native output, expected C exports, no CLR header, and no dynamic MSVC CRT dependency. Do not change the loader's linker/runtime flags.

**Deliverable:** A reusable, event-driven system-theme source and passing core contracts, independent of Editor paint hooks.

## Task 2: Shared window ownership and discovery

**Files:** Create `src/dlw_editor_ui.c/.h`. Modify only the agreed callback integration sections of `src/dlw_editor_exit_observer.c`, `src/dlw_editor_presence.c/.h`, `src/dlw_editor_quest_graph_bridge.c`, and `src/dlw_editor_host.c`.

**Interfaces:** Provide `int dluma_editor_ui_start(void)`, `int dluma_editor_ui_stop(void)`, `int dluma_editor_ui_callbacks_drained(void)`, `int dluma_editor_ui_subscribe(unsigned int owner, DlumaEditorUiListener listener, void *context)`, `int dluma_editor_ui_unsubscribe(unsigned int owner)`, and `int dluma_editor_ui_request_enroll(HWND window)`. Define listener stages `BEFORE`, `AFTER`, and `DESTROY`; signature: `int listener(HWND window, unsigned int stage, UINT message, WPARAM wparam, LPARAM lparam, LRESULT *result, void *context)`.

- [ ] Start the broker only in the accepted Editor host. Enumerate current process windows once, then track process-scoped `EVENT_OBJECT_CREATE`, `SHOW`, and `DESTROY` events. Filter to window objects and verify process/thread identity before enrollment.
- [ ] For each UI thread, bootstrap a private message dispatcher with a thread-specific Windows hook and a posted message to an existing process-owned window. Install `SetWindowSubclass` only on the actual owner thread. Track new UI threads through window events; a background event callback must never subclass across threads.
- [ ] Use one broker subclass per HWND and stable owner IDs. Dispatch exit observation, presence, graph, then theme listeners. `BEFORE` may handle only messages owned by that feature; otherwise call `DefSubclassProc` exactly once, followed by `AFTER`. Always deliver destruction cleanup and invalidate the record/token. Preserve existing before/after close semantics and later third-party subclasses.
- [ ] Migrate the three overlapping frame callback chains to broker listeners, keeping their feature logic intact. Retire the small presence predecessor-unlink API after its last consumer migrates. Keep the graph's Scintilla-specific behavior unless its ownership also moves through the broker explicitly.
- [ ] Process enrollment/retheme in batches of at most 128 HWNDs and yield after a 2 ms UI dispatch budget. Queue the remainder. Cache adapter classification and generation per window; no repeated full-tree scans, hashes, class queries or theme API calls inside `WM_PAINT` or a game-frame callback.
- [ ] On final main-frame destruction or confirmed process shutdown, stop admission, unregister event sources/hooks, restore live owned subclasses on their threads, and drain callbacks. Map/session teardown does not stop the process-wide theme broker. Do not block a UI thread waiting for work queued to itself.
- [ ] Inspect the final dispatch and teardown diff for command/notification forwarding. Use the Task 1 lifetime assertions and Task 9's live open/close/reopen and graph acceptance; do not add a fake Win32 UI framework.

**Deliverable:** Shared, thread-correct ownership without the raw predecessor-chain collision that previously affected graph discovery.

## Task 3: Theme controller, options row, and common controls

**Files:** Create `src/dlw_editor_theme.c/.h` and `src/dlw_editor_theme_controls.c/.h`. Modify the agreed options-page attach/layout/destroy calls in `src/dlw_editor_presence.c` and Editor host startup/drain integration.

**Interfaces:** Provide `int dluma_editor_theme_start(void)`, `int dluma_editor_theme_stop(void)`, `int dluma_editor_theme_callbacks_drained(void)`, `int dluma_editor_theme_copy_snapshot(DlumaEditorThemeResolved *out)`, `int dluma_editor_theme_set_preference(unsigned int preference)`, and options helpers `int dluma_editor_theme_options_attach(HWND page, HWND dialog, UINT first_id)`, `void dluma_editor_theme_options_layout(HWND page, int top_dip)`, `void dluma_editor_theme_options_detach(HWND page)`. Use control IDs starting at `0x6D20`; preserve the Discord control IDs and setting.

- [ ] Read the single INI key at Editor-theme startup; load/admit the packaged native system helper once and subscribe. Copy notifications into controller state and post a broker request. On effective change, create a palette generation, update cached brushes/fonts, retheme enrolled windows, and invalidate each affected region once.
- [ ] Add the Theme combo to the existing DLUMA options page below the existing occupied controls. Measure the available width/height and support keyboard selection. Persist successfully before publishing a changed preference; on write failure retain the previous selection and use existing error reporting outside the normal page copy.
- [ ] Implement per-parent `WM_CTLCOLOR*` handling for ordinary Edit/Static/dialog/listbox surfaces; readonly Edit uses the Static path. Use documented rich-edit color messages where encountered. Preserve read-only/disabled/password behavior and existing text alignment/scrolling.
- [ ] Implement button, checkbox, radio, group-box, header, tab, slider, toolbar and plain native menu painting through their custom-draw/owner-render paths. A returned `WM_CTLCOLORBTN` brush alone does not theme normal push buttons. Include normal, hover, pressed, checked, selected, default, focused and disabled states; preserve mouse hit testing, accelerators and command IDs.
- [ ] Apply list/tree background/text colors and per-item custom draw, including alternate rows, active/inactive selection, header sort arrows and focus rectangles. Preserve item-specific semantic colors by mapping known roles rather than replacing every foreground with white.
- [ ] Theme native scrollbar client/nonclient regions from cached palette and existing scroll geometry while retaining Windows input/scroll behavior. Enroll combo lists, tooltips, context menus, file dialogs, property sheets and message dialogs when shown. Do not depend on undocumented dark-control theme names.
- [ ] Use DWM for supported top-level frames and the explicit paint adapters for client areas. Reopen theme handles after theme changes; free only theme-owned brushes, fonts and glyph buffers. Snapshot original attributes before first modification and restore only those still owned by the adapter.
- [ ] Scale logical dimensions from each window's effective DPI, keep process DPI awareness unchanged, and measure long text. Verify the options row and one representative instance of each control family in Task 9.

**Deliverable:** Working System/Light/Dark selection and complete standard-control rendering without changing commands or document state.

## Task 4: Modern source presentation on the installed Scintilla

**Files:** Create `src/dlw_editor_theme_scintilla.c/.h`. Use broker enrollment and the existing QuestEditor dialog/control signature; do not replace the graph/autocomplete implementation in `src/dlw_editor_quest_graph_bridge.c`.

**Interfaces:** Implement `int dluma_editor_theme_scintilla_attach(HWND window)`, `void dluma_editor_theme_scintilla_apply(HWND window, const DlumaEditorThemeResolved *theme)`, and `void dluma_editor_theme_scintilla_detach(HWND window)`. These run on the control's owner thread and never modify source bytes.

- [ ] Snapshot actual supported style/color/font values before changing them. Use Scintilla 3.0.4 message definitions; do not use current-only element-color messages or reset all styles with `SCI_STYLECLEARALL`.
- [ ] Update colors for every used lexer style and the default/line-number/brace/calltip styles, selection, inactive selection, caret, whitespace, current line, margins, fold markers and error indicators. Preserve bold/italic semantics, lexer, keywords, codepage, document pointer, savepoint, undo history, zoom and current selection.
- [ ] Use dark/light syntax colors respectively: comments `#88AF78`/`#46713E`, numbers `#C9A4E8`/`#7446A8`, strings `#DCA778`/`#8F4E0F`, keywords `#85B8F0`/`#185CA8`, and identifiers `Text`. Matching-brace backgrounds are `#26472A`/`#D8F2D6`, and bad-brace backgrounds are `#652828`/`#FBE3E3`, both using `Text`. Use Alternate for the current line, Panel/MutedText for margins, and Error for error indicators. High Contrast uses system text/highlight plus non-color emphasis.
- [ ] Apply after the stock initial style configuration, then only on a new theme generation or a stock style reset. Enroll Scintilla autocomplete and call-tip HWNDs through broker events; theme their list/text/selected states separately. Preserve the primary agent's autocomplete separator and popup behavior.
- [ ] In Task 9, type/edit, select, scroll, fold, show completion and call tips, undo, save, compile, navigate a diagnostic and switch between source and graph. A theme change must not dirty a document or alter source/graph revision.

**Deliverable:** A modern readable source surface and popups with existing PXSL behavior intact.

## Task 5: MFC dock chrome and custom Objects/log grids

**Files:** Create `src/dlw_editor_theme_mfc.c/.h` and `src/dlw_editor_theme_grid.c/.h`. Use Task 0's reviewed exact-profile data; keep native profile ownership in these modules.

**Interfaces:** Each adapter provides `int ..._admit(void)`, `int ..._attach(HWND window)`, `void ..._apply(HWND window, const DlumaEditorThemeResolved *theme)`, and `void ..._detach(HWND window)` with prefixes `dluma_editor_theme_mfc` and `dluma_editor_theme_grid`. Admission is cached for the loaded module generation, including a negative result.

- [ ] Work through the Editor's existing `CEditorVisualManager` and verified rendering entry points. Preserve the installed MFC10 instance, allocation ownership, layouts and calling conventions. Do not construct modern MFC objects in the MFC10 runtime or ship another MFC runtime.
- [ ] Theme dock titles, active/inactive dock tabs, document tabs, toolbars, popup menus, floating mini-frame chrome, splitters, borders and status bars. Use the chosen metrics and project-owned interface glyphs; keep existing action placement and saved docking layout.
- [ ] Obtain permanent MFC objects on their owner thread and confirm the exact runtime class/vtable before reading an internal palette. Apply `CONTAINER_CTRL` colors through its validated palette fields and `CONTAINER_CTRL3` through its validated style object. Retain original values and avoid transferring ownership of engine brushes/style objects.
- [ ] Cover empty space, text, alternating rows, selected/focused/inactive rows, hover, disabled rows, tree expanders, grid headers, scrollbar regions, inline editors and diagnostic severity. Do not draw an opaque overlay over the grid or intercept editing input.
- [ ] Make all native patch/profile checks one-time admission or module-load work. Runtime paint callbacks use cached state and bounded work; failure disables that adapter and records one diagnostic. An unsupported adapter is an outstanding coverage item, not a reason to call the whole modernization complete.
- [ ] Verify Objects selection/search/inline editing, multiple log tabs/severity, dock/undock/redock, menu hover/disabled actions and status text in Task 9. Preserve scene and material preview colors.

**Deliverable:** The large custom surfaces and dock chrome match the rest of the Editor.

## Task 6: Existing CLR4 WinForms tools

**Files:** Create `src/dlw_editor_theme_framework.c/.h` and the Framework helper project/files. Integrate their build/package entries after ownership handoff.

**Interfaces:** The helper exposes public static methods `int Initialize(string argument)`, `int Apply(string argument)`, and `int Shutdown(string argument)` on `Dluma.EditorTheme.Framework.ThemeHost`. Initialize/Apply take `1|generation|kind|preference|rootHwndHex|role0,...,role16`, capped at 512 characters, with unsigned decimal fields, 16 hexadecimal HWND digits, and exactly 17 eight-digit ARGB colors. A zero root means all tracked roots; a nonzero root enrolls its existing `Control.FromHandle` object. These HWNDs are confined to the in-process helper call, never quest protocol or saved metadata. Shutdown takes `1`. Return 0 for completed, 1 for queued/pending owner-thread work, and a negative value for failure; keep the helper alive until queued work drains. No JSON library or CoreCLR dependency is needed. Native invocation uses the already loaded CLR4 hosting interface and `ExecuteInDefaultAppDomain` after the ownership check.

- [ ] Target .NET Framework 4.0 and reference System, System.Drawing and System.Windows.Forms. Pin `Microsoft.NETFramework.ReferenceAssemblies.net40` version `1.0.3` with `PrivateAssets=all`; the distributable contains only the small helper assembly and required project notices, not reference assemblies or another framework/runtime.
- [ ] Admit MEControl once after module load and load the helper into its confirmed CLR4 AppDomain. Initialize tracked controls from existing WinForms HWNDs with `Control.FromHandle`; subscribe to new forms, ControlAdded, HandleCreated and disposal. Marshal updates with each control's BeginInvoke/owning SynchronizationContext.
- [ ] Apply BackColor/ForeColor and explicit PropertyGrid view/help/category/command/line colors. Use a ToolStrip renderer for menus, toolbars and dropdowns. Handle TabControl/ListView/TreeView/ComboBox selected, disabled and focused states; retain meaningful per-item status colors.
- [ ] Theme MEArea, ProjectExplorer, SceneMaterialsList, SkinEditor, MaterialsInfo, statistics/error/P4/script windows and their dialogs when present. Preserve material/image previews, color pickers and shader/content coloring. Do not rewrite or redistribute MEControl.
- [ ] Keep events/delegates and original control properties until disposal or shutdown; unsubscribe and restore on the owning thread. Treat handle recreation as a new native enrollment without duplicating managed subscriptions.
- [ ] Verify one tool opened before a theme change and additional tools opened afterward in Task 9. Missing/failed helper admission leaves stock tool behavior and remains an explicit acceptance gap until repaired.

**Deliverable:** CLR4 tool windows participate in the same theme without involving the private .NET10 mod host.

## Task 7: WPF companion and settings synchronization

**Files:** Within `workbench/Dluma.QuestGraph/`, create `Services/EditorThemeService.cs` and `Themes/EditorTheme.xaml`; modify `App.xaml`, `App.xaml.cs`, `MainWindow.xaml`, `LaunchOptions.cs`, `Dluma.QuestGraph.csproj`, `Views/QuestDocumentView.xaml`, `Views/QuestDocumentView.ConnectionPopupControls.cs`, `Views/QuestInspectorPanel.xaml`, `ViewModels/QuestPaletteColors.cs`, `ViewModels/QuestNodeViewModel.cs`, and the brush construction in `ViewModels/MainViewModel.cs`. Modify only companion launch argument assembly in `src/dlw_editor_quest_graph_bridge.c`.

**Interfaces:** `EditorThemeService : IDisposable` provides `void Initialize(string? themeConfigPath)` and `void ApplyCurrentTheme()`; initialization completes before the main window is shown. It loads the packaged system helper through its fixed C ABI, retains the callback delegate, and applies colors on Application.Dispatcher.

- [ ] Link the generated role/default-brush inputs and merge `Themes/EditorTheme.xaml`. Replace fixed interface colors and StaticResource brush references with DynamicResource roles across App.xaml, windows, graph controls, inspectors, menus, tooltips, scrollbars, selection and validation visuals. Preserve graph node/category semantics with theme-aware variants.
- [ ] Resolve the initial preference before creating the visible main window. With no launcher config argument, use System. Resolve the native helper from `../editor/dluma_editor_theme_system.dll` relative to the companion's own directory, not the working directory, and load it once through NativeLibrary. Observe Windows theme/High Contrast through the shared native helper, coalescing changes onto Dispatcher.
- [ ] Add `--theme-config` to the private launch options and append the existing loader INI path using the current argument-quoting helper. Keep this path out of saved graph metadata and protocol payloads. Read only `editor_theme`; watch only the named file, debounce file replacement/change events by 100 ms, and reread off the UI thread. A malformed/unavailable value resolves to System.
- [ ] Update mutable brush resources in one Dispatcher transaction. Apply matching title-bar treatment. Handle high-contrast node text, connectors, selected nodes and inactive selection without losing category/error meaning. Avoid introducing status badges or descriptive copy merely to expose implementation details.
- [ ] Dispose the file watcher, native subscription, callback delegate and theme service in App.OnExit after view shutdown. Do not change source/graph protocol schema, authentication, save/compile messages, undo or document authority.
- [ ] Verify connected and standalone companion launches, live override changes from Editor options, Windows light/dark switching, High Contrast, node/connector selection and context menus in Task 9.

**Deliverable:** Companion and Editor share a live theme without adding another managed runtime or changing the quest bridge contract.

## Task 8: Build/package integration and concise documentation

**Files:** Modify `DLUMA.vcxproj`, `tools/build_managed_runtime.py`, `tools/verify_package_manifest.py`, applicable runtime admission entries, the two managed project build targets, and create `docs/EDITOR_APPEARANCE.md`. Update `docs/BUILDING.md` only for actual new build requirements.

- [ ] Run palette generation before native/managed compilation and expose `python tools/generate_editor_theme.py --check`. Include all new native objects in the project's authoritative object-manifest workflow.
- [ ] Build the native system helper and CLR4 helper through the existing package target into `build/editor-theme/$(Configuration)/`. Add `--editor-theme-output` to `tools/build_managed_runtime.py`, pass that directory from the MSBuild package target, and update its existing callers/fixtures together. Ship only the two required outputs at `dluma_runtime/editor/dluma_editor_theme_system.dll` and `dluma_runtime/editor/Dluma.EditorTheme.Framework.dll`; include their hashes in the existing runtime manifest. Admit/load payloads once per process/module generation, including cached failures. No paint, owner-frame or gameplay update may rehash the runtime tree.
- [ ] Retain private .NET/Windows Desktop runtime version `10.0.13` and the current companion target framework. Package only generated runtime outputs and required notices; exclude extracted reference material, generated build inputs, local coordinator/configuration, captures, source-profile notes and user INI files.
- [ ] Preserve exact public API/export behavior and all current package consumers. Extend existing managed-runtime/package checks for the two required helper payloads rather than creating a separate package validator.
- [ ] Document Theme/System/Light/Dark, live application, High Contrast precedence and the older-Windows frame fallback in short player-facing prose. Document any real supported-profile limitation accurately; no investigation or agent wording belongs in normal UI.
- [ ] Produce a clean-source package using the coordinated workflow. The generator and pinned build-time reference assemblies must allow the same build from a source archive without private corpus files or local SDK paths.

**Deliverable:** A complete reproducible package, with its runtime files/manifests and short user documentation aligned.

## Task 9: Focused checks and bounded live acceptance

**Files:** Update only the plan's execution checkboxes and a concise result note in `docs/EDITOR_APPEARANCE.md` if it affects supported public behavior. Keep local screenshots/logs outside tracked source and release payloads.

- [ ] Acquire the `native-build` lease through the existing ignored local wrapper. Run `cmd /d /c tools\build_editor_theme_core_tests.bat`, `python tools/generate_editor_theme.py --check`, and `python -m pytest tests/test_quest_graph_edits_core.py tests/test_dual_host_runtime.py -q`. Run additional existing checks only for changed contracts or an observed failure.
- [ ] Build with `cmd /d /c build_windows_msvc.bat Release Offline`. Require exit 0 and inspect all new compiler/packaging diagnostics. Then run `python -m pytest tests/test_managed_runtime_package.py -q`, `dotnet test workbench/Dluma.QuestGraph.Core.Tests/Dluma.QuestGraph.Core.Tests.csproj -c Release`, `dotnet test workbench/Dluma.QuestGraph.Tests/Dluma.QuestGraph.Tests.csproj -c Release`, `python tools/generate_api.py --check`, the existing PE verifier against the built mod, and `tools/verify_package_manifest.py` against the complete Release package with the current mod name. The public API should remain unchanged.
- [ ] Release the build lease. Once local deployment/live testing is authorized, acquire `native-deployment`, verify the intended stopped Editor generation and configured destination, and use the existing DeployLocal workflow. Install the whole verified package while preserving INI/mod data, other mods and saves; do not copy just the mod/helper. No publication is part of this plan.
- [ ] Coordinate the live session with the primary agent; use the exact intended Editor process and a generic temporary quest/project. Capture starting appearance/docking state and current user settings for restoration. Do not launch or attach to DL2.
- [ ] In dark Windows app mode, open the Editor, Quest source, autocomplete/call tip, Objects, every available log tab, standard dialogs, floating docks, menus/tooltips, WinForms tools and WPF companion. Confirm there are no missed bright interface surfaces or unreadable controls in those windows.
- [ ] Switch Windows app mode to light and back with windows open. Change the Theme combo through all three choices. Require every open surface to update and later-created surfaces to match; source dirty flags/revisions, focus, selection and docking must stay intact.
- [ ] Enable and restore High Contrast once. Check normal/hover/pressed/checked/default/disabled states, selected/inactive rows, log severity and source diagnostics. Confirm scene previews, material swatches and images keep their intended colors.
- [ ] Check representative windows at 100%, 150% and 200% display scaling, including long text and keyboard/controller navigation already supported by each surface. Verify primary actions remain visible; do not change process DPI awareness to satisfy a screenshot.
- [ ] Exercise source edits, completion, undo/redo, save, compile, diagnostic navigation, graph edits, source/graph switching, map/session close/reopen, dock/undock and a cancelled Editor close. Then close the Editor normally and verify helper/broker callbacks finish without hangs or leaks of owned GDI handles.
- [ ] Verify Player/playtest still uses its original UI and that no theme helper, theme watcher, enumeration or new per-frame hashing starts there. Compare a bounded idle/editor interaction sample against the primary agent's final performance baseline; investigate a regression before accepting.
- [ ] Close Computer Use immediately after each visual pass so its overlay does not remain active. Detach any owned diagnostic session, restore changed system settings and end the live lease.
- [ ] Record exact build/package identity, focused check/build results, windows actually exercised, source/graph roundtrip result, observed performance and any remaining control/profile gap. Core acceptance requires the coverage list above to pass; do not equate an offline build with visual acceptance.

## Deferred code-editor follow-up

This implementation does not replace Scintilla. If the user later authorizes a richer code workspace, create a separate plan for Monaco in a Source/Graph tab within the existing WPF companion, using locally bundled assets through WebView2 and the current revision/hash-checked bridge. Specify UTF-16-to-source-byte mapping, encoding/line-ending preservation, undo authority, catalog-backed completion, compiler diagnostics, theme synchronization, runtime distribution and lifecycle before coding.

VSCodium is an optional external IDE distribution, not the embedded control for this plan. A VSCodium extension would need a dedicated authenticated broker; the current native pipe deliberately admits the packaged companion process. Ordinary VS Code extensions do not automatically run inside Monaco. A direct Scintilla 5 upgrade also needs a separate legacy-message/Lexilla compatibility plan. None of these choices is left to the implementer during core modernization.

## Reference links

- [Windows system-theme observation and title bars](https://learn.microsoft.com/windows/apps/desktop/modernize/apply-windows-themes).
- [DWM attribute support](https://learn.microsoft.com/en-us/windows/win32/api/dwmapi/ne-dwmapi-dwmwindowattribute), [owner-thread subclass requirement](https://learn.microsoft.com/en-us/windows/win32/api/commctrl/nf-commctrl-setwindowsubclass), and [High Contrast behavior](https://learn.microsoft.com/en-us/windows/win32/winauto/high-contrast-parameter).
- [Edit color messages](https://learn.microsoft.com/en-us/windows/win32/controls/wm-ctlcoloredit), [readonly/disabled edit and static colors](https://learn.microsoft.com/en-us/windows/win32/controls/wm-ctlcolorstatic), and [push-button painting limitations](https://learn.microsoft.com/en-us/windows/win32/controls/wm-ctlcolorbtn).
- [Scintilla styling](https://www.scintilla.org/ScintillaDoc.html), [license](https://www.scintilla.org/License.txt), and [Scintilla 5/Lexilla migration](https://www.scintilla.org/Scintilla5Migration.html).
- [WinForms Control.FromHandle](https://learn.microsoft.com/en-us/dotnet/api/system.windows.forms.control.fromhandle), [ToolStrip rendering](https://learn.microsoft.com/en-us/dotnet/api/system.windows.forms.toolstriprenderer), and [MFC visual-manager surface](https://learn.microsoft.com/en-us/cpp/mfc/reference/cmfcvisualmanageroffice2007-class).
- [Framework helper hosting entry-point contract](https://learn.microsoft.com/en-us/dotnet/framework/unmanaged-api/hosting/iclrruntimehost-executeindefaultappdomain-method) and [pinned Framework 4.0 reference assemblies](https://www.nuget.org/packages/Microsoft.NETFramework.ReferenceAssemblies.net40/1.0.3).
- Deferred only: [Monaco architecture/license/extension FAQ](https://github.com/microsoft/monaco-editor), [WebView2 runtime deployment](https://learn.microsoft.com/en-us/microsoft-edge/webview2/concepts/distribution), [local content](https://learn.microsoft.com/en-us/microsoft-edge/webview2/concepts/working-with-local-content), and [VSCodium distribution](https://vscodium.com/).

## Execution handoff

The current deliverable is this plan. It authorizes no implementation, publication or new live session by itself. The user intends to hand it to a separate collaborating agent and work through it with the primary agent. Begin implementation only when that execution is requested, preserve the supplied method, and take the latest primary-agent baseline/ownership handoff first.

Self-review completed for scope coverage, shared interfaces, ownership, resource lifetime, Player separation, limited core tests, package contents, and the live acceptance matrix. Any contradictory exact-build evidence must be resolved before its adapter is enabled; do not silently reduce whole-Editor coverage or introduce the deferred editor replacement.
