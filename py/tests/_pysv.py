"""Tiny pure-Python statevector oracle for the r022a tests (stdlib only; bit q of an index = qubit q).

PySV exposes the same gate-method names as hyq.Circuit for the gates it supports, so one builder function
`prep(c, A)` can fill a hyq.Circuit (A = [hyq.param(i), ...]) and a PySV (A = [floats]) identically.
Conventions match core.h / ref_sim: RX/RY/RZ(t) = exp(-i t P / 2); RZZ(t) = exp(-i t Z Z / 2);
U3(a0, a1, a2) = RZ(a1) RY(a0) RZ(a2) exactly; SX = 0.5 [[1+i, 1-i], [1-i, 1+i]]; CX(control, target).
"""
from __future__ import annotations

import cmath
import math
from typing import List, Sequence


def _rx(t):
    c, s = math.cos(t / 2), math.sin(t / 2)
    return ((c, -1j * s), (-1j * s, c))


def _ry(t):
    c, s = math.cos(t / 2), math.sin(t / 2)
    return ((c, -s), (s, c))


def _rz(t):
    return ((cmath.exp(-0.5j * t), 0), (0, cmath.exp(0.5j * t)))


def _mul(a, b):
    return tuple(tuple(sum(a[i][k] * b[k][j] for k in range(2)) for j in range(2)) for i in range(2))


R2 = 1 / math.sqrt(2)
_FIXED = {"h": ((R2, R2), (R2, -R2)), "x": ((0, 1), (1, 0)), "y": ((0, -1j), (1j, 0)), "z": ((1, 0), (0, -1)),
          "s": ((1, 0), (0, 1j)), "sdg": ((1, 0), (0, -1j)),
          "sx": ((0.5 + 0.5j, 0.5 - 0.5j), (0.5 - 0.5j, 0.5 + 0.5j))}


class PySV:
    def __init__(self, n: int):
        self.n = n
        self.a: List[complex] = [0j] * (1 << n)
        self.a[0] = 1 + 0j

    def _one(self, q: int, m) -> "PySV":
        b = 1 << q
        for i in range(len(self.a)):
            if not i & b:
                x, y = self.a[i], self.a[i | b]
                self.a[i], self.a[i | b] = m[0][0] * x + m[0][1] * y, m[1][0] * x + m[1][1] * y
        return self

    def __getattr__(self, name):
        if name in _FIXED:
            return lambda q: self._one(q, _FIXED[name])
        raise AttributeError(name)

    def rx(self, q, t): return self._one(q, _rx(t))
    def ry(self, q, t): return self._one(q, _ry(t))
    def rz(self, q, t): return self._one(q, _rz(t))
    def u3(self, q, a0, a1, a2): return self._one(q, _mul(_rz(a1), _mul(_ry(a0), _rz(a2))))

    def cx(self, c, t):
        bc, bt = 1 << c, 1 << t
        for i in range(len(self.a)):
            if i & bc and not i & bt:
                self.a[i], self.a[i | bt] = self.a[i | bt], self.a[i]
        return self

    def cz(self, c, t):
        for i in range(len(self.a)):
            if (i >> c) & 1 and (i >> t) & 1:
                self.a[i] = -self.a[i]
        return self

    def swap(self, p, q):
        for i in range(len(self.a)):
            if (i >> p) & 1 and not (i >> q) & 1:
                j = (i & ~(1 << p)) | (1 << q)
                self.a[i], self.a[j] = self.a[j], self.a[i]
        return self

    def rzz(self, p, q, t):
        for i in range(len(self.a)):
            par = ((i >> p) ^ (i >> q)) & 1
            self.a[i] *= cmath.exp((0.5j if par else -0.5j) * t)
        return self


def pauli_apply(a: Sequence[complex], x: int, z: int) -> List[complex]:
    """P|a> for P = i^{popcount(x & z)} X^x Z^z (so 'Y' = iXZ is the Hermitian Pauli Y)."""
    ph = 1j ** bin(x & z).count("1")
    out = [0j] * len(a)
    for i, v in enumerate(a):
        out[i ^ x] += ph * (-1 if bin(i & z).count("1") & 1 else 1) * v
    return out


def inner(a: Sequence[complex], b: Sequence[complex]) -> complex:
    return sum(u.conjugate() * v for u, v in zip(a, b))


def expect(a: Sequence[complex], x: int, z: int) -> float:
    return inner(a, pauli_apply(a, x, z)).real


def label_xz(label: str):
    x = z = 0
    for k, ch in enumerate(reversed(label)):
        if ch in "XY":
            x |= 1 << k
        if ch in "ZY":
            z |= 1 << k
    return x, z
