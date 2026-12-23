# compile/Makefile - libhyq_compile (r002). Run from repo root: make -C compile test | test-asan | test-ubsan
# Links ../build/libhyq_core.a (built via the root Makefile if missing). Optional Qiskit C probe:
#   QISKIT_C_ROOT=<dir with include/qiskit.h and lib/libqiskit*> => -DHYQ_HAVE_QISKIT_C=1
CC       ?= clang
ROOT     := ..
BUILD    := $(ROOT)/build
CFLAGS   := -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I$(ROOT)/include
SANBASE  := -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all -I$(ROOT)/include
CORE_SRCS := $(ROOT)/core/src/hyq_run.c $(ROOT)/core/src/ref_sim.c $(ROOT)/core/src/wrappers.c
SRCS     := src/hyq_compile.c
HDRS     := $(ROOT)/include/hyq/core.h $(ROOT)/include/hyq/device.h $(ROOT)/include/hyq/compile.h

QISKIT_C_ROOT ?=
ifneq ($(QISKIT_C_ROOT),)
  ifneq ($(wildcard $(QISKIT_C_ROOT)/include/qiskit.h),)
    QK_CFLAGS := -DHYQ_HAVE_QISKIT_C=1 -I$(QISKIT_C_ROOT)/include
    QK_LIBS   := -L$(QISKIT_C_ROOT)/lib -lqiskit -Wl,-rpath,$(QISKIT_C_ROOT)/lib
  endif
endif

.PHONY: all test test-asan test-ubsan qiskit-probe spike clean
all: $(BUILD)/libhyq_compile.a

$(BUILD)/libhyq_core.a:
	$(MAKE) -C $(ROOT) build/libhyq_core.a

$(BUILD)/hyq_compile.o: $(SRCS) $(HDRS)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(QK_CFLAGS) -c $(SRCS) -o $@

$(BUILD)/libhyq_compile.a: $(BUILD)/hyq_compile.o
	ar rcs $@ $^

$(BUILD)/test_compile: tests/test_compile.c $(BUILD)/libhyq_compile.a $(BUILD)/libhyq_core.a
	$(CC) $(CFLAGS) $(QK_CFLAGS) tests/test_compile.c $(BUILD)/libhyq_compile.a $(BUILD)/libhyq_core.a $(QK_LIBS) -lm -o $@

test: $(BUILD)/test_compile
	$(BUILD)/test_compile

# Sanitizer builds compile core from source too (no instrumented/uninstrumented mixing).
$(BUILD)/test_compile_asan: tests/test_compile.c $(SRCS) $(CORE_SRCS) $(HDRS)
	@mkdir -p $(BUILD)
	$(CC) $(SANBASE) -fsanitize=address,undefined $(QK_CFLAGS) tests/test_compile.c $(SRCS) $(CORE_SRCS) $(QK_LIBS) -lm -o $@

test-asan: $(BUILD)/test_compile_asan
	$(BUILD)/test_compile_asan

$(BUILD)/test_compile_ubsan: tests/test_compile.c $(SRCS) $(CORE_SRCS) $(HDRS)
	@mkdir -p $(BUILD)
	$(CC) $(SANBASE) -fsanitize=undefined $(QK_CFLAGS) tests/test_compile.c $(SRCS) $(CORE_SRCS) $(QK_LIBS) -lm -o $@

test-ubsan: $(BUILD)/test_compile_ubsan
	$(BUILD)/test_compile_ubsan

# Phase 1A spike: Pass 1 through real qk_transpile, standalone (zero libpython linkage).
$(BUILD)/test_qiskit_c_spike: tests/test_compile.c $(SRCS) $(BUILD)/libhyq_core.a $(HDRS)
	@test -n "$(QK_CFLAGS)" || { echo "spike: QISKIT_C_ROOT not set or qiskit.h missing"; exit 2; }
	$(CC) $(CFLAGS) $(QK_CFLAGS) tests/test_compile.c $(SRCS) $(BUILD)/libhyq_core.a $(QK_LIBS) -lm -o $@

spike: $(BUILD)/test_qiskit_c_spike
	@if command -v otool >/dev/null 2>&1; then otool -L $(BUILD)/test_qiskit_c_spike; else ldd $(BUILD)/test_qiskit_c_spike; fi > $(BUILD)/test_qiskit_c_spike.deps
	@cat $(BUILD)/test_qiskit_c_spike.deps
	@if grep -i python $(BUILD)/test_qiskit_c_spike.deps; then echo "spike: FAIL (libpython linked)"; exit 1; else echo "spike: zero libpython linkage"; fi
	$(BUILD)/test_qiskit_c_spike

qiskit-probe:
	@if [ -n "$(QK_CFLAGS)" ]; then echo "qiskit C: FOUND at $(QISKIT_C_ROOT)"; else echo "qiskit C: NOT FOUND (set QISKIT_C_ROOT); pure-C Pass 1 in use"; fi

clean:
	rm -f $(BUILD)/hyq_compile.o $(BUILD)/libhyq_compile.a $(BUILD)/test_compile $(BUILD)/test_compile_asan $(BUILD)/test_compile_ubsan $(BUILD)/test_qiskit_c_spike $(BUILD)/test_qiskit_c_spike.deps
