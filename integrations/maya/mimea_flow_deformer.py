"""Maya plug-in: the mimeaFlow deformer, Mimea's wind and water motion (integrations/WIND.md) on a Mimea mesh.
Loaded by mimea_maya.add_wind / import_meadow (cmds.loadPlugin on this file). The motion is
integrations/shaders/mimea_flow.py (flow_math) evaluated with numpy on all vertices at once, the same maths as
the Unreal, Unity, Blender and studio versions.

Mesh frame: Maya Y up; `unitScale` = mesh units per metre (the plant's local height / its height in metres).
Per vertex: UV sets `mimea_wind` (bend weight, limb phase) and `mimea_flutter` (flutter weight, leaf phase), as the
FBX importer creates them; `flipV` undoes an importer that stores V as 1 - v.
"""
import math
import os
import sys

import maya.OpenMaya as om
import maya.OpenMayaMPx as ompx

mimea_flow = None  # integrations/shaders/mimea_flow.py, imported in initializePlugin (Maya runs plug-in files
                   # without __file__: the plug-in's own folder comes from MFnPlugin.loadPath)

NODE = "mimeaFlow"
NODE_ID = om.MTypeId(0x0013A2C1)  # local-use id range (not registered with Autodesk)
FLOATS = (("medium", 0.0), ("height", 10.0), ("swayHz", 0.5), ("leanSpeed", 30.0), ("maxLean", 0.25), ("leafSize", 0.1),
          ("flutterHz", 6.0), ("stemBend", 1.0), ("windSpeed", 6.7), ("gustiness", 0.3), ("flowDirX", 1.0),
          ("flowDirZ", 0.0), ("waterDirX", 1.0), ("waterDirZ", 0.0), ("current", 0.15), ("orbital", 0.37),
          ("period", 8.0), ("wavelength", 30.0), ("localWind", 1.0), ("localWindDir", 0.0), ("localWater", 1.0),
          ("localWaterDir", 0.0), ("unitScale", 100.0))
KEYS = {"medium": "medium", "height": "height", "swayHz": "sway_hz", "leanSpeed": "lean_speed", "maxLean": "max_lean",
        "leafSize": "leaf_size", "flutterHz": "flutter_hz", "stemBend": "stem_bend", "windSpeed": "wind_speed",
        "gustiness": "gustiness", "flowDirX": "dir_x", "flowDirZ": "dir_z", "waterDirX": "water_dir_x",
        "waterDirZ": "water_dir_z", "current": "current", "orbital": "orbital", "period": "period",
        "wavelength": "wavelength", "localWind": "local_wind", "localWindDir": "local_dir", "localWater": "local_water",
        "localWaterDir": "local_water_dir"}


