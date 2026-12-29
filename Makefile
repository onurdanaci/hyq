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

# r021a CUDA backend: nvcc auto-probe (HYQ_CUDA=auto|1|0); without CUDA libhyq links the CPU stub sim/src/gpu_stub.c
NVCC     ?= $(shell command -v nvcc 2>/dev/null || ([ -x /usr/local/cuda/bin/nvcc ] && echo /usr/local/cuda/bin/nvcc))
HYQ_CUDA ?= auto
CUDA_ARCH ?= -arch=sm_86
ifeq ($(HYQ_CUDA),auto)
  USE_CUDA := $(if $(strip $(NVCC)),1,0)
else ifeq ($(HYQ_CUDA),1)
  USE_CUDA := 1
else
  USE_CUDA := 0
endif
CUDA_HOME   ?= $(patsubst %/bin/nvcc,%,$(NVCC))
CUDA_LIBDIR ?= $(CUDA_HOME)/lib64
GPU_HDRS := include/hyq/gpu.h sim/src/sim_gpu_iface.h
ifeq ($(USE_CUDA),1)
  GPU_OBJ  := build/shlib_sim_src_gpu_kernels.o
  GPU_LIBS := -L$(CUDA_LIBDIR) -Wl,-rpath,$(CUDA_LIBDIR) -lcudart
else
  GPU_OBJ  := build/shlib_sim_src_gpu_stub.o
  GPU_LIBS :=
endif

QISKIT_C_ROOT ?=
ifneq ($(QISKIT_C_ROOT),)
  ifneq ($(wildcard $(QISKIT_C_ROOT)/include/qiskit.h),)
    QK_CFLAGS := -DHYQ_HAVE_QISKIT_C=1 -I$(QISKIT_C_ROOT)/include
    QK_LIBS   := -L$(QISKIT_C_ROOT)/lib -lqiskit -Wl,-rpath,$(QISKIT_C_ROOT)/lib
  endif
endif

CORE_SRCS := core/src/hyq_run.c core/src/ref_sim.c core/src/wrappers.c
CORE_OBJS := $(patsubst core/src/%.c,build/%.o,$(CORE_SRCS))

UNIFIED_C_SRCS := $(CORE_SRCS) opt/src/hyq_opt.c opt/src/cmaes_cobyla.c opt/src/grad_opt.c opt/src/dfree_opt.c \
                  alg/src/vqls.c alg/src/vqe.c alg/src/skqd.c alg/src/rtqkls.c alg/src/hhl.c alg/src/qkernel.c alg/src/qaoa.c \
                  alg/src/shadows.c alg/src/primitives.c alg/src/ansatz.c alg/src/qkernel_ext.c alg/src/qse.c alg/src/vqd.c alg/src/qng_varqite.c alg/src/shadow_adapt.c alg/src/psr_grad.c alg/src/qnspsa_rotosolve.c alg/src/dqe.c alg/src/cut.c alg/src/forge.c \
                  cal/src/cal_math.c cal/src/cal_parse.c cal/src/cal_cache.c
UNIFIED_C_OBJS := $(patsubst %.c,build/shlib_%.o,$(subst /,_,$(UNIFIED_C_SRCS)))
UNIFIED_ALL_OBJS := $(UNIFIED_C_OBJS) build/shlib_compile_src_hyq_compile.o build/shlib_sim_src_hyq_sim.o $(GPU_OBJ)

.PHONY: all test test-ubsan test-asan test-py test-cal test-qaoa test-shadows test-primitives test-ansatz test-excited test-adaptive test-grad test-dqe test-cut test-optimizers test-draw test-acceptance test-examples test-gpu bench-gpu test-gpu-memcheck check-icm clean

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
build/shlib_alg_src_shadows.o: include/hyq/shadows.h include/hyq/core.h
build/shlib_alg_src_primitives.o: include/hyq/primitives.h include/hyq/core.h
build/shlib_alg_src_ansatz.o: include/hyq/ansatz.h include/hyq/primitives.h include/hyq/shadows.h include/hyq/alg.h include/hyq/core.h
build/shlib_alg_src_qkernel_ext.o: include/hyq/ansatz.h include/hyq/primitives.h include/hyq/shadows.h include/hyq/alg.h alg/src/qk_internal.h
build/shlib_alg_src_qkernel.o: alg/src/qk_internal.h
build/shlib_alg_src_vqls.o: include/hyq/ansatz.h
build/shlib_alg_src_qse.o build/shlib_alg_src_vqd.o: include/hyq/excited.h include/hyq/primitives.h include/hyq/opt.h include/hyq/core.h alg/src/ex_internal.h
build/shlib_alg_src_qng_varqite.o build/shlib_alg_src_shadow_adapt.o: include/hyq/adaptive.h include/hyq/alg.h include/hyq/shadows.h include/hyq/primitives.h include/hyq/opt.h include/hyq/core.h alg/src/ex_internal.h alg/src/adaptive_internal.h
build/shlib_alg_src_psr_grad.o build/shlib_alg_src_qnspsa_rotosolve.o build/shlib_alg_src_vqd.o build/shlib_alg_src_shadow_adapt.o: include/hyq/grad.h include/hyq/opt_ext.h alg/src/grad_internal.h alg/src/ex_internal.h include/hyq/primitives.h include/hyq/opt.h include/hyq/core.h
build/shlib_alg_src_dqe.o: include/hyq/dqe.h include/hyq/primitives.h include/hyq/core.h include/hyq/grad.h alg/src/grad_internal.h alg/src/ex_internal.h
build/shlib_alg_src_cut.o build/shlib_alg_src_forge.o: include/hyq/cut.h include/hyq/primitives.h include/hyq/core.h include/hyq/grad.h alg/src/cut_internal.h alg/src/grad_internal.h

