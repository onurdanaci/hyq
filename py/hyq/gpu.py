"""CUDA GPU simulator backends (r021a, include/hyq/gpu.h): drop-in `Backend`s for every hyq algorithm and wrapper.

    import hyq
    if hyq.gpu_available():
        print(hyq.gpu_info())                                      # name, compute capability, VRAM
        sim = hyq.GpuNoiselessSim(hyq._abi.HYQ_SIM_NATIVE_SV)       # 1..26 qubits
        noisy = hyq.GpuNoisySim(hw, compiler, method=hyq._abi.HYQ_SIM_TRAJECTORIES)

The GPU backends keep the CPU simulator's validation, calibration, compile cache, readout model, keyed shot sampler and
honesty flags on the host; only the state evolution (and small readouts) runs on the device. With the same seed,
PTM_PAULI / SUPEROP_2N / NATIVE_SV counts equal the CPU engine's. On a CPU-only build (macOS / Apple Silicon,
HYQ_CUDA=0) `gpu_available()` is False and the constructors raise HyqError(HYQ_E_UNSUPPORTED).
A request larger than the device's free memory (minus a 128 MiB reserve) raises HyqError(HYQ_E_MEMORY); the backend
stays usable.

Ownership (Trap #38): GpuNoisySim borrows its Compiler exactly as NoisySim does; the compiler's C destroy is deferred
until the simulator is gone.
"""
from __future__ import annotations

import ctypes
from ctypes import POINTER, byref, c_char, c_int, c_int32, c_size_t, c_uint64, c_void_p
from dataclasses import dataclass
from typing import Optional, Tuple

from . import _abi
from .backends import U64, Backend, Compiler
from .hardware import Hardware
from .report import HyqError

lib = _abi.lib


class HyqGpuInfo(ctypes.Structure):
    """hyq_gpu_info (include/hyq/gpu.h), 176 bytes on LP64."""
    _fields_ = [("struct_size", c_size_t), ("available", c_int32), ("device_count", c_int32), ("device_id", c_int32),
                ("compute_major", c_int32), ("compute_minor", c_int32), ("reserved", c_int32),
                ("total_vram_bytes", c_uint64), ("free_vram_bytes", c_uint64), ("name", c_char * 128)]


if ctypes.sizeof(HyqGpuInfo) != 176 or HyqGpuInfo.total_vram_bytes.offset != 32 or HyqGpuInfo.name.offset != 48:
    raise ImportError("hyq.gpu: hyq_gpu_info layout mismatch (sizeof %d, expected 176)" % ctypes.sizeof(HyqGpuInfo))

_SYMBOLS = ("hyq_gpu_available", "hyq_gpu_query", "hyq_sim_gpu_noiseless_new", "hyq_sim_gpu_noisy_new")
#: False if the loaded libhyq predates r021a (no GPU entry points at all)
HAVE_GPU_SYMBOLS = all(hasattr(lib, s) for s in _SYMBOLS)
if HAVE_GPU_SYMBOLS:
    _PB = POINTER(_abi.HyqBackend)
    lib.hyq_gpu_available.restype, lib.hyq_gpu_available.argtypes = c_int32, []
    lib.hyq_gpu_query.restype, lib.hyq_gpu_query.argtypes = c_int, [c_int32, POINTER(HyqGpuInfo)]
    lib.hyq_sim_gpu_noiseless_new.restype = _PB
    lib.hyq_sim_gpu_noiseless_new.argtypes = [c_int32, c_int32, c_uint64]
    lib.hyq_sim_gpu_noisy_new.restype = _PB
    # compile_cb is typed c_void_p: the C symbol hyq_compiler_run is passed directly, never a Python trampoline
    lib.hyq_sim_gpu_noisy_new.argtypes = [POINTER(_abi.HyqHardware), POINTER(_abi.HyqSimOptions), c_void_p, c_void_p,
                                          c_int32, c_uint64]


@dataclass(frozen=True)
class GpuInfo:
    available: bool
    device_count: int
    device_id: int
    compute_capability: Tuple[int, int]
    total_vram_bytes: int
    free_vram_bytes: int
    name: str

    def __str__(self) -> str:
        if not self.available:
            return "GpuInfo(no CUDA device available)"
        return "GpuInfo(%s, sm_%d%d, %.0f MiB total, %.0f MiB free, device %d of %d)" % (
            self.name, self.compute_capability[0], self.compute_capability[1], self.total_vram_bytes / 2 ** 20,
            self.free_vram_bytes / 2 ** 20, self.device_id, self.device_count)


