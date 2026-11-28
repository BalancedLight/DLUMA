#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out="$(mktemp -d)"
trap 'rm -rf -- "$out"' EXIT
for suite in boss_cadence boss_scheduler boss_scheduler_registry boss_scheduler_native boss_template_resolver; do
    "${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -UNDEBUG \
        "tests/${suite}_fake_harness.c" -o "$out/$suite"
    "$out/$suite"
done
