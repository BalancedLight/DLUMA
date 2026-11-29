#!/usr/bin/env bash
# Compiled Lua bridge and standalone positional audio contract fixtures.
set -euo pipefail
cd "$(dirname "$0")/.."
out="$(mktemp -d)"
trap 'rm -rf -- "$out"' EXIT
src=third_party/lua-5.4.8/src
cc=${CC:-cc}
flags=(-std=gnu11 -O2 -fPIC -I"$src" -Isrc)
objects=()
for unit in lcode lctype ldebug ldo ldump lfunc lgc llex lmem lobject lopcodes \
    lparser lstate lstring ltable ltm lundump lvm lzio lauxlib lbaselib \
    lcorolib lmathlib lstrlib ltablib lutf8lib; do
    "$cc" "${flags[@]}" -DNDEBUG -c "$src/$unit.c" -o "$out/$unit.o"
    objects+=("$out/$unit.o")
done
"$cc" "${flags[@]}" -DNDEBUG -Dlua_setglobal=dluma_real_lua_setglobal -c "$src/lapi.c" -o "$out/lapi.o"
objects+=("$out/lapi.o")
for unit in dlw_lua54_helper dlw_lua54_player_bridge dlw_lua54_stdlib; do
    "$cc" "${flags[@]}" -DNDEBUG -Wall -Wextra -c "src/$unit.c" -o "$out/$unit.o"
    objects+=("$out/$unit.o")
done
"$cc" -shared -Wl,-z,defs -o "$out/libdluma_lua54.so" "${objects[@]}" -lm
"$cc" -std=c11 -O2 -Wall -Wextra -Werror -UNDEBUG \
    tests/positional_audio_fake_harness.c -lm -o "$out/native"
"$out/native"
"$cc" "${flags[@]}" -Wall -Wextra -Werror -Wno-unused-parameter \
    tests/fixtures/positional_audio_bridge_runner.c -L"$out" -Wl,-rpath,"$out" -ldluma_lua54 -lm -o "$out/audio"
"$out/audio" tests/fixtures/positional_audio_bridge.lua examples/workshop-marker-audio/main.lua
