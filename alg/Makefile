# alg/Makefile - pure C99 build and test targets for libhyq_alg
CC ?= cc
CFLAGS ?= -std=c99 -pedantic -Wall -Wextra -Werror -O2 -I../include
ASAN_FLAGS ?= -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -I../include
UBSAN_FLAGS ?= -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=undefined -fno-sanitize-recover=all -I../include

BUILD := ../build
ALG_SRC := src/vqls.c src/vqe.c src/skqd.c src/rtqkls.c src/hhl.c src/qkernel.c src/qaoa.c src/shadows.c src/primitives.c src/ansatz.c src/qkernel_ext.c src/qse.c src/vqd.c src/qng_varqite.c src/shadow_adapt.c src/psr_grad.c src/qnspsa_rotosolve.c src/dqe.c src/cut.c src/forge.c
ALG_OBJ := $(patsubst src/%.c,$(BUILD)/alg_%.o,$(ALG_SRC))
DEP_SRC := ../opt/src/hyq_opt.c ../opt/src/cmaes_cobyla.c ../opt/src/grad_opt.c ../opt/src/dfree_opt.c ../core/src/hyq_run.c ../core/src/ref_sim.c ../core/src/wrappers.c

.PHONY: all lib test test-grad test-grad-asan test-grad-ubsan test-dqe test-dqe-asan test-dqe-ubsan test-cut test-cut-asan test-cut-ubsan test-asan test-vqls test-vqls-asan test-vqe-skqd test-vqe-skqd-asan test-rtqkls test-rtqkls-asan test-hhl test-hhl-asan test-qkernel test-qkernel-asan test-qaoa test-qaoa-asan test-shadows test-shadows-asan test-shadows-ubsan test-primitives test-primitives-asan test-primitives-ubsan test-ansatz test-ansatz-asan test-ansatz-ubsan test-excited test-excited-asan test-excited-ubsan test-adaptive test-adaptive-asan test-adaptive-ubsan clean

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

test-rtqkls:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) tests/test_rtqkls.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_rtqkls
	$(BUILD)/test_rtqkls

test-rtqkls-asan:
	@mkdir -p $(BUILD)
	$(CC) $(ASAN_FLAGS) tests/test_rtqkls.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_rtqkls_asan
	$(BUILD)/test_rtqkls_asan

test-hhl:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) tests/test_hhl.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_hhl
	$(BUILD)/test_hhl

test-hhl-asan:
	@mkdir -p $(BUILD)
	$(CC) $(ASAN_FLAGS) tests/test_hhl.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_hhl_asan
	$(BUILD)/test_hhl_asan

test-qkernel:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) tests/test_qkernel.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_qkernel
	$(BUILD)/test_qkernel

test-qkernel-asan:
	@mkdir -p $(BUILD)
	$(CC) $(ASAN_FLAGS) tests/test_qkernel.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_qkernel_asan
	$(BUILD)/test_qkernel_asan

test-qaoa:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) tests/test_qaoa.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_qaoa
	$(BUILD)/test_qaoa

test-qaoa-asan:
	@mkdir -p $(BUILD)
	$(CC) $(ASAN_FLAGS) tests/test_qaoa.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_qaoa_asan
	$(BUILD)/test_qaoa_asan

test: lib
	@if [ -f tests/test_vqls.c ]; then $(MAKE) test-vqls; fi
	@if [ -f tests/test_vqe_skqd.c ]; then $(MAKE) test-vqe-skqd; fi
	@if [ -f tests/test_rtqkls.c ]; then $(MAKE) test-rtqkls; fi
	@if [ -f tests/test_hhl.c ]; then $(MAKE) test-hhl; fi
	@if [ -f tests/test_qkernel.c ]; then $(MAKE) test-qkernel; fi
	@if [ -f tests/test_qaoa.c ]; then $(MAKE) test-qaoa; fi
	@if [ -f tests/test_shadows.c ]; then $(MAKE) test-shadows; fi
	@if [ -f tests/test_primitives.c ]; then $(MAKE) test-primitives; fi
	@if [ -f tests/test_ansatz.c ]; then $(MAKE) test-ansatz; fi
	@if [ -f tests/test_excited.c ]; then $(MAKE) test-excited; fi
	@if [ -f tests/test_adaptive.c ]; then $(MAKE) test-adaptive; fi
	@if [ -f tests/test_grad.c ]; then $(MAKE) test-grad; fi
	@if [ -f tests/test_dqe.c ]; then $(MAKE) test-dqe; fi
	@if [ -f tests/test_cut.c ]; then $(MAKE) test-cut; fi

