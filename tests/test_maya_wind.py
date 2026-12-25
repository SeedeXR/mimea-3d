#!/usr/bin/env python3
"""Maya wind and water check: export oak (fbx + glb) and a small Thalassia meadow, then in mayapy:
- Maya's FBX importer and the mimea_wind V convention (matched against the glb's TEXCOORD_1);
- mimea_maya.add_wind on the oak: ground still, leaf tips move, every vertex equals flow_math (plain floats);
- import_meadow: the exact path (one deformed copy per plant) and the instancer path (every plant instanced).
Usage: test_maya_wind.py <mimea binary> [mayapy]. Exits 0 (skip) without Maya. Runs itself again inside mayapy."""
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
MAYAPY = "/Applications/Autodesk/maya2027/Maya.app/Contents/bin/mayapy"


def outside(mimea, mayapy):
    if not mayapy or not os.path.exists(mayapy):
        print("SKIP: Maya not installed")
        return 0
    out = tempfile.mkdtemp(prefix="mimea_mwind_")
    try:
        subprocess.run([mimea, os.path.join(ROOT, "presets", "oak.species"), "-o", out, "-f", "fbx,glb", "-l", "1"],
                       check=True, capture_output=True)
        subprocess.run([mimea, "scatter", os.path.join(ROOT, "presets", "marine", "thalassia_hemprichii.species"), "-o",
                        os.path.join(out, "meadow"), "-f", "fbx", "-l", "1", "--area", "1", "--max", "30", "--variants", "2"],
                       check=True, capture_output=True)
        rc = 0
        for engine in ("compiled", "python"):  # the C++ plug-in (when built) and the Python fallback, same checks
            env = dict(os.environ, MIMEA_MAYA_PLUGIN="python") if engine == "python" else dict(os.environ)
            r = subprocess.run([mayapy, os.path.abspath(__file__), "--inside", out], capture_output=True, text=True, env=env)
            print("\n".join(l for l in r.stdout.splitlines() if l.startswith(("maya", "FAIL", "PASS"))))
            if r.returncode:
                print(r.stdout[-3000:], r.stderr[-3000:])
            rc |= r.returncode
        return rc
    finally:
        shutil.rmtree(out, ignore_errors=True)


def glb_wind(path):
    """(position, TEXCOORD_1) of every vertex of the glb's first mesh (wind sets: normalized uint16)."""
    b = open(path, "rb").read()
    n = struct.unpack_from("<I", b, 12)[0]
    j = json.loads(b[20:20 + n])
    m = struct.unpack_from("<I", b, 20 + n)[0]
    bin_ = b[28 + n:28 + n + m]
    out = []
    for prim in j["meshes"][0]["primitives"]:
        def acc(i):
            a = j["accessors"][i]
            v = j["bufferViews"][a["bufferView"]]
            fmt, size, scale = {5126: ("f", 4, 1.0), 5123: ("H", 2, 65535.0)}[a["componentType"]]
            k = {"VEC2": 2, "VEC3": 3}[a["type"]]
            off = v.get("byteOffset", 0) + a.get("byteOffset", 0)
            stride = v.get("byteStride", size * k)
            return [tuple(x / scale for x in struct.unpack_from("<%d%s" % (k, fmt), bin_, off + stride * e)) for e in range(a["count"])]
        pos, wind = acc(prim["attributes"]["POSITION"]), acc(prim["attributes"]["TEXCOORD_1"])
        out += list(zip(pos, wind))
    return out


