#define COBJMACROS
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objidl.h>
#include <stddef.h>
#include <stdint.h>
#include "dlw_player_splash_art.h"

#define SPLASH_MAX_BYTES (16U * 1024U * 1024U)
#define SPLASH_MAX_EDGE 2048U
#define SPLASH_PATH_CAPACITY 32768U
#define SPLASH_PARGB 0x000E200BU
#define SPLASH_NOMINAL_WIDTH 1200
#define SPLASH_WORK_MARGIN 12
/* Alpha-zero pixels are hit-tested by USER32. Do not add WS_EX_TRANSPARENT. */
#define SPLASH_POPUP_EX_STYLE (WS_EX_LAYERED | WS_EX_APPWINDOW | WS_EX_TOPMOST)
#define SPLASH_POPUP_SHOW_FLAGS (SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW)

typedef int SplashGpStatus;
typedef struct SplashGpInput {
    UINT version;
    void *debug_callback;
    BOOL suppress_background_thread, suppress_external_codecs;
} SplashGpInput;

typedef struct SplashGpData {
    UINT width, height;
    INT stride, format;
    void *scan;
    UINT_PTR reserved;
} SplashGpData;
typedef struct SplashGpRect { INT x, y, width, height; } SplashGpRect;

typedef struct SplashGpApi {
    HMODULE module;
    SplashGpStatus (WINAPI *start)(ULONG_PTR *, const SplashGpInput *, void *);
    void (WINAPI *stop)(ULONG_PTR);
    SplashGpStatus (WINAPI *load)(IStream *, void **);
    SplashGpStatus (WINAPI *dispose)(void *);
    SplashGpStatus (WINAPI *width)(void *, UINT *);
    SplashGpStatus (WINAPI *height)(void *, UINT *);
    SplashGpStatus (WINAPI *lock)(void *, const SplashGpRect *, UINT, INT, SplashGpData *);
    SplashGpStatus (WINAPI *unlock)(void *, SplashGpData *);
} SplashGpApi;

typedef struct SplashCanvas {
    HDC output_dc, mask_dc;
    HBITMAP output_dib, mask_dib;
    HGDIOBJ old_output, old_mask, old_font;
    BYTE *base, *pixels, *mask;
    UINT width, height, mask_height, status_dpi;
    TEXTMETRICW status_metrics;
    POINT origin;
} SplashCanvas;

typedef struct SplashOverlay {
    SplashCanvas canvas;
    HWND popup;
    POINT grab;
    int yielded, dismissed;
} SplashOverlay;

/* No GDI handles cross the thread boundary. Only the UI thread owns the
   canvas, window class and HWND. Status updates collapse into the latest text. */
typedef struct SplashSession {
    volatile LONG refs, shown;
    HANDLE stop, ready, update;
    HMODULE module;
    HWND stock;
    DWORD stock_thread;
    RECT work;
    UINT dpi;
    int dialog;
    char status[256];
#ifdef DLUMA_PLAYER_SPLASH_OFFSCREEN_TEST
    HWND test_popup;
#endif
} SplashSession;

static SRWLOCK art_lock = SRWLOCK_INIT;
static SplashSession *art;
static const WCHAR art_class[] = L"DLUMA.Player.LayeredSplash.1";
static const WCHAR art_property[] = L"DLUMA.Player.LayeredSplash.Stock.1";

static int art_directory_is_regular(const WCHAR *path)
{
    HANDLE h = CreateFileW(path, FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
        OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS,
        NULL);
    BY_HANDLE_FILE_INFORMATION info;
    int valid;
    if (h == INVALID_HANDLE_VALUE) return 0;
    valid = GetFileInformationByHandle(h, &info) &&
        (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
        !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT);
    CloseHandle(h);
    return valid;
}

static HANDLE art_open_file(void)
{
    HMODULE self;
    WCHAR path[SPLASH_PATH_CAPACITY];
    DWORD length;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            (LPCWSTR)(const void *)&art_open_file, &self))
        return INVALID_HANDLE_VALUE;
    length = GetModuleFileNameW(self, path, SPLASH_PATH_CAPACITY);
    if (!length || length >= SPLASH_PATH_CAPACITY - 40U)
        return INVALID_HANDLE_VALUE;
    while (length && path[length - 1U] != L'\\' && path[length - 1U] != L'/')
        --length;
    if (!length) return INVALID_HANDLE_VALUE;
    path[length] = L'\0';
    lstrcatW(path, L"dluma_runtime");
    if (!art_directory_is_regular(path)) return INVALID_HANDLE_VALUE;
    lstrcatW(path, L"\\player");
    if (!art_directory_is_regular(path)) return INVALID_HANDLE_VALUE;
    lstrcatW(path, L"\\startup.png");
    return CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                       FILE_FLAG_OPEN_REPARSE_POINT, NULL);
}

