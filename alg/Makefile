# alg/Makefile - pure C99 build and test targets for libhyq_alg
CC ?= cc
CFLAGS ?= -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include
ASAN_FLAGS ?= -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -I../include

BUILD := ../build
ALG_SRC := src/vqls.c src/vqe.c src/skqd.c src/alg_stubs.c
ALG_OBJ := $(patsubst src/%.c,$(BUILD)/alg_%.o,$(ALG_SRC))
DEP_SRC := ../opt/src/hyq_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c

.PHONY: all lib test test-asan test-vqls test-vqls-asan test-vqe-skqd test-vqe-skqd-asan clean

all: lib

$(BUILD)/alg_%.o: src/%.c
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

lib: $(ALG_OBJ)
	ar rcs $(BUILD)/libhyq_alg.a $(ALG_OBJ)

test-vqls:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) tests/test_vqls.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_vqls
	$(BUILD)/test_vqls

test-vqls-asan:
	@mkdir -p $(BUILD)
	$(CC) $(ASAN_FLAGS) tests/test_vqls.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_vqls_asan
	$(BUILD)/test_vqls_asan

test-vqe-skqd:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) tests/test_vqe_skqd.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_vqe_skqd
	$(BUILD)/test_vqe_skqd

test-vqe-skqd-asan:
	@mkdir -p $(BUILD)
	$(CC) $(ASAN_FLAGS) tests/test_vqe_skqd.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_vqe_skqd_asan
	$(BUILD)/test_vqe_skqd_asan

test: lib
	@if [ -f tests/test_vqls.c ]; then $(MAKE) test-vqls; fi
	@if [ -f tests/test_vqe_skqd.c ]; then $(MAKE) test-vqe-skqd; fi

test-asan:
	@if [ -f tests/test_vqls.c ]; then $(MAKE) test-vqls-asan; fi
	@if [ -f tests/test_vqe_skqd.c ]; then $(MAKE) test-vqe-skqd-asan; fi

clean:
	rm -f $(ALG_OBJ) $(BUILD)/libhyq_alg.a $(BUILD)/test_vqls $(BUILD)/test_vqls_asan $(BUILD)/test_vqe_skqd $(BUILD)/test_vqe_skqd_asan
