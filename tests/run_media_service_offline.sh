#!/usr/bin/env bash
# Run the existing DLL media service fixture with optimized portable support.
set -euo pipefail
cd "$(dirname "$0")/.."
exe="$(mktemp)"
trap 'rm -f -- "$exe"' EXIT
"${CC:-cc}" -std=c11 -O2 -DNDEBUG -Wall -Wextra -Werror -Wno-unused-parameter \
  -Isrc -include tests/fixtures/media_service_portable.h \
  tests/media_service_fake_harness.c -o "$exe"
"$exe"
