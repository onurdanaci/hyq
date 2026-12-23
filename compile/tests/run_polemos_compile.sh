#!/bin/sh
# compile/tests/run_polemos_compile.sh - r002 03_polemos adversarial probe driver. Run from repo root.
set -u
CC=${CC:-clang}
SAN=${POLEMOS_SAN:-undefined}
QK_CFLAGS=""
QK_LIBS=""
if [ -n "${QISKIT_C_ROOT:-}" ] && [ -f "$QISKIT_C_ROOT/include/qiskit.h" ]; then
    QK_CFLAGS="-DHYQ_HAVE_QISKIT_C=1 -I$QISKIT_C_ROOT/include"
    QK_LIBS="-L$QISKIT_C_ROOT/lib -lqiskit -Wl,-rpath,$QISKIT_C_ROOT/lib"
fi
mkdir -p build
$CC -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer \
    -fsanitize="$SAN" -fno-sanitize-recover=all $QK_CFLAGS -Iinclude \
    compile/src/hyq_compile.c core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c \
    compile/tests/test_polemos_compile.c $QK_LIBS -lm -o build/test_polemos_compile || exit 2

GM=""
if [ "$SAN" = "undefined" ] && [ -f /usr/lib/libgmalloc.dylib ] && [ "${POLEMOS_NO_GMALLOC:-0}" = "0" ]; then
    GM=/usr/lib/libgmalloc.dylib
fi

holds=0; bugs=0
for p in $(./build/test_polemos_compile); do
    out=$(DYLD_INSERT_LIBRARIES=$GM MallocScribble=1 perl -e 'alarm 30; exec @ARGV' ./build/test_polemos_compile "$p" 2>&1)
    rc=$?
    line=$(printf '%s\n' "$out" | grep -E '^(HOLDS|BUG)' | head -1)
    if [ $rc -eq 0 ]; then
        holds=$((holds + 1)); printf 'HOLDS  %-36s %s\n' "$p" "${line#HOLDS: }"
    elif [ $rc -eq 1 ] && [ -n "$line" ]; then
        bugs=$((bugs + 1));   printf 'BUG    %-36s %s\n' "$p" "${line#BUG: }"
    else
        ub=$(printf '%s\n' "$out" | grep -m1 -E 'runtime error|ERROR: AddressSanitizer|SUMMARY:' | sed -e 's/^.*runtime error: //')
        [ -z "$ub" ] && [ $rc -gt 128 ] && ub="signal $((rc - 128))"
        [ -z "$ub" ] && [ $rc -eq 142 ] && ub="timeout (30s alarm)"
        bugs=$((bugs + 1));   printf 'CRASH  %-36s rc=%d %s\n' "$p" "$rc" "${ub:-abnormal exit}"
    fi
done
echo "polemos_compile probes: $holds hold, $bugs broken"
[ $bugs -eq 0 ]
