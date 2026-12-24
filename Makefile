# Portable POSIX/macOS/Linux Makefile for hyq Phase 0+ (zero CMake required on minimal nodes)
CC       ?= clang
CXX      ?= clang++
PYTHON   ?= python3
CFLAGS   := -std=c99 -pedantic -Wall -Wextra -Werror -O2 -Iinclude
SANFLAGS   := -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -Iinclude
UBSANFLAGS := -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -Iinclude

UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
    SHLIB_EXT := dylib
    SHLIB_FLAGS := -dynamiclib
else
    SHLIB_EXT := so
    SHLIB_FLAGS := -shared -fPIC
    CFLAGS += -fPIC
endif

OMP := $(shell printf 'int main(){return 0;}' | $(CXX) -fopenmp -x c++ - -o /dev/null >/dev/null 2>&1 && echo -fopenmp)
SHLIB_CFLAGS   := -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fPIC -Iinclude
SHLIB_CXXFLAGS := -std=c++17 -pedantic -Wall -Wextra -Werror -O3 -fPIC $(OMP) -Iinclude

QISKIT_C_ROOT ?=
ifneq ($(QISKIT_C_ROOT),)
  ifneq ($(wildcard $(QISKIT_C_ROOT)/include/qiskit.h),)
    QK_CFLAGS := -DHYQ_HAVE_QISKIT_C=1 -I$(QISKIT_C_ROOT)/include
    QK_LIBS   := -L$(QISKIT_C_ROOT)/lib -lqiskit -Wl,-rpath,$(QISKIT_C_ROOT)/lib
  endif
endif

CORE_SRCS := core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c
CORE_OBJS := $(patsubst core/src/%.c,build/%.o,$(CORE_SRCS))

UNIFIED_C_SRCS := $(CORE_SRCS) opt/src/hyq_opt.c opt/src/cmaes_cobyla.c \
                  alg/src/vqls.c alg/src/vqe.c alg/src/skqd.c alg/src/rtqkls.c alg/src/hhl.c alg/src/qkernel.c alg/src/qaoa.c \
                  cal/src/cal_math.c cal/src/cal_parse.c cal/src/cal_cache.c
UNIFIED_C_OBJS := $(patsubst %.c,build/shlib_%.o,$(subst /,_,$(UNIFIED_C_SRCS)))
UNIFIED_ALL_OBJS := $(UNIFIED_C_OBJS) build/shlib_compile_src_hyq_compile.o build/shlib_sim_src_hyq_sim.o

.PHONY: all test test-ubsan test-asan test-py test-cal test-qaoa test-draw test-acceptance test-examples check-icm clean

all: build/libhyq_core.a build/libhyq_core.$(SHLIB_EXT) build/libhyq.$(SHLIB_EXT)

build/%.o: core/src/%.c include/hyq/core.h
	@mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@

define SHLIB_C_RULE
build/shlib_$(subst /,_,$(1:.c=.o)): $(1)
	@mkdir -p build
	$(CC) $(SHLIB_CFLAGS) -c $(1) -o $$@
endef
$(foreach src,$(UNIFIED_C_SRCS),$(eval $(call SHLIB_C_RULE,$(src))))
# cal objects also track their private header and the ABI headers they implement
$(filter build/shlib_cal_%,$(UNIFIED_C_OBJS)): cal/src/cal_internal.h include/hyq/cal.h include/hyq/device.h include/hyq/sim.h include/hyq/core.h
build/shlib_alg_src_qaoa.o: include/hyq/qaoa.h include/hyq/opt.h include/hyq/core.h

build/shlib_compile_src_hyq_compile.o: compile/src/hyq_compile.c
	@mkdir -p build
	$(CC) $(SHLIB_CFLAGS) $(QK_CFLAGS) -c compile/src/hyq_compile.c -o $@

