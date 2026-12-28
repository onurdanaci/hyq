"""hyq: stdlib-only ctypes bindings for the hyq C99 ABI (HYQ_ABI = 3).

The shared library is located through $HYQ_LIB, else <repo>/build/libhyq.{dylib,so}. All 30 ABI struct sizes are
checked at import.
"""
from __future__ import annotations

from . import _abi
from ._abi import HYQ_ABI, lib
from .algorithms import (ARITY, CMAES, COBYLA, HHL, HYQ_QAOA_MIXER_X, HYQ_QAOA_MIXER_XY_RING, QAOA, RTQKLS, SKQD, SPSA,
                         VQE, VQLS, Algorithm, Circuit, Csr, HyqOpt, Observable, QKernel, param, pauli_label,
                         qaoa_eval_cost, run, run_python_loop)
from .backends import (ZNE, Backend, Compiler, ItemResult, NoiselessSim, NoisySim, PythonQpuBackend, ReadoutFix, Record,
                       RefStatevector, Replay, Request, TransientBackendError, copy_reply, forward_to,
                       promote_log)
from .cal import CalBundle, CalHardware
from . import draw  # the submodule, callable: hyq.draw(snap, output) == hyq.draw.draw(snap, output)
from .draw import AffineAngle, AngleExpr, CircuitSnapshot, NativeSnapshot, OpRecord, draw_mpl, draw_svg, draw_text
from .tap import CircuitTap, peek_circuits
from .gpu import GpuInfo, GpuNoiselessSim, GpuNoisySim, gpu_available, gpu_info  # r021a CUDA backends
from .shadows import (HYQ_SHADOW_X, HYQ_SHADOW_Y, HYQ_SHADOW_Z, Renyi2Result, ShadowCollector, ShadowData,  # r022a
                      ShadowEstimate, sample_bases, shadow_collect)
from . import primitives  # r022a Hadamard / SWAP-test builders and evaluators (also re-exported below)
from .primitives import (OwnedCircuit, PrimValue, adjoint, controlled, destructive_swap, destructive_swap_parity,
                         eval_destructive_swap, eval_hadamard_unitary, eval_helstrom, eval_matrix_element,
                         eval_multicopy_swap, eval_overlap, eval_swap_test, hadamard_pauli, hadamard_pauli_rot,
                         hadamard_unitary, helstrom_classifier, matrix_element_pauli, multicopy_swap,
                         overlap_hadamard, swap_test)
from . import ansatz  # r022b ansatz / feature-map / extended-kernel library (also re-exported below)
from .ansatz import (FeatureMap, QKernelExt, VQLSAnsatz, hea, hea_nparams, np_fabric, np_fabric_nparams,
                     prep_amplitudes, prep_bitstring, qaoa_ansatz, ry_cz, trotter_circuit, uccsd, uccsd_nparams)
from . import excited  # r023b GEVP / QSE / NO-QKD / VQD / SSVQE (also re-exported below)
from .excited import NOQKD, QSE, SSVQE, VQD, gevp_solve, subspace_split
from . import adaptive  # r023c QNG / VarQITE / shadow-pool ADAPT-VQE (also re-exported below)
from .adaptive import QNG, ShadowAdapt, VarQITE
from . import optimizers  # r025a / r025b classical, gradient and circuit-aware optimizers (also re-exported below)
from .optimizers import (AMSGrad, FDGradOpt, GradOpt, GradVQE, LBFGS, PSROpt, QNSPSA, SGD, SPSA2, Adam, NelderMead,
                         Powell, RotosolveOpt, eval_fubini_study, eval_psr_gradient, inspect_param_spectrum)
from . import dqe  # r026b Dissipative Quantum Eigensolver (r026a dqe.h; also re-exported below)
from .dqe import DQELindblad, DQELocal, dqe_eval_round, dqe_lindblad_circuit, dqe_local_circuit
from . import cut  # r027b circuit cutting & entanglement forging (r027a cut.h; also re-exported below)
from .cut import (CutBlockVQE, CutPlan, CutVQE, ForgedVQE, MuxBackend, ParallelMultiQpuBackend, cut_auto_partition,
                  cut_check_trace_psd, cut_eval_matrix_element, cut_eval_observable, forge_eval_energy, forge_hop_ansatz,
                  forge_hop_ansatz_nparams, forge_prep_phi_circuit, forge_solve_lambdas)
