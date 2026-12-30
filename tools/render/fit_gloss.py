"""Fits how much of what is all round a rough surface mirrors (light.glsl, shares()): the two parts of the split sum of GGX with height-correlated
shadowing, by how rough it is and the cosine of the angle it is seen under. Prints the numbers for the shader and how far off the fit is."""
import math

def shares(nv, rough, rays=1024):
    a2 = rough ** 4; edge = whole = 0.0; vx = math.sqrt(1 - nv * nv)
    for i in range(rays):
        u, turn = (i + 0.5) / rays, i * 2.3999632297
        c = math.sqrt((1 - u) / (1 + (a2 - 1) * u)); vh = vx * math.sqrt(1 - c * c) * math.cos(turn) + nv * c
        nl = 2 * vh * c - nv
        if vh <= 0 or nl <= 0: continue
        w = 2 * vh * nl / c / (nl * math.sqrt(nv * nv * (1 - a2) + a2) + nv * math.sqrt(nl * nl * (1 - a2) + a2))
        edge += w * (1 - vh) ** 5; whole += w
    return edge / rays, whole / rays

def solve(rows, values, weights):
    n = len(rows[0]); m = [[sum(w * r[i] * r[j] for r, w in zip(rows, weights)) for j in range(n)] + [sum(w * r[i] * v for r, v, w in zip(rows, values, weights))] for i in range(n)]
    for i in range(n):
        p = max(range(i, n), key=lambda k: abs(m[k][i])); m[i], m[p] = m[p], m[i]
        for k in range(n):
            if k != i:
                f = m[k][i] / m[i][i]; m[k] = [x - f * y for x, y in zip(m[k], m[i])]
    return [m[i][n] / m[i][i] for i in range(n)]

at = [(0.04 + 0.06 * i, 0.1 + 0.075 * k) for i in range(17) for k in range(13)]
true = [shares(*p) for p in at]
low = [[1, r, v, v * r, v * v, r * r] for v, r in at]
edge = solve(low, [math.log2(max(e, 1e-5)) for e, _ in true], [max(e, 1e-5) ** 1.5 for e, _ in true])
high = [[1, r, v, v * r, r * r, v * r * r] for v, r in at]
whole = solve(high, [w for _, w in true], [1] * len(at))
fit = lambda k, row: sum(a * b for a, b in zip(k, row))
print('edge  = exp2 of', [round(x, 4) for x in edge], 'of 1, r, v, v r, v v, r r; worst off by', round(max(abs(2 ** fit(edge, l) - e) for l, (e, _) in zip(low, true)), 3))
print('whole =', [round(x, 4) for x in whole], 'of 1, r, v, v r, r r, v r r; worst off by', round(max(abs(fit(whole, h) - w) for h, (_, w) in zip(high, true)), 3))
for v, r in ((0.1, 0.75), (0.25, 0.75), (0.5, 0.75), (0.1, 0.3), (0.5, 0.3), (0.9, 0.3), (0.25, 1.0)):
    e, w = shares(v, r); print(f'  v {v} r {r}: edge {e:.4f} fit {2 ** fit(edge, [1, r, v, v * r, v * v, r * r]):.4f}, whole {w:.3f} fit {fit(whole, [1, r, v, v * r, r * r, v * r * r]):.3f}')