static DWORD art_be32(const unsigned char *bytes)
{
    return ((DWORD)bytes[0] << 24) | ((DWORD)bytes[1] << 16) |
        ((DWORD)bytes[2] << 8) | (DWORD)bytes[3];
}

static int art_png_size(const unsigned char *data, DWORD size, UINT *w, UINT *h)
{
    static const unsigned char signature[8] =
        {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
    UINT index;
    if (size < 33U) return 0;
    for (index = 0; index < sizeof(signature); ++index)
        if (data[index] != signature[index]) return 0;
    if (art_be32(data + 8) != 13U || art_be32(data + 12) != 0x49484452UL)
        return 0;
    *w = art_be32(data + 16);
    *h = art_be32(data + 20);
    return *w && *h && *w <= SPLASH_MAX_EDGE && *h <= SPLASH_MAX_EDGE;
}

static int art_gp_open(SplashGpApi *api)
{
    api->module = LoadLibraryExW(L"gdiplus.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!api->module) return 0;
#define LOAD(field, name) do { \
    *(FARPROC *)&api->field = GetProcAddress(api->module, name); \
    if (!api->field) return 0; \
} while (0)
    LOAD(start, "GdiplusStartup");
    LOAD(stop, "GdiplusShutdown");
    LOAD(load, "GdipLoadImageFromStream");
    LOAD(dispose, "GdipDisposeImage");
    LOAD(width, "GdipGetImageWidth");
    LOAD(height, "GdipGetImageHeight");
    LOAD(lock, "GdipBitmapLockBits");
    LOAD(unlock, "GdipBitmapUnlockBits");
#undef LOAD
    return 1;
}

static BYTE *art_decode(UINT *width, UINT *height)
{
    typedef HRESULT (WINAPI *CreateStreamFn)(HGLOBAL, BOOL, IStream **);
    HANDLE file = art_open_file();
    BY_HANDLE_FILE_INFORMATION info;
    HMODULE ole = NULL;
    HGLOBAL block = NULL;
    IStream *stream = NULL;
    CreateStreamFn create_stream;
    ULONG_PTR token = 0;
    void *image = NULL;
    BYTE *result = NULL;
    unsigned char *data;
    UINT declared_width, declared_height, y;
    DWORD got;
    SplashGpApi gp = {0};
    SplashGpRect rect;
    SplashGpData pixels = {0};
    const SplashGpInput input = {1, NULL, FALSE, TRUE};

    if (file == INVALID_HANDLE_VALUE) return NULL;
    if (!GetFileInformationByHandle(file, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) ||
        info.nFileSizeHigh || info.nFileSizeLow < 33U ||
        info.nFileSizeLow > SPLASH_MAX_BYTES)
        goto cleanup;
    block = GlobalAlloc(GMEM_MOVEABLE, info.nFileSizeLow);
    if (!block) goto cleanup;
    data = (unsigned char *)GlobalLock(block);
    if (!data) goto cleanup;
    if (!ReadFile(file, data, info.nFileSizeLow, &got, NULL) ||
        got != info.nFileSizeLow ||
        !art_png_size(data, got, &declared_width, &declared_height)) {
        (void)GlobalUnlock(block);
        goto cleanup;
    }
    (void)GlobalUnlock(block);
    ole = LoadLibraryExW(L"ole32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!ole || !art_gp_open(&gp)) goto cleanup;
    *(FARPROC *)&create_stream = GetProcAddress(ole, "CreateStreamOnHGlobal");
    if (!create_stream || FAILED(create_stream(block, TRUE, &stream))) goto cleanup;
    block = NULL;
    if (gp.start(&token, &input, NULL) ||
        gp.load(stream, &image) || !image ||
        gp.width(image, width) || gp.height(image, height) ||
        *width != declared_width || *height != declared_height)
        goto cleanup;
    rect.x = rect.y = 0;
    rect.width = (INT)*width;
    rect.height = (INT)*height;
    if (gp.lock(image, &rect, 1U, SPLASH_PARGB, &pixels)) goto cleanup;
    if (pixels.scan && pixels.width == *width && pixels.height == *height &&
        (uint64_t)(pixels.stride < 0 ? -(int64_t)pixels.stride : pixels.stride) >=
            (uint64_t)*width * 4U) {
        result = (BYTE *)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)*width * *height * 4U);
        if (result) {
            for (y = 0; y < *height; ++y)
                CopyMemory(result + (SIZE_T)y * *width * 4U,
                           (const BYTE *)pixels.scan + (ptrdiff_t)y * pixels.stride,
                           (SIZE_T)*width * 4U);
        }
    }
    if (gp.unlock(image, &pixels) && result) {
        HeapFree(GetProcessHeap(), 0, result);
        result = NULL;
    }
cleanup:
    if (image) (void)gp.dispose(image);
    if (token) gp.stop(token);
    if (stream) (void)IStream_Release(stream);
    if (block) GlobalFree(block);
    if (gp.module) FreeLibrary(gp.module);
    if (ole) FreeLibrary(ole);
    CloseHandle(file);
    return result;
}

