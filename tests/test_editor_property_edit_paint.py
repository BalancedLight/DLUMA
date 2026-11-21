"""Verify scoped property-edit paint forwarding and theme colors."""
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def test_property_edit_paint_forwards_and_respects_theme(tmp_path):
    source = (ROOT / "src/dlw_editor_theme_properties.c").read_text(encoding="utf-8")
    role = source[source.index("static COLORREF role("):source.index("static int properties_dc_translation(")]
    callbacks = source[source.index("static COLORREF property_edit_color("):source.index("static int properties_exchange(")]
    harness = r"""

#include <windows.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "core/dlw_editor_theme_core.h"
enum { DLUMA_EDITOR_THEME_ROLE_SURFACE=2, DLUMA_EDITOR_THEME_ROLE_DISABLED_TEXT=7 };
#define EDIT_FILL_CALL 0x513B4AU
#define EDIT_TEXT_CALL 0x513B7AU
static volatile LONG properties_stopping,properties_callbacks;
static BYTE *editor_base=(BYTE *)(uintptr_t)0x10000000;
static void *caller;
#define _ReturnAddress() caller
static DlumaEditorThemeResolved current;
static int available=1, fill_count=0, text_count=0;
static COLORREF actual;
static void *actual_dc;
static const RECT *actual_rect;
static int dluma_editor_theme_copy_snapshot(DlumaEditorThemeResolved *out)
{ if (!available) return 0; *out=current; return 1; }
static void __fastcall fill_native(void *dc,const RECT *rect,COLORREF color)
{ ++fill_count; actual=color; actual_dc=dc; actual_rect=rect; }
static COLORREF __fastcall text_native(void *dc,COLORREF color)
{ ++text_count; actual=color; actual_dc=dc; return 0x00123456; }
static void (__fastcall *original_edit_fill)(void *,const RECT *,COLORREF)=fill_native;
static COLORREF (__fastcall *original_edit_text)(void *,COLORREF)=text_native;
""" + role + callbacks + r"""
int main(void)
{
    void *dc=(void *)(uintptr_t)42;
    RECT rect={1,2,30,40};
    COLORREF white=RGB(255,255,255), gray=RGB(128,128,128);
    current.size=sizeof(current); current.version=1; current.generation=1;
    current.kind=DLUMA_EDITOR_THEME_KIND_DARK;
    current.argb[DLUMA_EDITOR_THEME_ROLE_SURFACE]=0xff1a2b3c;
    current.argb[DLUMA_EDITOR_THEME_ROLE_DISABLED_TEXT]=0xffa5b6c7;
    caller=editor_base+EDIT_FILL_CALL+6U; property_edit_fill(dc,&rect,white);
    assert(fill_count==1 && actual==RGB(0x1a,0x2b,0x3c) && actual_dc==dc && actual_rect==&rect && !properties_callbacks);
    caller=editor_base+EDIT_TEXT_CALL+6U;
    assert(property_edit_text(dc,gray)==0x00123456 && text_count==1 && actual==RGB(0xa5,0xb6,0xc7) && !properties_callbacks);
    caller=editor_base+EDIT_FILL_CALL+7U; property_edit_fill(dc,&rect,white);
    assert(fill_count==2 && actual==white);
    caller=editor_base+EDIT_TEXT_CALL+6U; assert(property_edit_text(dc,RGB(0,0,0))==0x00123456 && actual==RGB(0,0,0));
    current.kind=DLUMA_EDITOR_THEME_KIND_HIGH_CONTRAST; property_edit_text(dc,gray); assert(actual==gray);
    caller=editor_base+EDIT_FILL_CALL+6U;property_edit_fill(dc,&rect,white);assert(actual==white);
    current.kind=DLUMA_EDITOR_THEME_KIND_LIGHT;current.argb[DLUMA_EDITOR_THEME_ROLE_SURFACE]=0xffeeeeee;
    property_edit_fill(dc,&rect,white);assert(actual==RGB(0xee,0xee,0xee));
    available=0;property_edit_fill(dc,&rect,white);assert(actual==white);
    available=1;properties_stopping=1;caller=editor_base+EDIT_TEXT_CALL+6U;property_edit_text(dc,gray);assert(actual==gray);
    assert(!properties_callbacks);
    puts("PASS property edit forwarding and colors");return 0;
}
"""
    test_source = tmp_path / "property_edit_test.c"
    executable = tmp_path / "property_edit_test.exe"
    obj = tmp_path / "property_edit_test.obj"
    command = tmp_path / "compile.cmd"
    test_source.write_text(harness, encoding="utf-8")
    command.write_text(
        '@echo off\ncall tools\\setup_msvc.bat\nif errorlevel 1 exit /b 1\n'
        f'cl.exe /nologo /TC /MT /W4 /WX /I"{ROOT / "src"}" '
        f'/Fo"{obj}" /Fe"{executable}" "{test_source}"\n'
        'exit /b %errorlevel%\n',
        encoding="utf-8",
    )
    built = subprocess.run(["cmd.exe", "/d", "/c", str(command)], cwd=ROOT,
                           capture_output=True, text=True, timeout=90)
    assert built.returncode == 0, built.stdout + built.stderr
    run = subprocess.run([str(executable)], capture_output=True, text=True, timeout=10)
    assert run.returncode == 0, run.stdout + run.stderr
    assert "PASS property edit forwarding and colors" in run.stdout
