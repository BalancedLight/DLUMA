from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
BRIDGE = ROOT / "src/dlw_editor_animation_bridge.c"


def test_project_registration_precedes_one_stock_refresh_and_coalesces_reentry():
    source = BRIDGE.read_text(encoding="utf-8")
    setup, procedure = source.split("static LRESULT CALLBACK dluma_editor_animation_window_proc(", 1)
    registration = setup.split("static void dluma_editor_project_rpack_refresh(", 1)[1]
    assert registration.count("dluma_project_rpacks_load(") == 1
    assert "dluma_editor_animation_refresh_filesystem(" not in registration
    refresh = procedure.split("LOWORD(wparam) == DLUMA_EDITOR_ANIMATION_REFRESH_FILESYSTEM_COMMAND", 1)[1]
    refresh = refresh.split("if (message == WM_INITMENUPOPUP)", 1)[0]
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
