# sim/Makefile - libhyq_sim (r003). Run from repo root: make -C sim test | test-asan | test-ubsan | bench
# C++17 library (PTM_PAULI / SUPEROP_2N / DENSITY_MAT / NATIVE_SV), C99 tests linked with $(CXX). OpenMP is probed:
# -fopenmp is used when the compiler accepts it (gcc), otherwise a 1-thread build (Apple clang).
CC       ?= clang
CXX      ?= clang++
ROOT     := ..
BUILD    := $(ROOT)/build
WARN     := -pedantic -Wall -Wextra -Werror
OMP      := $(shell printf 'int main(){return 0;}' | $(CXX) -fopenmp -x c++ - -o /dev/null >/dev/null 2>&1 && echo -fopenmp)
CXXFLAGS := -std=c++17 $(WARN) -O3 $(OMP) -I$(ROOT)/include
CFLAGS   := -std=c99 $(WARN) -O2 -I$(ROOT)/include
SANBASE  := -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all
CORE_SRCS := $(ROOT)/core/src/hyq_run.c $(ROOT)/core/src/ref_sim.c $(ROOT)/core/src/wrappers.c
HDRS     := $(ROOT)/include/hyq/core.h $(ROOT)/include/hyq/device.h $(ROOT)/include/hyq/sim.h
# r021a CUDA backend: nvcc is auto-probed (HYQ_CUDA=auto|1|0). libhyq_sim.a always carries the CPU stub
# (src/gpu_stub.c), so test / bench / sanitizer builds never need CUDA; test-gpu and bench-gpu link the device engine
# (src/gpu_kernels.cu) when nvcc is available.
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
NVCCFLAGS := -std=c++17 -O3 $(CUDA_ARCH) -Xcompiler -Wall,-Wextra -I$(ROOT)/include
CUDA_LIBS := -L$(CUDA_LIBDIR) -Wl,-rpath,$(CUDA_LIBDIR) -lcudart
GPU_HDRS := $(ROOT)/include/hyq/gpu.h src/sim_gpu_iface.h
COMPUTE_SANITIZER ?= /usr/local/cuda/bin/compute-sanitizer

.PHONY: all test test-asan test-ubsan bench bench-superop bench-traj bench-traj-asan bench-traj-ubsan test-gpu bench-gpu test-gpu-memcheck clean
all: $(BUILD)/libhyq_sim.a

$(BUILD)/libhyq_core.a:
	$(MAKE) -C $(ROOT) build/libhyq_core.a

$(BUILD)/hyq_sim.o: src/hyq_sim.cpp src/superop_2n.hpp src/trajectories.hpp $(HDRS) $(GPU_HDRS)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -DHYQ_SIM_GPU_GLUE=1 -c src/hyq_sim.cpp -o $@

$(BUILD)/gpu_stub.o: src/gpu_stub.c $(GPU_HDRS) $(HDRS)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -c src/gpu_stub.c -o $@

$(BUILD)/gpu_kernels.o: src/gpu_kernels.cu $(GPU_HDRS) $(HDRS)
	@mkdir -p $(BUILD)
	$(NVCC) $(NVCCFLAGS) -c src/gpu_kernels.cu -o $@

$(BUILD)/libhyq_sim.a: $(BUILD)/hyq_sim.o $(BUILD)/gpu_stub.o
	ar rcs $@ $^

$(BUILD)/test_sim.o: tests/test_sim.c $(HDRS)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -c tests/test_sim.c -o $@

$(BUILD)/test_sim: $(BUILD)/test_sim.o $(BUILD)/libhyq_sim.a $(BUILD)/libhyq_core.a
	$(CXX) $(OMP) $(BUILD)/test_sim.o $(BUILD)/libhyq_sim.a $(BUILD)/libhyq_core.a -lm -o $@

test: $(BUILD)/test_sim
	$(BUILD)/test_sim

