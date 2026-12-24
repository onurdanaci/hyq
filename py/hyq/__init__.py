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
from .hardware import Hardware
from .report import Cost, HyqError, Report

__all__ = ["ARITY", "HYQ_ABI", "lib", "AffineAngle", "AngleExpr", "CircuitSnapshot", "CircuitTap", "NativeSnapshot", "OpRecord",
           "draw", "draw_mpl", "draw_svg", "draw_text", "peek_circuits", "Algorithm", "Backend", "CMAES", "COBYLA", "CalBundle", "CalHardware", "Circuit", "Compiler",
           "Cost", "Csr", "GpuInfo", "GpuNoiselessSim", "GpuNoisySim", "HHL", "HYQ_QAOA_MIXER_X", "HYQ_QAOA_MIXER_XY_RING",
           "Hardware", "HyqError", "HyqOpt", "ItemResult", "NoiselessSim", "NoisySim", "Observable",
           "PythonQpuBackend", "QAOA", "QKernel", "RTQKLS", "ReadoutFix", "Record", "RefStatevector",
           "Replay", "Report", "Request", "SKQD", "SPSA", "TransientBackendError", "VQE", "VQLS", "ZNE", "copy_reply",
           "forward_to", "gpu_available", "gpu_info", "param", "promote_log", "pauli_label", "qaoa_eval_cost", "run", "run_python_loop"]
