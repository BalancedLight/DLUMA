#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objidl.h>
#include "dlw_crash_dialog.h"
#include "dlw_crash_dialog_resource.h"

typedef struct CrashDialogState {
    const DlumaCrashDialog *content;
    HBITMAP artwork;
    BITMAP artwork_info;
    HFONT heading_font;
    HBRUSH background, panel;
    COLORREF background_color, panel_color, text_color, border_color;
    BOOL dark, contrast;
} CrashDialogState;

typedef struct CrashGdiStartup {
    UINT version;
    void *debug_callback;
    BOOL suppress_background_thread, suppress_external_codecs;
} CrashGdiStartup;

static BOOL crash_high_contrast(void)
{
    HIGHCONTRASTW settings = {0};
    settings.cbSize = sizeof(settings);
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(settings),
                                 &settings, 0) &&
           (settings.dwFlags & HCF_HIGHCONTRASTON) != 0;
}

static BOOL crash_system_dark(void)
{
    DWORD light = 1, size = sizeof(light);
    return RegGetValueW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &light, &size) ==
        ERROR_SUCCESS && light == 0;
}

/* Decode only the bounded, embedded artwork. No project file or codec
   plug-in is consulted in the process of reporting a crash. */
static HBITMAP crash_load_artwork(HINSTANCE instance, int id, COLORREF background)
{
    HRSRC resource = FindResourceW(instance, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
    HGLOBAL loaded;
    const BYTE *bytes;
    DWORD size;
    HMODULE gdiplus = NULL, shlwapi = NULL;
    ULONG_PTR token = 0;
    IStream *stream = NULL;
    void *image = NULL;
    HBITMAP result = NULL;
    UINT width = 0, height = 0;
    CrashGdiStartup input = {1, NULL, FALSE, TRUE};
    int (WINAPI *start)(ULONG_PTR *, const CrashGdiStartup *, void *);
    void (WINAPI *shutdown)(ULONG_PTR);
    int (WINAPI *load)(IStream *, void **);
    int (WINAPI *dispose)(void *);
    int (WINAPI *get_width)(void *, UINT *);
    int (WINAPI *get_height)(void *, UINT *);
    int (WINAPI *bitmap)(void *, HBITMAP *, DWORD);
    IStream *(WINAPI *make_stream)(const BYTE *, UINT);
    if (!resource) return NULL;
    size = SizeofResource(instance, resource);
    if (!size || size > 1024U * 1024U) return NULL;
    loaded = LoadResource(instance, resource);
    if (!loaded || !(bytes = (const BYTE *)LockResource(loaded))) return NULL;
    gdiplus = LoadLibraryExW(L"gdiplus.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    shlwapi = LoadLibraryExW(L"shlwapi.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!gdiplus || !shlwapi) goto done;
#define GET(module, symbol, name) \
    do { *(FARPROC *)&symbol = GetProcAddress(module, name); if (!(symbol)) goto done; } while (0)
    GET(gdiplus, start, "GdiplusStartup");
    GET(gdiplus, shutdown, "GdiplusShutdown");
    GET(gdiplus, load, "GdipLoadImageFromStream");
    GET(gdiplus, dispose, "GdipDisposeImage");
    GET(gdiplus, get_width, "GdipGetImageWidth");
    GET(gdiplus, get_height, "GdipGetImageHeight");
    GET(gdiplus, bitmap, "GdipCreateHBITMAPFromBitmap");
    GET(shlwapi, make_stream, "SHCreateMemStream");
#undef GET
    if (start(&token, &input, NULL) == 0) {
        stream = make_stream(bytes, size);
        if (stream && load(stream, &image) == 0 && image &&
            get_width(image, &width) == 0 && get_height(image, &height) == 0 &&
            width && width <= 2048 && height && height <= 1024) {
            DWORD argb = 0xff000000UL | ((DWORD)GetRValue(background) << 16) |
                         ((DWORD)GetGValue(background) << 8) | GetBValue(background);
            if (bitmap(image, &result, argb) != 0 && result) {
                DeleteObject(result);
                result = NULL;
            }
        }
        if (image) (void)dispose(image);
        if (stream) (void)stream->lpVtbl->Release(stream);
        shutdown(token);
    }
done:
    if (shlwapi) FreeLibrary(shlwapi);
    if (gdiplus) FreeLibrary(gdiplus);
    return result;
}

/* Only directories produced by the crash reporter are accepted. Never
   pass paths through a command interpreter or create a folder on crash. */
static BOOL crash_local_directory(const WCHAR *path)
{
    DWORD attributes;
    if (!path || !((path[0] >= L'A' && path[0] <= L'Z') ||
                   (path[0] >= L'a' && path[0] <= L'z')) ||
        path[1] != L':' || path[2] != L'\\') return FALSE;
    attributes = GetFileAttributesW(path);
    return attributes != INVALID_FILE_ATTRIBUTES &&
           (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

static BOOL crash_open_folder(HWND parent, const WCHAR *path)
{
    HMODULE shell;
    HINSTANCE result = NULL;
    HINSTANCE (WINAPI *execute)(HWND, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, INT);
    if (!crash_local_directory(path)) return FALSE;
    shell = LoadLibraryExW(L"shell32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!shell) return FALSE;
    *(FARPROC *)&execute = GetProcAddress(shell, "ShellExecuteW");
    if (execute) result = execute(parent, L"open", path, NULL, NULL, SW_SHOWNORMAL);
    FreeLibrary(shell);
    return (INT_PTR)result > 32;
}

static void crash_dark_caption(HWND window)
{
    HMODULE library = LoadLibraryExW(L"dwmapi.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    HRESULT (WINAPI *set_attribute)(HWND, DWORD, LPCVOID, DWORD);
    const BOOL dark = TRUE;
    if (!library) return;
    *(FARPROC *)&set_attribute = GetProcAddress(library, "DwmSetWindowAttribute");
    if (set_attribute) (void)set_attribute(window, 20, &dark, sizeof(dark));
    FreeLibrary(library);
}

static void crash_draw_artwork(const CrashDialogState *state, const DRAWITEMSTRUCT *item)
{
    RECT r = item->rcItem;
    int width, height;
    HDC source;
    HGDIOBJ old;
    FillRect(item->hDC, &r, state->background);
    if (!state->artwork || state->artwork_info.bmWidth <= 0 ||
        state->artwork_info.bmHeight <= 0) return;
    width = r.right - r.left;
    height = MulDiv(width, state->artwork_info.bmHeight, state->artwork_info.bmWidth);
    if (height > r.bottom - r.top) {
        height = r.bottom - r.top;
        width = MulDiv(height, state->artwork_info.bmWidth, state->artwork_info.bmHeight);
    }
    source = CreateCompatibleDC(item->hDC);
    if (!source) return;
    old = SelectObject(source, state->artwork);
    if (old && old != HGDI_ERROR) {
        const int mode = SetStretchBltMode(item->hDC, HALFTONE);
        POINT origin;
        BOOL origin_changed = SetBrushOrgEx(item->hDC, 0, 0, &origin);
        (void)StretchBlt(item->hDC, r.left + (r.right - r.left - width) / 2,
            r.top, width, height, source, 0, 0, state->artwork_info.bmWidth,
            state->artwork_info.bmHeight, SRCCOPY);
        if (origin_changed) (void)SetBrushOrgEx(item->hDC, origin.x, origin.y, NULL);
        if (mode) (void)SetStretchBltMode(item->hDC, mode);
        SelectObject(source, old);
    }
    DeleteDC(source);
}

static void crash_draw_button(const CrashDialogState *state, const DRAWITEMSTRUCT *item)
{
    RECT r = item->rcItem;
    WCHAR label[128];
    HBRUSH border;
    HGDIOBJ previous_font = NULL;
    HFONT font = (HFONT)SendMessageW(item->hwndItem, WM_GETFONT, 0, 0);
    COLORREF fill = state->panel_color, ink = state->text_color;
    if (state->contrast) {
        UINT flags = DFCS_BUTTONPUSH;
        if (item->itemState & ODS_DISABLED) flags |= DFCS_INACTIVE;
        if (item->itemState & ODS_SELECTED) flags |= DFCS_PUSHED;
        DrawFrameControl(item->hDC, &r, DFC_BUTTON, flags);
        ink = GetSysColor(item->itemState & ODS_DISABLED ? COLOR_GRAYTEXT : COLOR_BTNTEXT);
    } else {
        if (item->itemState & ODS_SELECTED) fill = state->border_color;
        if (item->itemState & ODS_DISABLED)
            ink = state->dark ? RGB(140, 144, 149) : RGB(103, 108, 117);
        SetBkColor(item->hDC, fill);
        ExtTextOutW(item->hDC, 0, 0, ETO_OPAQUE, &r, NULL, 0, NULL);
        border = CreateSolidBrush(state->border_color);
        if (border) { FrameRect(item->hDC, &r, border); DeleteObject(border); }
    }
    SetBkMode(item->hDC, TRANSPARENT);
    SetTextColor(item->hDC, ink);
    InflateRect(&r, -3, -2);
    if (font) previous_font = SelectObject(item->hDC, font);
    GetWindowTextW(item->hwndItem, label, ARRAYSIZE(label));
    DrawTextW(item->hDC, label, -1, &r,
        DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    if (previous_font && previous_font != HGDI_ERROR) SelectObject(item->hDC, previous_font);
    if ((item->itemState & (ODS_FOCUS | ODS_NOFOCUSRECT)) == ODS_FOCUS)
        DrawFocusRect(item->hDC, &r);
}

static void crash_fit_work_area(HWND dialog)
{
    RECT window, child;
    MONITORINFO screen = {0};
    int cut, x, y, width, height;
    const int buttons[] = {IDC_DLUMA_CRASH_LOG, IDC_DLUMA_CRASH_DUMP, IDOK};
    UINT i;
    HWND report = GetDlgItem(dialog, IDC_DLUMA_CRASH_REPORT);
    screen.cbSize = sizeof(screen);
    if (!GetWindowRect(dialog, &window) ||
        !GetMonitorInfoW(MonitorFromWindow(dialog, MONITOR_DEFAULTTONEAREST), &screen) ||
        !GetWindowRect(report, &child)) return;
    width = window.right - window.left;
    height = window.bottom - window.top;
    cut = height - (screen.rcWork.bottom - screen.rcWork.top - 16);
    if (cut <= 0 || child.bottom - child.top - cut < 72) return;
    MapWindowPoints(NULL, dialog, (POINT *)&child, 2);
    SetWindowPos(report, NULL, 0, 0, child.right - child.left,
                 child.bottom - child.top - cut, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    for (i = 0; i < ARRAYSIZE(buttons); ++i) {
        HWND button = GetDlgItem(dialog, buttons[i]);
        if (!GetWindowRect(button, &child)) continue;
        MapWindowPoints(NULL, dialog, (POINT *)&child, 2);
        SetWindowPos(button, NULL, child.left, child.top - cut, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    height -= cut;
    x = screen.rcWork.left + (screen.rcWork.right - screen.rcWork.left - width) / 2;
    y = screen.rcWork.top + (screen.rcWork.bottom - screen.rcWork.top - height) / 2;
    SetWindowPos(dialog, NULL, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
}

static INT_PTR CALLBACK crash_dialog_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    CrashDialogState *state = (CrashDialogState *)GetWindowLongPtrW(window, DWLP_USER);
    if (message == WM_INITDIALOG) {
        LOGFONTW font = {0};
        HFONT base;
        HWND heading = GetDlgItem(window, IDC_DLUMA_CRASH_HEADING);
        HWND report = GetDlgItem(window, IDC_DLUMA_CRASH_REPORT);
        state = (CrashDialogState *)lparam;
        SetWindowLongPtrW(window, DWLP_USER, (LONG_PTR)state);
        SetWindowTextW(window, state->content->title);
        SetWindowTextW(heading, state->content->heading);
        SetWindowTextW(report, state->content->report);
        SendMessageW(report, EM_SETSEL, 0, 0);
        SetDlgItemTextW(window, IDC_DLUMA_CRASH_LOG, state->content->log_label);
        SetDlgItemTextW(window, IDC_DLUMA_CRASH_DUMP, state->content->dump_label);
        EnableWindow(GetDlgItem(window, IDC_DLUMA_CRASH_LOG),
                     crash_local_directory(state->content->log_dir));
        EnableWindow(GetDlgItem(window, IDC_DLUMA_CRASH_DUMP),
                     crash_local_directory(state->content->dump_dir));
        base = (HFONT)SendMessageW(heading, WM_GETFONT, 0, 0);
        if (base && GetObjectW(base, sizeof(font), &font)) {
            font.lfHeight = MulDiv(font.lfHeight, 5, 3);
            font.lfWeight = FW_SEMIBOLD;
            state->heading_font = CreateFontIndirectW(&font);
            if (state->heading_font)
                SendMessageW(heading, WM_SETFONT, (WPARAM)state->heading_font, FALSE);
        }
        crash_fit_work_area(window);
        if (state->dark) crash_dark_caption(window);
        SetFocus(GetDlgItem(window, IDOK));
        return FALSE;
    }
    if (!state) return FALSE;
    switch (message) {
    case WM_CTLCOLORDLG:
        return (INT_PTR)state->background;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wparam;
        BOOL report = GetDlgCtrlID((HWND)lparam) == IDC_DLUMA_CRASH_REPORT;
        SetTextColor(dc, state->text_color);
        SetBkColor(dc, report ? state->panel_color : state->background_color);
        return (INT_PTR)(report ? state->panel : state->background);
    }
    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT *item = (const DRAWITEMSTRUCT *)lparam;
        if (item->CtlID == IDC_DLUMA_CRASH_HEADER) {
            crash_draw_artwork(state, item);
            return TRUE;
        }
        if (item->CtlID == IDC_DLUMA_CRASH_LOG || item->CtlID == IDC_DLUMA_CRASH_DUMP) {
            crash_draw_button(state, item);
            return TRUE;
        }
        break;
    }
    case WM_COMMAND:
        if (HIWORD(wparam) == BN_CLICKED) {
            switch (LOWORD(wparam)) {
            case IDOK:
            case IDCANCEL:
                EndDialog(window, IDOK);
                return TRUE;
            case IDC_DLUMA_CRASH_LOG:
            case IDC_DLUMA_CRASH_DUMP: {
                const WCHAR *path = LOWORD(wparam) == IDC_DLUMA_CRASH_LOG ?
                    state->content->log_dir : state->content->dump_dir;
                if (!crash_open_folder(window, path)) MessageBeep(MB_ICONWARNING);
                return TRUE;
            }
            }
        }
        break;
    case WM_CLOSE:
        EndDialog(window, IDOK);
        return TRUE;
    }
    return FALSE;
}

static void crash_set_palette(CrashDialogState *state)
{
    state->background_color = state->contrast ? GetSysColor(COLOR_WINDOW) :
        state->dark ? RGB(0, 0, 0) : RGB(255, 255, 255);
    state->panel_color = state->contrast ? GetSysColor(COLOR_WINDOW) :
        state->dark ? RGB(27, 29, 32) : RGB(246, 247, 248);
    state->text_color = state->contrast ? GetSysColor(COLOR_WINDOWTEXT) :
        state->dark ? RGB(241, 242, 244) : RGB(35, 38, 41);
    state->border_color = state->dark ? RGB(65, 70, 76) : RGB(182, 187, 192);
}

int dluma_crash_dialog_show(void *module, const DlumaCrashDialog *content)
{
    CrashDialogState state = {0};
    INT_PTR result = -1;
    if (!module || !content) return FALSE;
    state.content = content;
    state.contrast = crash_high_contrast();
    state.dark = !state.contrast && crash_system_dark();
    crash_set_palette(&state);
    state.background = CreateSolidBrush(state.background_color);
    state.panel = CreateSolidBrush(state.panel_color);
    if (!state.background || !state.panel) goto done;
    if (!state.contrast) {
        state.artwork = crash_load_artwork(module, state.dark ? IDR_DLUMA_CRASH_DARK :
                                           IDR_DLUMA_CRASH_LIGHT, state.background_color);
        if (state.artwork)
            GetObjectW(state.artwork, sizeof(state.artwork_info), &state.artwork_info);
    }
    result = DialogBoxParamW(module, MAKEINTRESOURCEW(IDD_DLUMA_CRASH), NULL,
                             crash_dialog_proc, (LPARAM)&state);
done:
    if (state.heading_font) DeleteObject(state.heading_font);
    if (state.artwork) DeleteObject(state.artwork);
    if (state.panel) DeleteObject(state.panel);
    if (state.background) DeleteObject(state.background);
    return result == IDOK;
}