/* Like the Editor splash, use a top-down 32-bit DIB and per-pixel PARGB. */
static HBITMAP art_make_dib(UINT width, UINT height, BYTE **bits)
{
    BITMAPINFO info;
    ZeroMemory(&info, sizeof(info));
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = (LONG)width;
    info.bmiHeader.biHeight = -(LONG)height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    return CreateDIBSection(NULL, &info, DIB_RGB_COLORS, (void **)bits, NULL, 0);
}

static int art_fit(const RECT *work, UINT source_width, UINT source_height, RECT *out)
{
    LONG work_w = work->right - work->left, work_h = work->bottom - work->top;
    int cap_w, cap_h, width, height;
    if (work_w < 48 || work_h < 48 || work_w > 32767 || work_h > 32767 ||
        !source_width || !source_height)
        return 0;
    cap_w = (int)work_w - SPLASH_WORK_MARGIN * 2;
    cap_h = (int)work_h - SPLASH_WORK_MARGIN * 2;
    /* The supplied 1200x736 artwork is the full-size target, not the stock control. */
    width = SPLASH_NOMINAL_WIDTH;
    height = MulDiv(width, (int)source_height, (int)source_width);
    if (height > (int)SPLASH_MAX_EDGE) {
        height = (int)SPLASH_MAX_EDGE;
        width = MulDiv(height, (int)source_width, (int)source_height);
    }
    if (width > cap_w) {
        height = MulDiv(height, cap_w, width);
        width = cap_w;
    }
    if (height > cap_h) {
        width = MulDiv(width, cap_h, height);
        height = cap_h;
    }
    if (width <= 0 || height <= 0) return 0;
    out->left = work->left + (work_w - width) / 2;
    out->top = work->top + (work_h - height) / 2;
    out->right = out->left + width;
    out->bottom = out->top + height;
    return 1;
}

static void art_scale(const BYTE *input, UINT sw, UINT sh, SplashCanvas *c)
{
    UINT x, y, channel;
    UINT x_sample[SPLASH_NOMINAL_WIDTH];
    if (sw == c->width && sh == c->height) {
        CopyMemory(c->base, input, (SIZE_T)sw * sh * 4U);
        return;
    }
    for (x = 0; x < c->width; ++x)
        x_sample[x] = c->width > 1U ? x * (sw - 1U) * 256U / (c->width - 1U) : 0U;
    for (y = 0; y < c->height; ++y) {
        UINT sy = c->height > 1U ? y * (sh - 1U) * 256U / (c->height - 1U) : 0U;
        UINT iy = sy >> 8, fy = sy & 255U, next_y = iy + (iy + 1U < sh);
        const BYTE *upper = input + (SIZE_T)iy * sw * 4U;
        const BYTE *lower = input + (SIZE_T)next_y * sw * 4U;
        BYTE *dest = c->base + (SIZE_T)y * c->width * 4U;
        for (x = 0; x < c->width; ++x) {
            UINT ix = x_sample[x] >> 8, fx = x_sample[x] & 255U;
            UINT next_x = ix + (ix + 1U < sw);
            for (channel = 0; channel < 4U; ++channel) {
                UINT u = upper[ix * 4U + channel] * (256U - fx) + upper[next_x * 4U + channel] * fx;
                UINT l = lower[ix * 4U + channel] * (256U - fx) + lower[next_x * 4U + channel] * fx;
                dest[x * 4U + channel] = (BYTE)((u * (256U - fy) + l * fy + 32768U) >> 16);
            }
        }
    }
}

