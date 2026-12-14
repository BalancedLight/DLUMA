#!/usr/bin/env bash
# Release-optimized embedded Lua helper and focused marker-range watch regression.
set -euo pipefail
cd "$(dirname "$0")/.."
out="$(mktemp -d)"
trap 'rm -rf -- "$out"' EXIT
src=third_party/lua-5.4.8/src
cc=${CC:-cc}
flags=(-std=gnu11 -O2 -DNDEBUG -fPIC -I"$src" -Isrc)
objects=()
for unit in lcode lctype ldebug ldo ldump lfunc lgc llex lmem lobject lopcodes \
    lparser lstate lstring ltable ltm lundump lvm lzio lauxlib lbaselib \
    lcorolib lmathlib lstrlib ltablib lutf8lib; do
    "$cc" "${flags[@]}" -c "$src/$unit.c" -o "$out/$unit.o"
    objects+=("$out/$unit.o")
done
"$cc" "${flags[@]}" -Dlua_setglobal=dluma_real_lua_setglobal -c "$src/lapi.c" -o "$out/lapi.o"
objects+=("$out/lapi.o")
for unit in dlw_lua54_helper dlw_lua54_player_bridge dlw_lua54_stdlib; do
    fixture_define=()
    if [[ "$unit" == dlw_lua54_helper ]]; then fixture_define=(-Dlua_setglobal=dluma_fixture_setglobal); fi
    "$cc" "${flags[@]}" "${fixture_define[@]}" -Wall -Wextra -c "src/$unit.c" -o "$out/$unit.o"
    objects+=("$out/$unit.o")
done
# Link directly so only this binary provides the test bootstrap alias.
"$cc" "${flags[@]}" -Wall -Wextra -Werror -Wno-unused-parameter \
    tests/fixtures/marker_range_watch_runner.c "${objects[@]}" -lm -o "$out/marker-watch"
"$out/marker-watch" tests/fixtures/marker_range_watch.lua
