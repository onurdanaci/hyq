#!/bin/sh
# r028b polemos referee: time Table 2.2 rows on a prebuilt tree; $2=1 adds GPU rows
set -u
cd "$1" || exit 9
python3 -c "import numpy" 2>/dev/null && echo "[env] numpy present" || echo "[env] numpy ABSENT (zero-pip claim under test)"
python3 --version
fail=0
t() { name=$1; shift; s=$(python3 -c 'import time;print(time.time())'); "$@" > /tmp/r028b_$name.log 2>&1; rc=$?; e=$(python3 -c "import time;print(round(time.time()-$s,2))"); echo "[time] $name rc=$rc ${e}s :: $(tail -1 /tmp/r028b_$name.log | cut -c1-120)"; [ $rc = 0 ] || fail=1; }
make -s all >/dev/null 2>&1; make -s qising >/dev/null 2>&1
t doctor python3 _tools/hyq_doctor.py --skip-gpu --no-color
t make-test make -s test
t make-test-py make -s test-py
t qising-and-test-py sh -c "make -s qising && make -s test-qising-py"
t docs-build make -s docs-build
if [ "$2" = 1 ]; then t test-gpu make -s test-gpu; t test-qising-cuda make -s test-qising-cuda; fi
exit $fail
