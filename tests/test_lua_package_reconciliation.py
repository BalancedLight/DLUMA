from pathlib import Path
import subprocess


def test_reconciliation_replaces_changed_package_with_identical_entry(tmp_path):
    root = Path(__file__).resolve().parents[1]
    source = (root / 'src/dlw_lua_runtime.c').read_text()
    start = source.index('static int dluma_lua_runtime_metadata_matches(')
    end = source.index('static void dluma_lua_runtime_reconcile_globals', start)
    test = '''
#include <assert.h>
#include <string.h>
#include <wchar.h>
#define dluma_stricmp _stricmp
#define dluma_wstricmp _wcsicmp
typedef struct {
    unsigned scope, fingerprint;
    const char *id, *content_sha256, *manifest_sha256, *lock_sha256;
    const wchar_t *file_path;
} DlumaLuaMetadata;
typedef struct { unsigned occupied; DlumaLuaMetadata metadata; } DlumaLuaRuntimeSlot;
''' + source[start:end] + '''
int main(void) {
    DlumaLuaMetadata next = {2, 17, "example.project", "entry", "manifest", "lock", L"project/main.lua"};
    DlumaLuaRuntimeSlot active = {1, next};
    assert(dluma_lua_runtime_metadata_matches(&active, &next));
    next.lock_sha256 = "different-dependency";
    if (dluma_lua_runtime_metadata_matches(&active, &next)) return 2;
    next.lock_sha256 = "LOCK";
    assert(dluma_lua_runtime_metadata_matches(&active, &next));
    next.manifest_sha256 = "different-manifest";
    assert(!dluma_lua_runtime_metadata_matches(&active, &next));
    return 0;
}
'''
    (tmp_path / 'reconcile.c').write_text(test)
    batch = tmp_path / 'run.cmd'
    batch.write_text('@echo off\n' + f'call "{root / "tools/setup_msvc.bat"}" || exit /b 1\n'
                     + 'cl /nologo /W4 /WX reconcile.c || exit /b 1\nreconcile.exe\nexit /b %errorlevel%\n')
    result = subprocess.run(['cmd.exe', '/d', '/c', str(batch)], cwd=tmp_path,
                            capture_output=True, text=True, timeout=60)
    assert result.returncode == 0, result.stdout + result.stderr
