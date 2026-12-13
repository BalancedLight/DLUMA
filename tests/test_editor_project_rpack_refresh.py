from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
BRIDGE = ROOT / "src/dlw_editor_animation_bridge.c"


def test_project_registration_precedes_one_stock_refresh_and_coalesces_reentry():
    source = BRIDGE.read_text(encoding="utf-8")
    setup, procedure = source.split("static LRESULT CALLBACK dluma_editor_animation_window_proc(", 1)
    registration = setup.split("static void dluma_editor_project_rpack_refresh(", 1)[1]
    registration = registration.split("typedef struct DlumaEditorFirstOpenRPackOwner", 1)[0]
    assert registration.count("dluma_project_rpacks_load(") == 1
    assert "dluma_editor_animation_refresh_filesystem(" not in registration
    refresh = procedure.split("LOWORD(wparam) == DLUMA_EDITOR_ANIMATION_REFRESH_FILESYSTEM_COMMAND", 1)[1]
    refresh = refresh.split("if (message == WM_COMMAND && predecessor && !lparam", 1)[0]
    steps = (
        "project_rpack_refresh_active) return 0",
        "project_rpack_refresh_active = 1",
        "dluma_editor_project_rpack_refresh()",
        "predecessor != bridge->predecessor",
        "CallWindowProcW(",
        "__finally",
        "project_rpack_refresh_active = 0",
    )
    assert refresh.count("CallWindowProcW(") == 1
    assert refresh.count("dluma_editor_project_rpack_refresh()") == 1
    assert [refresh.index(step) for step in steps] == sorted(refresh.index(step) for step in steps)


def test_project_registration_rechecks_editor_window_document_and_anchor():
    source = BRIDGE.read_text(encoding="utf-8")
    owner = source.split("static int dluma_editor_project_rpack_is_current(", 1)[1]
    owner = owner.split("static void dluma_editor_project_rpack_refresh(", 1)[0]
    assert "owner->window == bridge->window && IsWindow(owner->window)" in owner
    assert "GetCurrentThreadId() == bridge->owner_thread_id" in owner
    assert "dluma_stricmp(current_map, owner->map) == 0" in owner
    assert "owner->project->final_path, owner->map, owner->project" in owner


def test_first_open_takes_only_current_chooser_workspace_before_stock_open():
    source = BRIDGE.read_text(encoding="utf-8")
    start = source.index("static int dluma_editor_first_open_project(")
    end = source.index("static LRESULT CALLBACK", start)
    preopen = source[start:end]
    assert "DLUMA_EDITOR_PACKAGE_MANAGER_INITIALIZED_RVA" in preopen
    assert 'dluma_wstricmp(separator + 1, L"packages")' in preopen
    assert "dluma_editor_launch_resolve_workshop_root(" in preopen
    assert "dluma_directory_identity_equal(&current, &owner->project)" in preopen
    ready = preopen.index("dluma_animation_pack_runtime_editor_registry_ready()")
    assert preopen.index("!dluma_editor_first_open_no_document()", preopen.index(
        "static void dluma_editor_project_rpack_before_open")) < ready
    assert ready < preopen.index("dluma_project_rpacks_load(")
    assert "dluma_editor_animation_refresh_filesystem(" not in preopen
    assert "dluma_animation_pack_runtime_swap(" not in preopen
    wnd = source[end:]
    owner = wnd.index("GetCurrentThreadId() == bridge->owner_thread_id",
                      wnd.index("DLUMA_EDITOR_OPEN_DOCUMENT_FIRST_COMMAND"))
    first = wnd.index("dluma_editor_project_rpack_before_open(window, predecessor, LOWORD(wparam))")
    assert owner < first < wnd.index("result = predecessor", first)
    assert wnd.count("dluma_editor_project_rpack_before_open(window, predecessor, LOWORD(wparam))") == 1

def test_recent_open_requires_scoped_target_and_preserves_one_stock_dispatch():
    source = BRIDGE.read_text(encoding="utf-8")
    scope = source.split("static int dluma_editor_recent_project_map_core(", 1)[1]
    scope = scope.split("static int dluma_editor_first_open_project_is_current(", 1)[0]
    assert "dluma_editor_recent_path(window, command, path)" in scope
    assert "dluma_editor_recent_map_name(path, map)" in scope
    assert "dluma_project_recent_map_matches(project, physical, map)" in scope
    assert "release((void*)resolved.data)" in scope
    first_open = source.split("static void dluma_editor_project_rpack_before_open(", 1)[1]
    first_open = first_open.split("static LRESULT CALLBACK dluma_editor_animation_window_proc(", 1)[0]
    assert first_open.index("dluma_editor_recent_project_map(") < first_open.index("dluma_project_rpacks_load(")
    wnd = source.split("static LRESULT CALLBACK dluma_editor_animation_window_proc(", 1)[1]
    early = wnd.split("if (message == WM_COMMAND && predecessor && !lparam", 1)[1]
    early = early.split("if (message == WM_INITMENUPOPUP)", 1)[0]
    assert "DLUMA_EDITOR_RECENT_FIRST_COMMAND" in early
    assert "DLUMA_EDITOR_RECENT_LAST_COMMAND" in early
    assert early.count("dluma_editor_project_rpack_before_open(") == 1
    assert "CallWindowProcW(" not in early
    assert "return 0;" in early  # Only the independent stale-window gate returns.
    assert "predecessor != bridge->predecessor" in early
    tail = wnd.split("if (message == WM_INITMENUPOPUP)", 1)[1]
    dispatch = tail.split("return result;", 1)[1].split("if (message == WM_NCDESTROY", 1)[0]
    assert dispatch.count("CallWindowProcW(") == 1
    assert "predecessor, window, message, wparam, lparam" in dispatch
