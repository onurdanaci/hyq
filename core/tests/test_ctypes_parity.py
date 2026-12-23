#!/usr/bin/env python3
"""Verify bitwise equality between C `hyq_run` and a Python `ctypes` driver loop over libhyq_core."""
import ctypes
import struct
import sys
from pathlib import Path

HYQ_ABI = 3
HYQ_DONE = 0
HYQ_NEED_DATA = 1
HYQ_RY = 8
HYQ_RZ = 9
HYQ_CX = 12
HYQ_AVERAGES = 1


class HyqAngle(ctypes.Structure):
    _fields_ = [("param", ctypes.c_int32), ("reserved", ctypes.c_int32), ("scale", ctypes.c_double), ("shift", ctypes.c_double)]


class HyqOp(ctypes.Structure):
    _fields_ = [
        ("gate", ctypes.c_int32),
        ("q", ctypes.c_int32 * 2),
        ("reserved", ctypes.c_int32),
        ("a", HyqAngle * 3),
        ("x", ctypes.c_uint64),
        ("z", ctypes.c_uint64),
    ]


class HyqCircuit(ctypes.Structure):
    _fields_ = [
        ("id", ctypes.c_uint64),
        ("nqubits", ctypes.c_int32),
        ("nparams", ctypes.c_int32),
        ("nops", ctypes.c_size_t),
        ("ops", ctypes.POINTER(HyqOp)),
    ]


class HyqPauli(ctypes.Structure):
    _fields_ = [("x", ctypes.c_uint64), ("z", ctypes.c_uint64), ("coeff", ctypes.c_double)]


class HyqObservable(ctypes.Structure):
    _fields_ = [("nterms", ctypes.c_size_t), ("terms", ctypes.POINTER(HyqPauli))]


class HyqItem(ctypes.Structure):
    _fields_ = [
        ("circuit", ctypes.POINTER(HyqCircuit)),
        ("theta", ctypes.POINTER(ctypes.c_double)),
        ("tail", ctypes.POINTER(HyqCircuit)),
        ("kind", ctypes.c_int32),
        ("fold", ctypes.c_int32),
        ("shots", ctypes.c_uint64),
        ("nobs", ctypes.c_size_t),
        ("obs", ctypes.POINTER(HyqObservable)),
    ]


class HyqRequest(ctypes.Structure):
    _fields_ = [("id", ctypes.c_uint64), ("nitems", ctypes.c_size_t), ("items", ctypes.POINTER(HyqItem))]


class HyqCost(ctypes.Structure):
    _fields_ = [
        ("circuits", ctypes.c_uint64),
        ("shots", ctypes.c_uint64),
        ("two_qubit_gates", ctypes.c_uint64),
        ("seconds", ctypes.c_double),
    ]


class HyqResult(ctypes.Structure):
    _fields_ = [
        ("status", ctypes.c_int32),
        ("flags", ctypes.c_uint32),
        ("mean", ctypes.POINTER(ctypes.c_double)),
        ("var", ctypes.POINTER(ctypes.c_double)),
        ("nkeys", ctypes.c_size_t),
        ("keys", ctypes.POINTER(ctypes.c_uint64)),
        ("counts", ctypes.POINTER(ctypes.c_uint64)),
        ("state", ctypes.POINTER(ctypes.c_double)),
    ]


class HyqReply(ctypes.Structure):
    _fields_ = [
        ("request_id", ctypes.c_uint64),
        ("nitems", ctypes.c_size_t),
        ("results", ctypes.POINTER(HyqResult)),
        ("cost", HyqCost),
    ]


RUN_FN = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.POINTER(HyqRequest), ctypes.POINTER(ctypes.POINTER(HyqReply)))
ERR_FN = ctypes.CFUNCTYPE(ctypes.c_char_p, ctypes.c_void_p)
DESTROY_FN = ctypes.CFUNCTYPE(None, ctypes.c_void_p)
QUOTE_FN = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.POINTER(HyqRequest), ctypes.POINTER(HyqCost))


class HyqBackend(ctypes.Structure):
    _fields_ = [
        ("abi", ctypes.c_uint32),
        ("self", ctypes.c_void_p),
        ("run", RUN_FN),
        ("error", ERR_FN),
        ("destroy", DESTROY_FN),
        ("quote", QUOTE_FN),
    ]


NEXT_FN = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.POINTER(ctypes.POINTER(HyqRequest)))
FEED_FN = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.POINTER(HyqReply))
REPORT_FN = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p)


class HyqAlg(ctypes.Structure):
    _fields_ = [
        ("abi", ctypes.c_uint32),
        ("self", ctypes.c_void_p),
        ("next", NEXT_FN),
        ("feed", FEED_FN),
        ("report", REPORT_FN),
        ("error", ERR_FN),
        ("destroy", DESTROY_FN),
    ]


