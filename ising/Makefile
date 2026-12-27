# Standalone build of the sibling qising library (QISING_ABI = 1).
# Zero link or header dependency on libhyq.
#
#   make -C ising               build ../build/libqising.{dylib,so}
#   make -C ising test          kill gates + OMP_NUM_THREADS 1/4/16 digest + exports + headers
#   make -C ising test-ubsan    UBSan build of library + tests
#   make -C ising test-asan     ASan + UBSan (+ LSan on Linux) build of library + tests
#   make -C ising test-cuda     USE_CUDA=1: CUDA kill gates on the device (laptop-01, sm_86)
#   make -C ising test-cuda-memcheck   compute-sanitizer memcheck (+ leak check), quick mode
#   make -C ising test-coexist  HYQ_LIB=../build/libhyq.so: dlopen libhyq + libqising, concurrent
#   USE_CUDA=0 (default) links the pure-C99 GPU stub; USE_CUDA=1 builds src/gpu_ising.cu with
#   nvcc ($(CUDA_ARCH)) and links cuSPARSE, cuBLAS and the CUDA runtime.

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
NVCC      ?= $(shell command -v nvcc 2>/dev/null || ([ -x /usr/local/cuda/bin/nvcc ] && echo /usr/local/cuda/bin/nvcc))
CUDA_ARCH ?= -arch=sm_86
CUDA_HOME ?= $(patsubst %/bin/nvcc,%,$(NVCC))
CUDA_LIBDIR ?= $(CUDA_HOME)/lib64
OMP ?= $(shell printf 'int main(){return 0;}' | $(CXX) -fopenmp -x c++ - -o /dev/null >/dev/null 2>&1 && echo -fopenmp)

INC      := -I$(ROOT)/include -Isrc
CSTD     := -std=c99 -pedantic -Wall -Wextra -Werror
CXXSTD   := -std=c++17 -pedantic -Wall -Wextra -Werror
OPT      ?= -O2
PIC      := -fPIC -fvisibility=hidden

LIB_CXX  := src/bqm_hubo.cpp src/presolve_qpbo.cpp src/samplers_cpu.cpp \
            src/krylov_ref.cpp src/linsolver.cpp src/discrete_ls.cpp src/lns.cpp \
            src/minorminer_embed.cpp
LIB_C    := src/gpu_stub.c
CUDA_SRC := src/gpu_ising.cu
HDRS     := $(ROOT)/include/qising/core.h $(ROOT)/include/qising/solvers.h \
            src/qising_internal.hpp src/qising_gpu_iface.h src/solvers_internal.hpp
TEST_SRC := tests/test_ising_core.c
SOLV_SRC := tests/test_ising_solvers.c
CUDA_TSRC := tests/test_ising_cuda.c
COEX_SRC := tests/test_coexist_hyq_qising.c
EMB_SRC  := tests/test_ising_embed.c

LIB      := $(BUILD)/libqising.$(SHLIB_EXT)
TEST_BIN := $(BUILD)/test_ising_core
SOLV_BIN := $(BUILD)/test_ising_solvers
CUDA_BIN := $(BUILD)/test_ising_cuda
COEX_BIN := $(BUILD)/test_coexist_hyq_qising
EMB_BIN  := $(BUILD)/test_ising_embed

UBSAN := -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all
ASAN  := -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all

.PHONY: all test test-ubsan test-asan header-check exports-check digest-check clean test-py lib-asan

all: $(LIB)

$(BUILD)/qising_obj/%.o: src/%.cpp $(HDRS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXSTD) $(OPT) $(PIC) $(OMP) $(INC) -c $< -o $@

