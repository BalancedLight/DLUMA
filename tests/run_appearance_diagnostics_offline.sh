#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
exe="$(mktemp)"
trap 'rm -f -- "$exe"' EXIT
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror \
  -Isrc -include tests/fixtures/player_appearance_portable.h \
  tests/player_appearance_service_harness.c -o "$exe"
"$exe"
