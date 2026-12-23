# opt/Makefile - libhyq_opt (pure C99, no BLAS). Targets: lib, test, test-asan, test-ubsan, clean.
CC      ?= cc
ROOT    := ..
BUILD   := build
CFLAGS  ?= -O2
WARN    := -std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes
INC     := -I$(ROOT)/include
LDLIBS  := -lm
SAN     := -O1 -g -fno-omit-frame-pointer

SRC     := src/hyq_opt.c
TEST    := tests/test_opt.c

.PHONY: all lib test test-asan test-ubsan clean

all: lib

lib: $(BUILD)/libhyq_opt.a

$(BUILD)/hyq_opt.o: $(SRC) $(ROOT)/include/hyq/opt.h $(ROOT)/include/hyq/core.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(WARN) $(INC) -c $(SRC) -o $@

$(BUILD)/libhyq_opt.a: $(BUILD)/hyq_opt.o
	ar rcs $@ $^

$(BUILD)/test_opt: $(TEST) $(BUILD)/libhyq_opt.a
	$(CC) $(CFLAGS) $(WARN) $(INC) $(TEST) $(BUILD)/libhyq_opt.a $(LDLIBS) -o $@

test: $(BUILD)/test_opt
	./$(BUILD)/test_opt

test-asan:
	@mkdir -p $(BUILD)/san_asan
	$(CC) $(SAN) -fsanitize=address,undefined -fno-sanitize-recover=all $(WARN) $(INC) $(SRC) $(TEST) $(LDLIBS) -o $(BUILD)/san_asan/test_opt
	./$(BUILD)/san_asan/test_opt

test-ubsan:
	@mkdir -p $(BUILD)/san_ubsan
	$(CC) $(SAN) -fsanitize=undefined -fno-sanitize-recover=all $(WARN) $(INC) $(SRC) $(TEST) $(LDLIBS) -o $(BUILD)/san_ubsan/test_opt
	./$(BUILD)/san_ubsan/test_opt

clean:
	rm -rf $(BUILD)
