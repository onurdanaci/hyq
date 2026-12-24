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

.PHONY: all test test-asan test-ubsan bench bench-superop bench-traj bench-traj-asan bench-traj-ubsan clean
all: $(BUILD)/libhyq_sim.a

$(BUILD)/libhyq_core.a:
	$(MAKE) -C $(ROOT) build/libhyq_core.a

$(BUILD)/hyq_sim.o: src/hyq_sim.cpp src/superop_2n.hpp src/trajectories.hpp $(HDRS)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -c src/hyq_sim.cpp -o $@

$(BUILD)/libhyq_sim.a: $(BUILD)/hyq_sim.o
	ar rcs $@ $^

$(BUILD)/test_sim.o: tests/test_sim.c $(HDRS)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -c tests/test_sim.c -o $@

$(BUILD)/test_sim: $(BUILD)/test_sim.o $(BUILD)/libhyq_sim.a $(BUILD)/libhyq_core.a
	$(CXX) $(OMP) $(BUILD)/test_sim.o $(BUILD)/libhyq_sim.a $(BUILD)/libhyq_core.a -lm -o $@

test: $(BUILD)/test_sim
	$(BUILD)/test_sim

# Sanitizer builds compile sim + core + test from source (no instrumented/uninstrumented mixing).
$(BUILD)/test_sim_asan: tests/test_sim.c src/hyq_sim.cpp src/superop_2n.hpp src/trajectories.hpp $(CORE_SRCS) $(HDRS)
	@mkdir -p $(BUILD)/san_asan
	$(CXX) -std=c++17 $(WARN) $(SANBASE) -fsanitize=address,undefined $(OMP) -I$(ROOT)/include -c src/hyq_sim.cpp -o $(BUILD)/san_asan/hyq_sim.o
	$(CC) -std=c99 $(WARN) $(SANBASE) -fsanitize=address,undefined -I$(ROOT)/include -c tests/test_sim.c -o $(BUILD)/san_asan/test_sim.o
	$(CC) -std=c99 $(WARN) $(SANBASE) -fsanitize=address,undefined -I$(ROOT)/include -c $(ROOT)/core/src/hyq_run.c -o $(BUILD)/san_asan/hyq_run.o
	$(CC) -std=c99 $(WARN) $(SANBASE) -fsanitize=address,undefined -I$(ROOT)/include -c $(ROOT)/core/src/ref_sim.c -o $(BUILD)/san_asan/ref_sim.o
	$(CC) -std=c99 $(WARN) $(SANBASE) -fsanitize=address,undefined -I$(ROOT)/include -c $(ROOT)/core/src/wrappers.c -o $(BUILD)/san_asan/wrappers.o
	$(CXX) -fsanitize=address,undefined $(OMP) $(BUILD)/san_asan/*.o -lm -o $@

test-asan: $(BUILD)/test_sim_asan
	$(BUILD)/test_sim_asan

$(BUILD)/test_sim_ubsan: tests/test_sim.c src/hyq_sim.cpp src/superop_2n.hpp src/trajectories.hpp $(CORE_SRCS) $(HDRS)
	@mkdir -p $(BUILD)/san_ubsan
	$(CXX) -std=c++17 $(WARN) $(SANBASE) -fsanitize=undefined $(OMP) -I$(ROOT)/include -c src/hyq_sim.cpp -o $(BUILD)/san_ubsan/hyq_sim.o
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
	$(CXX) -fsanitize=address,undefined $(OMP) $(BUILD)/san_bench/bench_traj_asan.o $(BUILD)/san_asan/hyq_sim.o $(BUILD)/san_asan/hyq_run.o $(BUILD)/san_asan/ref_sim.o $(BUILD)/san_asan/wrappers.o -lm -o $@

bench-traj-asan: $(BUILD)/bench_traj_asan
	$(BUILD)/bench_traj_asan

$(BUILD)/bench_traj_ubsan: tests/bench_traj.c $(BUILD)/test_sim_ubsan
	@mkdir -p $(BUILD)/san_bench
	$(CC) -std=c99 $(WARN) $(SANBASE) -fsanitize=undefined -I$(ROOT)/include -c tests/bench_traj.c -o $(BUILD)/san_bench/bench_traj_ubsan.o
	$(CXX) -fsanitize=undefined $(OMP) $(BUILD)/san_bench/bench_traj_ubsan.o $(BUILD)/san_ubsan/hyq_sim.o $(BUILD)/san_ubsan/hyq_run.o $(BUILD)/san_ubsan/ref_sim.o $(BUILD)/san_ubsan/wrappers.o -lm -o $@

bench-traj-ubsan: $(BUILD)/bench_traj_ubsan
	$(BUILD)/bench_traj_ubsan

clean:
	rm -f $(BUILD)/hyq_sim.o $(BUILD)/libhyq_sim.a $(BUILD)/test_sim.o $(BUILD)/test_sim $(BUILD)/test_sim_asan $(BUILD)/test_sim_ubsan $(BUILD)/bench_sim $(BUILD)/bench_sim.o $(BUILD)/bench_superop $(BUILD)/bench_superop.o
	rm -f $(BUILD)/bench_traj $(BUILD)/bench_traj.o $(BUILD)/bench_traj_asan $(BUILD)/bench_traj_ubsan $(BUILD)/san_bench/*.o
	rm -f $(BUILD)/san_asan/*.o $(BUILD)/san_ubsan/*.o
