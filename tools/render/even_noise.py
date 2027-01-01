#!/usr/bin/env python3
"""Makes src/render/even_noise.h: blue noise, 64 x 64 and without a seam, in four pictures that have nothing to do with each other (needs numpy).

Void and cluster (Ulichney 1993): each pixel's number is its turn when pixels are set one by one, always where the widest gap is. So those below any
number are spread evenly, with no direction and no period to be seen: what is chosen by it is grain, never a grid.
"""
import pathlib
import numpy as np

N, SIGMA = 64, 1.5
d = np.minimum(np.arange(N), N - np.arange(N))
near = np.fft.fft2(np.exp(-(d[:, None] ** 2 + d[None, :] ** 2) / (2 * SIGMA**2)))
kernel = np.fft.ifft2(near).real


def ranks(seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    around = lambda at: np.roll(kernel, at, (0, 1))
    def crowd(dots): return np.fft.ifft2(np.fft.fft2(dots) * near).real
    most = lambda e, where: np.unravel_index(np.argmax(np.where(where, e, -np.inf)), e.shape)
    dots = np.zeros((N, N), bool)
    dots.flat[rng.choice(N * N, N * N // 10, False)] = True
    e = crowd(dots)
    while True:  # the first tenth: from the thickest crowd to the widest gap, until that is the same place
        a = most(e, dots)
        dots[a] = False
        e -= around(a)
        b = most(-e, ~dots)
        dots[b] = True
        e += around(b)
        if a == b: break
    rank, first, count = np.zeros((N, N), int), dots.copy(), int(dots.sum())
    left = e.copy()
    for r in range(count - 1, -1, -1):
        a = most(left, dots)
        dots[a], rank[a] = False, r
        left -= around(a)
    dots = first
    for r in range(count, N * N):
        b = most(-e, ~dots)
        dots[b], rank[b] = True, r
        e += around(b)
    return rank * 256 // (N * N)


four = np.stack([ranks(s) for s in (1, 2, 3, 4)], -1).reshape(-1)
lines = ["    " + ",".join(map(str, four[k : k + 64])) + "," for k in range(0, len(four), 64)]
out = pathlib.Path(__file__).resolve().parents[2] / "src/render/even_noise.h"
out.write_text(f"// Made by tools/render/even_noise.py: blue noise, four numbers a pixel. Do not edit.\n#pragma once\n\nnamespace nms {{\n\ninline constexpr int kEvenNoise = {N}; // a side\n"
               f"inline constexpr unsigned char kEvenNoiseIs[{len(four)}] = {{\n" + "\n".join(lines) + "\n};\n\n} // namespace nms\n")
