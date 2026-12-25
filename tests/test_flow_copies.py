#!/usr/bin/env python3
"""The Python flow model has one source (integrations/shaders/mimea_flow.py) and one embedded copy (the Blender
add-on installs as a single file): the code between the COPY markers must be identical. flow_math must also give
the same numbers on plain floats (PyMath) and on numpy arrays (Maya's deformer), in air and in water."""
import os
import random
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")


def between(path):
    s = open(path, encoding="utf-8").read()
    a = s.index("\nTAU = 6.2831853")
    return s[a:s.index("# ---- END COPY ----", a)]


shared, blender = (between(os.path.join(ROOT, p)) for p in ("integrations/shaders/mimea_flow.py", "integrations/blender/mimea_blender.py"))
if shared != blender:
    print("FAIL: mimea_blender.py's copy of the flow model differs from integrations/shaders/mimea_flow.py")
    sys.exit(1)
sys.path.insert(0, os.path.join(ROOT, "integrations", "shaders"))
import mimea_flow as mf  # noqa: E402
try:
    import numpy as np
except ImportError:
    print("copies equal; SKIP numpy check (no numpy)")
    sys.exit(0)
rnd = random.Random(7)
NM = mf.numpy_math()
worst = 0.0
for water in (0.0, 1.0):
    P = dict(medium=water, height=12.0, sway_hz=0.45, lean_speed=30.0 if not water else 0.2, max_lean=0.4 if not water else 1.3,
             leaf_size=0.2, flutter_hz=5.0, stem_bend=1.0, dir_x=0.8, dir_z=0.6, wind_speed=15.0, gustiness=0.3, current=0.2,
             orbital=0.37, period=8.0, wavelength=30.0, water_dir_x=0.0, water_dir_z=1.0, local_wind=1.2, local_dir=0.3,
             local_water=0.8, local_water_dir=-0.5)
    n = 2000
    pts = [(rnd.uniform(-3, 3), rnd.uniform(0, 12), rnd.uniform(-3, 3)) for _ in range(n)]
    nrm = [(0.0, 1.0, 0.0)] * n
    uv1 = [(rnd.random(), rnd.random()) for _ in range(n)]
    uv2 = [(rnd.random(), rnd.random()) for _ in range(n)]
    A = lambda k, src: np.array([v[k] for v in src])  # noqa: E731
    q = mf.flow_math(P, (A(0, pts), A(1, pts), A(2, pts)), (A(0, nrm), A(1, nrm), A(2, nrm)), (A(0, uv1), A(1, uv1)),
                     (A(0, uv2), A(1, uv2)), (5.0, -2.0), 3.7, NM)
    for i in range(n):
        r = mf.flow_math(P, pts[i], nrm[i], uv1[i], uv2[i], (5.0, -2.0), 3.7, mf.PyMath)
        worst = max(worst, max(abs(r[k] - q[k][i]) for k in range(3)))
# Yaw invariance: seagrass at one place 200 m from the origin leans the same way in the world whatever its yaw
# (the wave phase comes from where it stands), and an interactor pushes it the same way.
import math  # noqa: E402
P.update(medium=1.0, height=0.3, dir_x=1.0, dir_z=0.0, local_dir=0.0, local_water_dir=0.0, stem_bend=0.0, leaf_size=0.3)
world, base, it, ref = (0.6, 0.8), (200.0, -130.0), (200.1, 0.0, -130.05, 0.4), None
for yaw in (0.0, 1.0, 2.5, 4.0):
    c, s = math.cos(yaw), math.sin(yaw)
    own = (c * world[0] + s * world[1], -s * world[0] + c * world[1])  # the world direction in the plant's axes
    P.update(water_dir_x=own[0], water_dir_z=own[1])
    piv = mf.turn_pivot(base, world, own)
    tip = mf.flow_math(P, (0.0, 0.3, 0.0), (0.0, 0.0, 0.0), (0.0, 0.0), (1.0, 0.2), piv, 3.7, mf.PyMath)
    ti = mf.turn_pivot((it[0], it[2]), world, own)
    q = mf.flow_push(tip, (0.0, 0.3, 0.0), (piv[0], 0.0, piv[1]), 0.3, (ti[0], it[1], ti[1], it[3]), mf.PyMath)
    got = [f for v in (tip, q) for f in (c * v[0] - s * v[2], v[1], s * v[0] + c * v[2])]  # back in the world
    ref = ref or got
    if max(abs(a - b) for a, b in zip(got, ref)) > 1e-9 or math.hypot(got[0], got[2]) < 0.01:
        print(f"FAIL: yaw {yaw}: tip {got} differs from the unrotated plant's {ref}")
        sys.exit(1)
print(f"copies equal; rotated plants move alike; numpy vs float max difference {worst:.2e} m")
sys.exit(0 if worst < 1e-9 else 1)