static void art_release_canvas(SplashCanvas *c)
{
    if (c->old_font && c->old_font != HGDI_ERROR) SelectObject(c->mask_dc, c->old_font);
    if (c->old_mask && c->old_mask != HGDI_ERROR) SelectObject(c->mask_dc, c->old_mask);
    if (c->old_output && c->old_output != HGDI_ERROR) SelectObject(c->output_dc, c->old_output);
    if (c->mask_dib) DeleteObject(c->mask_dib);
    if (c->output_dib) DeleteObject(c->output_dib);
    if (c->mask_dc) DeleteDC(c->mask_dc);
    if (c->output_dc) DeleteDC(c->output_dc);
    if (c->base) HeapFree(GetProcessHeap(), 0, c->base);
    ZeroMemory(c, sizeof(*c));
}

static UINT art_status_dpi(HWND stock)
{
    typedef UINT (WINAPI *GetWindowDpiFn)(HWND);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    GetWindowDpiFn get_dpi = NULL;
    UINT dpi = 0;
    if (user32 && stock) {
        *(FARPROC *)&get_dpi = GetProcAddress(user32, "GetDpiForWindow");
        if (get_dpi) dpi = get_dpi(stock);
    }
    return dpi >= 48U && dpi <= 768U ? dpi : 96U;
}

static int art_select_status_font(SplashCanvas *c, UINT dpi)
{
    /* The original Player startup status was painted onto the stock bitmap by
       dluma_player_startup_draw_status. Resource dialog 127 has only the bitmap
       child, not a separate status label; that painter selects DEFAULT_GUI_FONT.
       Borrow that exact GDI font (never delete or derive a scaled face from it). */
    HGDIOBJ font = GetStockObject(DEFAULT_GUI_FONT);
    if (!font) return 0;
    c->old_font = SelectObject(c->mask_dc, font);
    if (!c->old_font || c->old_font == HGDI_ERROR ||
        !GetTextMetricsW(c->mask_dc, &c->status_metrics) ||
        c->status_metrics.tmHeight <= 0 || c->status_metrics.tmHeight > 128 ||
        c->status_metrics.tmExternalLeading < 0 ||
        c->status_metrics.tmExternalLeading > 128)
        return 0;
    c->status_dpi = dpi;
    c->mask_height = (UINT)(c->status_metrics.tmHeight +
        c->status_metrics.tmExternalLeading + MulDiv(4, (int)dpi, 96));
    return c->mask_height != 0;
}

static int art_make_canvas(SplashCanvas *c, const RECT *work, UINT dpi)
{
    UINT sw = 0, sh = 0;
    BYTE *input = art_decode(&sw, &sh);
    RECT outer;
    int ok = 0;
    if (!input) return 0;
    if (!art_fit(work, sw, sh, &outer)) goto done;
    c->width = (UINT)(outer.right - outer.left);
    c->height = (UINT)(outer.bottom - outer.top);
    c->origin.x = outer.left;
    c->origin.y = outer.top;
    c->base = (BYTE *)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)c->width * c->height * 4U);
    c->output_dc = CreateCompatibleDC(NULL);
    c->output_dib = art_make_dib(c->width, c->height, &c->pixels);
    if (!c->base || !c->output_dc || !c->output_dib) goto done;
    c->old_output = SelectObject(c->output_dc, c->output_dib);
    if (!c->old_output || c->old_output == HGDI_ERROR) goto done;
    art_scale(input, sw, sh, c);
    c->mask_dc = CreateCompatibleDC(NULL);
    if (!c->mask_dc || !art_select_status_font(c, dpi)) goto done;
    c->mask_dib = art_make_dib(c->width, c->mask_height, &c->mask);
    if (!c->mask_dib) goto done;
    c->old_mask = SelectObject(c->mask_dc, c->mask_dib);
    if (!c->old_mask || c->old_mask == HGDI_ERROR) goto done;
    ok = 1;
done:
    HeapFree(GetProcessHeap(), 0, input);
    if (!ok) art_release_canvas(c);
    return ok;
}