class MimeaFlow(ompx.MPxDeformerNode):
    attrs = {}
    time = None
    flipV = None

    def __init__(self):
        ompx.MPxDeformerNode.__init__(self)
        self._cache = {}  # vertex count -> (normals, uv1, uv2) numpy arrays

    def _vertex_data(self, mesh_obj, n, flip):
        import numpy as np
        key = (n, flip)
        if key in self._cache:
            return self._cache[key]
        fn = om.MFnMesh(mesh_obj)
        counts, verts = om.MIntArray(), om.MIntArray()
        fn.getVertices(counts, verts)

        def per_vertex(uv_set):
            out = np.zeros((n, 2))
            sets = []
            fn.getUVSetNames(sets)
            if uv_set not in sets:
                return out
            us, vs = om.MFloatArray(), om.MFloatArray()
            fn.getUVs(us, vs, uv_set)
            ucounts, uvids = om.MIntArray(), om.MIntArray()
            fn.getAssignedUVs(ucounts, uvids, uv_set)
            for k in range(min(verts.length(), uvids.length())):
                i, u = verts[k], uvids[k]
                out[i, 0] = us[u]
                out[i, 1] = 1.0 - vs[u] if flip else vs[u]
            return out
        normals = om.MFloatVectorArray()
        fn.getVertexNormals(False, normals, om.MSpace.kObject)
        nrm = np.array([[normals[i].x, normals[i].y, normals[i].z] for i in range(normals.length())])
        data = (nrm, per_vertex("mimea_wind"), per_vertex("mimea_flutter"))
        self._cache = {key: data}
        return data

    def deform(self, block, it, matrix, index):
        import numpy as np
        env = block.inputValue(ompx.cvar.MPxGeometryFilter_envelope).asFloat()
        if env == 0.0:
            return
        v = {name: block.inputValue(MimeaFlow.attrs[name]).asDouble() for name, _ in FLOATS}
        t = block.inputValue(MimeaFlow.time).asTime().asUnits(om.MTime.kSeconds)
        flip = block.inputValue(MimeaFlow.flipV).asBool()
        handle = block.outputArrayValue(ompx.cvar.MPxGeometryFilter_input)
        handle.jumpToElement(index)
        mesh_obj = handle.outputValue().child(ompx.cvar.MPxGeometryFilter_inputGeom).asMesh()
        pts = om.MPointArray()
        it.allPositions(pts)
        n = pts.length()
        if n == 0 or mesh_obj.isNull():
            return
        nrm, uv1, uv2 = self._vertex_data(mesh_obj, n, flip)
        if nrm.shape[0] != n:
            return
        k = max(v["unitScale"], 1e-6)
        P0 = np.array([[pts[i].x, pts[i].y, pts[i].z] for i in range(n)])
        p = P0 / k
        P = {KEYS[name]: v[name] for name in KEYS}
        # The plant's base in the world, Mimea frame (x, z), turned into the plant's own axes: the wind's world
        # direction is flowDir (which is in those axes) taken back through the plant's matrix.
        dl = (v["flowDirX"], v["flowDirZ"])
        wx, wz = matrix(2, 2) * dl[0] - matrix(0, 2) * dl[1], matrix(0, 0) * dl[1] - matrix(2, 0) * dl[0]
        ln = math.hypot(wx, wz) or 1.0
        pivot = mimea_flow.turn_pivot((matrix(3, 0) / k, matrix(3, 2) / k), (wx / ln, wz / ln), dl)
        q = mimea_flow.flow_math(P, (p[:, 0], p[:, 1], p[:, 2]), (nrm[:, 0], nrm[:, 1], nrm[:, 2]), (uv1[:, 0], uv1[:, 1]),
                                 (uv2[:, 0], uv2[:, 1]), pivot, t, mimea_flow.numpy_math())
        Q = np.stack([np.broadcast_to(c, (n,)) for c in q], axis=1) * k
        out = P0 + (Q - P0) * env
        res = om.MPointArray(n)
        for i in range(n):
            res.set(i, out[i, 0], out[i, 1], out[i, 2])
        it.setAllPositions(res)


def creator():
    return ompx.asMPxPtr(MimeaFlow())


def initialize():
    nf, uf, bf = om.MFnNumericAttribute(), om.MFnUnitAttribute(), om.MFnNumericAttribute()
    out = ompx.cvar.MPxGeometryFilter_outputGeom
    MimeaFlow.time = uf.create("time", "tm", om.MFnUnitAttribute.kTime, 0.0)
    MimeaFlow.addAttribute(MimeaFlow.time)
    MimeaFlow.attributeAffects(MimeaFlow.time, out)
    MimeaFlow.flipV = bf.create("flipV", "fv", om.MFnNumericData.kBoolean, False)
    MimeaFlow.addAttribute(MimeaFlow.flipV)
    MimeaFlow.attributeAffects(MimeaFlow.flipV, out)
    for name, default in FLOATS:
        a = nf.create(name, name, om.MFnNumericData.kDouble, default)
        nf.setKeyable(True)
        MimeaFlow.attrs[name] = a
        MimeaFlow.addAttribute(a)
        MimeaFlow.attributeAffects(a, out)


def initializePlugin(obj):
    global mimea_flow
    plugin = ompx.MFnPlugin(obj, "Mimea", "1.0")
    shaders = os.path.normpath(os.path.join(plugin.loadPath(), "..", "shaders"))
    if shaders not in sys.path:
        sys.path.insert(0, shaders)
    import mimea_flow as mf
    mimea_flow = mf
    plugin.registerNode(NODE, NODE_ID, creator, initialize, ompx.MPxNode.kDeformerNode)


def uninitializePlugin(obj):
    ompx.MFnPlugin(obj).deregisterNode(NODE_ID)
