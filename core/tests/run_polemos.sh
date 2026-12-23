#!/bin/sh
# core/tests/run_polemos.sh - r001 03_polemos adversarial probe driver. Run from workspace root.
# Each probe runs in its own process: exit 0 = HOLDS, 1 = BUG, signal/UB abort = BUG (CRASH).
# Linux: POLEMOS_SAN=address,undefined for full ASan. Default memory checker: UBSan (abort on first UB) + macOS Guard Malloc when present (Apple clang 15 ASan
# runtime aborts at init on Darwin 27 even for an empty main(); see 03_polemos/output/audit.md).
set -u
CC=${CC:-clang}
mkdir -p build
$CC -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer \
    -fsanitize=${POLEMOS_SAN:-undefined} -fno-sanitize-recover=all -Iinclude \
    core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c core/tests/test_polemos.c \
    -lm -o build/test_polemos || exit 2

GM=""
if [ -f /usr/lib/libgmalloc.dylib ] && [ "${POLEMOS_NO_GMALLOC:-0}" = "0" ]; then
    GM=/usr/lib/libgmalloc.dylib
fi

holds=0; bugs=0
for p in $(./build/test_polemos); do
    out=$(DYLD_INSERT_LIBRARIES=$GM MallocScribble=1 perl -e 'alarm 120; exec @ARGV' ./build/test_polemos "$p" 2>&1)
    rc=$?
    line=$(printf '%s\n' "$out" | grep -E '^(HOLDS|BUG)' | head -1)
    if [ $rc -eq 0 ]; then
        holds=$((holds + 1)); printf 'HOLDS  %-30s %s\n' "$p" "${line#HOLDS: }"
    elif [ $rc -eq 1 ] && [ -n "$line" ]; then
        bugs=$((bugs + 1));   printf 'BUG    %-30s %s\n' "$p" "${line#BUG: }"
    else
        ub=$(printf '%s\n' "$out" | grep -m1 -E 'runtime error|SUMMARY' | sed -e 's/^.*runtime error: //' -e 's/^SUMMARY: UndefinedBehaviorSanitizer: //')
        [ -z "$ub" ] && printf '%s\n' "$out" | grep -q 'DEADLYSIGNAL' && ub="fatal signal (SEGV/BUS) inside sanitizer"
        [ -z "$ub" ] && [ $rc -gt 128 ] && ub="signal $((rc - 128))"
        bugs=$((bugs + 1));   printf 'CRASH  %-30s rc=%d %s\n' "$p" "$rc" "${ub:-abnormal exit}"
    fi
done
echo "polemos probes: $holds hold, $bugs broken"
[ $bugs -eq 0 ]
