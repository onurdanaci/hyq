# cal/Makefile - libhyq_cal (r015): calibration parser + pre-fused noisy-gate cache. Run from the repo root:
#   make -C cal test | test-ubsan | test-asan     (asan = ASan + UBSan, plus LSan on Linux)
# The kill-gate test links cal + sim + core from source so sanitizer builds never mix instrumentation.
CC       ?= clang
CXX      ?= clang++
ROOT     := ..
BUILD    := $(ROOT)/build/cal
WARN     := -pedantic -Wall -Wextra -Werror
OMP      := $(shell printf 'int main(){return 0;}' | $(CXX) -fopenmp -x c++ - -o /dev/null >/dev/null 2>&1 && echo -fopenmp)
SANBASE  := -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all
comma    := ,
# LeakSanitizer ships with ASan on Linux only (Apple clang aborts on detect_leaks=1)
LEAKS    := $(if $(filter Linux,$(shell uname -s)),detect_leaks=1:,)
CAL_SRCS := src/cal_math.c src/cal_parse.c src/cal_cache.c
DEP_C    := $(ROOT)/core/src/hyq_run.c $(ROOT)/core/src/ref_sim.c $(ROOT)/core/src/wrappers.c
SIM_SRC  := $(ROOT)/sim/src/hyq_sim.cpp
HDRS     := $(wildcard $(ROOT)/include/hyq/*.h) src/cal_internal.h $(wildcard $(ROOT)/sim/src/*.hpp)
TMPDIR_T ?= $(BUILD)/tmp
T_OBJS   := hyq_sim.o cal_math.o cal_parse.o cal_cache.o test_cal.o hyq_run.o ref_sim.o wrappers.o

.PHONY: all test test-ubsan test-asan clean
all: $(BUILD)/libhyq_cal.a

# $(1) variant dir, $(2) C flags, $(3) C++ flags, $(4) link flags
define CAL_BUILD
$(BUILD)/$(1)/test_cal: $(CAL_SRCS) tests/test_cal.c $(DEP_C) $(SIM_SRC) $(HDRS)
	@mkdir -p $(BUILD)/$(1)
	$(CXX) -std=c++17 $(WARN) $(3) -I$(ROOT)/include -c $(SIM_SRC) -o $(BUILD)/$(1)/hyq_sim.o
	for s in $(CAL_SRCS) tests/test_cal.c $(DEP_C); do \
		$(CC) -std=c99 $(WARN) $(2) -I$(ROOT)/include -Isrc -c $$$$s -o $(BUILD)/$(1)/$$$$(basename $$$$s .c).o || exit 1; done
	$(CXX) $(4) $(addprefix $(BUILD)/$(1)/,$(T_OBJS)) -lm -o $$@
endef
$(eval $(call CAL_BUILD,rel,-O2,-O3 $(OMP),$(OMP)))
$(eval $(call CAL_BUILD,ubsan,$(SANBASE) -fsanitize=undefined,$(SANBASE) -fsanitize=undefined $(OMP),-fsanitize=undefined $(OMP)))
$(eval $(call CAL_BUILD,asan,$(SANBASE) -fsanitize=address$(comma)undefined,$(SANBASE) -fsanitize=address$(comma)undefined $(OMP),-fsanitize=address$(comma)undefined $(OMP)))

$(BUILD)/libhyq_cal.a: $(CAL_SRCS) $(HDRS)
	@mkdir -p $(BUILD)/lib
	for s in $(CAL_SRCS); do $(CC) -std=c99 $(WARN) -O2 -fPIC -I$(ROOT)/include -Isrc -c $$s -o $(BUILD)/lib/$$(basename $$s .c).o || exit 1; done
	ar rcs $@ $(BUILD)/lib/cal_math.o $(BUILD)/lib/cal_parse.o $(BUILD)/lib/cal_cache.o

test: $(BUILD)/rel/test_cal
	@mkdir -p $(TMPDIR_T)
	$(BUILD)/rel/test_cal $(abspath $(ROOT)) $(abspath $(TMPDIR_T))
test-ubsan: $(BUILD)/ubsan/test_cal
	@mkdir -p $(TMPDIR_T)
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 $(BUILD)/ubsan/test_cal $(abspath $(ROOT)) $(abspath $(TMPDIR_T))
test-asan: $(BUILD)/asan/test_cal
	@mkdir -p $(TMPDIR_T)
	ASAN_OPTIONS=$(LEAKS)abort_on_error=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 $(BUILD)/asan/test_cal $(abspath $(ROOT)) $(abspath $(TMPDIR_T))

clean:
	rm -rf $(BUILD)
