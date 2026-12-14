"""Exercise the exact-identity respawn exporter memory correction and ownership."""
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def test_respawn_export_field_guard_and_restore(tmp_path):
    source = ROOT / 'src/dlw_editor_respawn_export.c'
    harness = tmp_path / 'respawn.c'
    executable = tmp_path / 'respawn.exe'
    obj = tmp_path / 'respawn.obj'
    script = tmp_path / 'compile.cmd'
    harness.write_text(r'''
#include <windows.h>
#include <stdint.h>
#include <assert.h>
#include <string.h>
static unsigned char test_expected_call[]={0x48,0x8d,0x15,0x1b,0x0a,0x40,0x01};
static unsigned char *call_bytes;
static char *test_field;
static int admitted=1;
#include "dlw_editor_theme_profile.h"
void *dluma_editor_theme_profile_address(unsigned int profile,uintptr_t rva,size_t bytes) {
    (void)profile;(void)bytes;if(!admitted)return 0;
    if(rva==0x12EBBEU)return call_bytes;
    if(rva==0x152F5E0U)return test_field;
    return 0;
}
void dluma_log_line(const char *level,const char *message) { (void)level;(void)message; }
#include "''' + source.as_posix() + r'''"
int main(void) {
    call_bytes=(unsigned char*)VirtualAlloc(0,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    test_field=(char*)VirtualAlloc(0,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(call_bytes && test_field); memcpy(call_bytes,test_expected_call,sizeof(test_expected_call));
    memcpy(test_field,"m_RespawnFlag",sizeof("m_RespawnFlag"));
    admitted=0;assert(!dluma_editor_respawn_export_start());assert(!strcmp(test_field,"m_RespawnFlag"));
    admitted=1;call_bytes[0]=0;assert(!dluma_editor_respawn_export_start());
    call_bytes[0]=test_expected_call[0];test_field[10]='X';assert(!dluma_editor_respawn_export_start());
    test_field[10]='l';assert(dluma_editor_respawn_export_start());assert(!strcmp(test_field,"m_Respawn"));
    dluma_editor_respawn_export_stop();assert(!strcmp(test_field,"m_RespawnFlag"));
    assert(dluma_editor_respawn_export_start());test_field[9]='Z';
    dluma_editor_respawn_export_stop();assert(test_field[9]=='Z'); /* Never overwrite another owner. */
    return 0;
}
''')
    script.write_text('@echo off\ncall tools\\setup_msvc.bat || exit /b 1\n'
        f'cl /nologo /TC /W4 /WX /I"{ROOT / "src"}" /Fo"{obj}" /Fe"{executable}" "{harness}" || exit /b 1\n'
        f'"{executable}"\nexit /b %errorlevel%\n')
    result = subprocess.run(['cmd.exe','/d','/c',str(script)],cwd=ROOT,capture_output=True,text=True,timeout=90)
    assert result.returncode == 0, result.stdout + result.stderr
