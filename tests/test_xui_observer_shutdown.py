from pathlib import Path
import subprocess


ROOT = Path(__file__).resolve().parents[1]


def test_observer_finalization_requires_quiescence_but_has_no_isolation_reports(tmp_path):
    source = (ROOT / 'src/fixes/custom_map_asset_isolation/CustomMapAssetIsolationFix.cpp').read_text()
    begin = source.index('static int FinalizeContentReportsOnGameThread(')
    end = source.index('\nextern "C" int', begin)
    finalizer = source[begin:end]
    stub = r'''
#include <cassert>
#include <cstdint>
using LONG = long;
namespace dluma::fixes::custom_map_asset_isolation {}
struct { int engine; } g_dluma;
struct DlumaNaturalShutdownOwnerProof {};
struct DlumaContentFinalizationAuthorityEvidence {};
static bool g_initialized = true;
static bool g_xui_observation_only = false;
static bool g_report_finalized = true;
static unsigned g_trace_summary_sequence, g_ledger_snapshot_sequence;
static LONG g_trace_stopping, g_trace_live, g_frontend_reset_stopping, g_content_live;
static bool authoritative = true, hooks_drained = true, consumers_drained = true;
static bool reports_ok = false;
static int drains, writes, pins;
static LONG dluma_atomic_exchange(LONG* p, LONG v) { const LONG old=*p; *p=v; return old; }
static LONG dluma_atomic_compare_exchange(LONG* p, LONG v, LONG expected) {
    const LONG old=*p; if(old==expected)*p=v; return old;
}
static LONG dluma_engine_game_frame_window_owner_thread_id(int*) { return 1; }
static int dluma_shutdown_snapshot_natural_exit_owner(std::uint32_t, DlumaNaturalShutdownOwnerProof*) { return 1; }
static int dluma_engine_current_thread_can_finalize_content_ex(int*, LONG,
    DlumaNaturalShutdownOwnerProof*, DlumaContentFinalizationAuthorityEvidence*) { return authoritative; }
static void ReportContentFinalizationAuthority(DlumaContentFinalizationAuthorityEvidence) {}
static const char* ContentFinalizationAuthorityFailure(DlumaContentFinalizationAuthorityEvidence, bool) { return "wrong owner"; }
static bool WaitForActiveCalls() { return hooks_drained; }
static bool WaitForConsumerCalls() { return consumers_drained; }
static bool WaitForExitGameOwnerCalls(std::uint32_t, const char**) { return hooks_drained && consumers_drained; }
static void DrainContentDiagnostics() { ++drains; }
static bool FinalizeCustomContentReports() { ++writes; return reports_ok && !g_xui_observation_only; }
static bool DrainColdRebootCriticalDiagnostics(bool) { ++writes; return reports_ok && !g_xui_observation_only; }
static void dluma_log_pair(const char*, const char*, const char*) {}
static bool PinLoaderIfNeeded(bool retain) { if(retain)++pins; return true; }
'''
    main = r'''
int main() {
    g_xui_observation_only = true;
    g_trace_live = g_content_live = 1;
    assert(FinalizeContentReportsOnGameThread(false, 0) && "observer shutdown tried uninitialized report writers");
    assert(!g_trace_live && !g_content_live && g_trace_stopping && g_frontend_reset_stopping);
    assert(!drains && !writes && !pins);
    consumers_drained = false;
    assert(!FinalizeContentReportsOnGameThread(false, 0) && pins == 1 && !writes);
    assert(!FinalizeContentReportsOnGameThread(true, 1) && pins == 2 && !writes);
    consumers_drained = true;
    authoritative = false;
    assert(!FinalizeContentReportsOnGameThread(false, 0) && pins == 3 && !writes);
    authoritative = true;
    g_xui_observation_only = false;
    assert(!FinalizeContentReportsOnGameThread(false, 0) && pins == 4 && writes == 2 && drains == 1);
    reports_ok = true;
    assert(FinalizeContentReportsOnGameThread(false, 0) && pins == 4 && writes == 4 && drains == 2);
}
'''
    (tmp_path / 'observer.cpp').write_text(stub + finalizer + main)
    script = tmp_path / 'build.cmd'
    script.write_text(
        '@echo off\n'
        f'call "{ROOT / "tools/setup_msvc.bat"}" || exit /b 1\n'
        'cl.exe /nologo /TP /std:c++17 /W4 /WX /Feobserver.exe observer.cpp || exit /b 1\n'
        'observer.exe\nexit /b %errorlevel%\n'
    )
    result = subprocess.run(['cmd.exe', '/d', '/c', str(script)], cwd=tmp_path,
                            capture_output=True, text=True, timeout=90)
    assert result.returncode == 0, result.stdout + result.stderr
