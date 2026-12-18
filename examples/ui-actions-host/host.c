#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include "dlw_lua54_stdlib.h"

typedef struct Screen {
    const char *name;
    HWND window, button, unrelated, reopen;
    lua_Integer generation, serial;
} Screen;
typedef struct Subscription {
    Screen *screen;
    int listener, retire;
    int live;
    unsigned long long token;
} Subscription;

static lua_State *L;
static Screen screens[2] = {{"loadout", 0, 0, 0, 0, 0, 0}, {"journal", 0, 0, 0, 0, 0, 0}};
static Subscription subscriptions[16];
static int host_failed;
static lua_Integer next_token;
static lua_Integer next_generation;
static unsigned unrelated_count;
static int reopen_loadout(void);
static int refresh_details(HWND button)
{
    lua_getglobal(L, "details_value");
    if (lua_pcall(L, 0, 1, 0) != LUA_OK || !lua_isboolean(L, -1)) {
        fprintf(stderr, "could not read the Show details setting\n");
        lua_pop(L, 1);
        return 0;
    }
    SendMessageW(button, BM_SETCHECK, lua_toboolean(L, -1) ? BST_CHECKED : BST_UNCHECKED, 0);
    lua_pop(L, 1);
    return 1;
}

static Screen *find_screen(const char *name)
{
    unsigned i;
    for (i = 0; i < 2; ++i)
        if (strcmp(screens[i].name, name) == 0) return &screens[i];
    return NULL;
}
static void release(Subscription *s, int notify)
{
    int listener, retire;
    if (!s->live) return;
    listener = s->listener;
    retire = s->retire;
    s->live = 0;
    if (notify) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, retire);
        if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
            fprintf(stderr, "retirement failed: %s\n", lua_tostring(L, -1));
            lua_pop(L, 1);
            host_failed = 1;
        }
    }
    luaL_unref(L, LUA_REGISTRYINDEX, listener);
    luaL_unref(L, LUA_REGISTRYINDEX, retire);
}
static int unsubscribe(lua_State *state)
{
    int id = (int)lua_tointeger(state, lua_upvalueindex(1));
    lua_Integer token = lua_tointeger(state, lua_upvalueindex(2));
    if (id >= 0 && id < 16 && subscriptions[id].token == (unsigned long long)token)
        release(&subscriptions[id], 0);
    return 0;
}
static int status(lua_State *state)
{
    Screen *screen = find_screen(luaL_checkstring(state, 1));
    if (!screen) { lua_pushnil(state); lua_pushliteral(state, "unsupported"); return 2; }
    if (!screen->window || !IsWindow(screen->window)) {
        lua_pushnil(state); lua_pushliteral(state, "not_ready"); return 2;
    }
    lua_pushinteger(state, screen->generation);
    return 1;
}
static int subscribe(lua_State *state)
{
    Screen *screen = find_screen(luaL_checkstring(state, 1));
    const char *control = luaL_checkstring(state, 2);
    lua_Integer generation = luaL_checkinteger(state, 3);
    unsigned i;
    if (!screen || strcmp(control, "apply")) {
        lua_pushnil(state); lua_pushliteral(state, "unsupported"); return 2;
    }
    if (!screen->window || !IsWindow(screen->window) || generation != screen->generation) {
        lua_pushnil(state); lua_pushliteral(state, "not_ready"); return 2;
    }
    luaL_checktype(state, 4, LUA_TFUNCTION);
    luaL_checktype(state, 5, LUA_TFUNCTION);
    for (i = 0; i < 16; ++i) if (!subscriptions[i].live) break;
    if (i == 16 || next_token == LUA_MAXINTEGER) {
        lua_pushnil(state); lua_pushliteral(state, "capacity"); return 2;
    }
    subscriptions[i].screen = screen;
    subscriptions[i].token = (unsigned long long)++next_token;
    lua_pushvalue(state, 4); subscriptions[i].listener = luaL_ref(state, LUA_REGISTRYINDEX);
    lua_pushvalue(state, 5); subscriptions[i].retire = luaL_ref(state, LUA_REGISTRYINDEX);
    subscriptions[i].live = 1;
    lua_pushinteger(state, i);
    lua_pushinteger(state, next_token);
    lua_pushcclosure(state, unsubscribe, 2);
    return 1;
}
static int fingerprint(lua_State *state) { lua_pushinteger(state, 1); return 1; }
static int builtin(lua_State *state)
{
    const char *source;
    size_t size;
    unsigned int section = (unsigned int)luaL_checkinteger(state, 1);
    if (!dluma_lua54_stdlib_module(section, &source, &size))
        return luaL_error(state, "unknown stdlib section");
    if (luaL_loadbufferx(state, source, size, "=dluma.module", "t") != LUA_OK)
        return lua_error(state);
    return 1;
}

