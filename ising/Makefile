# Standalone build of the sibling qising library (QISING_ABI = 1).
# Zero link or header dependency on libhyq.
#
#   make -C ising               build ../build/libqising.{dylib,so}
#   make -C ising test          kill gates + OMP_NUM_THREADS 1/4/16 digest + exports + headers
#   make -C ising test-ubsan    UBSan build of library + tests
#   make -C ising test-asan     ASan + UBSan (+ LSan on Linux) build of library + tests
#   USE_CUDA=0 (default) links the pure-C99 GPU stub.

ROOT  := ..
BUILD := $(ROOT)/build
PYTHON ?= python3

UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
    SHLIB_EXT   := dylib
    SHLIB_FLAGS  = -dynamiclib -install_name @rpath/libqising.dylib -Wl,-exported_symbol,_qising_*
    NM_EXPORTS  := nm -gU
else
    SHLIB_EXT   := so
    SHLIB_FLAGS  = -shared -Wl,-soname,libqising.so -Wl,--version-script=src/qising.map
    NM_EXPORTS  := nm -D --defined-only
endif

USE_CUDA ?= 0
OMP ?= $(shell printf 'int main(){return 0;}' | $(CXX) -fopenmp -x c++ - -o /dev/null >/dev/null 2>&1 && echo -fopenmp)

INC      := -I$(ROOT)/include -Isrc
CSTD     := -std=c99 -pedantic -Wall -Wextra -Werror
CXXSTD   := -std=c++17 -pedantic -Wall -Wextra -Werror
OPT      ?= -O2
PIC      := -fPIC -fvisibility=hidden

LIB_CXX  := src/bqm_hubo.cpp src/presolve_qpbo.cpp src/samplers_cpu.cpp
LIB_C    := src/gpu_stub.c
HDRS     := $(ROOT)/include/qising/core.h src/qising_internal.hpp src/qising_gpu_iface.h
TEST_SRC := tests/test_ising_core.c

LIB      := $(BUILD)/libqising.$(SHLIB_EXT)
TEST_BIN := $(BUILD)/test_ising_core

UBSAN := -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all
ASAN  := -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all

.PHONY: all test test-ubsan test-asan header-check exports-check digest-check clean

all: $(LIB)

$(BUILD)/qising_obj/%.o: src/%.cpp $(HDRS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXSTD) $(OPT) $(PIC) $(OMP) $(INC) -c $< -o $@

$(BUILD)/qising_obj/%.o: src/%.c $(HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(CSTD) $(OPT) $(PIC) $(INC) -c $< -o $@

LIB_OBJS := $(patsubst src/%.cpp,$(BUILD)/qising_obj/%.o,$(LIB_CXX)) $(patsubst src/%.c,$(BUILD)/qising_obj/%.o,$(LIB_C))

$(LIB): $(LIB_OBJS) src/qising.map
	$(CXX) $(SHLIB_FLAGS) $(OMP) $(LIB_OBJS) -lm -o $@

$(TEST_BIN): $(TEST_SRC) $(LIB) $(ROOT)/include/qising/core.h
	$(CC) $(CSTD) $(OPT) -I$(ROOT)/include $(TEST_SRC) -L$(BUILD) -lqising -lm -Wl,-rpath,$(abspath $(BUILD)) -o $@

# Strict C99 and C++17 syntax check of every public qising header.
header-check:
	@for h in $(ROOT)/include/qising/*.h; do \
		$(CC) $(CSTD) -I$(ROOT)/include -fsyntax-only "$$h" || exit 1; \
		$(CXX) $(CXXSTD) -I$(ROOT)/include -x c++-header -fsyntax-only "$$h" || exit 1; \
	done
	@echo "header-check: include/qising/*.h clean under -std=c99 and -std=c++17"

# Only qising_* symbols may be exported. Every defined symbol type counts,
# including weak W/V template instantiations; the version node QISING_1 is allowed.
exports-check: $(LIB)
	@bad=$$($(NM_EXPORTS) $(LIB) | awk 'NF >= 3 {print $$3}' | sed 's/^_//; s/@.*//' | grep -v '^qising_' | grep -v '^QISING_1$$' || true); \
	if [ -n "$$bad" ]; then echo "exports-check: unexpected exported symbols:"; echo "$$bad"; exit 1; fi; \
	echo "exports-check: $$($(NM_EXPORTS) $(LIB) | awk 'NF >= 3' | grep -c qising_) exported symbols, all qising_*"

# Bitwise identical digests for OMP_NUM_THREADS = 1, 4, 16.
digest-check: $(TEST_BIN)
	@d=$$(for t in 1 4 16; do OMP_NUM_THREADS=$$t $(TEST_BIN) --digest || exit 1; done | sort -u); \
	echo "$$d"; [ $$(echo "$$d" | wc -l) -eq 1 ] || { echo "digest-check: thread-count dependence"; exit 1; }

test: $(TEST_BIN) header-check exports-check
	$(TEST_BIN)
	$(MAKE) --no-print-directory digest-check
	cd $(ROOT) && $(PYTHON) _tools/check_boundaries.py

# Sanitizer variants compile library sources and tests into one executable.
$(BUILD)/test_ising_core_ubsan: $(LIB_CXX) $(LIB_C) $(TEST_SRC) $(HDRS)
	@mkdir -p $(BUILD)/qising_ubsan
	$(CC) $(CSTD) $(UBSAN) $(INC) -c src/gpu_stub.c -o $(BUILD)/qising_ubsan/gpu_stub.o
	$(CC) $(CSTD) $(UBSAN) -I$(ROOT)/include -c $(TEST_SRC) -o $(BUILD)/qising_ubsan/test.o
	$(CXX) $(CXXSTD) $(UBSAN) $(OMP) $(INC) $(LIB_CXX) $(BUILD)/qising_ubsan/gpu_stub.o $(BUILD)/qising_ubsan/test.o -lm -o $@

$(BUILD)/test_ising_core_asan: $(LIB_CXX) $(LIB_C) $(TEST_SRC) $(HDRS)
	@mkdir -p $(BUILD)/qising_asan
	$(CC) $(CSTD) $(ASAN) $(INC) -c src/gpu_stub.c -o $(BUILD)/qising_asan/gpu_stub.o
	$(CC) $(CSTD) $(ASAN) -I$(ROOT)/include -c $(TEST_SRC) -o $(BUILD)/qising_asan/test.o
	$(CXX) $(CXXSTD) $(ASAN) $(OMP) $(INC) $(LIB_CXX) $(BUILD)/qising_asan/gpu_stub.o $(BUILD)/qising_asan/test.o -lm -o $@

test-ubsan: $(BUILD)/test_ising_core_ubsan
	UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 $(BUILD)/test_ising_core_ubsan

test-asan: $(BUILD)/test_ising_core_asan
	MallocNanoZone=0 ASAN_OPTIONS=detect_leaks=$(if $(filter Darwin,$(UNAME_S)),0,1):halt_on_error=1 \
	UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 $(BUILD)/test_ising_core_asan

clean:
	rm -rf $(BUILD)/qising_obj $(BUILD)/qising_ubsan $(BUILD)/qising_asan \
	       $(LIB) $(TEST_BIN) $(BUILD)/test_ising_core_ubsan $(BUILD)/test_ising_core_asan