test-asan:
	@if [ -f tests/test_vqls.c ]; then $(MAKE) test-vqls-asan; fi
	@if [ -f tests/test_vqe_skqd.c ]; then $(MAKE) test-vqe-skqd-asan; fi
	@if [ -f tests/test_rtqkls.c ]; then $(MAKE) test-rtqkls-asan; fi
	@if [ -f tests/test_hhl.c ]; then $(MAKE) test-hhl-asan; fi
	@if [ -f tests/test_qkernel.c ]; then $(MAKE) test-qkernel-asan; fi
	@if [ -f tests/test_qaoa.c ]; then $(MAKE) test-qaoa-asan; fi
	@if [ -f tests/test_shadows.c ]; then $(MAKE) test-shadows-asan; fi
	@if [ -f tests/test_primitives.c ]; then $(MAKE) test-primitives-asan; fi
	@if [ -f tests/test_ansatz.c ]; then $(MAKE) test-ansatz-asan; fi
	@if [ -f tests/test_excited.c ]; then $(MAKE) test-excited-asan; fi
	@if [ -f tests/test_adaptive.c ]; then $(MAKE) test-adaptive-asan; fi
	@if [ -f tests/test_grad.c ]; then $(MAKE) test-grad-asan; fi
	@if [ -f tests/test_dqe.c ]; then $(MAKE) test-dqe-asan; fi
	@if [ -f tests/test_cut.c ]; then $(MAKE) test-cut-asan; fi

clean:
	rm -f $(ALG_OBJ) $(BUILD)/libhyq_alg.a $(BUILD)/test_vqls $(BUILD)/test_vqls_asan $(BUILD)/test_vqe_skqd $(BUILD)/test_vqe_skqd_asan $(BUILD)/test_rtqkls $(BUILD)/test_rtqkls_asan $(BUILD)/test_hhl $(BUILD)/test_hhl_asan $(BUILD)/test_qkernel $(BUILD)/test_qkernel_asan $(BUILD)/test_qaoa $(BUILD)/test_qaoa_asan $(BUILD)/test_shadows $(BUILD)/test_shadows_asan $(BUILD)/test_shadows_ubsan $(BUILD)/test_primitives $(BUILD)/test_primitives_asan $(BUILD)/test_primitives_ubsan $(BUILD)/test_ansatz $(BUILD)/test_ansatz_asan $(BUILD)/test_ansatz_ubsan $(BUILD)/test_excited $(BUILD)/test_excited_asan $(BUILD)/test_excited_ubsan $(BUILD)/test_adaptive $(BUILD)/test_adaptive_asan $(BUILD)/test_adaptive_ubsan $(BUILD)/test_grad $(BUILD)/test_grad_asan $(BUILD)/test_grad_ubsan $(BUILD)/test_dqe $(BUILD)/test_dqe_asan $(BUILD)/test_dqe_ubsan $(BUILD)/test_cut $(BUILD)/test_cut_asan $(BUILD)/test_cut_ubsan

# r022a: shadows kill gate (reference statevector oracle); -ubsan for hosts without ASan (Air, Trap #23)
test-shadows:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) tests/test_shadows.c src/shadows.c $(DEP_SRC) -lm -o $(BUILD)/test_shadows
	$(BUILD)/test_shadows

test-shadows-asan:
	@mkdir -p $(BUILD)
	$(CC) $(ASAN_FLAGS) tests/test_shadows.c src/shadows.c $(DEP_SRC) -lm -o $(BUILD)/test_shadows_asan
	$(BUILD)/test_shadows_asan

test-shadows-ubsan:
	@mkdir -p $(BUILD)
	$(CC) $(UBSAN_FLAGS) tests/test_shadows.c src/shadows.c $(DEP_SRC) -lm -o $(BUILD)/test_shadows_ubsan
	$(BUILD)/test_shadows_ubsan

# r022a: primitives kill gate (reference statevector oracle); -ubsan for hosts without ASan (Air, Trap #23)
test-primitives:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) tests/test_primitives.c src/primitives.c $(DEP_SRC) -lm -o $(BUILD)/test_primitives
	$(BUILD)/test_primitives

test-primitives-asan:
	@mkdir -p $(BUILD)
	$(CC) $(ASAN_FLAGS) tests/test_primitives.c src/primitives.c $(DEP_SRC) -lm -o $(BUILD)/test_primitives_asan
	$(BUILD)/test_primitives_asan

