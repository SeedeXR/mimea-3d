"""Mimea flow model in plain Python (integrations/WIND.md): the same maths as integrations/shaders/MimeaFlow.hlsl and
the studio's GLSL, written once on scalars with every function taken from a namespace M, so it runs on
- plain floats (PyMath: test references),
- numpy arrays (NumpyMath: Maya's deformer, one call per mesh),
- Blender Geometry Nodes sockets (mimea_blender._NodeMath builds the node graph from it).
No branches on values (mix instead), so all three agree. integrations/blender/mimea_blender.py embeds an exact copy
of everything below the COPY marker (its add-on installs as one file); tests/test_flow_copies.py keeps them equal.
"""
import math

# ---- COPY: mimea_blender.py embeds everything from here to END COPY ----
TAU = 6.2831853


def flow_math(P, p, n, uv1, uv2, pivot, t, M):
    """The flow model on scalars (M = _Ex for the node graph; tests pass a plain-float namespace). p, n: Mimea-frame
    (x, y, z); uv1/uv2: (x, y) as exported; pivot: plant base, metres (x, z), through turn_pivot; P: plant + weather values by name."""
    W, H = P["medium"], M.max(P["height"], 0.01)
    sway, ls, ml = P["sway_hz"], P["lean_speed"], P["max_lean"]
    leaf, ffz, sb = P["leaf_size"], P["flutter_hz"], P["stem_bend"]
    # Local conditions of this plant (MimeaFlowCore::localize): turn both flows, scale wind and water speeds.
    lc_, ls_ = M.cos(P["local_dir"]), M.sin(P["local_dir"])
    awx, awz = lc_ * P["dir_x"] - ls_ * P["dir_z"], ls_ * P["dir_x"] + lc_ * P["dir_z"]
    wc_, ws_ = M.cos(P["local_water_dir"]), M.sin(P["local_water_dir"])
    aqx, aqz = wc_ * P["water_dir_x"] - ws_ * P["water_dir_z"], ws_ * P["water_dir_x"] + wc_ * P["water_dir_z"]
    dx, dz = M.mix(awx, aqx, W), M.mix(awz, aqz, W)
    P = dict(P, wind_speed=P["wind_speed"] * P["local_wind"], current=P["current"] * P["local_water"],
             orbital=P["orbital"] * P["local_water"])

    def lean(u, k):
        return ml * (1.0 - M.exp(-M.pow(M.max(u, 0.0) / M.max(ls, 1e-3), k)))

    px, py, pz = p
    s = (pivot[0] + px) * dx + (pivot[1] + pz) * dz
    rnd = M.fract(pivot[0] * 0.7548776 + pivot[1] * 0.5698403)  # per-plant phase; stable in float32
    # Air: log-profile exposure, gusts and honami travelling at 1.5x the canopy-top wind.
    U = P["wind_speed"] * M.clamp(M.log(M.max(H, 0.02) / 0.01) / 6.9078, 0.15, 1.15)
    G = P["gustiness"]
    c = M.max(1.5 * U, 0.3)
    lam = M.max(6.0 * U, 12.0)
    g = 0.5 + 0.5 * (0.65 * M.sin(TAU * (s - c * t) / lam) + 0.35 * M.sin(TAU * (s - c * t) / (0.37 * lam) + 1.7))
    g = g * g
    Ue = U * (1.0 + G * (2.0 * g - 0.75))
    l0 = lean(U, 2.0)
    oscA = M.sin(TAU * (sway * t - s * sway / c) + 0.6 * rnd)
    thA = lean(Ue, 2.0) + 1.1 * G * l0 * oscA * (0.5 + g) + 0.004 * M.sin(TAU * (0.3 * sway * t + rnd)) * M.clamp(U / 1.5, 0.0, 1.0)
    thA = M.clamp(thA, -ml, 1.15 * ml)
    loadA = M.pow(M.clamp(U / 35.0, 0.0, 1.0), 1.83)
    envA = M.smoothstep(1.0, 2.6, Ue) * (1.0 - 0.8 * M.smoothstep(11.0, 35.0, U))
    # Water: current + linear-wave orbital motion (following the displacement) + monami.
    T, L = M.max(P["period"], 0.5), M.max(P["wavelength"], 1.0)
    ph = TAU * (s / L - t / T)
    reach = M.clamp(P["orbital"] * T / TAU / (0.6 * H), 0.0, 1.0)
    lc = lean(P["current"], 1.33)
    lw = lean(P["orbital"], 1.33) * reach
    mon = M.clamp((P["current"] - 0.1) / 0.2, 0.0, 1.0) * 0.25 * lc * M.sin(TAU * (s / 4.0 - 0.06 * t))
    oscW = -M.cos(ph)
    thW = M.clamp(lc + lw * oscW + mon, -ml, ml)
    loadW = M.clamp(M.abs(thW) / M.max(ml, 1e-3), 0.0, 1.0)
    envW = 0.3 + 0.7 * loadW
    theta, load = M.mix(thA, thW, W), M.mix(loadA, loadW, W)
    osc, env, Ue = M.mix(oscA, oscW, W), M.mix(envA, envW, W), Ue * (1.0 - W)

    # Stem bend: constant-curvature arc downstream, length kept (phi + 1e-5: no division by zero).
    phi = theta * sb + 1e-5
    u, v, y = px * dx + pz * dz, -px * dz + pz * dx, M.max(py, 0.0)
    a = phi * M.min(y / H, 1.0)
    over = M.max(py - H, 0.0)
    X = H / phi * (1.0 - M.cos(a)) + over * M.sin(a)
    Y = H / phi * M.sin(a) + over * M.cos(a)
    along, up, side = X + u * M.cos(a), Y - u * M.sin(a) + M.min(py, 0.0), v
    # Limbs: one phase per limb, ~2x the trunk frequency (water: the wave).
    w, lph = uv1[0], uv1[1] * TAU
    fb = M.mix(sway * 2.0, 1.0 / T, W) * (0.85 + 0.3 * uv1[1])
    ab = H * 0.07 * w * w * (0.02 + load)
    alongA = ab * (0.55 + 0.45 * M.sin(TAU * fb * t + lph))
    upA = ab * 0.35 * M.sin(TAU * fb * 1.37 * t + lph + 1.3)
    sideA = ab * 0.3 * M.sin(TAU * fb * 0.71 * t + lph + 2.1)
    alongW = H * 0.06 * w * w * load * (osc + 0.25 * M.sin(lph))
    sideW = ab * 0.25 * M.sin(TAU * fb * t + lph)
    along, up, side = along + M.mix(alongA, alongW, W), up + upA * (1.0 - W), side + M.mix(sideA, sideW, W)
    # Leaf flutter along the normal, and every leaf/blade arcing downstream from its own base.
    wf, fph = uv2[0], uv2[1] * TAU
    fa = leaf * 0.1 * wf * env
    fl = fa * M.sin(TAU * ffz * t + fph)
    along = along + fa * 0.35 * M.sin(TAU * ffz * 1.31 * t + fph + 0.9)
    rb = M.fract(uv2[1] * 7.13)
    phiAir = (1.0 - sb) * theta + sb * (1.2 * (1.0 - M.exp(-M.pow(M.max(Ue, 0.0) / 14.0, 2.0)))) * (1.0 + 0.25 * osc)
    phiWat = theta * (1.0 + 0.2 * M.gt(sb, 0.5))
    phiL = M.mix(phiAir, phiWat, W) * (0.8 + 0.4 * rb) + 1e-5
    aL = phiL * wf
    Lb = M.min(leaf, 1.2 * H)
    along = along + Lb * (1.0 - M.cos(aL)) / phiL
    up = up + Lb * M.sin(aL) / phiL - Lb * wf
    # Back to x, y, z; never through the ground.
    nx, ny, nz = n
    qx = dx * along - dz * side + nx * fl
    qz = dz * along + dx * side + nz * fl
    qy = M.max(up + ny * fl, M.min(py, 0.0))
    return qx, qy, qz


