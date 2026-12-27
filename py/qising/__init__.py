"""qising: Python bindings of the sibling Ising / QUBO / HUBO library (QISING_ABI = 1).

Standard library only; numpy / scipy are optional fast paths and the D-Wave SDKs are imported lazily by the
providers. Never imports hyq.
"""

from . import _abi
from ._abi import (BACKENDS, ENCODINGS, FLAG_AUTOSCALED, FLAG_EMBEDDED, FLAG_EXACT_REF, FLAG_FP32_DYNAMICS,
                   FLAG_IC0_SHIFTED, FLAG_LINE_SEARCH, FLAG_PRESOLVED, FLAG_QUADRATIZED, MATRIX_TYPES, MODES,
                   PRECONDS, QISING_ABI, VARTYPES)
from .core import (BQM, HUBO, Context, Handle, PhysicalQpuAdapter, QisingCallbackError, QisingError,
                   SampleSetResult, embedding, gpu_info, sample, sample_options)
from .solvers import (Csr, LinearSolver, LinsolveResult, as_csr, binary_least_squares, linsolve_options, lns,
                      solve_linear)

abi_version = _abi.lib.qising_abi_version

__all__ = ["QISING_ABI", "abi_version", "Context", "BQM", "HUBO", "Handle", "SampleSetResult", "PhysicalQpuAdapter",
           "QisingError", "QisingCallbackError", "sample", "sample_options", "embedding", "gpu_info", "Csr",
           "as_csr", "LinearSolver", "LinsolveResult", "linsolve_options", "solve_linear", "binary_least_squares",
           "lns", "BACKENDS", "MODES", "VARTYPES", "MATRIX_TYPES", "PRECONDS", "ENCODINGS", "FLAG_PRESOLVED",
           "FLAG_QUADRATIZED", "FLAG_EMBEDDED", "FLAG_AUTOSCALED", "FLAG_FP32_DYNAMICS", "FLAG_IC0_SHIFTED",
           "FLAG_EXACT_REF", "FLAG_LINE_SEARCH"]