build/shlib_compile_src_hyq_compile.o: compile/src/hyq_compile.c
	@mkdir -p build
	$(CC) $(SHLIB_CFLAGS) $(QK_CFLAGS) -c compile/src/hyq_compile.c -o $@

build/shlib_sim_src_hyq_sim.o: sim/src/hyq_sim.cpp $(wildcard sim/src/*.hpp) $(GPU_HDRS)
	@mkdir -p build
	$(CXX) $(SHLIB_CXXFLAGS) -DHYQ_SIM_GPU_GLUE=1 -c sim/src/hyq_sim.cpp -o $@

build/shlib_sim_src_gpu_stub.o: sim/src/gpu_stub.c $(GPU_HDRS)
	@mkdir -p build
	$(CC) $(SHLIB_CFLAGS) -c sim/src/gpu_stub.c -o $@

build/shlib_sim_src_gpu_kernels.o: sim/src/gpu_kernels.cu $(GPU_HDRS)
	@mkdir -p build
	$(NVCC) -std=c++17 -O3 $(CUDA_ARCH) -Xcompiler -fPIC,-Wall,-Wextra -Iinclude -c sim/src/gpu_kernels.cu -o $@

build/libhyq.$(SHLIB_EXT): $(UNIFIED_ALL_OBJS)
	$(CXX) $(SHLIB_FLAGS) $(OMP) $(UNIFIED_ALL_OBJS) $(QK_LIBS) $(GPU_LIBS) -lm -o $@

# r021a GPU gates: C engine checks (sim/tests/test_gpu.c), then the Python stack on the GPU backends
test-gpu: build/libhyq.$(SHLIB_EXT)
	$(MAKE) -C sim test-gpu
	PYTHONPATH=py HYQ_LIB=$(CURDIR)/build/libhyq.$(SHLIB_EXT) $(PYTHON) py/tests/test_gpu.py

bench-gpu:
	$(MAKE) -C sim bench-gpu

test-gpu-memcheck:
	$(MAKE) -C sim test-gpu-memcheck

test-py: build/libhyq.$(SHLIB_EXT)
	PYTHONPATH=py HYQ_LIB=$(CURDIR)/build/libhyq.$(SHLIB_EXT) $(PYTHON) py/tests/test_py_bindings.py

# r015 calibration parser + pre-fused noisy-gate cache: C kill gates, then the Python wrapper
test-cal: build/libhyq.$(SHLIB_EXT)
	$(MAKE) -C cal test
	PYTHONPATH=py HYQ_LIB=$(CURDIR)/build/libhyq.$(SHLIB_EXT) $(PYTHON) py/tests/test_cal.py

test-qaoa: build/libhyq.$(SHLIB_EXT)
	$(MAKE) -C alg test-qaoa
	PYTHONPATH=py HYQ_LIB=$(CURDIR)/build/libhyq.$(SHLIB_EXT) $(PYTHON) py/tests/test_qaoa.py

# r022a classical shadows + Hadamard / SWAP primitives: C kill gates (alg/tests), then the Python wrappers
test-shadows: build/libhyq.$(SHLIB_EXT)
	$(MAKE) -C alg test-shadows
	PYTHONPATH=py HYQ_LIB=$(CURDIR)/build/libhyq.$(SHLIB_EXT) $(PYTHON) py/tests/test_shadows.py

test-primitives: build/libhyq.$(SHLIB_EXT)
	$(MAKE) -C alg test-primitives
	PYTHONPATH=py HYQ_LIB=$(CURDIR)/build/libhyq.$(SHLIB_EXT) $(PYTHON) py/tests/test_primitives.py

# r022b ansatz / feature-map / extended-kernel library: C kill gates, then the Python wrappers
test-ansatz: build/libhyq.$(SHLIB_EXT)
	$(MAKE) -C alg test-ansatz
	PYTHONPATH=py HYQ_LIB=$(CURDIR)/build/libhyq.$(SHLIB_EXT) $(PYTHON) py/tests/test_ansatz.py

# r023b excited states (GEVP, QSE, NO-QKD, VQD, SSVQE): C kill gate, then the Python wrappers
test-excited: build/libhyq.$(SHLIB_EXT)
	$(MAKE) -C alg test-excited
	PYTHONPATH=py HYQ_LIB=$(CURDIR)/build/libhyq.$(SHLIB_EXT) $(PYTHON) py/tests/test_excited.py

# r023c QNG / VarQITE / shadow-pool ADAPT-VQE: C kill gate, then the Python wrappers
test-adaptive: build/libhyq.$(SHLIB_EXT)
	$(MAKE) -C alg test-adaptive
	PYTHONPATH=py HYQ_LIB=$(CURDIR)/build/libhyq.$(SHLIB_EXT) $(PYTHON) py/tests/test_adaptive.py

# r025b: PSR gradients, Rotosolve, QN-SPSA (C kill gate; Python bindings arrive in r025c)
test-grad: build/libhyq.$(SHLIB_EXT)
	$(MAKE) -C alg test-grad

# r026a: DQE kill gates on the reference oracle (the engine tier, G5, is py/tests/test_dqe.py from r026b)
test-dqe: build/libhyq.$(SHLIB_EXT)
	$(MAKE) -C alg test-dqe

# r027a: multi-cut circuit cutting & entanglement forging C kill gates on the reference oracle
test-cut: build/libhyq.$(SHLIB_EXT)
	$(MAKE) -C alg test-cut

# r025c: Python bindings for opt_ext.h / grad.h (layouts, lifetimes, C == Python loop, CPU / GPU algorithm matrix)
test-optimizers: build/libhyq.$(SHLIB_EXT)
	PYTHONPATH=py HYQ_LIB=$(CURDIR)/build/libhyq.$(SHLIB_EXT) $(PYTHON) py/tests/test_optimizers.py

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
build/header_check.stamp: include/hyq/core.h include/hyq/device.h include/hyq/opt.h include/hyq/compile.h include/hyq/sim.h include/hyq/alg.h include/hyq/cal.h include/hyq/qaoa.h include/hyq/gpu.h include/hyq/shadows.h include/hyq/primitives.h include/hyq/ansatz.h include/hyq/excited.h include/hyq/adaptive.h include/hyq/opt_ext.h include/hyq/grad.h include/hyq/dqe.h include/hyq/cut.h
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

# ---- sibling qising library (r024a; QISING_ABI = 1, independent of libhyq) ----
# `make qising` builds libqising (it is not part of `all`, which stays libhyq
# only); HYQ_CUDA=1, or nvcc auto-detection, selects its CUDA backends, and
# test-qising forwards the same USE_CUDA (Carbon r024c RA-C8). The sanitizer
# variants (test-qising-ubsan / -asan) always link the CPU stub.
.PHONY: qising test-qising test-qising-ubsan test-qising-asan qising-header-check test-qising-cuda test-qising-coexist test-qising-py
qising:
	$(MAKE) -C ising all USE_CUDA=$(USE_CUDA)
test-qising-cuda:
	$(MAKE) -C ising test-cuda USE_CUDA=1
# libhyq GpuNoiselessSim and libqising CUDA_DSB concurrently in one process (dlopen only)
test-qising-coexist: build/libhyq.$(SHLIB_EXT)
	$(MAKE) -C ising test-coexist USE_CUDA=$(USE_CUDA) HYQ_LIB=$(abspath build/libhyq.$(SHLIB_EXT))
test-qising:
	$(MAKE) -C ising test USE_CUDA=$(USE_CUDA)
test-qising-ubsan:
	$(MAKE) -C ising test-ubsan
test-qising-asan:
	$(MAKE) -C ising test-asan
# r024d: py/qising (stdlib-only ctypes) gates
test-qising-py:
	$(MAKE) -C ising test-py PYTHON=$(PYTHON)
# strict C99 + C++17 syntax check of include/qising/*.h
qising-header-check:
	$(MAKE) -C ising header-check

# ---- Phase 18 onboarding & offline docs portal (r028a; stdlib-only tools, no C build needed) ----
.PHONY: doctor docs-build docs-serve docs-check
doctor:
	$(PYTHON) _tools/hyq_doctor.py

docs-build:
	$(PYTHON) -I _tools/hyq_portal.py build --out build/portal --reproducible

docs-serve:
	$(PYTHON) -I _tools/hyq_portal.py serve --dir build/portal --host 127.0.0.1 --port 8765

docs-check: check-icm
	$(PYTHON) -I _tools/hyq_portal.py check --strict