from .hardware import Hardware
from .report import Cost, HyqError, Report

__all__ = ["ARITY", "HYQ_ABI", "lib", "AffineAngle", "AngleExpr", "CircuitSnapshot", "CircuitTap", "NativeSnapshot", "OpRecord",
           "draw", "draw_mpl", "draw_svg", "draw_text", "peek_circuits", "Algorithm", "Backend", "CMAES", "COBYLA", "CalBundle", "CalHardware", "Circuit", "Compiler",
           "Cost", "Csr", "GpuInfo", "GpuNoiselessSim", "GpuNoisySim", "HHL", "HYQ_QAOA_MIXER_X", "HYQ_QAOA_MIXER_XY_RING",
           "Hardware", "HyqError", "HyqOpt", "ItemResult", "NoiselessSim", "NoisySim", "Observable",
           "PythonQpuBackend", "QAOA", "QKernel", "RTQKLS", "ReadoutFix", "Record", "RefStatevector",
           "Replay", "Report", "Request", "SKQD", "SPSA", "TransientBackendError", "VQE", "VQLS", "ZNE", "copy_reply",
           "forward_to", "gpu_available", "gpu_info", "param", "promote_log", "pauli_label", "qaoa_eval_cost", "run", "run_python_loop",
           # r022a classical shadows + Hadamard / SWAP primitives
           "HYQ_SHADOW_X", "HYQ_SHADOW_Y", "HYQ_SHADOW_Z", "OwnedCircuit", "PrimValue", "Renyi2Result", "ShadowCollector",
           "ShadowData", "ShadowEstimate", "adjoint", "controlled", "destructive_swap", "destructive_swap_parity",
           "eval_destructive_swap", "eval_hadamard_unitary", "eval_helstrom", "eval_matrix_element", "eval_multicopy_swap",
           "eval_overlap", "eval_swap_test", "hadamard_pauli", "hadamard_pauli_rot", "hadamard_unitary", "helstrom_classifier",
           "matrix_element_pauli", "multicopy_swap", "overlap_hadamard", "primitives", "sample_bases", "shadow_collect", "swap_test",
           "FeatureMap", "QKernelExt", "VQLSAnsatz", "ansatz", "hea", "hea_nparams", "np_fabric", "np_fabric_nparams",
           "prep_amplitudes", "prep_bitstring", "qaoa_ansatz", "ry_cz", "trotter_circuit", "uccsd", "uccsd_nparams",
           # r023b excited states
           "NOQKD", "QSE", "SSVQE", "VQD", "excited", "gevp_solve", "subspace_split",
           # r023c natural gradient / adaptive
           "QNG", "ShadowAdapt", "VarQITE", "adaptive",
           # r025c optimizer bindings (opt_ext.h / grad.h)
           "AMSGrad", "Adam", "FDGradOpt", "GradOpt", "GradVQE", "LBFGS", "NelderMead", "PSROpt", "Powell", "QNSPSA",
           "RotosolveOpt", "SGD", "SPSA2", "eval_fubini_study", "eval_psr_gradient", "inspect_param_spectrum",
           "optimizers",
           # r026b Dissipative Quantum Eigensolver (dqe.h)
           "DQELindblad", "DQELocal", "dqe", "dqe_eval_round", "dqe_lindblad_circuit", "dqe_local_circuit",
           # r027b circuit cutting & entanglement forging (cut.h); hyq.cut_ffsim is lazy (module __getattr__ below)
           "CutBlockVQE", "CutPlan", "CutVQE", "ForgedVQE", "MuxBackend", "ParallelMultiQpuBackend", "cut",
           "cut_auto_partition", "cut_check_trace_psd", "cut_eval_matrix_element", "cut_eval_observable",
           "forge_eval_energy", "forge_hop_ansatz", "forge_hop_ansatz_nparams", "forge_prep_phi_circuit",
           "forge_solve_lambdas"]


def __getattr__(name: str):
    """Lazy optional submodules: hyq.cut_ffsim (stdlib-only itself) is imported on first attribute access only."""
    if name == "cut_ffsim":
        import importlib
        return importlib.import_module(".cut_ffsim", __name__)
    raise AttributeError("module 'hyq' has no attribute %r" % name)
