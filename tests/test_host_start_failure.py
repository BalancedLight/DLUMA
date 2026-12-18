from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def test_host_start_initial_failure_states(tmp_path):
    source = (ROOT / "src/dlw_host.c").read_text(encoding="utf-8")
    start = source.index("static int dluma_host_prepare_runtime(void)")
    end = source.index("    if (!dluma_lua_runtime_start())", start)
    # Compile the actual initial portion of host startup with controlled OS and
    # path functions. Later startup owners are outside this test's boundary.
    startup = source[start:end] + "    return 1;\n}\n"
    harness = r'''
#include <assert.h>
#include <string.h>
typedef unsigned long DWORD;
typedef struct DlumaEditorPlaytestActivation DlumaEditorPlaytestActivation;
#define TRUE 1
#define FALSE 0
#define DLUMA_LIFECYCLE_RUNNING 1
#define DLUMA_LIFECYCLE_FINALIZED 2
#define DLUMA_DISPLAY_VERSION "test"
static struct {
    long started, stop_requested, retained_for_process_exit, lifecycle_state;
    char active_project_root[1], active_map[1];
    int active_project_owner_epoch, active_project_owner_transition_generation;
    void *stop_event;
} g_dluma;
static int paths_ok, event_ok, event_calls;
static long dluma_atomic_compare_exchange(long *p, long value, long expected) {
    long old = *p; if (old == expected) *p = value; return old;
}
static void dluma_atomic_exchange(long *p, long value) {
    if (p == &g_dluma.started && !value)
        assert(g_dluma.lifecycle_state == DLUMA_LIFECYCLE_FINALIZED);
    *p = value;
}
static void dluma_crash_publish_runtime_context(const char *a, const char *b,
    const char *c, int d, int e) { (void)a; (void)b; (void)c; (void)d; (void)e; }
static int dluma_configure_runtime_paths(void) {
    assert(g_dluma.lifecycle_state != DLUMA_LIFECYCLE_RUNNING);
    return paths_ok;
}
static void dluma_log_line(const char *a, const char *b) { (void)a; (void)b; }
static void dluma_log_hex(const char *a, const char *b, DWORD c) { (void)a; (void)b; (void)c; }
static DWORD GetLastError(void) { return 1; }
static void *CreateEventW(void *a, int b, int c, void *d) {
    (void)a; (void)b; (void)c; (void)d; ++event_calls;
    assert(g_dluma.lifecycle_state != DLUMA_LIFECYCLE_RUNNING);
    return event_ok ? &g_dluma : 0;
}
''' + startup + r'''
int main(void) {
    paths_ok = 0; event_ok = 1;
    assert(!dluma_host_start());
    assert(g_dluma.started == 0 && g_dluma.lifecycle_state == DLUMA_LIFECYCLE_FINALIZED);
    assert(event_calls == 0);
    paths_ok = 1; event_ok = 0;
    assert(!dluma_host_start());
    assert(g_dluma.started == 0 && g_dluma.lifecycle_state == DLUMA_LIFECYCLE_FINALIZED);
    assert(event_calls == 1);
    event_ok = 1;
    assert(dluma_host_start());
    assert(g_dluma.started == 1 && g_dluma.lifecycle_state == DLUMA_LIFECYCLE_RUNNING);
    assert(g_dluma.stop_event != 0 && event_calls == 2);
    return 0;
}
'''
    test_source = tmp_path / "host_start_test.c"
    executable = tmp_path / "host_start_test.exe"
    test_source.write_text(harness, encoding="utf-8")
    batch = tmp_path / "compile.cmd"
    batch.write_text(
        '@echo off\n'
        f'call "{ROOT / "tools/setup_msvc.bat"}" || exit /b 1\n'
        f'cl.exe /nologo /TC /Od /Fe"{executable}" /Fo"{tmp_path / "host_start_test.obj"}" "{test_source}" || exit /b 1\n',
        encoding="utf-8",
    )
    subprocess.run(["cmd.exe", "/d", "/c", str(batch)], cwd=ROOT, check=True)
    subprocess.run([str(executable)], check=True)
