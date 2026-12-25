// Maya plug-in (C++): the mimeaFlow deformer, Mimea's wind and water motion (integrations/WIND.md), compiled for
// speed. Same node name, type id and attributes as the Python fallback (../mimea_flow_deformer.py), so
// mimea_maya.py drives either; it loads this one when it is built.
// The maths is a line-for-line port of flow_math in integrations/shaders/mimea_flow.py (double precision, like the
// Python reference); tests/test_maya_wind.py checks the compiled node against it.
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

#include <maya/MArrayDataHandle.h>
#include <maya/MDataBlock.h>
#include <maya/MDataHandle.h>
#include <maya/MFloatArray.h>
#include <maya/MFloatVectorArray.h>
#include <maya/MFnMesh.h>
#include <maya/MFnNumericAttribute.h>
#include <maya/MFnPlugin.h>
#include <maya/MFnUnitAttribute.h>
#include <maya/MIntArray.h>
#include <maya/MItGeometry.h>
#include <maya/MMatrix.h>
#include <maya/MPointArray.h>
#include <maya/MPxDeformerNode.h>
#include <maya/MStringArray.h>
#include <maya/MTime.h>
#include <maya/MTypeId.h>

namespace {

constexpr double TAU = 6.2831853;

struct Params {  // flow_math's P
    double medium, height, sway_hz, lean_speed, max_lean, leaf_size, flutter_hz, stem_bend, wind_speed, gustiness,
        dir_x, dir_z, water_dir_x, water_dir_z, current, orbital, period, wavelength, local_wind, local_dir,
        local_water, local_water_dir;
};

inline double clampd(double x, double lo, double hi) { return std::min(std::max(x, lo), hi); }
inline double mix(double a, double b, double t) { return a + (b - a) * t; }
inline double powp(double a, double b) { return a > 0.0 ? std::pow(a, b) : 0.0; }
inline double fract(double x) { return x - std::floor(x); }
inline double smoothstep(double e0, double e1, double x) {
    const double t = clampd((x - e0) / (e1 - e0), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

// The per-plant part of flow_math (everything that does not depend on the vertex).
struct Plant {
    double W, H, sway, ls, ml, leaf, ffz, sb, dx, dz, current, orbital, U, G, c, lam, T, L, l0, lc, lw_base, reach;
    double lean(double u, double k) const { return ml * (1.0 - std::exp(-powp(std::max(u, 0.0) / std::max(ls, 1e-3), k))); }
};

Plant plant_of(const Params& P) {
    Plant p{};
    p.W = P.medium;
    p.H = std::max(P.height, 0.01);
    p.sway = P.sway_hz, p.ls = P.lean_speed, p.ml = P.max_lean, p.leaf = P.leaf_size, p.ffz = P.flutter_hz, p.sb = P.stem_bend;
    const double lc_ = std::cos(P.local_dir), ls_ = std::sin(P.local_dir);
    const double awx = lc_ * P.dir_x - ls_ * P.dir_z, awz = ls_ * P.dir_x + lc_ * P.dir_z;
    const double wc_ = std::cos(P.local_water_dir), ws_ = std::sin(P.local_water_dir);
    const double aqx = wc_ * P.water_dir_x - ws_ * P.water_dir_z, aqz = ws_ * P.water_dir_x + wc_ * P.water_dir_z;
    p.dx = mix(awx, aqx, p.W), p.dz = mix(awz, aqz, p.W);
    const double wind_speed = P.wind_speed * P.local_wind;
    p.current = P.current * P.local_water, p.orbital = P.orbital * P.local_water;
    p.U = wind_speed * clampd(std::log(std::max(p.H, 0.02) / 0.01) / 6.9078, 0.15, 1.15);
    p.G = P.gustiness;
    p.c = std::max(1.5 * p.U, 0.3);
    p.lam = std::max(6.0 * p.U, 12.0);
    p.l0 = p.lean(p.U, 2.0);
    p.T = std::max(P.period, 0.5), p.L = std::max(P.wavelength, 1.0);
    p.reach = clampd(p.orbital * p.T / TAU / (0.6 * p.H), 0.0, 1.0);
    p.lc = p.lean(p.current, 1.33);
    p.lw_base = p.lean(p.orbital, 1.33) * p.reach;
    return p;
}

// flow_math for one vertex: p, n in the Mimea frame; returns the moved position.
void flow(const Plant& k, const double p[3], const double n[3], const double uv1[2], const double uv2[2], double pvx, double pvz,
          double t, double q[3]) {
    const double W = k.W, H = k.H, sway = k.sway, ml = k.ml, sb = k.sb, dx = k.dx, dz = k.dz;
    const double px = p[0], py = p[1], pz = p[2];
    const double s = (pvx + px) * dx + (pvz + pz) * dz;
    const double rnd = fract(pvx * 0.7548776 + pvz * 0.5698403);
    const double U = k.U, G = k.G, c = k.c, lam = k.lam;
    double g = 0.5 + 0.5 * (0.65 * std::sin(TAU * (s - c * t) / lam) + 0.35 * std::sin(TAU * (s - c * t) / (0.37 * lam) + 1.7));
    g = g * g;
    double Ue = U * (1.0 + G * (2.0 * g - 0.75));
    const double oscA = std::sin(TAU * (sway * t - s * sway / c) + 0.6 * rnd);
    double thA = k.lean(Ue, 2.0) + 1.1 * G * k.l0 * oscA * (0.5 + g) + 0.004 * std::sin(TAU * (0.3 * sway * t + rnd)) * clampd(U / 1.5, 0.0, 1.0);
    thA = clampd(thA, -ml, 1.15 * ml);
    const double loadA = powp(clampd(U / 35.0, 0.0, 1.0), 1.83);
    const double envA = smoothstep(1.0, 2.6, Ue) * (1.0 - 0.8 * smoothstep(11.0, 35.0, U));
    const double T = k.T, L = k.L;
    const double ph = TAU * (s / L - t / T);
    const double mon = clampd((k.current - 0.1) / 0.2, 0.0, 1.0) * 0.25 * k.lc * std::sin(TAU * (s / 4.0 - 0.06 * t));
    const double oscW = -std::cos(ph);
    const double thW = clampd(k.lc + k.lw_base * oscW + mon, -ml, ml);
    const double loadW = clampd(std::fabs(thW) / std::max(ml, 1e-3), 0.0, 1.0);
    const double envW = 0.3 + 0.7 * loadW;
    const double theta = mix(thA, thW, W), load = mix(loadA, loadW, W);
    const double osc = mix(oscA, oscW, W), env = mix(envA, envW, W);
    Ue = Ue * (1.0 - W);

    const double phi = theta * sb + 1e-5;
    const double u = px * dx + pz * dz, v = -px * dz + pz * dx, y = std::max(py, 0.0);
    const double a = phi * std::min(y / H, 1.0);
    const double over = std::max(py - H, 0.0);
    const double X = H / phi * (1.0 - std::cos(a)) + over * std::sin(a);
    const double Y = H / phi * std::sin(a) + over * std::cos(a);
    double along = X + u * std::cos(a), up = Y - u * std::sin(a) + std::min(py, 0.0), side = v;
    const double w = uv1[0], lph = uv1[1] * TAU;
    const double fb = mix(sway * 2.0, 1.0 / T, W) * (0.85 + 0.3 * uv1[1]);
    const double ab = H * 0.07 * w * w * (0.02 + load);
    const double alongA = ab * (0.55 + 0.45 * std::sin(TAU * fb * t + lph));
    const double upA = ab * 0.35 * std::sin(TAU * fb * 1.37 * t + lph + 1.3);
    const double sideA = ab * 0.3 * std::sin(TAU * fb * 0.71 * t + lph + 2.1);
    const double alongW = H * 0.06 * w * w * load * (osc + 0.25 * std::sin(lph));
    const double sideW = ab * 0.25 * std::sin(TAU * fb * t + lph);
    along += mix(alongA, alongW, W), up += upA * (1.0 - W), side += mix(sideA, sideW, W);
    const double wf = uv2[0], fph = uv2[1] * TAU;
    const double fa = k.leaf * 0.1 * wf * env;
    const double fl = fa * std::sin(TAU * k.ffz * t + fph);
    along += fa * 0.35 * std::sin(TAU * k.ffz * 1.31 * t + fph + 0.9);
    const double rb = fract(uv2[1] * 7.13);
    const double phiAir = (1.0 - sb) * theta + sb * (1.2 * (1.0 - std::exp(-powp(std::max(Ue, 0.0) / 14.0, 2.0)))) * (1.0 + 0.25 * osc);
    const double phiWat = theta * (1.0 + 0.2 * (sb > 0.5 ? 1.0 : 0.0));
    const double phiL = mix(phiAir, phiWat, W) * (0.8 + 0.4 * rb) + 1e-5;
    const double aL = phiL * wf;
    const double Lb = std::min(k.leaf, 1.2 * H);
    along += Lb * (1.0 - std::cos(aL)) / phiL;
    up += Lb * std::sin(aL) / phiL - Lb * wf;
    q[0] = dx * along - dz * side + n[0] * fl;
    q[2] = dz * along + dx * side + n[2] * fl;
    q[1] = std::max(up + n[1] * fl, std::min(py, 0.0));
}

const char* const kFloats[] = {"medium", "height", "swayHz", "leanSpeed", "maxLean", "leafSize", "flutterHz", "stemBend",
                               "windSpeed", "gustiness", "flowDirX", "flowDirZ", "waterDirX", "waterDirZ", "current",
                               "orbital", "period", "wavelength", "localWind", "localWindDir", "localWater",
                               "localWaterDir", "unitScale"};
const double kDefaults[] = {0.0, 10.0, 0.5, 30.0, 0.25, 0.1, 6.0, 1.0, 6.7, 0.3, 1.0, 0.0, 1.0, 0.0, 0.15, 0.37, 8.0, 30.0,
                            1.0, 0.0, 1.0, 0.0, 100.0};
constexpr int kN = int(sizeof kDefaults / sizeof kDefaults[0]);

class MimeaFlow : public MPxDeformerNode {
public:
    static void* creator() { return new MimeaFlow; }
    static MStatus initialize();
    MStatus deform(MDataBlock& block, MItGeometry& it, const MMatrix& m, unsigned int index) override;
    static MTypeId id;
    static MObject aTime, aFlipV, aFloat[kN];

private:
    struct Cache { unsigned n = 0; bool flip = false; std::vector<double> nrm, uv1, uv2; };
    std::unordered_map<unsigned, Cache> cache_;  // by geometry index
    void vertex_data(MObject mesh, unsigned n, bool flip, Cache& c);
};

MTypeId MimeaFlow::id(0x0013A2C1);  // the Python fallback's id: only one of the two is loaded
MObject MimeaFlow::aTime, MimeaFlow::aFlipV, MimeaFlow::aFloat[kN];

MStatus MimeaFlow::initialize() {
    MFnUnitAttribute ua;
    MFnNumericAttribute na;
    aTime = ua.create("time", "tm", MFnUnitAttribute::kTime, 0.0);
    addAttribute(aTime);
    attributeAffects(aTime, outputGeom);
    aFlipV = na.create("flipV", "fv", MFnNumericData::kBoolean, false);
    addAttribute(aFlipV);
    attributeAffects(aFlipV, outputGeom);
    for (int i = 0; i < kN; ++i) {
        aFloat[i] = na.create(kFloats[i], kFloats[i], MFnNumericData::kDouble, kDefaults[i]);
        na.setKeyable(true);
        addAttribute(aFloat[i]);
        attributeAffects(aFloat[i], outputGeom);
    }
    return MS::kSuccess;
}

void MimeaFlow::vertex_data(MObject mesh, unsigned n, bool flip, Cache& c) {
    if (c.n == n && c.flip == flip && !c.nrm.empty()) return;
    MFnMesh fn(mesh);
    c = Cache{};
    c.n = n, c.flip = flip;
    c.nrm.assign(size_t(n) * 3, 0.0), c.uv1.assign(size_t(n) * 2, 0.0), c.uv2.assign(size_t(n) * 2, 0.0);
    MFloatVectorArray normals;
    fn.getVertexNormals(false, normals, MSpace::kObject);
    for (unsigned i = 0; i < std::min(n, normals.length()); ++i)
        c.nrm[3 * i] = normals[i].x, c.nrm[3 * i + 1] = normals[i].y, c.nrm[3 * i + 2] = normals[i].z;
    MIntArray counts, verts;
    fn.getVertices(counts, verts);
    MStringArray sets;
    fn.getUVSetNames(sets);
    auto per_vertex = [&](const char* name, std::vector<double>& out) {
        bool found = false;
        for (unsigned i = 0; i < sets.length(); ++i) found |= sets[i] == name;
        if (!found) return;
        const MString set(name);
        MFloatArray us, vs;
        fn.getUVs(us, vs, &set);
        MIntArray ucounts, ids;
        fn.getAssignedUVs(ucounts, ids, &set);
        for (unsigned k = 0; k < std::min(verts.length(), ids.length()); ++k) {
            const unsigned vi = unsigned(verts[k]);
            if (vi >= n) continue;
            out[2 * vi] = us[unsigned(ids[k])];
            out[2 * vi + 1] = flip ? 1.0 - vs[unsigned(ids[k])] : vs[unsigned(ids[k])];
        }
    };
    per_vertex("mimea_wind", c.uv1);
    per_vertex("mimea_flutter", c.uv2);
}

MStatus MimeaFlow::deform(MDataBlock& block, MItGeometry& it, const MMatrix& m, unsigned int index) {
    const float env = block.inputValue(envelope).asFloat();
    if (env == 0.0f) return MS::kSuccess;
    double v[kN];
    for (int i = 0; i < kN; ++i) v[i] = block.inputValue(aFloat[i]).asDouble();
    const double t = block.inputValue(aTime).asTime().as(MTime::kSeconds);
    const bool flip = block.inputValue(aFlipV).asBool();
    MArrayDataHandle inputs = block.outputArrayValue(input);
    inputs.jumpToElement(index);
    MObject mesh = inputs.outputValue().child(inputGeom).asMesh();
    MPointArray pts;
    it.allPositions(pts);
    const unsigned n = pts.length();
    if (n == 0 || mesh.isNull()) return MS::kSuccess;
    Cache& c = cache_[index];
    vertex_data(mesh, n, flip, c);
    const Params P{v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10], v[11], v[12], v[13], v[14], v[15],
                   v[16], v[17], v[18], v[19], v[20], v[21]};
    const double k = std::max(v[22], 1e-6);
    const Plant plant = plant_of(P);
    // The plant's base in the world, Mimea frame (x, z), turned into the plant's own axes (turn_pivot): the wind's
    // world direction is flowDir (which is in those axes) taken back through the plant's matrix.
    const double lx = v[10], lz = v[11];
    double wx = m(2, 2) * lx - m(0, 2) * lz, wz = m(0, 0) * lz - m(2, 0) * lx;
    const double ln = std::hypot(wx, wz);
    if (ln > 0.0) wx /= ln, wz /= ln;
    const double cs = wx * lx + wz * lz, sn = wx * lz - wz * lx, wpx = m(3, 0) / k, wpz = m(3, 2) / k;
    const double pvx = cs * wpx - sn * wpz, pvz = sn * wpx + cs * wpz;
    for (unsigned i = 0; i < n; ++i) {
        const double p[3] = {pts[i].x / k, pts[i].y / k, pts[i].z / k};
        double q[3];
        flow(plant, p, &c.nrm[3 * i], &c.uv1[2 * i], &c.uv2[2 * i], pvx, pvz, t, q);
        pts[i].x += (q[0] * k - pts[i].x) * env;
        pts[i].y += (q[1] * k - pts[i].y) * env;
        pts[i].z += (q[2] * k - pts[i].z) * env;
    }
    it.setAllPositions(pts);
    return MS::kSuccess;
}

}  // namespace

MStatus initializePlugin(MObject obj) {
    MFnPlugin plugin(obj, "Mimea", "1.0", "Any");
    return plugin.registerNode("mimeaFlow", MimeaFlow::id, MimeaFlow::creator, MimeaFlow::initialize, MPxNode::kDeformerNode);
}

MStatus uninitializePlugin(MObject obj) {
    MFnPlugin plugin(obj);
    return plugin.deregisterNode(MimeaFlow::id);
}