static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    Screen *screen = (Screen *)GetWindowLongPtrW(window, GWLP_USERDATA);
    if (message == WM_NCCREATE) {
        screen = (Screen *)((CREATESTRUCTW *)lp)->lpCreateParams;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)screen);
    }
    if (screen && message == WM_COMMAND && HIWORD(wp) == BN_CLICKED &&
        LOWORD(wp) == 102 && (HWND)lp == screen->unrelated &&
        GetActiveWindow() == screen->window && GetFocus() == screen->unrelated) {
        ++unrelated_count;
        printf("other control %s count %u\n", screen->name, unrelated_count);
    }
    if (screen == &screens[1] && message == WM_COMMAND && HIWORD(wp) == BN_CLICKED &&
        LOWORD(wp) == 103 && (HWND)lp == screen->reopen &&
        GetActiveWindow() == screen->window && GetFocus() == screen->reopen) {
        if (!reopen_loadout()) host_failed = 1;
        return 0;
    }
    if (screen && message == WM_COMMAND && HIWORD(wp) == BN_CLICKED &&
        LOWORD(wp) == 101 && (HWND)lp == screen->button &&
        GetActiveWindow() == screen->window && GetFocus() == screen->button) {
        unsigned i;
        unsigned long long tokens[16];
        lua_Integer serial = ++screen->serial;
        for (i = 0; i < 16; ++i)
            tokens[i] = subscriptions[i].live && subscriptions[i].screen == screen
                ? subscriptions[i].token : 0;
        for (i = 0; i < 16; ++i) {
            Subscription *s = &subscriptions[i];
            if (!tokens[i] || !s->live || s->token != tokens[i] || s->screen != screen) continue;
            lua_rawgeti(L, LUA_REGISTRYINDEX, s->listener);
            lua_pushstring(L, screen->name);
            lua_pushliteral(L, "apply");
            lua_pushinteger(L, screen->generation);
            lua_pushinteger(L, serial);
            if (lua_pcall(L, 4, 2, 0) != LUA_OK) {
                fprintf(stderr, "listener failed: %s\n", lua_tostring(L, -1));
                lua_pop(L, 1);
                host_failed = 1;
            } else {
                if (!lua_toboolean(L, -2)) {
                    fprintf(stderr, "listener rejected activation on %s\n", screen->name);
                    host_failed = 1;
                } else if (screen == &screens[0] && screen->window == window &&
                           (GetWindowLongPtrW(screen->button, GWL_STYLE) & BS_TYPEMASK) == BS_CHECKBOX &&
                           !refresh_details(screen->button)) {
                    host_failed = 1;
                }
                lua_pop(L, 2);
            }
        }
        return 0;
    }
    if (screen && message == WM_DESTROY) {
        unsigned i;
        screen->window = NULL;
        for (i = 0; i < 16; ++i)
            if (subscriptions[i].live && subscriptions[i].screen == screen) release(&subscriptions[i], 1);
        printf("closed %s generation %lld\n", screen->name, (long long)screen->generation);
        return 0;
    }
    return DefWindowProcW(window, message, wp, lp);
}
static int create_screen(Screen *s, const wchar_t *title, int x)
{
    int reopening = s->generation != 0;
    DWORD button_style = WS_CHILD|WS_VISIBLE|WS_TABSTOP;
    if (next_generation == LUA_MAXINTEGER) return 0;
    s->window = CreateWindowExW(0, L"DlumaActionsExample", title, WS_OVERLAPPEDWINDOW,
        x, 200, 400, 200, NULL, NULL, GetModuleHandleW(NULL), s);
    if (!s->window) return 0;
    s->button = CreateWindowExW(0, L"BUTTON",
        s == &screens[0] ? (reopening ? L"Show details" : L"Preview upgrade") : L"Confirm upgrade",
        button_style | (s == &screens[0] && reopening ? BS_CHECKBOX : BS_PUSHBUTTON),
        30, 35, 120, 36, s->window, (HMENU)101, GetModuleHandleW(NULL), NULL);
    s->unrelated = CreateWindowExW(0, L"BUTTON", L"Other", WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_PUSHBUTTON,
        180, 35, 120, 36, s->window, (HMENU)102, GetModuleHandleW(NULL), NULL);
    s->reopen = NULL;
    if (s == &screens[1])
        s->reopen = CreateWindowExW(0, L"BUTTON", L"Reopen Loadout", WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_PUSHBUTTON,
            30, 85, 160, 36, s->window, (HMENU)103, GetModuleHandleW(NULL), NULL);
    if (!s->button || !s->unrelated || (s == &screens[1] && !s->reopen)) {
        DestroyWindow(s->window);
        return 0;
    }
    s->generation = ++next_generation;
    s->serial = 0;
    return 1;
}
static int load_stdlib(void)
{
    if (luaL_loadbufferx(L, g_dluma_lua54_stdlib_source,
        g_dluma_lua54_stdlib_source_size, "=dluma.stdlib", "t") != LUA_OK) return 0;
    lua_pushnil(L);
    lua_pushnil(L);
    lua_pushcfunction(L, builtin);
    if (lua_pcall(L, 3, 1, 0) != LUA_OK) return 0;
    lua_getglobal(L, "dluma");
    lua_getfield(L, -2, "xui");
    lua_setfield(L, -2, "xui");
    lua_getfield(L, -2, "std");
    lua_setfield(L, -2, "std");
    lua_pop(L, 2);
    return 1;
}
static int call_check(const char *name)
{
    lua_getglobal(L, name);
    if (!lua_isfunction(L, -1)) {
        fprintf(stderr, "missing verification function: %s\n", name);
        lua_pop(L, 1);
        return 0;
    }
    if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
        fprintf(stderr, "%s: %s\n", name, lua_tostring(L, -1));
        lua_pop(L, 1);
        return 0;
    }
    return 1;
}
static int reopen_loadout(void)
{
    if (screens[0].window) return 1;
    if (!create_screen(&screens[0], L"Loadout", 100)) return 0;
    if (!call_check("bind_reopened_example") || !refresh_details(screens[0].button)) {
        DestroyWindow(screens[0].window);
        return 0;
    }
    ShowWindow(screens[0].window, SW_SHOW);
    printf("reopened loadout generation %lld\n", (long long)screens[0].generation);
    return 1;
}
static int load_example(void)
{
    wchar_t path[32768];
    wchar_t *separator;
    DWORD length, read;
    LARGE_INTEGER size;
    HANDLE file;
    char *bytes;
    int result;
    length = GetModuleFileNameW(NULL, path, (DWORD)(sizeof(path) / sizeof(path[0])));
    if (!length || length >= sizeof(path) / sizeof(path[0]) ||
        !(separator = wcsrchr(path, L'\\')) ||
        (size_t)(separator - path) + 10 >= sizeof(path) / sizeof(path[0])) return 0;
    wcscpy(separator + 1, L"main.lua");
    file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return 0;
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 0 || size.QuadPart > 1024 * 1024) {
        CloseHandle(file);
        return 0;
    }
    bytes = (char *)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)size.QuadPart + 1);
    if (!bytes) { CloseHandle(file); return 0; }
    result = ReadFile(file, bytes, (DWORD)size.QuadPart, &read, NULL) && read == (DWORD)size.QuadPart;
    CloseHandle(file);
    if (result) result = luaL_loadbufferx(L, bytes, read, "@main.lua", "t") == LUA_OK;
    HeapFree(GetProcessHeap(), 0, bytes);
    return result && lua_pcall(L, 0, 0, 0) == LUA_OK;
}
int main(int argc, char **argv)
{
    WNDCLASSW cls = {0};
    MSG message;
    int automated = argc > 1 && strcmp(argv[1], "--verify") == 0;
    setvbuf(stdout, NULL, _IONBF, 0);
    cls.lpfnWndProc = window_proc;
    cls.hInstance = GetModuleHandleW(NULL);
    cls.lpszClassName = L"DlumaActionsExample";
    if (!RegisterClassW(&cls) || !create_screen(&screens[0], L"Loadout", 100) ||
        !create_screen(&screens[1], L"Journal", 550)) return 2;
    L = luaL_newstate();
    if (!L) return 2;
    luaL_openlibs(L);
    lua_newtable(L);
    lua_pushcfunction(L, fingerprint); lua_setfield(L, -2, "_source_fingerprint");
    lua_newtable(L); lua_setfield(L, -2, "hud");
    lua_newtable(L);
    lua_pushcfunction(L, status); lua_setfield(L, -2, "status");
    lua_pushcfunction(L, subscribe); lua_setfield(L, -2, "subscribe");
    lua_setfield(L, -2, "_ui_action_host");
    lua_setglobal(L, "dluma");
    if (!load_stdlib() || !load_example()) {
        const char *error = lua_tostring(L, -1);
        fprintf(stderr, "Lua initialization failed: %s\n", error ? error : "could not load main.lua");
        host_failed = 1;
        goto cleanup;
    }
    ShowWindow(screens[0].window, SW_SHOW);
    ShowWindow(screens[1].window, SW_SHOW);
    if (automated) {
        unsigned i;
        int stale_listener = LUA_NOREF;
        lua_Integer old_generation = screens[0].generation;
        for (i = 0; i < 2; ++i) {
            SetForegroundWindow(screens[i].window);
            SetFocus(screens[i].button);
            if (i == 0) {
                SendMessageW(screens[i].button, WM_KEYDOWN, VK_SPACE, 1);
                SendMessageW(screens[i].button, WM_KEYUP, VK_SPACE, 1);
            } else {
                SendMessageW(screens[i].button, BM_CLICK, 0, 0);
            }
            SetFocus(screens[i].unrelated);
            SendMessageW(screens[i].window, WM_COMMAND, MAKEWPARAM(101, BN_CLICKED),
                (LPARAM)screens[i].button);
            SendMessageW(screens[i].unrelated, BM_CLICK, 0, 0);
        }
        if (unrelated_count != 2) host_failed = 1;
        if (!call_check("verify_actions_example")) host_failed = 1;
        /* Retain the old delivery closure to exercise a late host callback. */
        for (i = 0; i < 16; ++i) {
            if (subscriptions[i].live && subscriptions[i].screen == &screens[0]) {
                lua_rawgeti(L, LUA_REGISTRYINDEX, subscriptions[i].listener);
                stale_listener = luaL_ref(L, LUA_REGISTRYINDEX);
                break;
            }
        }
        if (stale_listener == LUA_NOREF) host_failed = 1;
        DestroyWindow(screens[0].window);
        for (i = 0; i < 16; ++i)
            if (subscriptions[i].live && subscriptions[i].screen == &screens[0]) host_failed = 1;
        if (!call_check("verify_retired_example")) host_failed = 1;
        if (!reopen_loadout()) {
            host_failed = 1;
            goto cleanup;
        }
        if (stale_listener != LUA_NOREF) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, stale_listener);
            lua_pushliteral(L, "loadout");
            lua_pushliteral(L, "apply");
            lua_pushinteger(L, old_generation);
            lua_pushinteger(L, 2);
            if (lua_pcall(L, 4, 2, 0) != LUA_OK) {
                fprintf(stderr, "late callback failed: %s\n", lua_tostring(L, -1));
                lua_pop(L, 1);
                host_failed = 1;
            } else {
                if (!lua_isboolean(L, -2) || lua_toboolean(L, -2) || !lua_isnil(L, -1)) host_failed = 1;
                else printf("late listener rejected for generation %lld\n", (long long)old_generation);
                lua_pop(L, 2);
            }
            luaL_unref(L, LUA_REGISTRYINDEX, stale_listener);
        }
        SetForegroundWindow(screens[0].window);
        SetFocus(screens[0].button);
        SendMessageW(screens[0].button, BM_CLICK, 0, 0);
        if (SendMessageW(screens[0].button, BM_GETCHECK, 0, 0) != BST_CHECKED) host_failed = 1;
        SendMessageW(screens[0].button, WM_KEYDOWN, VK_SPACE, 1);
        SendMessageW(screens[0].button, WM_KEYUP, VK_SPACE, 1);
        if (SendMessageW(screens[0].button, BM_GETCHECK, 0, 0) != BST_UNCHECKED) host_failed = 1;
        SetFocus(screens[0].unrelated);
        SendMessageW(screens[0].unrelated, BM_CLICK, 0, 0);
        if (unrelated_count != 3 || !call_check("verify_reopened_example")) host_failed = 1;
        DestroyWindow(screens[0].window);
    } else {
        while (screens[0].window || screens[1].window) {
            if (GetMessageW(&message, NULL, 0, 0) <= 0) break;
            if ((screens[0].window && IsDialogMessageW(screens[0].window, &message)) ||
                (screens[1].window && IsDialogMessageW(screens[1].window, &message))) continue;
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
cleanup:
    /* Also retire callbacks if the message loop ends before WM_DESTROY. */
    for (unsigned i = 0; i < 2; ++i)
        if (screens[i].window) DestroyWindow(screens[i].window);
    lua_close(L);
    return host_failed ? 1 : 0;
}