static void art_compose(SplashCanvas *c, const char *status)
{
    WCHAR wide[256];
    RECT text;
    LONG top, pad;
    UINT x, y, channel;
    CopyMemory(c->pixels, c->base, (SIZE_T)c->width * c->height * 4U);
    if (!status || !status[0] || !MultiByteToWideChar(CP_ACP, 0, status, -1, wide, 256))
        return;
    /* Anchor to the artwork; preserve the original DPI-derived text padding. */
    top = (LONG)c->height - MulDiv(45, (int)c->height, 736) - (LONG)c->mask_height / 2;
    pad = MulDiv(54, (int)c->width, SPLASH_NOMINAL_WIDTH) +
        MulDiv(10, (int)c->status_dpi, 96);
    if (top < 0) top = 0;
    if (top + (LONG)c->mask_height > (LONG)c->height ||
        pad * 2 >= (LONG)c->width)
        return;
    ZeroMemory(c->mask, (SIZE_T)c->width * c->mask_height * 4U);
    SetRect(&text, pad, 0, (LONG)c->width - pad, (LONG)c->mask_height);
    (void)SetTextColor(c->mask_dc, RGB(255, 255, 255));
    (void)SetBkMode(c->mask_dc, TRANSPARENT);
    (void)DrawTextW(c->mask_dc, wide, -1, &text,
                    DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    (void)GdiFlush();
    for (y = 0; y < c->mask_height; ++y) {
        BYTE *line = c->pixels + (SIZE_T)((UINT)top + y) * c->width * 4U;
        const BYTE *mask = c->mask + (SIZE_T)y * c->width * 4U;
        for (x = 0; x < c->width; ++x) {
            UINT weight = mask[x * 4U + 1U];
            /* Do not add text pixels outside the fully opaque artwork. */
            if (!weight || line[x * 4U + 3U] != 255U) continue;
            for (channel = 0; channel < 3U; ++channel) {
                BYTE *p = &line[x * 4U + channel];
                *p = (BYTE)(weight + (*p * (255U - weight) + 127U) / 255U);
            }
        }
    }
}

static int art_render(SplashOverlay *view, const char *status)
{
    POINT from = {0, 0};
    SIZE size = {(LONG)view->canvas.width, (LONG)view->canvas.height};
    BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    art_compose(&view->canvas, status);
    return UpdateLayeredWindow(view->popup, NULL, NULL, &size,
        view->canvas.output_dc, &from, 0, &blend, ULW_ALPHA) != 0;
}

/* The caller, the published session and its window thread each own a reference.
   Do not wait for the loader thread or use a cross-thread SendMessage here. */
static void art_drop(SplashSession *session)
{
    if (InterlockedDecrement(&session->refs)) return;
    if (session->ready) CloseHandle(session->ready);
    if (session->stop) CloseHandle(session->stop);
    if (session->update) CloseHandle(session->update);
    HeapFree(GetProcessHeap(), 0, session);
}

static void art_retire(SplashSession *expected, int restore_stock)
{
    SplashSession *old;
    AcquireSRWLockExclusive(&art_lock);
    old = art;
    if (old && (!expected || expected == old)) {
        art = NULL;
        SetEvent(old->stop);
        SetEvent(old->ready);
    } else {
        old = NULL;
    }
    ReleaseSRWLockExclusive(&art_lock);
    if (!old) return;
    if (GetPropW(old->stock, art_property) == (HANDLE)old) {
        RemovePropW(old->stock, art_property);
        if (restore_stock && !IsWindowVisible(old->stock)) {
            if (GetCurrentThreadId() == old->stock_thread)
                ShowWindow(old->stock, SW_SHOWNOACTIVATE);
            else
                ShowWindowAsync(old->stock, SW_SHOWNOACTIVATE);
        }
    }
    art_drop(old);
}

static LRESULT CALLBACK art_window_proc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    SplashOverlay *view = (SplashOverlay *)GetWindowLongPtrW(window, GWLP_USERDATA);
    if (message == WM_NCCREATE) {
        view = (SplashOverlay *)((CREATESTRUCTW *)lp)->lpCreateParams;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)view);
    }
    if (!view) return DefWindowProcW(window, message, wp, lp);
    switch (message) {
    case WM_MOUSEACTIVATE:
        return MA_ACTIVATE;
    case WM_LBUTTONDOWN:
        SetFocus(window);
        view->grab.x = (short)LOWORD(lp);
        view->grab.y = (short)HIWORD(lp);
        SetCapture(window);
        return 0;
    case WM_MOUSEMOVE:
        if (GetCapture() == window && (wp & MK_LBUTTON)) {
            POINT cursor;
            if (GetCursorPos(&cursor))
                SetWindowPos(window, NULL, cursor.x - view->grab.x, cursor.y - view->grab.y,
                    0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOZORDER);
        }
        return 0;
    case WM_CANCELMODE:
    case WM_LBUTTONUP:
        if (GetCapture() == window) ReleaseCapture();
        return 0;
    case WM_CLOSE:
        view->dismissed = 1;
        DestroyWindow(window);
        return 0;
    case WM_NCDESTROY:
        view->popup = NULL;
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        break;
    }
    return DefWindowProcW(window, message, wp, lp);
}

