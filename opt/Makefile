# opt/Makefile - libhyq_opt (pure C99, no BLAS). Targets: lib, test, test-asan, test-ubsan, test-opt-ext[-asan|-ubsan], clean.
CC      ?= cc
ROOT    := ..
BUILD   := build
CFLAGS  ?= -O2
WARN    := -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes
INC     := -I$(ROOT)/include
LDLIBS  := -lm
SAN     := -O1 -g -fno-omit-frame-pointer

SRC     := src/hyq_opt.c src/cmaes_cobyla.c src/grad_opt.c src/dfree_opt.c
TEST    := tests/test_opt.c
TEST_CC := tests/test_cmaes_cobyla.c
TEST_EX := tests/test_opt_ext.c

.PHONY: all lib test test-asan test-ubsan test-cmaes-cobyla test-cmaes-cobyla-asan test-cmaes-cobyla-ubsan test-opt-ext test-opt-ext-asan test-opt-ext-ubsan clean

all: lib

lib: $(BUILD)/libhyq_opt.a

$(BUILD)/hyq_opt.o: src/hyq_opt.c $(ROOT)/include/hyq/opt.h $(ROOT)/include/hyq/core.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(WARN) $(INC) -c src/hyq_opt.c -o $@

$(BUILD)/cmaes_cobyla.o: src/cmaes_cobyla.c $(ROOT)/include/hyq/opt.h $(ROOT)/include/hyq/core.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(WARN) $(INC) -c src/cmaes_cobyla.c -o $@

$(BUILD)/grad_opt.o: src/grad_opt.c $(ROOT)/include/hyq/opt_ext.h $(ROOT)/include/hyq/opt.h $(ROOT)/include/hyq/core.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(WARN) $(INC) -c src/grad_opt.c -o $@

$(BUILD)/dfree_opt.o: src/dfree_opt.c $(ROOT)/include/hyq/opt_ext.h $(ROOT)/include/hyq/opt.h $(ROOT)/include/hyq/core.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(WARN) $(INC) -c src/dfree_opt.c -o $@

$(BUILD)/libhyq_opt.a: $(BUILD)/hyq_opt.o $(BUILD)/cmaes_cobyla.o $(BUILD)/grad_opt.o $(BUILD)/dfree_opt.o
	ar rcs $@ $^

$(BUILD)/test_opt: $(TEST) $(BUILD)/libhyq_opt.a
	$(CC) $(CFLAGS) $(WARN) $(INC) $(TEST) $(BUILD)/libhyq_opt.a $(LDLIBS) -o $@

$(BUILD)/test_cmaes_cobyla: $(TEST_CC) $(BUILD)/libhyq_opt.a
	$(CC) $(CFLAGS) $(WARN) $(INC) $(TEST_CC) $(BUILD)/libhyq_opt.a $(LDLIBS) -o $@

$(BUILD)/test_opt_ext: $(TEST_EX) $(BUILD)/libhyq_opt.a
	$(CC) $(CFLAGS) $(WARN) $(INC) $(TEST_EX) $(BUILD)/libhyq_opt.a $(LDLIBS) -o $@

test-opt-ext: $(BUILD)/test_opt_ext
	./$(BUILD)/test_opt_ext

test-opt-ext-asan:
	@mkdir -p $(BUILD)/san_asan
	$(CC) $(SAN) -fsanitize=address,undefined -fno-sanitize-recover=all $(WARN) $(INC) $(SRC) $(TEST_EX) $(LDLIBS) -o $(BUILD)/san_asan/test_opt_ext
	./$(BUILD)/san_asan/test_opt_ext

test-opt-ext-ubsan:
	@mkdir -p $(BUILD)/san_ubsan
	$(CC) $(SAN) -fsanitize=undefined -fno-sanitize-recover=all $(WARN) $(INC) $(SRC) $(TEST_EX) $(LDLIBS) -o $(BUILD)/san_ubsan/test_opt_ext
	./$(BUILD)/san_ubsan/test_opt_ext

test-cmaes-cobyla: $(BUILD)/test_cmaes_cobyla
	./$(BUILD)/test_cmaes_cobyla

test-cmaes-cobyla-asan:
	@mkdir -p $(BUILD)/san_asan
	$(CC) $(SAN) -fsanitize=address,undefined -fno-sanitize-recover=all $(WARN) $(INC) $(SRC) $(TEST_CC) $(LDLIBS) -o $(BUILD)/san_asan/test_cmaes_cobyla
	./$(BUILD)/san_asan/test_cmaes_cobyla

test-cmaes-cobyla-ubsan:
	@mkdir -p $(BUILD)/san_ubsan
	$(CC) $(SAN) -fsanitize=undefined -fno-sanitize-recover=all $(WARN) $(INC) $(SRC) $(TEST_CC) $(LDLIBS) -o $(BUILD)/san_ubsan/test_cmaes_cobyla
	./$(BUILD)/san_ubsan/test_cmaes_cobyla

test: $(BUILD)/test_opt
	./$(BUILD)/test_opt
	@if [ -f $(TEST_CC) ]; then $(MAKE) test-cmaes-cobyla; fi
	$(MAKE) test-opt-ext

test-asan:
	@mkdir -p $(BUILD)/san_asan
	$(CC) $(SAN) -fsanitize=address,undefined -fno-sanitize-recover=all $(WARN) $(INC) $(SRC) $(TEST) $(LDLIBS) -o $(BUILD)/san_asan/test_opt
	./$(BUILD)/san_asan/test_opt
	@if [ -f $(TEST_CC) ]; then $(MAKE) test-cmaes-cobyla-asan; fi
	$(MAKE) test-opt-ext-asan

test-ubsan:
	@mkdir -p $(BUILD)/san_ubsan
	$(CC) $(SAN) -fsanitize=undefined -fno-sanitize-recover=all $(WARN) $(INC) $(SRC) $(TEST) $(LDLIBS) -o $(BUILD)/san_ubsan/test_opt
	./$(BUILD)/san_ubsan/test_opt
	@if [ -f $(TEST_CC) ]; then $(MAKE) test-cmaes-cobyla-ubsan; fi
	$(MAKE) test-opt-ext-ubsan

clean:
	rm -rf $(BUILD)