def gpu_available() -> bool:
    """True if this libhyq was built with CUDA and sees at least one device."""
    return bool(HAVE_GPU_SYMBOLS and lib.hyq_gpu_available())


def gpu_info(device_id: int = 0) -> GpuInfo:
    """hyq_gpu_query: device properties and live VRAM. On a CPU-only build device 0 reports available=False."""
    did = _abi.check_int("device_id", device_id, 0, 2 ** 31 - 1)
    if not HAVE_GPU_SYMBOLS:
        if did:
            raise HyqError(_abi.HYQ_E_ARG, "device_id %d: this libhyq has no GPU support" % did)
        return GpuInfo(False, 0, 0, (0, 0), 0, 0, "")
    inf = HyqGpuInfo()
    inf.struct_size = ctypes.sizeof(inf)
    rc = lib.hyq_gpu_query(did, byref(inf))
    if rc < 0:
        raise HyqError(rc, "hyq_gpu_query(%d) failed" % did)
    return GpuInfo(bool(inf.available), int(inf.device_count), int(inf.device_id),
                   (int(inf.compute_major), int(inf.compute_minor)), int(inf.total_vram_bytes),
                   int(inf.free_vram_bytes), inf.name.decode("utf-8", "replace"))


def _require_device(did: int, what: str) -> int:
    """`did` is already validated; called last, so bad arguments raise ValueError / TypeError on any build."""
    if not gpu_available():
        raise HyqError(_abi.HYQ_E_UNSUPPORTED, "%s: no CUDA device (CPU-only build, e.g. macOS / HYQ_CUDA=0)" % what)
    n = gpu_info(0).device_count
    if did >= n:
        raise HyqError(_abi.HYQ_E_ARG, "%s: device_id %d >= device_count %d" % (what, did, n))
    return did


class GpuNoiselessSim(Backend):
    """hyq_sim_gpu_noiseless_new: NATIVE_SV (1..26 qubits), PTM_PAULI or SUPEROP_2N (1..13)."""

    def __init__(self, method: int = _abi.HYQ_SIM_NATIVE_SV, device_id: int = 0, seed: int = 1):
        did = _abi.check_int("device_id", device_id, 0, 2 ** 31 - 1)
        m = _abi.check_int("method", method, -2 ** 31, 2 ** 31 - 1)
        sd = _abi.check_int("seed", seed, 0, U64)
        if m not in (_abi.HYQ_SIM_NATIVE_SV, _abi.HYQ_SIM_PTM_PAULI, _abi.HYQ_SIM_SUPEROP_2N):
            raise HyqError(_abi.HYQ_E_UNSUPPORTED, "GpuNoiselessSim: method %d not in {NATIVE_SV, PTM_PAULI, SUPEROP_2N}" % m)
        self.device_id = _require_device(did, "GpuNoiselessSim")
        super().__init__(lib.hyq_sim_gpu_noiseless_new(m, did, sd), "hyq_sim_gpu_noiseless_new")


class GpuNoisySim(Backend):
    """hyq_sim_gpu_noisy_new: PTM_PAULI / SUPEROP_2N (1..13 active qubits) or TRAJECTORIES (1..24), same options and
    compile callback as NoisySim (the C hyq_compiler_run symbol, no Python trampoline)."""

    def __init__(self, hw: Hardware, compiler: Optional[Compiler] = None, device_id: int = 0, seed: int = 1,
                 **sim_options):
        did = _abi.check_int("device_id", device_id, 0, 2 ** 31 - 1)
        sd = _abi.check_int("seed", seed, 0, U64)
        self._opts = _abi.fill_options(_abi.HyqSimOptions(), lib.hyq_sim_options_init, sim_options, "GpuNoisySim")
        if self._opts.method not in (_abi.HYQ_SIM_PTM_PAULI, _abi.HYQ_SIM_SUPEROP_2N, _abi.HYQ_SIM_TRAJECTORIES):
            raise HyqError(_abi.HYQ_E_UNSUPPORTED,
                           "GpuNoisySim: method %d not in {PTM_PAULI, SUPEROP_2N, TRAJECTORIES}" % self._opts.method)
        self.device_id = _require_device(did, "GpuNoisySim")
        self._hw = hw
        cb = _abi.COMPILER_RUN_ADDR if compiler is not None else None
        ch = compiler.handle if compiler is not None else None
        super().__init__(lib.hyq_sim_gpu_noisy_new(hw.ptr, byref(self._opts), cb, ch, did, sd),
                         "hyq_sim_gpu_noisy_new", (compiler,) if compiler is not None else ())