/* A modal question must never be hidden behind the loading artwork. Restrict
   the check to visible dialogs in this process, including the startup thread. */
static int art_is_dialog(HWND window)
{
    WCHAR name[16];
    DWORD pid = 0;
    return window && IsWindowVisible(window) &&
        GetWindowThreadProcessId(window, &pid) && pid == GetCurrentProcessId() &&
        GetClassNameW(window, name, 16) && !lstrcmpW(name, L"#32770");
}

static BOOL CALLBACK art_find_dialog(HWND window, LPARAM result)
{
    SplashSession *session = (SplashSession *)result;
    if (window == session->stock || !art_is_dialog(window)) return TRUE;
    session->dialog = 1;
    return FALSE;
}

static void art_yield_to_dialog(SplashSession *session, SplashOverlay *view)
{
    HWND foreground = GetForegroundWindow();
    session->dialog = foreground != session->stock && art_is_dialog(foreground);
    if (!session->dialog)
        EnumThreadWindows(session->stock_thread, art_find_dialog, (LPARAM)session);
    if (view->yielded == session->dialog) return;
    if (SetWindowPos(view->popup, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOACTIVATE |
            SWP_NOMOVE | SWP_NOSIZE | (session->dialog ? SWP_HIDEWINDOW : SWP_SHOWWINDOW)))
        view->yielded = session->dialog;
}

static void art_copy_status(SplashSession *session, char *copy)
{
    AcquireSRWLockShared(&art_lock);
    CopyMemory(copy, session->status, sizeof(session->status));
    ReleaseSRWLockShared(&art_lock);
}

static DWORD WINAPI art_worker(void *context)
{
    SplashSession *session = (SplashSession *)context;
    HMODULE module = session->module;
    HANDLE events[2] = {session->stop, session->update};
    WNDCLASSEXW wc = {0};
    SplashOverlay view = {0};
    char status[256];
    ULONGLONG next_check = 0;
    int registered = 0;

    if (!art_make_canvas(&view.canvas, &session->work, session->dpi) ||
        WaitForSingleObject(session->stop, 0) != WAIT_TIMEOUT) goto done;
    wc.cbSize = sizeof(wc);
    wc.hInstance = module;
    wc.lpszClassName = art_class;
    wc.lpfnWndProc = art_window_proc;
    wc.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));
    if (!RegisterClassExW(&wc)) goto done;
    registered = 1;
    view.popup = CreateWindowExW(SPLASH_POPUP_EX_STYLE, art_class, L"DLuma - Dying Light Player",
        WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX, view.canvas.origin.x, view.canvas.origin.y,
        (int)view.canvas.width, (int)view.canvas.height, NULL, NULL, module, &view);
    art_copy_status(session, status);
    if (!view.popup || !art_render(&view, status) ||
        WaitForSingleObject(session->stop, 0) != WAIT_TIMEOUT) goto done;
#ifdef DLUMA_PLAYER_SPLASH_OFFSCREEN_TEST
    session->test_popup = view.popup;
#else
    if (!SetWindowPos(view.popup, HWND_TOPMOST, 0, 0, 0, 0, SPLASH_POPUP_SHOW_FLAGS) ||
        !IsWindowVisible(view.popup)) goto done;
