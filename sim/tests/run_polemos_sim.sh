#!/bin/sh
# sim/tests/run_polemos_sim.sh - r003 03_polemos adversarial probe driver. Run from repo root.
set -u
CC=${CC:-clang}
CXX=${CXX:-clang++}
SAN=${POLEMOS_SAN:-undefined}
OMP=$(printf 'int main(){return 0;}' | $CXX -fopenmp -x c++ - -o /dev/null >/dev/null 2>&1 && echo -fopenmp || true)
mkdir -p build/polemos_sim
$CXX -std=c++17 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer \
    -fsanitize="$SAN" -fno-sanitize-recover=all $OMP -Iinclude -c sim/src/hyq_sim.cpp -o build/polemos_sim/hyq_sim.o || exit 2
$CC -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer \
    -fsanitize="$SAN" -fno-sanitize-recover=all -Iinclude -c sim/tests/test_polemos_sim.c -o build/polemos_sim/test.o || exit 2
$CXX -fsanitize="$SAN" -fno-sanitize-recover=all $OMP \
    build/polemos_sim/hyq_sim.o build/polemos_sim/test.o -lm -o build/test_polemos_sim || exit 2

GM=""
if [ "$SAN" = "undefined" ] && [ -f /usr/lib/libgmalloc.dylib ] && [ "${POLEMOS_NO_GMALLOC:-0}" = "0" ]; then
    GM=/usr/lib/libgmalloc.dylib
fi

holds=0; bugs=0
for p in $(./build/test_polemos_sim); do
    out=$(DYLD_INSERT_LIBRARIES=$GM MallocScribble=1 perl -e 'alarm 60; exec @ARGV' ./build/test_polemos_sim "$p" 2>&1)
    rc=$?
    line=$(printf '%s\n' "$out" | grep -E '^(HOLDS|BUG)' | head -1)
    if [ $rc -eq 0 ]; then
        holds=$((holds + 1)); printf 'HOLDS  %-36s %s\n' "$p" "${line#HOLDS: }"
    elif [ $rc -eq 1 ] && [ -n "$line" ]; then
        bugs=$((bugs + 1));   printf 'BUG    %-36s %s\n' "$p" "${line#BUG: }"
    else
        ub=$(printf '%s\n' "$out" | grep -m1 -E 'runtime error|ERROR: AddressSanitizer|SUMMARY:' | sed -e 's/^.*runtime error: //')
        [ -z "$ub" ] && [ $rc -gt 128 ] && ub="signal $((rc - 128))"
        bugs=$((bugs + 1));   printf 'CRASH  %-36s rc=%d %s\n' "$p" "$rc" "${ub:-abnormal exit}"
    fi
done
echo "polemos_sim probes: $holds hold, $bugs broken"
[ $bugs -eq 0 ]
