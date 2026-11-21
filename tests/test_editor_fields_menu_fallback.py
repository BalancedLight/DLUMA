"""Check the native fallback for the verified Fields popup."""
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def test_fields_popup_preserves_native_items_and_other_menus_are_themed(tmp_path):
    source = (ROOT / 'src/dlw_editor_theme_controls.c').read_text(encoding='utf-8')
    item = source[source.index('typedef struct ThemeMenuItem {'):source.index('static COLORREF color(', source.index('typedef struct ThemeMenuItem {'))]
    functions = source[source.index('static void menu_release('):source.index('static int menu_measure(')]
    harness = r'''
#include <windows.h>
#include <assert.h>
#include <stdio.h>
static int test_id=1077, is_property=1;
static int test_control_id(HWND owner) { (void)owner; return test_id; }
#define GetDlgCtrlID test_control_id
static int dluma_editor_theme_properties_is_list(HWND owner) { (void)owner; return is_property; }
''' + item + functions + r'''
static MENUITEMINFOW info(HMENU menu, unsigned pos) {
    MENUITEMINFOW x; ZeroMemory(&x,sizeof(x)); x.cbSize=sizeof(x);
    x.fMask=MIIM_FTYPE|MIIM_STATE|MIIM_DATA; assert(GetMenuItemInfoW(menu,pos,TRUE,&x)); return x;
}
int main(void) {
    HWND owner=(HWND)(ULONG_PTR)1; HMENU menu=CreatePopupMenu(); MENUITEMINFOW x;
    assert(menu); assert(AppendMenuW(menu,MF_STRING|MF_CHECKED,1,L"Checked"));
    assert(AppendMenuW(menu,MF_SEPARATOR,0,NULL));
    assert(AppendMenuW(menu,MF_OWNERDRAW,2,(LPCWSTR)(ULONG_PTR)0x1234));
    menu_prepare(owner,menu,0);
    x=info(menu,0); assert(!(x.fType&MFT_OWNERDRAW) && (x.fState&MFS_CHECKED));
    x=info(menu,1); assert(x.fType&MFT_SEPARATOR);
    x=info(menu,2); assert((x.fType&MFT_OWNERDRAW) && x.dwItemData==0x1234);
    assert(!menu_items);
    is_property=0; menu_prepare(owner,menu,0);
    x=info(menu,0); assert((x.fType&MFT_OWNERDRAW) && (x.fState&MFS_CHECKED));
    x=info(menu,1); assert(x.fType&MFT_SEPARATOR);
    x=info(menu,2); assert((x.fType&MFT_OWNERDRAW) && x.dwItemData==0x1234);
    assert(menu_items); menu_release(owner,menu);
    x=info(menu,0); assert(!(x.fType&MFT_OWNERDRAW) && (x.fState&MFS_CHECKED));
    test_id=1303; is_property=1; menu_prepare(owner,menu,0);
    x=info(menu,0); assert(x.fType&MFT_OWNERDRAW); menu_release(owner,menu);
    DestroyMenu(menu); puts("PASS native Fields menu fallback"); return 0;
}
'''
    test_source = tmp_path / 'fields_menu_test.c'
    executable = tmp_path / 'fields_menu_test.exe'
    obj = tmp_path / 'fields_menu_test.obj'
    command = tmp_path / 'compile.cmd'
    test_source.write_text(harness, encoding='utf-8')
    command.write_text(
        '@echo off\ncall tools\\setup_msvc.bat\nif errorlevel 1 exit /b 1\n'
        f'cl.exe /nologo /TC /MT /W4 /WX /Fo"{obj}" /Fe"{executable}" "{test_source}" /link user32.lib\n'
        'exit /b %errorlevel%\n', encoding='utf-8')
    built = subprocess.run(['cmd.exe', '/d', '/c', str(command)], cwd=ROOT,
                           capture_output=True, text=True, timeout=90)
    assert built.returncode == 0, built.stdout + built.stderr
    run = subprocess.run([str(executable)], capture_output=True, text=True, timeout=10)
    assert run.returncode == 0, run.stdout + run.stderr
    assert 'PASS native Fields menu fallback' in run.stdout