$(BUILD)/qising_obj/%.o: src/%.c $(HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(CSTD) $(OPT) $(PIC) $(INC) -c $< -o $@

ifeq ($(USE_CUDA),1)
    GPU_OBJ   := $(BUILD)/qising_obj/gpu_ising.o
    GPU_LIBS  := -L$(CUDA_LIBDIR) -Wl,-rpath,$(CUDA_LIBDIR) -lcusparse -lcublas -lcudart
    TEST_DEFS := -DQISING_TEST_CUDA=1
    CUDA_INC  := -I$(CUDA_HOME)/include
else
    GPU_OBJ   := $(BUILD)/qising_obj/gpu_stub.o
    GPU_LIBS  :=
    TEST_DEFS :=
    CUDA_INC  :=
endif
MODE_STAMP := $(BUILD)/qising_obj/.use_cuda_$(USE_CUDA)

$(MODE_STAMP):
	@mkdir -p $(dir $@)
	@rm -f $(BUILD)/qising_obj/.use_cuda_*
	@touch $@

# nvcc: host code with hidden visibility; only the qising_* C ABI is exported
$(BUILD)/qising_obj/gpu_ising.o: $(CUDA_SRC) $(HDRS)
	@mkdir -p $(dir $@)
	$(NVCC) -std=c++17 -O3 $(CUDA_ARCH) -Xcompiler -fPIC,-fvisibility=hidden,-Wall,-Wextra -Werror all-warnings $(INC) -c $< -o $@

LIB_OBJS := $(patsubst src/%.cpp,$(BUILD)/qising_obj/%.o,$(LIB_CXX)) $(GPU_OBJ)

$(LIB): $(LIB_OBJS) src/qising.map $(MODE_STAMP)
	$(CXX) $(SHLIB_FLAGS) $(OMP) $(LIB_OBJS) -lm $(GPU_LIBS) -o $@

$(TEST_BIN): $(TEST_SRC) $(LIB) $(ROOT)/include/qising/core.h $(MODE_STAMP)
	$(CC) $(CSTD) $(OPT) $(TEST_DEFS) -I$(ROOT)/include $(TEST_SRC) -L$(BUILD) -lqising -lm -Wl,-rpath,$(abspath $(BUILD)) -o $@

$(SOLV_BIN): $(SOLV_SRC) $(LIB) $(ROOT)/include/qising/core.h $(ROOT)/include/qising/solvers.h $(MODE_STAMP)
	$(CC) $(CSTD) $(OPT) $(TEST_DEFS) -I$(ROOT)/include $(SOLV_SRC) -L$(BUILD) -lqising -lm -Wl,-rpath,$(abspath $(BUILD)) -o $@

$(EMB_BIN): $(EMB_SRC) $(LIB) $(ROOT)/include/qising/core.h $(ROOT)/include/qising/solvers.h $(MODE_STAMP)
	$(CC) $(CSTD) $(OPT) -I$(ROOT)/include $(EMB_SRC) -L$(BUILD) -lqising -lpthread -lm -Wl,-rpath,$(abspath $(BUILD)) -o $@

# CUDA gates link the library objects statically (reaches the hidden qisingi_* test hook)
$(CUDA_BIN): $(CUDA_TSRC) $(LIB_OBJS) $(HDRS) $(MODE_STAMP)
	$(CC) $(CSTD) $(OPT) $(TEST_DEFS) $(INC) $(CUDA_INC) -c $(CUDA_TSRC) -o $(BUILD)/qising_obj/test_ising_cuda.o
	$(CXX) $(OMP) $(BUILD)/qising_obj/test_ising_cuda.o $(LIB_OBJS) -lm $(GPU_LIBS) -o $@

# dlopen-only coexistence test: zero compile-time coupling to hyq or qising headers
$(COEX_BIN): $(COEX_SRC)
	$(CC) $(CSTD) $(OPT) -D_POSIX_C_SOURCE=200809L $(COEX_SRC) -ldl -lpthread -lm -o $@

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

test: $(TEST_BIN) $(SOLV_BIN) $(CUDA_BIN) $(EMB_BIN) header-check exports-check
	$(TEST_BIN)
	$(SOLV_BIN)
	$(CUDA_BIN)
	$(EMB_BIN)
	$(MAKE) --no-print-directory digest-check
	cd $(ROOT) && $(PYTHON) _tools/check_boundaries.py

test-cuda:
	@[ "$(USE_CUDA)" = 1 ] || { echo "test-cuda: run with USE_CUDA=1"; exit 1; }
	$(MAKE) --no-print-directory test USE_CUDA=1

test-cuda-memcheck: $(CUDA_BIN)
	@[ "$(USE_CUDA)" = 1 ] || { echo "test-cuda-memcheck: run with USE_CUDA=1"; exit 1; }
	QISING_CUDA_QUICK=1 $(CUDA_HOME)/bin/compute-sanitizer --tool memcheck --leak-check full --error-exitcode 9 $(CUDA_BIN)

HYQ_LIB ?= $(BUILD)/libhyq.so
test-coexist: $(COEX_BIN) $(LIB)
	$(COEX_BIN) $(abspath $(HYQ_LIB)) $(abspath $(LIB))

# Sanitizer variants compile library sources and each test into one executable.
# $(call san_rule,<variant>,<flags>,<test name>,<test source>)
define san_rule
$(BUILD)/$(3)_$(1): $(LIB_CXX) $(LIB_C) $(4) $(HDRS)
	@mkdir -p $(BUILD)/qising_$(1)
	$(CC) $(CSTD) $(2) $(INC) -c src/gpu_stub.c -o $(BUILD)/qising_$(1)/gpu_stub.o
	$(CC) $(CSTD) $(2) $(INC) -c $(4) -o $(BUILD)/qising_$(1)/$(3).o
	$(CXX) $(CXXSTD) $(2) $(OMP) $(INC) $(LIB_CXX) $(BUILD)/qising_$(1)/gpu_stub.o $(BUILD)/qising_$(1)/$(3).o -lpthread -lm -o $$@
endef
$(eval $(call san_rule,ubsan,$(UBSAN),test_ising_core,$(TEST_SRC)))
$(eval $(call san_rule,ubsan,$(UBSAN),test_ising_solvers,$(SOLV_SRC)))
$(eval $(call san_rule,asan,$(ASAN),test_ising_core,$(TEST_SRC)))
$(eval $(call san_rule,asan,$(ASAN),test_ising_solvers,$(SOLV_SRC)))
$(eval $(call san_rule,ubsan,$(UBSAN),test_ising_cuda,$(CUDA_TSRC)))
$(eval $(call san_rule,asan,$(ASAN),test_ising_cuda,$(CUDA_TSRC)))
$(eval $(call san_rule,ubsan,$(UBSAN),test_ising_embed,$(EMB_SRC)))
$(eval $(call san_rule,asan,$(ASAN),test_ising_embed,$(EMB_SRC)))

UBSAN_ENV := UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1
ASAN_ENV  := MallocNanoZone=0 ASAN_OPTIONS=detect_leaks=$(if $(filter Darwin,$(UNAME_S)),0,1):halt_on_error=1 $(UBSAN_ENV)

test-ubsan: $(BUILD)/test_ising_core_ubsan $(BUILD)/test_ising_solvers_ubsan $(BUILD)/test_ising_cuda_ubsan $(BUILD)/test_ising_embed_ubsan
	$(UBSAN_ENV) $(BUILD)/test_ising_core_ubsan
	$(UBSAN_ENV) $(BUILD)/test_ising_solvers_ubsan
	$(UBSAN_ENV) $(BUILD)/test_ising_cuda_ubsan
	$(UBSAN_ENV) $(BUILD)/test_ising_embed_ubsan

test-asan: $(BUILD)/test_ising_core_asan $(BUILD)/test_ising_solvers_asan $(BUILD)/test_ising_cuda_asan $(BUILD)/test_ising_embed_asan
	$(ASAN_ENV) $(BUILD)/test_ising_core_asan
	$(ASAN_ENV) $(BUILD)/test_ising_solvers_asan
	$(ASAN_ENV) $(BUILD)/test_ising_cuda_asan
	$(ASAN_ENV) $(BUILD)/test_ising_embed_asan

# r024d: Python layer (stdlib-only ctypes) against the regular library
PY_TEST := $(ROOT)/py/tests/test_qising.py
test-py: $(LIB)
	cd $(ROOT) && PYTHONPATH=py QISING_LIB=$(abspath $(LIB)) $(PYTHON) py/tests/test_qising.py

# ASan + UBSan shared library for py-ASan runs (LD_PRELOAD libasan on Linux,
# DYLD_INSERT_LIBRARIES the clang runtime into a non-SIP python on macOS)
ASAN_LIB := $(BUILD)/qising_pyasan/libqising.$(SHLIB_EXT)
lib-asan: $(ASAN_LIB)
$(ASAN_LIB): $(LIB_CXX) $(LIB_C) $(HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(CSTD) $(ASAN) -fPIC $(INC) -c src/gpu_stub.c -o $(dir $@)gpu_stub.o
	$(CXX) $(CXXSTD) $(ASAN) -fPIC -fvisibility=hidden $(OMP) $(INC) $(LIB_CXX) $(dir $@)gpu_stub.o $(SHLIB_FLAGS) -fsanitize=address,undefined -lm -o $@

clean:
	rm -rf $(BUILD)/qising_obj $(BUILD)/qising_ubsan $(BUILD)/qising_asan $(BUILD)/qising_pyasan \
	       $(LIB) $(TEST_BIN) $(SOLV_BIN) $(BUILD)/test_ising_core_ubsan $(BUILD)/test_ising_core_asan \
	       $(BUILD)/test_ising_solvers_ubsan $(BUILD)/test_ising_solvers_asan \
	       $(CUDA_BIN) $(COEX_BIN) $(BUILD)/test_ising_cuda_ubsan $(BUILD)/test_ising_cuda_asan \
	       $(EMB_BIN) $(BUILD)/test_ising_embed_ubsan $(BUILD)/test_ising_embed_asan
