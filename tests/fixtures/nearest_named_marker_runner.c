/* Host for the actual compiled-in stdlib, using fake read-only adapters. */
#include <stdio.h>
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
#include "dlw_lua54_stdlib.h"

int main(int argc, char** argv)
{
    lua_State* state;
    if (argc != 2) return 2;
    state = luaL_newstate();
    if (!state) return 2;
    luaL_requiref(state, LUA_GNAME, luaopen_base, 1); lua_pop(state, 1);
    luaL_requiref(state, LUA_TABLIBNAME, luaopen_table, 1); lua_pop(state, 1);
    luaL_requiref(state, LUA_STRLIBNAME, luaopen_string, 1); lua_pop(state, 1);
    luaL_requiref(state, LUA_MATHLIBNAME, luaopen_math, 1); lua_pop(state, 1);
    luaL_requiref(state, LUA_UTF8LIBNAME, luaopen_utf8, 1); lua_pop(state, 1);
    if (luaL_loadfilex(state, argv[1], "t") != LUA_OK ||
        lua_pcall(state, 0, 0, 0) != LUA_OK) goto failed;
    lua_getglobal(state, "run_nearest_marker_regression");
    if (luaL_loadbufferx(state, g_dluma_lua54_stdlib_source,
            g_dluma_lua54_stdlib_source_size, "=dluma.stdlib", "t") != LUA_OK ||
        lua_pcall(state, 0, 1, 0) != LUA_OK ||
        lua_pcall(state, 1, 1, 0) != LUA_OK) goto failed;
    if (!lua_toboolean(state, -1)) { lua_close(state); return 1; }
    lua_close(state);
    puts("nearest named marker regression passed");
    return 0;
failed:
    fprintf(stderr, "%s\n", lua_tostring(state, -1));
    lua_close(state);
    return 1;
}