def build_fixture():
    ops = (HyqOp * 3)()
    ops[0].gate = HYQ_RY
    ops[0].q[0] = 0
    ops[0].a[0] = HyqAngle(0, 0, 1.0, 0.0)
    ops[1].gate = HYQ_CX
    ops[1].q[0], ops[1].q[1] = 0, 1
    ops[2].gate = HYQ_RZ
    ops[2].q[0] = 1
    ops[2].a[0] = HyqAngle(-1, 0, 0.0, 0.3)

    circ = HyqCircuit(1, 2, 1, 3, ops)
    terms = (HyqPauli * 2)(HyqPauli(0, 3, 0.8), HyqPauli(1, 0, -0.35))
    obs = HyqObservable(2, terms)
    return ops, circ, terms, obs


def bits64(x: float) -> int:
    return struct.unpack("<Q", struct.pack("<d", x))[0]


def main():
    if len(sys.argv) < 2:
        sys.exit("usage: test_ctypes_parity.py /path/to/libhyq_core.{dylib,so}")
    lib = ctypes.CDLL(str(Path(sys.argv[1]).resolve()))
    lib.hyq_ref_statevector_new.argtypes = [ctypes.c_uint64]
    lib.hyq_ref_statevector_new.restype = ctypes.POINTER(HyqBackend)
    lib.hyq_run.argtypes = [ctypes.POINTER(HyqAlg), ctypes.POINTER(HyqBackend), ctypes.c_void_p, ctypes.POINTER(HyqCost)]
    lib.hyq_run.restype = ctypes.c_int

    seed = 2026122399
    shots = 2048
    nsteps = 8

    # --- Run 1: Driven completely inside C `hyq_run` ---
    ops1, circ1, terms1, obs1 = build_fixture()
    theta1 = ctypes.c_double(0.7)
    item1 = HyqItem(ctypes.pointer(circ1), ctypes.pointer(theta1), None, HYQ_AVERAGES, 1, shots, 1, ctypes.pointer(obs1))
    req1 = HyqRequest(0, 1, ctypes.pointer(item1))
    c_history = []
    step1 = [0]

    @NEXT_FN
    def c_next(_self, out_ptr):
        if step1[0] >= nsteps:
            return HYQ_DONE
        req1.id = 500 + step1[0]
        out_ptr[0] = ctypes.pointer(req1)
        return HYQ_NEED_DATA

    @FEED_FN
    def c_feed(_self, rep_ptr):
        rep = rep_ptr.contents
        m = rep.results[0].mean[0]
        v = rep.results[0].var[0]
        c_history.append((bits64(m), bits64(v), bits64(theta1.value)))
        theta1.value = theta1.value + 0.35 * (m + 0.25)
        step1[0] += 1
        return 0

    @REPORT_FN
    def dummy_rep(_s, _o):
        return 0

    @ERR_FN
    def dummy_err(_s):
        return b""

    @DESTROY_FN
    def dummy_destroy(_s):
        pass

    alg = HyqAlg(HYQ_ABI, None, c_next, c_feed, dummy_rep, dummy_err, dummy_destroy)
    b1 = lib.hyq_ref_statevector_new(seed)
    cost1 = HyqCost()
    rc = lib.hyq_run(ctypes.pointer(alg), b1, None, ctypes.pointer(cost1))
    assert rc == 0, f"hyq_run failed with {rc}"

    # --- Run 2: Stepped completely from Python loop ---
    ops2, circ2, terms2, obs2 = build_fixture()
    theta2 = ctypes.c_double(0.7)
    item2 = HyqItem(ctypes.pointer(circ2), ctypes.pointer(theta2), None, HYQ_AVERAGES, 1, shots, 1, ctypes.pointer(obs2))
    req2 = HyqRequest(0, 1, ctypes.pointer(item2))
    b2 = lib.hyq_ref_statevector_new(seed)
    py_history = []
    rep_out = ctypes.POINTER(HyqReply)()

    for st in range(nsteps):
        req2.id = 500 + st
        rc2 = b2.contents.run(b2.contents.self, ctypes.pointer(req2), ctypes.byref(rep_out))
        assert rc2 == 0, f"python backend.run failed with {rc2}"
        m = rep_out.contents.results[0].mean[0]
        v = rep_out.contents.results[0].var[0]
        py_history.append((bits64(m), bits64(v), bits64(theta2.value)))
        theta2.value = theta2.value + 0.35 * (m + 0.25)

    b1.contents.destroy(b1.contents.self)
    b2.contents.destroy(b2.contents.self)

    assert c_history == py_history, f"Bitwise mismatch!\nC : {c_history}\nPy: {py_history}"
    print(f"ctypes parity: BITWISE EQUAL across all {nsteps} steps ({shots} shots/step).")


if __name__ == "__main__":
    main()
