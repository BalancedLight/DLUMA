#!/usr/bin/env bash
# Release-optimized embedded Lua helper and sensor music status regression.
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
    "$cc" "${flags[@]}" -Wall -Wextra -c "src/$unit.c" -o "$out/$unit.o"
    objects+=("$out/$unit.o")
done
"$cc" -shared -Wl,-z,defs -o "$out/libdluma_lua54.so" "${objects[@]}" -lm
for fixture in music_sensor_status xui_timeline; do
    "$cc" "${flags[@]}" -Wall -Wextra -Werror -Wno-unused-parameter \
        "tests/fixtures/${fixture}_runner.c" -L"$out" -Wl,-rpath,"$out" -ldluma_lua54 -lm -o "$out/$fixture"
    "$out/$fixture" "tests/fixtures/$fixture.lua"
done
"$cc" -std=c11 -O2 -Wall -Wextra -Werror -Isrc/game \
    -include tests/fixtures/music_sensor_status_portable.h \
    tests/music_sensor_harness.c src/game/dlw_music_sequence.c -o "$out/music-sensor-native"
"$out/music-sensor-native"
