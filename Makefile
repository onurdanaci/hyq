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

CORE_SRCS := core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c
CORE_OBJS := $(patsubst core/src/%.c,build/%.o,$(CORE_SRCS))

.PHONY: all test test-ubsan test-asan check-icm clean

all: build/libhyq_core.a build/libhyq_core.$(SHLIB_EXT)

build/%.o: core/src/%.c include/hyq/core.h
	@mkdir -p build
	$(CC) $(CFLAGS) -c $< -o $@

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
build/header_check.stamp: include/hyq/core.h include/hyq/device.h include/hyq/opt.h include/hyq/compile.h include/hyq/sim.h include/hyq/alg.h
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
