---
title: "Ansatz, Feature Maps & QKernelExt"
description: "Variational ansatz builders, feature-map expansion specs, and extended quantum kernel runner"
type: object
cluster: abi
universe: live
status: verified
entity: include/hyq/ansatz.h
---

# Ansatz, Feature Maps & QKernelExt (`include/hyq/ansatz.h`)

Additive `core.h`/`alg.h`/`shadows.h`/`primitives.h`-based library of variational circuit builders (HEA, Trap #1 single-bond RY-CZ, number-preserving fabrics, Trotterized JW UCCSD, QAOA ansatz), bilinear feature maps (`hyq_fmap_spec`), extended quantum kernel runner (`hyq_qkernel_ext_new`), state-prep/Trotter helpers, and `hyq_vqls_ansatz_new`.

## Why this shape
Separating bilinear feature expansion (`hyq_fmap_expand_features`) from circuit construction preserves affine `hyq_angle` binding across `compile`/`sim`, returning every builder as a content-hashed `hyq_owned_circuit` avoids ASLR heap-address leaks (Trap #49), and deep-copying `feature_map`, `X`, `y`, and `sample_weights` inside `hyq_qkernel_ext_new` prevents caller use-after-free while validating bound angles before dispatch.

## Shape
- Variational ansaetze: `HYQ_ROT_{RY,RY_RZ,RX_RZ,U3}`, `HYQ_TOPO_{LINEAR,RING,BRICK,FULL,CUSTOM}`, `hyq_hea_options`, `hyq_ansatz_ry_cz_new` (single-bond Trap #1 reachability), `HYQ_NP_{QUBIT_GIVENS,SPIN_ADAPTED_QNP}`, `HYQ_SPIN_{INTERLEAVED,BLOCKED}`, `HYQ_UCCSD_{SPIN_CONSERVING,SINGLET}`, `hyq_uccsd_options`.
- Feature maps: `HYQ_FMAP_{ANGLE,REUPLOAD,ZZ,IQP,PAULI}` via `hyq_fmap_spec`; `ZZ`/`IQP`/`PAULI` append bilinear pair features via `hyq_fmap_expand_features`.
- Extended kernel modes (`hyq_qkernel_ext_options`): `HYQ_QKERNEL_EXT_{ADJOINT,DESTRUCTIVE_SWAP,SWAP_TEST,PQK_EXACT,PQK_SHADOW,HELSTROM}`; `task_kind` selects `GRAM_ONLY`, `KRR`, `SVM`, or `HELSTROM`.
- Helpers & custom VQLS: `hyq_prep_bitstring_new`, `hyq_prep_amplitudes_new` (1..16Q Mottonen tree), `hyq_trotter_circuit_new`, `HYQ_QAOA_ANSATZ_MIXER_{X,XY_RING,XY_CUSTOM,WARM_START}` (`hyq_qaoa_ansatz_options`), `hyq_vqls_ansatz_new`.
- Python wrapper: `HyqHeaOptions`, `HyqUccsdOptions`, `HyqFmapSpec`, `HyqQkernelExtOptions`, `HyqQaoaAnsatzOptions`, `FeatureMap`, `QKernelExt`, `VQLSAnsatz` (`py/hyq/ansatz.py`).

Citations: `include/hyq/ansatz.h:32`, `include/hyq/ansatz.h:34`, `include/hyq/ansatz.h:51`, `include/hyq/ansatz.h:64`, `include/hyq/ansatz.h:74`, `include/hyq/ansatz.h:92`, `include/hyq/ansatz.h:93`, `include/hyq/ansatz.h:105`, `include/hyq/ansatz.h:112`, `include/hyq/ansatz.h:125`, `include/hyq/ansatz.h:150`, `include/hyq/ansatz.h:178`, `include/hyq/ansatz.h:193`, `include/hyq/ansatz.h:198`, `include/hyq/ansatz.h:201`, `include/hyq/ansatz.h:204`, `include/hyq/ansatz.h:212`, `include/hyq/ansatz.h:222`, `include/hyq/ansatz.h:230`, `alg/src/ansatz.c:181`, `alg/src/ansatz.c:200`, `alg/src/ansatz.c:235`, `alg/src/ansatz.c:263`, `alg/src/ansatz.c:328`, `alg/src/ansatz.c:386`, `alg/src/ansatz.c:492`, `alg/src/ansatz.c:528`, `alg/src/ansatz.c:617`, `alg/src/ansatz.c:667`, `alg/src/ansatz.c:692`, `alg/src/qkernel_ext.c:30`, `alg/src/qkernel_ext.c:365`, `alg/src/qkernel_ext.c:408`, `alg/src/vqls.c:11`, `alg/src/vqls.c:458`, `py/hyq/ansatz.py:84`, `py/hyq/ansatz.py:265`, `py/hyq/ansatz.py:319`, `py/hyq/ansatz.py:431`

## Connected to
- **joins:** [hyq-primitives](hyq-primitives.md) (`hyq_owned_circuit`), [hyq-shadows](hyq-shadows.md) (`PQK_SHADOW`), [hyq-core-vtables](hyq-core-vtables.md)
- **looks-like-but-is-not:** `hyq_qaoa_new` in [hyq-qaoa](hyq-qaoa.md) (full algorithm runner vs `hyq_ansatz_qaoa_new` circuit builder)

## If you change this
- **Hits:** `alg/src/ansatz.c`, `alg/src/qkernel_ext.c`, `alg/src/vqls.c` (`hyq_vqls_ansatz_new`), `py/hyq/ansatz.py`, `alg/CMakeLists.txt`, root `CMakeLists.txt` (`hyq_shared`), root `Makefile`, and `alg/Makefile`.
- **Does not hit:** `core/`, `compile/`, `sim/`, `cal/`.

## Surfaces
| Surface | Role |
|---|---|
| `alg/src/ansatz.c` | circuit builders, feature expansion, Mottonen state prep, Trotter, QAOA ansatz |
| `alg/src/qkernel_ext.c` | deep-copying kernel `hyq_alg` runner (`qx_t`) with Trap #48 bound-angle check |
| `alg/src/vqls.c` | implements `hyq_vqls_ansatz_new` custom-ansatz VQLS driver |
| `py/hyq/ansatz.py` | Python `ctypes` wrappers (`FeatureMap`, `QKernelExt`, `VQLSAnsatz`) |

## See
- Source: `include/hyq/ansatz.h`