def inside(out):
    import math
    import maya.standalone
    maya.standalone.initialize()
    import maya.cmds as cmds
    import maya.api.OpenMaya as om2
    sys.path.insert(0, os.path.join(ROOT, "integrations", "maya"))
    sys.path.insert(0, os.path.join(ROOT, "integrations", "shaders"))
    import mimea_maya as mm
    import mimea_flow as mf
    fails = []

    def check(ok, msg):
        print(("maya: ok   " if ok else "FAIL ") + msg)
        if not ok:
            fails.append(msg)

    fbx = os.path.join(out, "oak.fbx")
    nodes = mm.import_fbx(fbx)
    lod0 = [n for n in cmds.ls(nodes, type="transform", long=True) if n.split("|")[-1].endswith("_LOD0")][0]
    shape = cmds.listRelatives(lod0, shapes=True, fullPath=True, noIntermediate=True)[0]

    # V convention: match Maya vertices to glb vertices by position (Maya cm = Mimea m x 100 after unit conversion).
    sel = om2.MSelectionList()
    sel.add(shape)
    fn = om2.MFnMesh(sel.getDagPath(0))
    pts = fn.getPoints(om2.MSpace.kObject)
    us, vs = fn.getUVs("mimea_wind")
    counts, ids = fn.getAssignedUVs("mimea_wind")
    _, verts = fn.getVertices()
    uv_of = {}
    for k in range(len(verts)):
        uv_of[verts[k]] = (us[ids[k]], vs[ids[k]])
    k_unit = max(p.y for p in pts) / max(p[0][1] for p in glb_wind(os.path.join(out, "oak.glb")))
    lookup = {}
    for i, p in enumerate(pts):
        lookup.setdefault((round(p.x / k_unit, 3), round(p.y / k_unit, 3), round(p.z / k_unit, 3)), i)
    flipped = plain = tested = 0
    for pos, w in glb_wind(os.path.join(out, "oak.glb"))[::97]:
        i = lookup.get(tuple(round(c, 3) for c in pos))
        if i is None or i not in uv_of:
            continue
        tested += 1
        u, v = uv_of[i]
        plain += abs(u - w[0]) < 1e-3 and abs(v - w[1]) < 1e-3
        flipped += abs(u - w[0]) < 1e-3 and abs(v - (1 - w[1])) < 1e-3
    print(f"maya: unit scale {k_unit:.3f} units/m; V matches plain {plain}/{tested}, flipped {flipped}/{tested}")
    check(tested > 20 and (plain == tested) != (flipped == tested), "mimea_wind V convention is consistent")
    check((flipped == tested) == mm.FBX_FLIPS_V, f"FBX_FLIPS_V = {mm.FBX_FLIPS_V} matches Maya's FBX importer")

    # Wind on the oak, off the origin and turned: ground still, tips move, equals flow_math vertex by vertex.
    cmds.xform(lod0, worldSpace=True, translation=(300, 0, -200), rotation=(0, 25, 0))
    normals = fn.getVertexNormals(False, om2.MSpace.kObject)  # rest normals, before the deformer is attached
    import time
    node = mm.add_wind(lod0, fbx, beaufort=6, direction_deg=30)
    plugin = mm.load_plugin()
    print(f"maya: deformer plug-in {plugin}")
    rest = [om2.MPoint(p) for p in pts]

    def deformed(frame):
        cmds.currentTime(frame)
        return om2.MFnMesh(sel.getDagPath(0)).getPoints(om2.MSpace.kObject)

    a = deformed(1)
    t0 = time.time()
    for f in range(2, 12):
        deformed(f)
    per_frame = (time.time() - t0) / 10
    b = deformed(40)
    print(f"maya: {plugin}: {per_frame * 1000:.1f} ms per frame for {len(rest)} vertices")
    fps = om2.MTime(1, om2.MTime.kSeconds).asUnits(om2.MTime.uiUnit())
    t = 40.0 / fps
    g = lambda at: cmds.getAttr(node + "." + at)  # noqa: E731
    P = {mf_key: g(attr) for attr, mf_key in (("medium", "medium"), ("height", "height"), ("swayHz", "sway_hz"),
         ("leanSpeed", "lean_speed"), ("maxLean", "max_lean"), ("leafSize", "leaf_size"), ("flutterHz", "flutter_hz"),
         ("stemBend", "stem_bend"), ("windSpeed", "wind_speed"), ("gustiness", "gustiness"), ("flowDirX", "dir_x"),
         ("flowDirZ", "dir_z"), ("waterDirX", "water_dir_x"), ("waterDirZ", "water_dir_z"), ("current", "current"),
         ("orbital", "orbital"), ("period", "period"), ("wavelength", "wavelength"), ("localWind", "local_wind"),
         ("localWindDir", "local_dir"), ("localWater", "local_water"), ("localWaterDir", "local_water_dir"))}
    k = g("unitScale")
    fus, fvs = fn.getUVs("mimea_flutter")
    _, fids = fn.getAssignedUVs("mimea_flutter")
    fl_of = {verts[j]: (fus[fids[j]], fvs[fids[j]]) for j in range(len(verts))}
    m = cmds.xform(lod0, query=True, matrix=True, worldSpace=True)
    a30, dl = math.radians(30), (P["dir_x"], P["dir_z"])
    pivot = mf.turn_pivot((m[12] / k, m[14] / k), (math.cos(a30), math.sin(a30)), dl)
    check(abs(math.cos(a30) * dl[0] + math.sin(a30) * dl[1] - math.cos(math.radians(25))) < 1e-5, "the plant's yaw is in its flow direction")
    again = mm.add_wind(lod0, fbx, beaufort=6, direction_deg=30)
    check(len(cmds.ls(type=mm.DEFORMER)) == 1, "adding wind again replaces the deformer")
    node = again
    err, ground, tips = 0.0, [], []
    for i in range(0, len(rest), 7):
        p = (rest[i].x / k, rest[i].y / k, rest[i].z / k)
        n = (normals[i].x, normals[i].y, normals[i].z)
        q = mf.flow_math(P, p, n, uv_of.get(i, (0, 0)), fl_of.get(i, (0, 0)), pivot, t, mf.PyMath)
        err = max(err, max(abs(q[c] * k - b[i][c]) for c in range(3)))
        d = (a[i] - b[i]).length()
        if rest[i].y < 1e-4 * k:
            ground.append(d)
        if fl_of.get(i, (0, 0))[0] > 0.9:
            tips.append(d)
    moved = sum(x > 1e-3 * k for x in tips) / max(1, len(tips))
    print(f"maya: oak deformed: max deviation from flow_math {err / k:.1e} m; ground max {max(ground) if ground else 0:.1e}; "
          f"{moved:.0%} of {len(tips)} leaf tips moved")
    check(err / k < 1e-4, "mimeaFlow equals flow_math")
    check(ground and max(ground) < 1e-5 * k and tips and moved > 0.9, "ground still, leaf tips move")

    # Meadows: the exact path and the instancer path.
    meadow = os.path.join(out, "meadow", "thalassia_hemprichii_meadow.json")
    n_rows = len(json.load(open(meadow))["instances"])
    cmds.file(new=True, force=True)
    grp = mm.import_meadow(meadow, sea="Reef flat", exact_threshold=1000)
    placed = [c for c in cmds.listRelatives(grp, children=True, fullPath=True) or [] if cmds.listRelatives(c, shapes=True)]
    check(len(placed) == n_rows and len(cmds.ls(type=mm.DEFORMER)) == n_rows,
          f"meadow exact path: {len(placed)} of {n_rows} plants, {len(cmds.ls(type=mm.DEFORMER))} deformers")
    cmds.file(new=True, force=True)
    grp = mm.import_meadow(meadow, sea="Reef flat", exact_threshold=0)
    import maya.OpenMaya as om1
    import maya.OpenMayaFX as omfx
    inst = cmds.ls(type="instancer")[0]
    s1 = om1.MSelectionList()
    s1.add(inst)
    dp = om1.MDagPath()
    s1.getDagPath(0, dp)
    count = omfx.MFnInstancer(dp).particleCount()
    check(count == n_rows, f"meadow instancer path: {count} of {n_rows} plants instanced, {len(cmds.ls(type=mm.DEFORMER))} band drivers")
    # Every instance stands and faces as its row says, and leans down the current whatever its yaw.
    rows = mm.read_instances(meadow)[1]
    paths, mats, starts, idx = om1.MDagPathArray(), om1.MMatrixArray(), om1.MIntArray(), om1.MIntArray()
    omfx.MFnInstancer(dp).allInstances(paths, mats, starts, idx)

    def plants():
        out = []
        for i in range(count):
            src = paths[idx[starts[i]]]
            full = src.inclusiveMatrix() * mats[i]
            sel2 = om2.MSelectionList()
            sel2.add(src.fullPathName())
            vs = om2.MFnMesh(sel2.getDagPath(0).extendToShape()).getPoints(om2.MSpace.kObject)
            c = [sum(p[j] for p in vs) / len(vs) for j in range(3)]
            w = om1.MPoint(*c) * full
            out.append(((full(3, 0), full(3, 1), full(3, 2)), (full(0, 0), full(0, 2)), (w.x, w.z)))
        return out

    drivers = cmds.ls(type=mm.DEFORMER)
    mm.set_weather(nodes=drivers, wave_height=0.0, current=0.0, direction_deg=25.0)
    calm = plants()
    mm.set_weather(nodes=drivers, wave_height=0.0, current=0.4, direction_deg=25.0)
    strong = plants()
    off = turn = 0.0
    for r in rows:
        at, x_axis, _ = min(calm, key=lambda q: abs(q[0][0] - r["x"] * 100) + abs(q[0][2] - r["z"] * 100))
        off = max(off, abs(at[0] - r["x"] * 100), abs(at[2] - r["z"] * 100), abs(at[1] - r["y"] * 100))
        d = math.atan2(x_axis[1], x_axis[0]) - r["yaw"]
        turn = max(turn, abs(math.atan2(math.sin(d), math.cos(d))))
    check(off < 0.01 and turn < 1e-3, f"meadow instancer: plants within {off:.1e} cm and {turn:.1e} rad of their rows")
    lean = [math.degrees(math.atan2(b[2][1] - a[2][1], b[2][0] - a[2][0])) - 25.0 for a, b in zip(calm, strong)]
    worst = max(abs((x + 180) % 360 - 180) for x in lean)
    check(worst < 50, f"meadow instancer: every plant leans within {worst:.0f} degrees of the current")
    mm.import_meadow(meadow, sea="Reef flat", exact_threshold=0)
    check(len(cmds.ls(type="instancer")) == 1 and len(cmds.ls(type=mm.DEFORMER)) == len(drivers), "importing a meadow again replaces it")
    twin = os.path.join(os.path.dirname(meadow), "twin.json")  # another file with the same name inside: both stay
    shutil.copy(meadow, twin)
    mm.import_meadow(twin, sea="Reef flat", exact_threshold=0)
    check(len(cmds.ls(type="instancer")) == 2, "another meadow with the same name leaves the first alone")
    print("PASS" if not fails else f"FAIL {len(fails)}")
    maya.standalone.uninitialize()
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    if "--inside" in sys.argv:
        try:
            inside(sys.argv[sys.argv.index("--inside") + 1])
        except SystemExit:
            raise
        except BaseException:  # mayapy exits 0 on an uncaught exception: make failures fail
            import traceback
            traceback.print_exc()
            print("FAIL exception")
            sys.stdout.flush()
            sys.stderr.flush()
            os._exit(1)
    else:
        sys.exit(outside(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else MAYAPY))
