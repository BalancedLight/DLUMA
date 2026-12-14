#include <stdio.h>
#include <wchar.h>
#include "../src/dlw_crash_dialog.c"

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "crash dialog check failed at line %d\n", __LINE__); return 1; \
} } while (0)

int main(void)
{
    HINSTANCE module = GetModuleHandleW(NULL);
    CrashDialogState state = {0};
    DlumaCrashDialog report = {
        L"Crash test blurb", L"Editor closed", L"Exception: 0xC0000005\r\n"
        L"Fault module: gamedll_x64_rwdi.dll\r\nLog: C:\\fake\\crash.log",
        L"Open Log Folder", L"Open Dump Folder", NULL, L"."
    };
    WCHAR temp[MAX_PATH], text[256];
    HWND dialog, view;
    BITMAP info;
    HBITMAP dark, light;
    CHECK(module);
    crash_set_palette(&state);
    CHECK(state.background_color == RGB(255, 255, 255));
    CHECK(state.panel_color != state.background_color);
    state.dark = TRUE;
    crash_set_palette(&state);
    CHECK(state.background_color == RGB(0, 0, 0));
    CHECK(state.panel_color != state.background_color);
    state.dark = FALSE;
    crash_set_palette(&state);
    CHECK(FindResourceW(module, MAKEINTRESOURCEW(IDD_DLUMA_CRASH), MAKEINTRESOURCEW(5)));
    light = crash_load_artwork(module, IDR_DLUMA_CRASH_LIGHT, RGB(255, 255, 255));
    dark = crash_load_artwork(module, IDR_DLUMA_CRASH_DARK, RGB(0, 0, 0));
    CHECK(light && dark);
    CHECK(GetObjectW(light, sizeof(info), &info) && info.bmWidth == 1193 && info.bmHeight == 275);
    CHECK(GetObjectW(dark, sizeof(info), &info) && info.bmWidth == 1193 && info.bmHeight == 275);
    CHECK(!crash_load_artwork(module, IDR_DLUMA_CRASH_DARK + 1, RGB(0, 0, 0)));
    CHECK(GetTempPathW(ARRAYSIZE(temp), temp) < ARRAYSIZE(temp));
    CHECK(crash_local_directory(temp));
    CHECK(!crash_local_directory(L"."));
    CHECK(!crash_local_directory(L"X"));
    CHECK(!crash_local_directory(L"\\\\invalid\\folder"));
    CHECK(!crash_open_folder(NULL, L"relative.txt"));
    report.log_dir = temp;
    state.content = &report;
    dialog = CreateDialogParamW(module, MAKEINTRESOURCEW(IDD_DLUMA_CRASH), NULL,
                               crash_dialog_proc, (LPARAM)&state);
    CHECK(dialog && !IsWindowVisible(dialog));
    CHECK(GetWindowTextW(dialog, text, ARRAYSIZE(text)) && !wcscmp(text, report.title));
    CHECK(IsWindowEnabled(GetDlgItem(dialog, IDC_DLUMA_CRASH_LOG)));
    CHECK(!IsWindowEnabled(GetDlgItem(dialog, IDC_DLUMA_CRASH_DUMP)));
    view = GetDlgItem(dialog, IDC_DLUMA_CRASH_REPORT);
    CHECK((GetWindowLongPtrW(view, GWL_STYLE) & ES_READONLY) != 0);
    CHECK(GetWindowTextW(view, text, ARRAYSIZE(text)) && !wcscmp(text, report.report));
    CHECK(DestroyWindow(dialog));
    if (state.heading_font) DeleteObject(state.heading_font);
    DeleteObject(light);
    DeleteObject(dark);
    puts("crash dialog hidden-window harness passed");
    return 0;
}
