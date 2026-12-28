# examples/ - consumer-side callers of libhyq (public headers only).
#   make            build the C examples (-O2, strict C99)
#   make test       -O2 + UBSan (-fno-sanitize-recover=all) C examples, then the stdlib Python examples
#   make test-asan  ASan + UBSan C examples (laptops; Apple clang ASan is broken on Air, Trap #23)
#   make clean
# HYQ_LIB (from the root Makefile) points at build/libhyq.{dylib,so}; only its directory is used here.
CC      ?= cc
PYTHON  ?= python3
BUILD   := $(abspath ../build)
OUT     := build
WARN    := -std=c99 -pedantic -Wall -Wextra -Werror
INC     := -I../include
LINK    := -L$(BUILD) -lhyq -Wl,-rpath,$(BUILD) -lm
UBSAN   := -fsanitize=undefined -fno-sanitize-recover=all
ASAN    := -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
HDRS    := ../include/hyq/core.h ../include/hyq/alg.h ../include/hyq/opt.h ../include/hyq/gpu.h
BINS    := c_hydraulic_vqls c_molecule_vqe_skqd c_gpu_bench
PYS     := py_ourense_qkernel.py py_fault_tolerant_vqe.py py_gpu_quickstart.py py_gpu_all_algorithms.py vqa_optimizer_shootout.py dqe_cooling_demo.py cut_forge_workflows.py
RUNENV  := DYLD_LIBRARY_PATH="$(BUILD)" LD_LIBRARY_PATH="$(BUILD)"
HYQ_LSAN ?= $(if $(filter Darwin,$(shell uname -s)),0,1)
HAVE_CUDA := $(shell (command -v ldd >/dev/null 2>&1 && ldd $(BUILD)/libhyq.* 2>/dev/null | grep -q libcudart) && echo 1 || echo 0)
ASAN_OPTS := $(if $(filter 1,$(HAVE_CUDA)),detect_leaks=0:protect_shadow_gap=0,detect_leaks=$(HYQ_LSAN))

.PHONY: all test test-asan clean

all: $(BINS:%=$(OUT)/%)

$(OUT)/%: %.c $(HDRS)
	@mkdir -p $(OUT)
	$(CC) $(WARN) -O2 $(INC) $< -o $@ $(LINK)

$(OUT)/ubsan/%: %.c $(HDRS)
	@mkdir -p $(OUT)/ubsan
	$(CC) $(WARN) -O2 -g $(UBSAN) $(INC) $< -o $@ $(LINK)

$(OUT)/asan/%: %.c $(HDRS)
	@mkdir -p $(OUT)/asan
	$(CC) $(WARN) -O1 -g $(ASAN) $(INC) $< -o $@ $(LINK)

test: $(BINS:%=$(OUT)/ubsan/%)
	@set -e; for b in $(BINS); do echo "== $$b (O2 + UBSan)"; (cd .. && $(RUNENV) ./examples/$(OUT)/ubsan/$$b); done
	@set -e; for p in $(PYS); do echo "== $$p"; (cd .. && PYTHONPATH=py $(RUNENV) $(PYTHON) examples/$$p); done

test-asan: $(BINS:%=$(OUT)/asan/%)
	@set -e; for b in $(BINS); do echo "== $$b (ASan + UBSan)"; \
	  (cd .. && $(RUNENV) ASAN_OPTIONS=$(ASAN_OPTS) ./examples/$(OUT)/asan/$$b); done

clean:
	rm -rf $(OUT)