#endif
    InterlockedExchange(&session->shown, 1);
    SetEvent(session->ready);

    while (view.popup) {
        MSG msg;
        unsigned count;
        DWORD result = MsgWaitForMultipleObjectsEx(2, events, 150, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (result == WAIT_OBJECT_0 || result == WAIT_FAILED) break;
        if (result == WAIT_OBJECT_0 + 1) {
            art_copy_status(session, status);
            if (!art_render(&view, status)) break;
#ifdef DLUMA_PLAYER_SPLASH_OFFSCREEN_TEST
            SetEvent(session->ready);
#endif
        }
        /* Limit each dispatch group so neither status nor input can starve teardown. */
        for (count = 0; view.popup && count < 32 && PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE); ++count) {
            if (msg.message == WM_QUIT) goto done;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (session->stock && view.popup && GetTickCount64() >= next_check) {
            art_yield_to_dialog(session, &view);
            next_check = GetTickCount64() + 150;
        }
    }
done:
    if (view.popup) DestroyWindow(view.popup);
    if (registered) UnregisterClassW(art_class, module);
    art_release_canvas(&view.canvas);
    art_retire(session, !view.dismissed);
    art_drop(session);
    if (module != GetModuleHandleW(NULL)) FreeLibraryAndExitThread(module, 0);
    return 0;
}

int dluma_player_splash_art_start(void *stock_splash, const char *status)
{
    HWND stock = (HWND)stock_splash;
    DWORD pid = 0;
    MONITORINFO info = {0};
    SplashSession *session;
    HANDLE thread;
    int visible = 0;
    if (!stock || !IsWindowVisible(stock) ||
        GetWindowThreadProcessId(stock, &pid) != GetCurrentThreadId() ||
        pid != GetCurrentProcessId() || GetPropW(stock, art_property)) return 0;
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(MonitorFromWindow(stock, MONITOR_DEFAULTTONEAREST), &info)) return 0;
    session = (SplashSession *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*session));
    if (!session) return 0;
    session->refs = 1;
    session->stock = stock;
    session->stock_thread = GetCurrentThreadId();
    session->work = info.rcWork;
    session->dpi = art_status_dpi(stock);
    if (status) lstrcpynA(session->status, status, 256);
    session->ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    session->stop = CreateEventW(NULL, TRUE, FALSE, NULL);
    session->update = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!session->ready || !session->stop || !session->update ||
        !SetPropW(stock, art_property, (HANDLE)session)) goto done;
    AcquireSRWLockExclusive(&art_lock);
    if (art) {
        ReleaseSRWLockExclusive(&art_lock);
        RemovePropW(stock, art_property);
        goto done;
    }
    InterlockedIncrement(&session->refs);
    art = session;
    ReleaseSRWLockExclusive(&art_lock);

    /* Hold this module only until the UI thread and its window procedure exit. */
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            (LPCWSTR)(const void *)&art_worker, &session->module)) goto done;
    InterlockedIncrement(&session->refs);
    thread = CreateThread(NULL, 0, art_worker, session, 0, NULL);
    if (!thread) {
        FreeLibrary(session->module);
        art_drop(session);
        goto done;
    }
    CloseHandle(thread);
    /* Only the first frame needs an acknowledgement. On timeout the stock
       window remains in place, and the worker releases its own resources. */
    if (WaitForSingleObject(session->ready, 2000) == WAIT_OBJECT_0 &&
        InterlockedCompareExchange(&session->shown, 0, 0) &&
        GetPropW(stock, art_property) == (HANDLE)session) {
        ShowWindow(stock, SW_HIDE);
        visible = IsWindow(stock) && !IsWindowVisible(stock) &&
            WaitForSingleObject(session->stop, 0) == WAIT_TIMEOUT;
    }
done:
    if (!visible) art_retire(session, 1);
    art_drop(session);
    return visible;
}

void dluma_player_splash_art_clear(int restore_stock)
{
    art_retire(NULL, restore_stock);
}

int dluma_player_splash_art_status(const char *status)
{
    int queued = 0;
    if (!status) return 0;
    AcquireSRWLockExclusive(&art_lock);
    if (art) {
        queued = 1;
        if (lstrcmpA(art->status, status)) {
            lstrcpynA(art->status, status, 256);
            queued = SetEvent(art->update) != 0;
        }
    }
    ReleaseSRWLockExclusive(&art_lock);
    return queued;
}