test-primitives-ubsan:
	@mkdir -p $(BUILD)
	$(CC) $(UBSAN_FLAGS) tests/test_primitives.c src/primitives.c $(DEP_SRC) -lm -o $(BUILD)/test_primitives_ubsan
	$(BUILD)/test_primitives_ubsan

# r022b ansatz / feature-map / extended-kernel library (links every alg source: vqls, shadows, primitives, qkernel)
test-ansatz:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) tests/test_ansatz.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_ansatz
	$(BUILD)/test_ansatz

test-ansatz-asan:
	@mkdir -p $(BUILD)
	$(CC) $(ASAN_FLAGS) tests/test_ansatz.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_ansatz_asan
	$(BUILD)/test_ansatz_asan

test-ansatz-ubsan:
	@mkdir -p $(BUILD)
	$(CC) $(UBSAN_FLAGS) tests/test_ansatz.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_ansatz_ubsan
	$(BUILD)/test_ansatz_ubsan

# r023b excited states: GEVP / QSE / NO-QKD / VQD / SSVQE kill gate (links every alg source); -ubsan for Air (Trap #23)
test-excited:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) tests/test_excited.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_excited
	$(BUILD)/test_excited

test-excited-asan:
	@mkdir -p $(BUILD)
	$(CC) $(ASAN_FLAGS) tests/test_excited.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_excited_asan
	$(BUILD)/test_excited_asan

test-excited-ubsan:
	@mkdir -p $(BUILD)
	$(CC) $(UBSAN_FLAGS) tests/test_excited.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_excited_ubsan
	$(BUILD)/test_excited_ubsan

# r023c QNG / VarQITE / shadow-pool ADAPT-VQE kill gate (links every alg source); -ubsan for Air (Trap #23)
test-adaptive:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) tests/test_adaptive.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_adaptive
	$(BUILD)/test_adaptive

test-adaptive-asan:
	@mkdir -p $(BUILD)
	$(CC) $(ASAN_FLAGS) tests/test_adaptive.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_adaptive_asan
	$(BUILD)/test_adaptive_asan

test-adaptive-ubsan:
	@mkdir -p $(BUILD)
	$(CC) $(UBSAN_FLAGS) tests/test_adaptive.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_adaptive_ubsan
	$(BUILD)/test_adaptive_ubsan

# r025b PSR gradients / Rotosolve / QN-SPSA kill gate (links every alg source); -ubsan for Air (Trap #23)
test-grad:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) tests/test_grad.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_grad
	$(BUILD)/test_grad

test-grad-asan:
	@mkdir -p $(BUILD)
	$(CC) $(ASAN_FLAGS) tests/test_grad.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_grad_asan
	$(BUILD)/test_grad_asan

test-grad-ubsan:
	@mkdir -p $(BUILD)
	$(CC) $(UBSAN_FLAGS) tests/test_grad.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_grad_ubsan
	$(BUILD)/test_grad_ubsan

# r026a: Dissipative Quantum Eigensolver kill gates, reference-oracle tier (the engine tier, G5, is py/tests/test_dqe.py from r026b)
test-dqe:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) tests/test_dqe.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_dqe
	$(BUILD)/test_dqe

test-dqe-asan:
	@mkdir -p $(BUILD)
	$(CC) $(ASAN_FLAGS) tests/test_dqe.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_dqe_asan
	$(BUILD)/test_dqe_asan

test-dqe-ubsan:
	@mkdir -p $(BUILD)
	$(CC) $(UBSAN_FLAGS) tests/test_dqe.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_dqe_ubsan
	$(BUILD)/test_dqe_ubsan

# r027a: multi-cut circuit cutting & entanglement forging kill gates (G1, G2, G2', G3.1-G3.3, G4, G5, G8)
$(BUILD)/alg_cut.o $(BUILD)/alg_forge.o: ../include/hyq/cut.h src/cut_internal.h src/grad_internal.h

test-cut:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) tests/test_cut.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_cut
	$(BUILD)/test_cut

test-cut-asan:
	@mkdir -p $(BUILD)
	$(CC) $(ASAN_FLAGS) tests/test_cut.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_cut_asan
	$(BUILD)/test_cut_asan

test-cut-ubsan:
	@mkdir -p $(BUILD)
	$(CC) $(UBSAN_FLAGS) tests/test_cut.c $(ALG_SRC) $(DEP_SRC) -lm -o $(BUILD)/test_cut_ubsan
	$(BUILD)/test_cut_ubsan