build/shlib_sim_src_hyq_sim.o: sim/src/hyq_sim.cpp $(wildcard sim/src/*.hpp)
	@mkdir -p build
	$(CXX) $(SHLIB_CXXFLAGS) -c sim/src/hyq_sim.cpp -o $@

build/libhyq.$(SHLIB_EXT): $(UNIFIED_ALL_OBJS)
	$(CXX) $(SHLIB_FLAGS) $(OMP) $(UNIFIED_ALL_OBJS) $(QK_LIBS) -lm -o $@

test-py: build/libhyq.$(SHLIB_EXT)
	PYTHONPATH=py HYQ_LIB=$(CURDIR)/build/libhyq.$(SHLIB_EXT) $(PYTHON) py/tests/test_py_bindings.py

# r015 calibration parser + pre-fused noisy-gate cache: C kill gates, then the Python wrapper
test-cal: build/libhyq.$(SHLIB_EXT)
	$(MAKE) -C cal test
	PYTHONPATH=py HYQ_LIB=$(CURDIR)/build/libhyq.$(SHLIB_EXT) $(PYTHON) py/tests/test_cal.py

test-qaoa: build/libhyq.$(SHLIB_EXT)
	$(MAKE) -C alg test-qaoa
	PYTHONPATH=py HYQ_LIB=$(CURDIR)/build/libhyq.$(SHLIB_EXT) $(PYTHON) py/tests/test_qaoa.py

# r020a circuit snapshots, text / SVG / mpl drawing, CircuitTap, Compiler.to_qasm3, Backend.eval_* (pure Python)
test-draw: build/libhyq.$(SHLIB_EXT)
	PYTHONPATH=py HYQ_LIB=$(CURDIR)/build/libhyq.$(SHLIB_EXT) $(PYTHON) py/tests/test_draw.py

test-acceptance: build/libhyq.$(SHLIB_EXT)
	PYTHONPATH=py HYQ_LIB=$(CURDIR)/build/libhyq.$(SHLIB_EXT) $(PYTHON) acceptance/run_acceptance.py

test-examples: build/libhyq.$(SHLIB_EXT)
	$(MAKE) -C examples test HYQ_LIB=$(CURDIR)/build/libhyq.$(SHLIB_EXT)

build/libhyq_core.a: $(CORE_OBJS)
	ar rcs $@ $^

build/libhyq_core.$(SHLIB_EXT): $(CORE_SRCS) include/hyq/core.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SHLIB_FLAGS) $(CORE_SRCS) -lm -o $@

build/test_core: $(CORE_SRCS) core/tests/test_core.c include/hyq/core.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(CORE_SRCS) core/tests/test_core.c -lm -o $@

build/test_core_ubsan: $(CORE_SRCS) core/tests/test_core.c include/hyq/core.h
	@mkdir -p build
	$(CC) $(UBSANFLAGS) $(CORE_SRCS) core/tests/test_core.c -lm -o $@

build/test_core_asan: $(CORE_SRCS) core/tests/test_core.c include/hyq/core.h
	@mkdir -p build
	$(CC) $(SANFLAGS) $(CORE_SRCS) core/tests/test_core.c -lm -o $@

# Verify every public header compiles cleanly under strict C99 AND C++17
build/header_check.stamp: include/hyq/core.h include/hyq/device.h include/hyq/opt.h include/hyq/compile.h include/hyq/sim.h include/hyq/alg.h include/hyq/cal.h include/hyq/qaoa.h
	@mkdir -p build
	@for h in include/hyq/*.h; do \
		$(CC) -std=c99 -pedantic -Wall -Wextra -Werror -Iinclude -fsyntax-only "$$h" || exit 1; \
		$(CXX) -std=c++17 -Wall -Wextra -Werror -Iinclude -x c++-header -fsyntax-only "$$h" || exit 1; \
	done
	@touch $@

test: all build/header_check.stamp build/test_core build/test_core_ubsan
	./build/test_core
	./build/test_core_ubsan
	$(PYTHON) core/tests/test_ctypes_parity.py build/libhyq_core.$(SHLIB_EXT)
	$(PYTHON) _tools/check_boundaries.py

test-ubsan: test

test-asan: all build/header_check.stamp build/test_core_asan
	MallocNanoZone=0 ./build/test_core_asan
	$(PYTHON) core/tests/test_ctypes_parity.py build/libhyq_core.$(SHLIB_EXT)
	$(PYTHON) _tools/check_boundaries.py

check-icm:
	$(PYTHON) -I _tools/links.py
	$(PYTHON) _tools/check_boundaries.py

clean:
	rm -rf build