#ifdef DLUMA_PLAYER_SPLASH_OFFSCREEN_TEST
int dluma_player_splash_art_test_frame(long left, long top, long right, long bottom,
    UINT dpi, const char *status, DlumaPlayerSplashMetrics *metrics)
{
    RECT work = {left, top, right, bottom};
    SplashCanvas c;
    SIZE_T i, count;
    ZeroMemory(&c, sizeof(c));
    ZeroMemory(metrics, sizeof(*metrics));
    if (!art_make_canvas(&c, &work, dpi)) return 0;
    art_compose(&c, status);
    metrics->left = c.origin.x;
    metrics->top = c.origin.y;
    metrics->right = c.origin.x + (LONG)c.width;
    metrics->bottom = c.origin.y + (LONG)c.height;
    metrics->width = c.width;
    metrics->height = c.height;
    metrics->corner_alpha = c.pixels[3];
    metrics->font_height = (UINT)c.status_metrics.tmHeight;
    metrics->font_ascent = (UINT)c.status_metrics.tmAscent;
    metrics->font_descent = (UINT)c.status_metrics.tmDescent;
    metrics->font_weight = (UINT)c.status_metrics.tmWeight;
    metrics->font_dpi = c.status_dpi;
    metrics->text_mask_height = c.mask_height;
    metrics->stock_font_selected =
        GetCurrentObject(c.mask_dc, OBJ_FONT) == GetStockObject(DEFAULT_GUI_FONT);
    count = (SIZE_T)c.width * c.height;
    for (i = 0; i < count; ++i) {
        const BYTE *o = c.base + i * 4U, *p = c.pixels + i * 4U;
        if (!p[3]) ++metrics->transparent;
        else if (p[3] == 255U) ++metrics->opaque;
        else ++metrics->partial;
        if (p[0] > p[3] || p[1] > p[3] || p[2] > p[3])
            ++metrics->bad_premultiplied;
        if (p[3] != o[3]) ++metrics->alpha_changed;
        if (p[0] != o[0] || p[1] != o[1] || p[2] != o[2])
            ++metrics->status_pixels;
    }
    art_release_canvas(&c);
    return 1;
}

int dluma_player_splash_art_test_click_contract(UINT *style, UINT *show_flags)
{
    /* Use the real message loop on its own thread without displaying a window,
       taking focus, or sending keyboard or mouse input to the desktop. */
    SplashSession *s = (SplashSession *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*s));
    HANDLE thread;
    DWORD_PTR activation = 0;
    HWND popup;
    int ok = 0;
    if (!s) return 0;
    *show_flags = SPLASH_POPUP_SHOW_FLAGS;
    s->refs = 1;
    s->module = GetModuleHandleW(NULL);
    s->dpi = 96;
    SetRect(&s->work, 0, 0, 1920, 1080);
    s->ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    s->stop = CreateEventW(NULL, TRUE, FALSE, NULL);
    s->update = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!s->ready || !s->update || !s->stop) goto done;
    InterlockedIncrement(&s->refs);
    thread = CreateThread(NULL, 0, art_worker, s, 0, NULL);
    if (!thread) {
        art_drop(s);
        goto done;
    }
    if (WaitForSingleObject(s->ready, 3000) != WAIT_OBJECT_0) goto stop;
    popup = s->test_popup;
    if (!popup || IsWindowVisible(popup) || GetWindow(popup, GW_OWNER) ||
        GetWindowThreadProcessId(popup, NULL) == GetCurrentThreadId()) goto stop;
    *style = (UINT)GetWindowLongPtrW(popup, GWL_EXSTYLE);
    if (!SendMessageTimeoutW(popup, WM_MOUSEACTIVATE, (WPARAM)popup,
            MAKELPARAM(HTCLIENT, WM_LBUTTONDOWN), SMTO_ABORTIFHUNG | SMTO_BLOCK, 1000, &activation) ||
        activation != MA_ACTIVATE) goto stop;
    ResetEvent(s->ready);
    AcquireSRWLockExclusive(&art_lock);
    lstrcpynA(s->status, "Loading project", 256);
    ReleaseSRWLockExclusive(&art_lock);
    SetEvent(s->update);
    ok = WaitForSingleObject(s->ready, 1000) == WAIT_OBJECT_0;
stop:
    SetEvent(s->stop);
    if (WaitForSingleObject(thread, 3000) != WAIT_OBJECT_0 || IsWindow(s->test_popup)) ok = 0;
    CloseHandle(thread);
done:
    art_drop(s);
    return ok;
}
#endif