# Sanitizer builds compile sim + core + test from source (no instrumented/uninstrumented mixing).
$(BUILD)/test_sim_asan: tests/test_sim.c src/hyq_sim.cpp src/superop_2n.hpp src/trajectories.hpp src/gpu_stub.c $(GPU_HDRS) $(CORE_SRCS) $(HDRS)
	@mkdir -p $(BUILD)/san_asan
	$(CXX) -std=c++17 $(WARN) $(SANBASE) -fsanitize=address,undefined $(OMP) -I$(ROOT)/include -DHYQ_SIM_GPU_GLUE=1 -c src/hyq_sim.cpp -o $(BUILD)/san_asan/hyq_sim.o
	$(CC) -std=c99 $(WARN) $(SANBASE) -fsanitize=address,undefined -I$(ROOT)/include -c src/gpu_stub.c -o $(BUILD)/san_asan/gpu_stub.o
	$(CC) -std=c99 $(WARN) $(SANBASE) -fsanitize=address,undefined -I$(ROOT)/include -c tests/test_sim.c -o $(BUILD)/san_asan/test_sim.o
	$(CC) -std=c99 $(WARN) $(SANBASE) -fsanitize=address,undefined -I$(ROOT)/include -c $(ROOT)/core/src/hyq_run.c -o $(BUILD)/san_asan/hyq_run.o
	$(CC) -std=c99 $(WARN) $(SANBASE) -fsanitize=address,undefined -I$(ROOT)/include -c $(ROOT)/core/src/ref_sim.c -o $(BUILD)/san_asan/ref_sim.o
	$(CC) -std=c99 $(WARN) $(SANBASE) -fsanitize=address,undefined -I$(ROOT)/include -c $(ROOT)/core/src/wrappers.c -o $(BUILD)/san_asan/wrappers.o
	$(CXX) -fsanitize=address,undefined $(OMP) $(BUILD)/san_asan/*.o -lm -o $@

test-asan: $(BUILD)/test_sim_asan
	$(BUILD)/test_sim_asan

$(BUILD)/test_sim_ubsan: tests/test_sim.c src/hyq_sim.cpp src/superop_2n.hpp src/trajectories.hpp src/gpu_stub.c $(GPU_HDRS) $(CORE_SRCS) $(HDRS)
	@mkdir -p $(BUILD)/san_ubsan
	$(CXX) -std=c++17 $(WARN) $(SANBASE) -fsanitize=undefined $(OMP) -I$(ROOT)/include -DHYQ_SIM_GPU_GLUE=1 -c src/hyq_sim.cpp -o $(BUILD)/san_ubsan/hyq_sim.o
	$(CC) -std=c99 $(WARN) $(SANBASE) -fsanitize=undefined -I$(ROOT)/include -c src/gpu_stub.c -o $(BUILD)/san_ubsan/gpu_stub.o
	$(CC) -std=c99 $(WARN) $(SANBASE) -fsanitize=undefined -I$(ROOT)/include -c tests/test_sim.c -o $(BUILD)/san_ubsan/test_sim.o
	$(CC) -std=c99 $(WARN) $(SANBASE) -fsanitize=undefined -I$(ROOT)/include -c $(ROOT)/core/src/hyq_run.c -o $(BUILD)/san_ubsan/hyq_run.o
	$(CC) -std=c99 $(WARN) $(SANBASE) -fsanitize=undefined -I$(ROOT)/include -c $(ROOT)/core/src/ref_sim.c -o $(BUILD)/san_ubsan/ref_sim.o
	$(CC) -std=c99 $(WARN) $(SANBASE) -fsanitize=undefined -I$(ROOT)/include -c $(ROOT)/core/src/wrappers.c -o $(BUILD)/san_ubsan/wrappers.o
	$(CXX) -fsanitize=undefined $(OMP) $(BUILD)/san_ubsan/*.o -lm -o $@

test-ubsan: $(BUILD)/test_sim_ubsan
	$(BUILD)/test_sim_ubsan

$(BUILD)/bench_sim: tests/bench_sim.c $(BUILD)/libhyq_sim.a $(BUILD)/libhyq_core.a $(HDRS)
	$(CC) $(CFLAGS) -c tests/bench_sim.c -o $(BUILD)/bench_sim.o
	$(CXX) $(OMP) $(BUILD)/bench_sim.o $(BUILD)/libhyq_sim.a $(BUILD)/libhyq_core.a -lm -o $@

bench: $(BUILD)/bench_sim
	$(BUILD)/bench_sim

# r013 SUPEROP_2N performance kill gates (10Q speedup vs DENSITY_MAT, 12Q fold scaling): optimized build only
$(BUILD)/bench_superop: tests/bench_superop.c $(BUILD)/libhyq_sim.a $(BUILD)/libhyq_core.a $(HDRS)
	$(CC) $(CFLAGS) -c tests/bench_superop.c -o $(BUILD)/bench_superop.o
	$(CXX) $(OMP) $(BUILD)/bench_superop.o $(BUILD)/libhyq_sim.a $(BUILD)/libhyq_core.a -lm -o $@

bench-superop: $(BUILD)/bench_superop
	$(BUILD)/bench_superop

# r014 TRAJECTORIES 18Q execution gate (< 2.0 s for 128 trajectories): optimized and sanitizer builds
$(BUILD)/bench_traj: tests/bench_traj.c $(BUILD)/libhyq_sim.a $(BUILD)/libhyq_core.a $(HDRS)
	$(CC) $(CFLAGS) -c tests/bench_traj.c -o $(BUILD)/bench_traj.o
	$(CXX) $(OMP) $(BUILD)/bench_traj.o $(BUILD)/libhyq_sim.a $(BUILD)/libhyq_core.a -lm -o $@

bench-traj: $(BUILD)/bench_traj
	$(BUILD)/bench_traj

$(BUILD)/bench_traj_asan: tests/bench_traj.c $(BUILD)/test_sim_asan
	@mkdir -p $(BUILD)/san_bench
	$(CC) -std=c99 $(WARN) $(SANBASE) -fsanitize=address,undefined -I$(ROOT)/include -c tests/bench_traj.c -o $(BUILD)/san_bench/bench_traj_asan.o
	$(CXX) -fsanitize=address,undefined $(OMP) $(BUILD)/san_bench/bench_traj_asan.o $(BUILD)/san_asan/hyq_sim.o $(BUILD)/san_asan/gpu_stub.o $(BUILD)/san_asan/hyq_run.o $(BUILD)/san_asan/ref_sim.o $(BUILD)/san_asan/wrappers.o -lm -o $@

bench-traj-asan: $(BUILD)/bench_traj_asan
	$(BUILD)/bench_traj_asan

$(BUILD)/bench_traj_ubsan: tests/bench_traj.c $(BUILD)/test_sim_ubsan
	@mkdir -p $(BUILD)/san_bench
	$(CC) -std=c99 $(WARN) $(SANBASE) -fsanitize=undefined -I$(ROOT)/include -c tests/bench_traj.c -o $(BUILD)/san_bench/bench_traj_ubsan.o
	$(CXX) -fsanitize=undefined $(OMP) $(BUILD)/san_bench/bench_traj_ubsan.o $(BUILD)/san_ubsan/hyq_sim.o $(BUILD)/san_ubsan/gpu_stub.o $(BUILD)/san_ubsan/hyq_run.o $(BUILD)/san_ubsan/ref_sim.o $(BUILD)/san_ubsan/wrappers.o -lm -o $@

bench-traj-ubsan: $(BUILD)/bench_traj_ubsan
	$(BUILD)/bench_traj_ubsan

# r021a GPU kill gates (G2-G5): CUDA build on a CUDA host, else the CPU-stub portability checks only
ifeq ($(USE_CUDA),1)
GPU_LINK_OBJS := $(BUILD)/hyq_sim.o $(BUILD)/gpu_kernels.o $(BUILD)/libhyq_core.a
GPU_LINK_LIBS := $(CUDA_LIBS)
else
GPU_LINK_OBJS := $(BUILD)/libhyq_sim.a $(BUILD)/libhyq_core.a
GPU_LINK_LIBS :=
endif

$(BUILD)/test_gpu: tests/test_gpu.c $(GPU_LINK_OBJS) $(HDRS) $(GPU_HDRS)
	$(CC) $(CFLAGS) -c tests/test_gpu.c -o $(BUILD)/test_gpu.o
	$(CXX) $(OMP) $(BUILD)/test_gpu.o $(GPU_LINK_OBJS) $(GPU_LINK_LIBS) -lm -o $@

test-gpu: $(BUILD)/test_gpu
	$(BUILD)/test_gpu

$(BUILD)/bench_gpu: tests/bench_gpu.c $(GPU_LINK_OBJS) $(HDRS) $(GPU_HDRS)
	$(CC) $(CFLAGS) -c tests/bench_gpu.c -o $(BUILD)/bench_gpu.o
	$(CXX) $(OMP) $(BUILD)/bench_gpu.o $(GPU_LINK_OBJS) $(GPU_LINK_LIBS) -lm -o $@

bench-gpu: $(BUILD)/bench_gpu
	$(BUILD)/bench_gpu

# compute-sanitizer memcheck over all four device engines (reduced sizes: memcheck is ~100x slower)
test-gpu-memcheck: $(BUILD)/test_gpu
	$(COMPUTE_SANITIZER) --tool memcheck --leak-check full --error-exitcode 1 $(BUILD)/test_gpu memcheck

clean:
	rm -f $(BUILD)/test_gpu $(BUILD)/test_gpu.o $(BUILD)/bench_gpu $(BUILD)/bench_gpu.o $(BUILD)/gpu_stub.o $(BUILD)/gpu_kernels.o
	rm -f $(BUILD)/hyq_sim.o $(BUILD)/libhyq_sim.a $(BUILD)/test_sim.o $(BUILD)/test_sim $(BUILD)/test_sim_asan $(BUILD)/test_sim_ubsan $(BUILD)/bench_sim $(BUILD)/bench_sim.o $(BUILD)/bench_superop $(BUILD)/bench_superop.o
	rm -f $(BUILD)/bench_traj $(BUILD)/bench_traj.o $(BUILD)/bench_traj_asan $(BUILD)/bench_traj_ubsan $(BUILD)/san_bench/*.o
	rm -f $(BUILD)/san_asan/*.o $(BUILD)/san_ubsan/*.o