def turn_pivot(pivot, dw, dl):
    """MimeaFlowCore::turn: a world position (x, z) in the axes of a rotated plant. dw, dl: the flow direction in the
    world and in the plant's frame, unit (x, z); the angle between them is the plant's yaw."""
    c, s = dw[0] * dl[0] + dw[1] * dl[1], dw[0] * dl[1] - dw[1] * dl[0]
    return c * pivot[0] - s * pivot[1], s * pivot[0] + c * pivot[1]


def flow_push(q, p0, pivot3, H, it, M):
    """MimeaFlowCore::push on scalars: interactor it = (x, y, z, radius) in metres (radius 0 = off) pushes the moved
    vertex q aside; p0 = rest position, pivot3 = plant base (x, y, z). Turn the x, z of both with turn_pivot."""
    wx, wz = pivot3[0] + p0[0], pivot3[2] + p0[2]
    dx, dz = wx - it[0], wz - it[2]
    dist = M.sqrt(dx * dx + dz * dz)
    f = M.clamp(1.0 - dist / M.max(it[3], 1e-4), 0.0, 1.0) * M.gt(it[3], 0.0)
    f = f * f * M.clamp(1.0 - M.abs(pivot3[1] - it[1]) / (it[3] + H), 0.0, 1.0)
    a = 0.8 * it[3] * f * M.clamp(p0[1] / M.max(H, 0.01), 0.0, 1.0)
    inv = 1.0 / M.max(dist, 1e-4)
    qx, qy, qz = q[0] + dx * inv * a, q[1], q[2] + dz * inv * a
    low = M.sqrt(M.max(qy * qy - a * a, 0.0225 * qy * qy))
    return qx, M.mix(qy, low, M.gt(qy, 0.0)), qz
# ---- END COPY ----


class PyMath:
    """flow_math on plain floats."""
    sin, cos, exp, log, sqrt = math.sin, math.cos, math.exp, math.log, math.sqrt
    max, min, abs = staticmethod(max), staticmethod(min), staticmethod(abs)

    @staticmethod
    def pow(a, b): return a ** b if a > 0 else 0.0
    @staticmethod
    def fract(x): return x - math.floor(x)
    @staticmethod
    def clamp(x, lo, hi): return min(max(x, lo), hi)
    @staticmethod
    def mix(a, b, t): return a + (b - a) * t
    @staticmethod
    def gt(a, b): return 1.0 if a > b else 0.0
    @staticmethod
    def smoothstep(e0, e1, x):
        t = min(max((x - e0) / (e1 - e0), 0.0), 1.0)
        return t * t * (3.0 - 2.0 * t)


def numpy_math():
    """flow_math on numpy arrays (vertex positions of a whole mesh at once)."""
    import numpy as np

    class NumpyMath:
        sin, cos, exp, log, sqrt, abs = np.sin, np.cos, np.exp, np.log, np.sqrt, np.abs
        max, min = staticmethod(np.maximum), staticmethod(np.minimum)

        @staticmethod
        def pow(a, b): return np.power(np.maximum(a, 0.0), b)
        @staticmethod
        def fract(x): return x - np.floor(x)
        @staticmethod
        def clamp(x, lo, hi): return np.minimum(np.maximum(x, lo), hi)
        @staticmethod
        def mix(a, b, t): return a + (b - a) * t
        @staticmethod
        def gt(a, b): return np.where(np.greater(a, b), 1.0, 0.0)
        @staticmethod
        def smoothstep(e0, e1, x):
            t = np.minimum(np.maximum((x - e0) / (e1 - e0), 0.0), 1.0)
            return t * t * (3.0 - 2.0 * t)
    return NumpyMath
