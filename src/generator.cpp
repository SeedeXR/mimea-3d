// Skeleton growth (recursive stems + leaves) and LOD mesh construction.
// Y-up, metres, right-handed, counter-clockwise front faces (glTF/USD/FBX convention).
#include <algorithm>
#include <filesystem>

#include <stdexcept>

#include "log.h"
#include "mimea.h"

namespace mimea {
namespace {

// Child length factor along the trunk, t in [0,1] = attach height on the parent.
float crown_shape(int shape, float t) {
    switch (shape) {
        case 1: return 0.2f + 0.8f * std::sin(kPi * t);              // spherical
        case 2: return 1.0f;                                          // cylindrical
        case 3: return 0.5f + 0.5f * (1.0f - t);                      // tapered cylindrical
        case 4: return t <= 0.7f ? t / 0.7f : (1.0f - t) / 0.3f;      // flame
        case 5: return 0.3f + 0.7f * t;                               // umbrella (flat-topped acacia)
        default: return 0.2f + 0.8f * (1.0f - t);                     // conical
    }
}

struct Grower {
    const Species& sp;
    Rng rng;
    Skeleton& out;

    // Branch counts multiply across levels: stop a runaway preset before it eats the memory. The largest shipped
    // preset uses a small part of this. Callers report the exception (CLI error, studio message).
    void check_size(size_t stems, size_t leaves) const {
        if (out.stems.size() + stems > 100000 || out.leaves.size() + leaves > 1000000 || out.fruits.size() > 500000)
            throw std::length_error("plant is too heavy (over 100,000 stems or 1,000,000 leaves): lower branches, leaves_per_stem or levels");
    }

    // Point/direction/radius at parameter t along stem s.
    void sample(const Stem& s, float t, Vec3& p, Vec3& d, float& r) const {
        const float f = std::clamp(t, 0.0f, 1.0f) * float(s.points.size() - 1);
        size_t i = std::min(size_t(f), s.points.size() - 2);
        float u = f - float(i);
        p = lerp(s.points[i], s.points[i + 1], u);
        d = normalize(s.points[i + 1] - s.points[i]);
        r = s.radius[i] + (s.radius[i + 1] - s.radius[i]) * u;
    }

    void grow(int level, Vec3 origin, Vec3 dir, float len, float r0, float attach_t = 0.5f, int parent = -1, float parent_t = 0) {
        const LevelParams& L = sp.level[level];
        check_size(1, 0);
        Stem stem;
        stem.level = level;
        stem.parent = parent;
        stem.parent_t = parent_t;
        const int n = std::max(1, L.segments);
        const float step = len / float(n);
        if (sp.planar) dir = normalize(Vec3{dir.x, dir.y, 0}, Vec3{0, 1, 0});
        const Vec3 bend_axis = sp.planar ? Vec3{0, 0, 1} : perpendicular(dir);
        const float bend = radians(rng.vary(L.curve, L.curve_var)) / float(n);
        const float grav = radians(L.gravity) / float(n);
        // Snapped stems (Plantarium's "break" idea, own implementation): growth stops at the break, leaving a
        // thick blunt stub (capped by the mesher); nothing grows beyond it. Random draws happen only when the
        // level can break, so presets without breaks generate exactly as before.
        int n_keep = n;
        float chance = L.break_chance;  // break_below: shaded lower stems die first (stubs on a clear trunk)
        if (L.break_below > 0) chance *= 1.0f - std::clamp((attach_t - L.break_below + 0.05f) / 0.1f, 0.0f, 1.0f);
        if (level > 0 && chance > 0 && rng.uniform() < chance)
            n_keep = std::clamp(int(std::lround(float(n) * std::clamp(rng.vary(L.break_at, 0.2f), 0.1f, 0.95f))), 1, n - 1 > 0 ? n - 1 : 1);
        const bool broken = n_keep < n;
        const float keep = float(n_keep) / float(n);  // kept fraction of the planned stem
        Vec3 p = origin, d = dir;
        for (int i = 0; i <= n_keep; ++i) {
            float t = float(i) / float(n);
            float r = r0 * std::max(0.02f, 1.0f - L.taper * t);
            if (level == 0 && t < 0.1f) r *= 1.0f + sp.flare * (1.0f - t / 0.1f) * (1.0f - t / 0.1f);
            if (level == 0 && sp.trunk_bulge > 0) r *= 1.0f + sp.trunk_bulge * std::exp(-((t - sp.trunk_bulge_pos) / 0.25f) * ((t - sp.trunk_bulge_pos) / 0.25f));
            stem.points.push_back(p);
            stem.radius.push_back(r);
            d = normalize(rotate(d, bend_axis, bend));
            Vec3 gaxis = cross(d, Vec3{0, -1, 0});
            if (length(gaxis) > 1e-4f) d = normalize(rotate(d, normalize(gaxis), grav));
            if (sp.force_strength > 0) {  // world growth force; thin stems bend more (ez-tree-style, own implementation)
                const Vec3 F = normalize(Vec3{sp.force[0], sp.force[1], sp.force[2]});
                const Vec3 axis = cross(d, F);
                const float gap = std::acos(std::clamp(dot(d, F), -1.0f, 1.0f));
                if (length(axis) > 1e-5f) {
                    const float thin = std::sqrt(sp.base_radius / std::max(r, 0.05f * sp.base_radius));
                    d = normalize(rotate(d, normalize(axis), std::min(gap, radians(sp.force_strength) / float(n) * thin)));
                }
            }
            if (L.wobble > 0) {  // random kink per segment
                Vec3 axis = rotate(perpendicular(d), d, rng.uniform() * 2.0f * kPi);
                d = normalize(rotate(d, axis, radians(L.wobble * rng.signed_unit())));
            }
            if (sp.planar) d = normalize(Vec3{d.x, d.y, 0}, Vec3{0, 1, 0});
            p = p + d * step;
            if (p.y < -sp.elevation) {  // never grow underground (ground is at -elevation before the lift)
                p.y = -sp.elevation;
                if (d.y < 0) d = normalize(Vec3{d.x, 0, d.z}, Vec3{1, 0, 0});
            }
        }
        out.stems.push_back(std::move(stem));
        const size_t self = out.stems.size() - 1;

        if (level + 1 < sp.levels && L.branches > 0) {
            const LevelParams& C = sp.level[level + 1];
            float azimuth = rng.uniform() * 2.0f * kPi;
            const int W = std::max(1, L.whorl), nodes = (L.branches + W - 1) / W;
            float node_t = 0;
            for (int k = 0; k < L.branches; ++k) {
                float t;
                if (W == 1) {  // single branches along the stem (the original path: unchanged random draws)
                    t = L.start + (1.0f - L.start) * (float(k) + 0.5f + 0.4f * rng.signed_unit()) / float(L.branches);
                } else {  // whorls: W branches share a node, evenly spread around the stem
                    if (k % W == 0) node_t = L.start + (1.0f - L.start) * (float(k / W) + 0.5f + 0.15f * rng.signed_unit()) / float(nodes);
                    t = node_t;
                }
                t = std::clamp(t, 0.0f, 1.0f);
                if (t > keep) continue;  // would have grown on the snapped-off part
                Vec3 ap, ad;
                float ar;
                sample(out.stems[self], t / keep, ap, ad, ar);  // re-index: vector may have grown
                if (W == 1) azimuth += radians(rng.vary(L.rotate, L.rotate_var));
                else azimuth += k % W == 0 ? radians(rng.vary(L.rotate, L.rotate_var)) : 2.0f * kPi / float(W) + radians(8.0f * rng.signed_unit());
                Vec3 side = rotate(perpendicular(ad), ad, azimuth);
                Vec3 cd = normalize(rotate(ad, normalize(cross(ad, side)), radians(rng.vary(C.down_angle, C.down_angle_var))));
                float clen = len * std::max(0.05f, rng.vary(C.length, C.length_var));
                if (level == 0) clen *= crown_shape(sp.crown_shape, (t - L.start) / std::max(1e-3f, 1.0f - L.start));
                float cr = std::min(ar * 0.95f, r0 * C.radius_ratio * std::sqrt(std::max(0.05f, clen / len)));
                if (clen > 1e-3f) grow(level + 1, ap, cd, clen, cr, t, int(self), t / keep);
            }
        }

        if (level == sp.levels - 1 && sp.leaves_per_stem > 0 && sp.leaf_size > 0 && sp.leaf_arrangement != 2) {
            check_size(0, size_t(sp.leaves_per_stem));
            const bool pinnate = sp.leaf_arrangement == 1;
            const int pairs = (sp.leaves_per_stem + 1) / 2;
            for (int k = 0; k < sp.leaves_per_stem; ++k) {
                const float rel = pinnate ? (float(k / 2) + 0.5f) / float(pairs) : rng.uniform();
                float t = sp.leaf_start + (1.0f - sp.leaf_start) * rel;
                if (t > keep) continue;
                Vec3 ap, ad;
                float ar;
                sample(out.stems[self], t / keep, ap, ad, ar);
                Vec3 side;
                if (pinnate) {  // leaflets in the frond plane, alternating sides
                    Vec3 h = cross(ad, Vec3{0, 1, 0});
                    side = (length(h) > 1e-4f ? normalize(h) : perpendicular(ad)) * (k % 2 ? 1.0f : -1.0f);
                } else {
                    side = rotate(perpendicular(ad), ad, rng.uniform() * 2.0f * kPi);
                }
                Leaf lf;
                lf.dir = normalize(rotate(ad, normalize(cross(ad, side)), radians(rng.vary(sp.leaf_down_angle, 15.0f))));
                Vec3 w = cross(lf.dir, Vec3{0, 1, 0});
                w = length(w) > 1e-4f ? normalize(w) : Vec3{1, 0, 0};
                lf.normal = normalize(cross(w, lf.dir));
                if (lf.normal.y < 0) lf.normal = -lf.normal;  // face the sky
                if (sp.planar) {  // wall climbers: leaves lie on the wall, facing out (+Z)
                    lf.dir = normalize(Vec3{lf.dir.x, lf.dir.y, 0}, Vec3{0, 1, 0});
                    lf.normal = Vec3{0, 0, 1};
                }
                lf.pos = ap;
                lf.stem = int(self), lf.stem_t = t / keep;
                lf.length = std::max(0.002f, rng.vary(sp.leaf_size, sp.leaf_size_var));  // floor: degenerate cards only
                if (pinnate) lf.length *= 1.0f - 0.6f * rel;  // leaflets shrink toward the frond tip
                out.leaves.push_back(lf);
            }
        }

        if (sp.leaf_arrangement == 2 && sp.leaf_size > 0) {  // chain: segments end to end, each in its own plane
            const Stem& s = out.stems[self];
            float slen = 0;
            for (size_t i = 1; i < s.points.size(); ++i) slen += length(s.points[i] - s.points[i - 1]);
            const float want = std::max(1.0f, std::round(slen / sp.leaf_size));
            check_size(0, size_t(std::min(want, 1e9f)));
            const int n_seg = int(want);
            float twist = rng.uniform() * 2.0f * kPi;
            for (int k = 0; k < n_seg; ++k) {
                const float u = float(k) / float(n_seg);
                Vec3 ap, ad;
                float ar;
                sample(out.stems[self], u, ap, ad, ar);
                twist += radians(rng.vary(60.0f, 40.0f));  // multi-plane chains (Halimeda opuntia)
                Leaf lf;
                lf.dir = ad;
                lf.normal = rotate(perpendicular(ad), ad, twist);
                lf.pos = ap;
                lf.stem = int(self), lf.stem_t = u;
                lf.length = std::max(0.002f, std::min(slen / float(n_seg), rng.vary(sp.leaf_size, sp.leaf_size_var)));
                out.leaves.push_back(lf);
            }
        }

        const int fruit_level = sp.fruit_level < 0 ? sp.levels - 1 : sp.fruit_level;
        if (level == fruit_level && sp.fruits_per_stem > 0) {
            for (int k = 0; k < sp.fruits_per_stem; ++k) {
                float t = sp.fruit_start + (1.0f - sp.fruit_start) * rng.uniform();
                if (t > keep) continue;
                Vec3 ap, ad;
                float ar;
                sample(out.stems[self], t / keep, ap, ad, ar);
                const Vec3 side = rotate(perpendicular(ad), ad, rng.uniform() * 2.0f * kPi);
                Fruit fr;
                fr.stem = int(self), fr.stem_t = t / keep;
                fr.radius = std::max(0.0003f, rng.vary(sp.fruit_size, 0.1f * sp.fruit_size));  // seaweed bladders/ramuli are mm-sized
                fr.elong = sp.fruit_elong;
                const Vec3 attach = ap + side * ar;
                if (sp.fruit_axis == 1) {  // sits on the stem axis (cattail head)
                    fr.axis = ad;
                    fr.pos = ap;
                } else if (sp.fruit_hang > 0) {  // hangs on a stalk: stalk is a thin stem, fruit below it
                    // Short stalk near the ground: the fruit must still clear the ground (y >= -elevation).
                    const float room = attach.y + sp.elevation - 2.0f * fr.radius * fr.elong;
                    const float hang = std::max(0.0f, std::min(rng.vary(sp.fruit_hang, 0.3f * sp.fruit_hang), room));
                    const Vec3 end = attach + Vec3{0, -hang, 0};
                    out.stems.push_back(Stem{level, {attach, end}, {fr.radius * 0.12f, fr.radius * 0.1f}, int(self), t / keep});
                    fr.axis = Vec3{0, -1, 0};
                    fr.pos = end + fr.axis * (fr.radius * fr.elong);
                } else {
                    fr.axis = normalize(side * 0.5f + Vec3{0, -1, 0});
                    fr.pos = attach + side * fr.radius + fr.axis * (fr.radius * fr.elong * 0.6f);
                }
                fr.pos.y = std::max(fr.pos.y, fr.radius * fr.elong - sp.elevation);  // never below ground
                out.fruits.push_back(fr);
            }
        }

        if (level == sp.levels - 1 && sp.flower_petals > 0 && sp.flowers_per_stem > 0 && !broken) {
            for (int k = 0; k < sp.flowers_per_stem; ++k) {  // flower clusters along the twig, facing out and up
                Vec3 ap, ad;
                float ar;
                const float ft = sp.leaf_start + (1.0f - sp.leaf_start) * rng.uniform();
                sample(out.stems[self], ft, ap, ad, ar);
                const Vec3 side = rotate(perpendicular(ad), ad, rng.uniform() * 2.0f * kPi);
                flower(ap + side * ar, normalize(side + Vec3{0, 1.2f, 0}), int(self), ft);
            }
        }
        if (level == sp.levels - 1 && sp.flower_petals > 0 && !broken && rng.uniform() < sp.flower_chance) {
            const Stem& s = out.stems[self];
            flower(s.points.back(), normalize(s.points.back() - s.points[s.points.size() - 2]), int(self), 1.0f);
        }
    }

    void flower(Vec3 tip, Vec3 d, int stem, float stem_t) {
        const float phase = rng.uniform() * 2.0f * kPi;
        const Vec3 p0 = perpendicular(d);
        for (int k = 0; k < sp.flower_petals; ++k) {
            Vec3 axis = rotate(p0, d, phase + 2.0f * kPi * float(k) / float(sp.flower_petals));
            Leaf petal;
            petal.kind = 1;
            petal.pos = tip;
            petal.dir = normalize(rotate(d, axis, radians(sp.flower_cup)));
            petal.normal = normalize(d - petal.dir * dot(d, petal.dir), perpendicular(petal.dir));  // faces the flower's opening
            petal.length = std::max(0.003f, rng.vary(sp.flower_size, 0.15f * sp.flower_size));
            petal.stem = stem, petal.stem_t = stem_t;
            out.leaves.push_back(petal);
        }
        if (sp.flower_disc > 0) {  // centre disc: a low dome facing the flower's opening (no extra random draws)
            Fruit disc;
            disc.kind = 1;
            disc.axis = d;
            disc.radius = 0.5f * sp.flower_disc * sp.flower_size;
            disc.elong = 0.3f;
            disc.pos = tip + d * (disc.radius * disc.elong * 0.6f);
            disc.stem = stem, disc.stem_t = stem_t;
            out.fruits.push_back(disc);
        }
    }

    void rosette() {  // basal leaves: phyllotaxis spiral, outer leaves flatter than inner ones
        const int n = sp.basal_leaves;
        const float size = sp.basal_leaf_size > 0 ? sp.basal_leaf_size : sp.leaf_size;
        for (int i = 0; i < n; ++i) {
            const float frac = float(i) / float(std::max(1, n - 1));
            const float az = radians(137.5f) * float(i) + 0.2f * rng.signed_unit();
            const float elev = radians(std::clamp(sp.basal_angle * (1.0f - 0.6f * frac) + 8.0f * rng.signed_unit(), 0.0f, 120.0f));
            const Vec3 radial{std::cos(az), 0, std::sin(az)};
            Leaf lf;
            lf.dir = normalize(Vec3{radial.x * std::sin(elev), std::cos(elev), radial.z * std::sin(elev)});
            Vec3 w = cross(lf.dir, Vec3{0, 1, 0});
            w = length(w) > 1e-4f ? normalize(w) : Vec3{1, 0, 0};
            lf.normal = normalize(cross(w, lf.dir));
            if (lf.normal.y < 0) lf.normal = -lf.normal;
            lf.pos = radial * (sp.base_radius * 0.5f + sp.basal_spread * std::sqrt(rng.uniform()));
            lf.length = std::max(0.005f, size * (1.0f - 0.35f * frac) * (1.0f + 0.15f * rng.signed_unit()));
            out.leaves.push_back(lf);
        }
    }
};

// Bounds of the mesh the billboard replaces (stem thickness, whole leaves, LOD leaf growth included).
void set_bounds(Skeleton& sk, const Mesh& mesh) {
    Vec3 lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f};
    bool finite = true;
    for (const Part& part : mesh)
        for (const Vec3& p : part.pos) {
            finite = finite && std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
            lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
            hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
        }
    if (!finite || length(hi) > 1e5f || (lo.x <= hi.x && length(lo) > 1e5f)) throw std::length_error("plant is larger than 100 km: check height and length");
    if (lo.x > hi.x) lo = hi = Vec3{0, 0, 0};  // nothing to draw
    sk.bmin = lo;
    sk.bmax = hi;
}

// collar: visual swelling over the first 8% of a branch where it joins its parent. Applied here, not in the
// skeleton, so LOD culling and tip caps (which read the skeleton radii) are unaffected.
// Smooth 3D value noise in [-1, 1], two octaves. Evaluated at rest positions, so every LOD gets the same lumps.
float lump_noise(Vec3 p, uint64_t seed) {
    float sum = 0;
    for (int o = 0; o < 2; ++o) {
        const float k = o ? 2.17f : 1.0f;
        const float x = p.x * k, y = p.y * k, z = p.z * k, fx0 = std::floor(x), fy0 = std::floor(y), fz0 = std::floor(z);
        auto s = [](float t) { return t * t * (3.0f - 2.0f * t); };
        const float fx = s(x - fx0), fy = s(y - fy0), fz = s(z - fz0);
        auto at = [&](int a, int b, int c) {
            const int64_t ix = int64_t(fx0) + a, iy = int64_t(fy0) + b, iz = int64_t(fz0) + c;
            return hash01(uint64_t(ix) * 73856093u ^ uint64_t(iy) * 19349663u ^ uint64_t(iz) * 83492791u ^ (seed + uint64_t(o) * 7919u));
        };
        float v = 0;
        for (int c = 0; c < 8; ++c)
            v += at(c & 1, (c >> 1) & 1, c >> 2) * (c & 1 ? fx : 1 - fx) * ((c >> 1) & 1 ? fy : 1 - fy) * (c >> 2 ? fz : 1 - fz);
        sum += (v * 2.0f - 1.0f) * (o ? 0.35f : 0.65f);
    }
    return sum;
}

struct Lumps {  // Species::bark_noise; full strength on stems thicker than `full` metres of radius, none below `none`
    float amount = 0, size = 1, none = 0, full = 1;
    uint64_t seed = 0;
};

void add_tube(Part& part, const Stem& s, int radial, int stride, int ribs, float rib_depth, float tile, float w0, float w1, float phase,
              float collar = 0, const Lumps& lumps = {}) {
    std::vector<size_t> keep;
    for (size_t i = 0; i < s.points.size(); i += size_t(stride)) keep.push_back(i);
    if (keep.back() != s.points.size() - 1) keep.push_back(s.points.size() - 1);
    if (keep.size() < 2) return;

    const uint32_t base = uint32_t(part.pos.size());
    const float circumference = 2.0f * kPi * std::max(s.radius[0], 1e-4f);
    // World-scaled bark: `tile` metres per texture repeat, so thick trunks wrap several times (no stretching).
    const float wraps = tile > 0 ? std::max(1.0f, std::round(circumference / tile)) : 1.0f;
    const float vscale = tile > 0 ? tile : circumference;
    const float total = std::max(1e-6f, [&] { float a = 0; for (size_t i = 1; i < s.points.size(); ++i) a += length(s.points[i] - s.points[i - 1]); return a; }());
    Vec3 normal = perpendicular(normalize(s.points[keep[1]] - s.points[keep[0]]));
    if (s.level == 0) collar = 0;
    float arc = 0;
    for (size_t k = 0; k < keep.size(); ++k) {
        size_t i = keep[k];
        Vec3 a = s.points[keep[k > 0 ? k - 1 : 0]], b = s.points[keep[std::min(k + 1, keep.size() - 1)]];
        Vec3 t = normalize(b - a);
        normal = normalize(normal - t * dot(normal, t), perpendicular(t));  // parallel transport
        Vec3 bin = cross(t, normal);
        if (k > 0) arc += length(s.points[i] - s.points[keep[k - 1]]);
        for (int j = 0; j <= radial; ++j) {  // seam vertex duplicated for clean UVs
            float ang = 2.0f * kPi * float(j) / float(radial);
            Vec3 n = normal * std::cos(ang) + bin * std::sin(ang);
            float rf = 1.0f;
            Vec3 nn = n;
            if (ribs > 0) {  // r(a) = R (1 + depth cos(ribs a)); normal = r n - r' tangent
                const Vec3 tang = bin * std::cos(ang) - normal * std::sin(ang);
                rf = 1.0f + rib_depth * std::cos(float(ribs) * ang);
                nn = normalize(n * rf + tang * (rib_depth * float(ribs) * std::sin(float(ribs) * ang)), n);
            }
            const float u = total > 0 ? arc / total : 1.0f;
            const float cf = collar > 0 && u < 0.08f ? 1.0f + collar * (1.0f - u / 0.08f) * (1.0f - u / 0.08f) : 1.0f;
            const float r = s.radius[i] * rf * cf;
            Vec3 q = s.points[i] + n * r;
            const float la = lumps.amount * std::clamp((s.radius[i] - lumps.none) / std::max(1e-6f, lumps.full - lumps.none), 0.0f, 1.0f);
            if (la > 0) {  // push out by d(q), tilt the normal by the surface gradient of d
                const float e = 0.05f, inv = 1.0f / lumps.size;
                const Vec3 c = q * inv;
                const float d0 = lump_noise(c, lumps.seed);
                const Vec3 grad = Vec3{lump_noise(c + Vec3{e, 0, 0}, lumps.seed) - d0, lump_noise(c + Vec3{0, e, 0}, lumps.seed) - d0,
                                       lump_noise(c + Vec3{0, 0, e}, lumps.seed) - d0} * (la * r * inv / e);
                nn = normalize(nn - (grad - nn * dot(grad, nn)), nn);
                q = q + n * (la * r * d0);
            }
            q.y = std::max(q.y, 0.0f);  // tilted bases and creeping runners rest on the ground (flat underside)
            part.pos.push_back(q);
            part.nrm.push_back(nn);
            part.uv.push_back(wraps * float(j) / float(radial));
            part.uv.push_back(arc / vscale);
            part.uv2.push_back(w0 + (w1 - w0) * std::min(1.0f, arc / total));
            part.uv2.push_back(phase);
        }
    }
    const uint32_t ring = uint32_t(radial + 1);
    for (uint32_t k = 0; k + 1 < keep.size(); ++k)
        for (uint32_t j = 0; j < uint32_t(radial); ++j) {
            uint32_t a = base + k * ring + j, b = a + 1, c = a + ring, d = c + 1;
            part.idx.insert(part.idx.end(), {a, b, c, b, d, c});
        }
    // Cap blunt tips (cacti, palms, cut stems); fine tips stay open and save triangles.
    if (s.radius.back() > 0.1f * s.radius[0] && s.radius.back() > 1e-3f) {
        const Vec3 t = normalize(s.points.back() - s.points[keep[keep.size() - 2]]);
        const uint32_t centre = uint32_t(part.pos.size()), last = base + uint32_t(keep.size() - 1) * ring;
        part.pos.push_back(s.points.back() + t * (0.3f * s.radius.back()));  // slight dome
        part.nrm.push_back(t);
        part.uv.push_back(0.5f * wraps);
        part.uv.push_back(arc / vscale);
        part.uv2.push_back(w1);
        part.uv2.push_back(phase);
        for (uint32_t j = 0; j < uint32_t(radial); ++j) part.idx.insert(part.idx.end(), {last + j, last + j + 1, centre});
    }
}

// Lift the vertices added since `first` so the card's lowest corner sits on the ground. The skeleton-level
// lift only sees a leaf's centre line; card width, crossed cards and LOD enlargement are known only here.
void lift_above_ground(Part& part, size_t first) {
    float lo = 0;
    for (size_t v = first; v < part.pos.size(); ++v) lo = std::min(lo, part.pos[v].y);
    if (lo < 0)
        for (size_t v = first; v < part.pos.size(); ++v) part.pos[v].y -= lo;
}

void fill_wind(Part& part, float w, float phase) {  // constant wind weight for vertices added since last fill
    while (part.uv2.size() < 2 * part.pos.size()) {
        part.uv2.push_back(w);
        part.uv2.push_back(phase);
    }
}

// Flutter for vertices added since the last fill: 0 at the attach point (leaf stalk) .. 1 at the tip.
void fill_flutter(Part& part, Vec3 base, float len, float scale, float phase) {
    const float inv = len > 0 ? 1.0f / len : 0.0f;
    while (part.uv3.size() < 2 * part.pos.size()) {
        const size_t v = part.uv3.size() / 2;
        part.uv3.push_back(scale * std::min(1.0f, length(part.pos[v] - base) * inv));
        part.uv3.push_back(phase);
    }
}

// Wind hierarchy (integrations/WIND.md). Trunks (stems from the ground) bend with height in the shader, so they get
// weight 0. Every other stem belongs to the limb it grows from: weight = distance along the branches from where the
// limb leaves its trunk, over the plant's longest such distance (continuous across every junction), and the whole
// limb shares one phase, so twigs, leaves and fruit move with their branch instead of drifting apart.
struct WindTree {
    std::vector<float> path0, len, phase;
    float inv_max = 0;
    WindTree(const Skeleton& sk) : path0(sk.stems.size(), 0), len(sk.stems.size(), 0), phase(sk.stems.size(), 0) {
        std::vector<int> limb(sk.stems.size(), -1);
        float maxp = 0;
        for (size_t i = 0; i < sk.stems.size(); ++i) {
            const Stem& s = sk.stems[i];
            for (size_t k = 1; k < s.points.size(); ++k) len[i] += length(s.points[k] - s.points[k - 1]);
            const int p = s.parent;
            if (p >= 0 && size_t(p) < i) {
                limb[i] = limb[size_t(p)] >= 0 ? limb[size_t(p)] : int(i);
                path0[i] = limb[size_t(p)] >= 0 ? path0[size_t(p)] + s.parent_t * len[size_t(p)] : 0.0f;
                maxp = std::max(maxp, path0[i] + len[i]);
            }
            phase[i] = hash01(uint64_t(limb[i] >= 0 ? limb[i] : int(i)) + 77);
            if (limb[i] < 0) path0[i] = -1;  // trunk marker
        }
        inv_max = maxp > 1e-6f ? 1.0f / maxp : 0.0f;
    }
    float weight(int stem, float t) const {  // bend weight at parameter t along a stem
        if (stem < 0 || size_t(stem) >= path0.size() || path0[size_t(stem)] < 0) return 0.0f;
        return std::min(1.0f, (path0[size_t(stem)] + t * len[size_t(stem)]) * inv_max);
    }
    float stem_phase(int stem, float fallback) const { return stem >= 0 && size_t(stem) < phase.size() ? phase[size_t(stem)] : fallback; }
};

void add_ellipsoid(Part& part, const Fruit& f, int lon, int lat) {
    const Vec3 a = f.axis, u = perpendicular(a), v = cross(a, u);
    const uint32_t base = uint32_t(part.pos.size());
    for (int i = 0; i <= lat; ++i) {
        const float phi = kPi * float(i) / float(lat);
        for (int j = 0; j <= lon; ++j) {
            const float th = 2.0f * kPi * float(j) / float(lon);
            const Vec3 radial = u * std::cos(th) + v * std::sin(th);
            part.pos.push_back(f.pos + a * (std::cos(phi) * f.radius * f.elong) + radial * (std::sin(phi) * f.radius));
            part.nrm.push_back(normalize(a * (std::cos(phi) / f.elong) + radial * std::sin(phi), a));
            part.uv.push_back(float(j) / float(lon));
            part.uv.push_back(1.0f - float(i) / float(lat));
        }
    }
    const uint32_t row = uint32_t(lon + 1);
    for (uint32_t i = 0; i < uint32_t(lat); ++i)
        for (uint32_t j = 0; j < uint32_t(lon); ++j) {
            const uint32_t p = base + i * row + j, q = p + row;
            part.idx.insert(part.idx.end(), {p, q, p + 1, p + 1, q, q + 1});
        }
}

// o = bottom centre; uv rect (u0,v0)-(u1,v1), bottom-left origin.
void add_quad(Part& part, Vec3 o, Vec3 side, Vec3 up, Vec3 n, float u0 = 0, float v0 = 0, float u1 = 1, float v1 = 1) {
    const uint32_t base = uint32_t(part.pos.size());
    Vec3 v[4] = {o - side, o + side, o + side + up, o - side + up};
    const float uv[8] = {u0, v0, u1, v0, u1, v1, u0, v1};
    for (int i = 0; i < 4; ++i) {
        part.pos.push_back(v[i]);
        part.nrm.push_back(n);
        part.uv.push_back(uv[2 * i]);
        part.uv.push_back(uv[2 * i + 1]);
    }
    part.idx.insert(part.idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

// Curved / shaped / thick leaf. Falls back to the plain card (add_quad) when none apply,
// so presets without these features keep identical geometry.
// Blade shape: cup folds the halves about the midrib (+ V, - drooping A); wave ruffles the margins.
struct LeafForm {
    float cup_deg = 0, wave = 0;
    int waves = 4;
};

void add_leaf(Part& part, const Leaf& l, float len, float aspect, int segs, float bend_deg, int shape, float thick,
              float u0, float v0, float u1, float v1, const LeafForm& form = {}) {
    const Vec3 side0 = normalize(cross(l.dir, l.normal), perpendicular(l.dir));
    const float half = 0.5f * len * aspect;
    // A midrib column is needed to fold or ruffle the blade (solid succulent leaves keep their lens).
    const bool midrib = thick <= 0 && (form.cup_deg != 0 || form.wave > 0);
    if (segs <= 1 && bend_deg == 0 && shape == 0 && thick <= 0 && !midrib) {
        add_quad(part, l.pos, side0 * half, l.dir * len, l.normal, u0, v0, u1, v1);
        return;
    }
    segs = std::max(segs, shape ? 2 : 1);
    Vec3 k = cross(l.dir, Vec3{0, -1, 0});
    k = length(k) > 1e-4f ? normalize(k) : side0;
    const float bend = radians(bend_deg);
    const uint32_t base = uint32_t(part.pos.size());
    const uint32_t per = thick > 0 ? 4u : midrib ? 3u : 2u;
    const float cup = radians(form.cup_deg);
    // Ruffles need ~4 vertices per wave: fewer segments (lower LODs) fade them out instead of aliasing.
    const float wave_amp = form.wave * std::min(1.0f, float(segs) / float(4 * std::max(1, form.waves)));
    Vec3 p = l.pos;
    for (int i = 0; i <= segs; ++i) {
        const float s = float(i) / float(segs);
        if (i > 0) p = p + rotate(l.dir, k, bend * (float(i) - 0.5f) / float(segs)) * (len / float(segs));
        const Vec3 n = rotate(l.normal, k, bend * s), side = rotate(side0, k, bend * s);
        // sin(pi) is slightly negative in float: clamp, or pow() returns NaN at the leaf tip
        const float f = shape == 1 ? std::pow(std::max(0.0f, std::sin(kPi * s)), 0.7f) : shape == 2 ? (thick > 0 && i == segs ? 0.0f : 1.0f - 0.95f * s) : 1.0f;  // solid tips close in a point
        const float w = half * f, v = v0 + (v1 - v0) * s, um = 0.5f * (u0 + u1);
        auto put = [&](Vec3 pos, Vec3 nrm, float u) {
            part.pos.push_back(pos);
            part.nrm.push_back(nrm);
            part.uv.push_back(u);
            part.uv.push_back(v);
        };
        if (thick > 0) {  // lens cross-section: left, top, right, bottom
            const float t = 0.5f * thick * f;
            put(p - side * w, normalize(n * 0.3f - side), u0);
            put(p + n * t, n, um);
            put(p + side * w, normalize(n * 0.3f + side), u1);
            put(p - n * t, -n, um);
        } else if (midrib) {  // left margin, midrib, right margin; halves rotated about the blade axis
            const Vec3 axis = normalize(cross(n, side), l.dir);
            const float env = std::sin(kPi * s);  // no ruffle at the base and the tip
            const float ph = 2.0f * kPi * float(form.waves) * s;
            const float rl = wave_amp * w * env * std::sin(ph), rr = wave_amp * w * env * std::sin(ph + 1.9f);  // margins out of phase
            const Vec3 sl = rotate(-side, axis, -cup), sr = rotate(side, axis, cup);  // + cup lifts both margins
            const Vec3 nl = rotate(n, axis, -cup), nr = rotate(n, axis, cup);
            put(p + sl * w + nl * rl, nl, u0);
            put(p, n, um);
            put(p + sr * w + nr * rr, nr, u1);
        } else {
            put(p - side * w, n, u0);
            put(p + side * w, n, u1);
        }
    }
    auto quad = [&](uint32_t a0, uint32_t b0, uint32_t a1, uint32_t b1, bool up) {  // a left of b
        if (up) part.idx.insert(part.idx.end(), {a0, b0, b1, a0, b1, a1});
        else part.idx.insert(part.idx.end(), {a0, b1, b0, a0, a1, b1});
    };
    for (uint32_t i = 0; i < uint32_t(segs); ++i) {
        const uint32_t r0 = base + i * per, r1 = r0 + per;
        if (thick > 0) {
            quad(r0 + 0, r0 + 1, r1 + 0, r1 + 1, true);   // left -> top
            quad(r0 + 1, r0 + 2, r1 + 1, r1 + 2, true);   // top -> right
            quad(r0 + 0, r0 + 3, r1 + 0, r1 + 3, false);  // left -> bottom
            quad(r0 + 3, r0 + 2, r1 + 3, r1 + 2, false);  // bottom -> right
        } else if (midrib) {
            quad(r0, r0 + 1, r1, r1 + 1, true);          // left half
            quad(r0 + 1, r0 + 2, r1 + 1, r1 + 2, true);  // right half
        } else {
            quad(r0, r0 + 1, r1, r1 + 1, true);
        }
    }
    if (thick > 0 && shape == 0) {  // a solid leaf with a blunt end: close it
        const uint32_t e = base + uint32_t(segs) * per;
        part.idx.insert(part.idx.end(), {e, e + 1, e + 2, e, e + 2, e + 3});
    }
}

}  // namespace

Skeleton generate(const Species& sp) {
    Skeleton sk;
    Grower g{sp, Rng(sp.seed), sk};
    const float height = std::max(0.1f, g.rng.vary(sp.height, sp.height_var));
    for (int i = 0; i < sp.trunks; ++i) {
        Vec3 dir{0, 1, 0}, origin{0, 0, 0};
        if (sp.trunks > 1 || sp.trunk_spread >= 60) {  // multi-stem, or a single lying trunk (uprooted, fallen branch)
            float az = 2.0f * kPi * (float(i) + 0.3f * g.rng.signed_unit()) / float(sp.trunks);
            Vec3 axis{std::cos(az), 0, std::sin(az)};
            dir = rotate(dir, axis, radians(g.rng.vary(sp.trunk_spread, sp.trunk_spread * 0.3f)));
            origin = Vec3{-axis.z, 0, axis.x} * (sp.base_radius * 1.5f);
        }
        float len = height * std::max(0.05f, g.rng.vary(sp.level[0].length, sp.level[0].length_var));
        g.grow(0, origin, dir, len, sp.base_radius);
    }
    if (sp.basal_leaves > 0) g.rosette();
    if (sp.prop_roots > 0 && sp.trunks > 0 && !sk.stems.empty()) {  // stilt roots arch out and down
        const Stem trunk = sk.stems[0];
        for (int i = 0; i < sp.prop_roots; ++i) {
            Vec3 p, d;
            float r;
            g.sample(trunk, sp.prop_root_height * (0.35f + 0.65f * g.rng.uniform()), p, d, r);
            const float az = 2.0f * kPi * (float(i) + 0.3f * g.rng.signed_unit()) / float(sp.prop_roots);
            const Vec3 out{std::cos(az), 0, std::sin(az)};
            Stem root;
            root.level = 0;
            Vec3 q = p + out * r, dir = normalize(out * 0.8f + Vec3{0, 0.25f, 0});
            const int n = 10;
            const float len = std::max(0.2f, p.y * 1.8f) / float(n);
            for (int k = 0; k <= n && q.y >= 0; ++k) {
                root.points.push_back(q);
                root.radius.push_back(sp.base_radius * 0.16f * (1.0f - 0.4f * float(k) / float(n)));
                dir = normalize(rotate(dir, normalize(cross(dir, Vec3{0, -1, 0}), perpendicular(dir)), radians(16.0f)));
                q = q + dir * len;
            }
            if (root.points.size() >= 2) sk.stems.push_back(std::move(root));
        }
    }
    if (sp.roots > 0 && sp.trunks > 0 && !sk.stems.empty()) {  // surface roots: dive from the flare, then run along the ground
        const Stem trunk = sk.stems[0];
        float top = 0;
        for (const Vec3& q : trunk.points) top = std::max(top, q.y);
        for (int i = 0; i < sp.roots; ++i) {
            Vec3 p, d;
            float r;
            g.sample(trunk, 0.01f, p, d, r);
            const float az = 2.0f * kPi * (float(i) + 0.35f * g.rng.signed_unit()) / float(sp.roots);
            const Vec3 out{std::cos(az), 0, std::sin(az)};
            const float reach = std::max(0.05f, sp.root_reach * top * (0.6f + 0.4f * g.rng.uniform()));
            const float r0 = r * sp.root_thickness * (0.7f + 0.3f * g.rng.uniform());
            Stem root;
            root.level = 0;
            const int n = 9;
            Vec3 q = p + out * (r * 0.6f) + Vec3{0, std::max(0.0f, 0.12f * top * 0.15f), 0};
            for (int k = 0; k <= n; ++k) {
                const float u = float(k) / float(n);
                root.points.push_back(q);
                root.radius.push_back(std::max(0.002f, r0 * (1.0f - 0.85f * u)));
                const Vec3 side = cross(out, Vec3{0, 1, 0}) * (0.25f * g.rng.signed_unit());
                q = q + normalize(out + side + Vec3{0, -0.6f * (1.0f - u), 0}, out) * (reach / float(n));
                q.y = std::max(q.y, 0.0f);  // rest on the ground (the mesher half-buries nothing: tubes stay above y = 0)
            }
            sk.stems.push_back(std::move(root));
        }
    }
    for (Leaf& l : sk.leaves) {  // no leaf tip below the ground: lift the direction just enough
        const float tip = l.pos.y + sp.elevation + l.dir.y * l.length;
        if (tip < 0 && l.length > 0) {
            Vec3 d{l.dir.x, std::min(1.0f, -(l.pos.y + sp.elevation) / l.length), l.dir.z};
            const float hl = std::sqrt(std::max(0.0f, 1.0f - d.y * d.y)), h = std::sqrt(d.x * d.x + d.z * d.z);
            l.dir = h > 1e-6f ? normalize(Vec3{d.x / h * hl, d.y, d.z / h * hl}) : Vec3{0, 1, 0};
            Vec3 w = cross(l.dir, Vec3{0, 1, 0});
            w = length(w) > 1e-4f ? normalize(w) : Vec3{1, 0, 0};
            if (!sp.planar) {
                l.normal = normalize(cross(w, l.dir));
                if (l.normal.y < 0) l.normal = -l.normal;
            }
        }
    }
    if (sp.crown_flatten > 0) {  // envelope: compress the crown above crown_base into a flat-topped layer
        float top = 0;
        for (const Stem& s : sk.stems)
            for (Vec3 p : s.points) top = std::max(top, p.y);
        const float y0 = sp.crown_base * top, k = 1.0f - sp.crown_flatten;
        auto squash = [&](Vec3& p) { if (p.y > y0) p.y = y0 + (p.y - y0) * k; };
        for (Stem& s : sk.stems)
            for (Vec3& p : s.points) squash(p);
        for (Leaf& l : sk.leaves) squash(l.pos);
        for (Fruit& f : sk.fruits) squash(f.pos);
    }
    if (sp.elevation != 0) {  // epiphytes / hanging plants: lift everything (ground clamp is relative to the base)
        const Vec3 up{0, sp.elevation, 0};
        for (Stem& s : sk.stems)
            for (Vec3& p : s.points) p = p + up;
        for (Leaf& l : sk.leaves) l.pos = l.pos + up;
        for (Fruit& f : sk.fruits) f.pos = f.pos + up;
    }
    return sk;
}

std::vector<LodSettings> default_lods(int count) {
    // radial_max, radial_min, axial_stride, min_radius, leaf_keep, billboard, screen_size, leaf_segment_div
    static const LodSettings table[4] = {
        {12, 4, 1, 0.00f, 1.00f, false, 0.50f, 1},
        {8, 3, 2, 0.04f, 0.45f, false, 0.25f, 2},  // min_radius is relative: scales from trees to tulips
        {5, 3, 4, 0.15f, 0.15f, false, 0.10f, 8},
        {0, 0, 1, 0.000f, 0.00f, true, 0.02f, 1},
    };
    count = std::clamp(count, 1, 4);
    std::vector<LodSettings> v(table, table + count);
    if (count < 4 && count > 1) v.back().screen_size = 0.05f;
    return v;
}

Mesh build_lod(const Skeleton& sk, const Species& sp, const LodSettings& lod) {
    Mesh mesh(kMaterialCount);
    for (int m = 0; m < kMaterialCount; ++m) mesh[size_t(m)].material = m;

    if (lod.billboard) {  // three crossed billboards spanning the bounds, textured by an impostor atlas
        float w = 0.5f * std::max(sk.bmax.x - sk.bmin.x, sk.bmax.z - sk.bmin.z);
        Vec3 o{0.5f * (sk.bmin.x + sk.bmax.x), sk.bmin.y, 0.5f * (sk.bmin.z + sk.bmax.z)};
        Vec3 up{0, sk.bmax.y - sk.bmin.y, 0};
        for (int i = 0; i < 3; ++i) {
            float a = kPi * float(i) / 3.0f;
            Vec3 side{std::cos(a) * w, 0, std::sin(a) * w};
            // One quad per side, both with the view baked for this azimuth. The back quad's frame is the mirror image
            // of the front's, so its baked normals face the viewer behind the card and still point up (flipping one
            // double-sided quad would light the tree from below). The sides sit a hair apart: no z-fighting.
            const Vec3 n = normalize(cross(side, up));
            const float gap = 5e-4f * std::max(w, up.y);
            const float u0 = float(i) / 3.0f, u1 = float(i + 1) / 3.0f;
            add_quad(mesh[kImpostor], o + n * gap, side, up, billboard_normal(n), u0, 0.0f, u1, 1.0f);
            add_quad(mesh[kImpostor], o - n * gap, -side, up, billboard_normal(-n), u1, 0.0f, u0, 1.0f);
        }
        fill_wind(mesh[kImpostor], 0.0f, 0.0f);  // the trunk bend (height) moves the whole card
    } else {
        const float rmax = std::max(sp.base_radius, 1e-4f);
        const WindTree wt(sk);
        for (const Stem& s : sk.stems) {
            // Without leaves the twigs are the crown (dead and winter trees): keep them longer.
            if (s.radius[0] < lod.min_radius * rmax * (sk.leaves.empty() ? 0.35f : 1.0f)) continue;
            int radial = std::clamp(int(std::lround(float(lod.radial_max) * std::sqrt(s.radius[0] / rmax))), lod.radial_min, lod.radial_max);
            if (sp.ribs > 0) radial = std::max(radial, std::min(64, sp.ribs * (lod.radial_max >= 8 ? 4 : 2)));
            if (sp.bark_noise > 0 && lod.radial_max >= 8 && s.radius[0] > 0.3f * rmax) radial *= 2;  // room for the lumps
            const int si = int(&s - sk.stems.data());
            add_tube(mesh[kBark], s, radial, lod.axial_stride, sp.ribs, sp.rib_depth, sp.bark_tile,
                     wt.weight(si, 0.0f), wt.weight(si, 1.0f), wt.stem_phase(si, 0.0f), sp.collar,
                     Lumps{sp.bark_noise, sp.bark_noise_size, 0.1f * rmax, 0.35f * rmax, sp.seed});
        }
        Vec3 crown{0, 0, 0};  // leaf centroid: centre for rounded canopy normals
        for (const Leaf& l : sk.leaves) crown = crown + l.pos;
        if (!sk.leaves.empty()) crown = crown * (1.0f / float(sk.leaves.size()));
        size_t n_leaves = 0;
        for (const Leaf& l : sk.leaves) n_leaves += l.kind == 0;
        // Plants with few leaves keep at least ~8 (4 at the coarsest mesh LOD): a tulip must not lose all three.
        const float floor_count = lod.leaf_segment_div >= 8 ? 4.0f : 8.0f;
        const float keep = std::max(lod.leaf_keep, std::min(1.0f, floor_count / float(std::max<size_t>(1, n_leaves))));
        const float grow = keep > 0 ? 1.0f / std::sqrt(keep) : 1.0f;  // keep coverage
        float plant_h = 0;
        for (const Stem& s : sk.stems)
            for (const Vec3& p : s.points) plant_h = std::max(plant_h, p.y);
        // The leaves reaching furthest up and to each side stay in every LOD, so thinning never shrinks the outline.
        size_t outer[5] = {0, 0, 0, 0, 0};
        float reach[5] = {-1e30f, -1e30f, -1e30f, -1e30f, -1e30f};
        for (size_t i = 0; i < sk.leaves.size(); ++i) {
            const Leaf& l = sk.leaves[i];
            const Vec3 tip = l.pos + l.dir * l.length;
            plant_h = std::max(plant_h, tip.y);
            const float d[5] = {tip.y, tip.x, -tip.x, tip.z, -tip.z};
            for (size_t k = 0; k < 5; ++k)
                if (l.kind == 0 && d[k] > reach[k]) reach[k] = d[k], outer[k] = i;
        }
        for (size_t i = 0; i < sk.leaves.size(); ++i) {
            // Nested subsets (LOD2 leaves are in LOD1). Petals are always kept: a flower is all or nothing.
            if (sk.leaves[i].kind == 0 && hash01(i) >= keep && std::find(outer, outer + 5, i) == outer + 5) continue;
            // Seasons: leaves start falling past mid-autumn (up to 85% gone); a fixed subset, so LODs stay nested.
            if (sk.leaves[i].kind == 0 && sp.deciduous && sp.season > 0.45f && hash01(i * 7919u + 3u) < 0.85f * (sp.season - 0.45f) / 0.55f) continue;
            const Leaf& l = sk.leaves[i];
            // Fewer leaves are drawn larger to keep the crown's coverage, but a leaf as long as the plant (grass, sisal,
            // fronds) must not get longer, or the plant grows when the LOD switches: past 8% of its height, only wider.
            float len = l.length, aspect = sp.leaf_aspect;
            if (l.kind == 0 && grow > 1) {
                const float lg = std::min(grow, 1.0f + 0.08f * plant_h / std::max(1e-6f, l.length));
                const float wg = std::min(grow * grow / lg, std::max(grow, 3.0f));
                len *= lg, aspect *= wg / lg;
            }
            const int segs = std::max(1, sp.leaf_segments / std::max(1, lod.leaf_segment_div));
            if (l.kind == 1) {  // petal: ellipse outline, whole flower texture
                const size_t first = mesh[kFlower].pos.size();
                add_leaf(mesh[kFlower], l, len, 0.45f, std::max(1, 3 / lod.leaf_segment_div), 0, 1, 0, 0, 0, 1, 1);
                fill_flutter(mesh[kFlower], l.pos, len, 0.5f, hash01(i));
                lift_above_ground(mesh[kFlower], first);
                fill_wind(mesh[kFlower], wt.weight(l.stem, l.stem_t), wt.stem_phase(l.stem, hash01(i)));
                continue;
            }
            const int cols = sp.leaf_atlas_cols, rows = sp.leaf_atlas_rows;
            const int cell = int(hash01(i ^ 0x5EEDull) * float(cols * rows)) % (cols * rows);
            const float cu = 1.0f / float(cols), cv = 1.0f / float(rows);
            const float u0 = float(cell % cols) * cu, v0 = float(cell / cols) * cv;
            Part& lp = mesh[kLeaf];
            const size_t first = lp.pos.size(), first_idx = lp.idx.size();
            // Blade form is close-up detail: LOD0 gets cup + ruffles (enough segments for ~4 vertices per
            // ruffle), LOD1 keeps only the cup, coarser LODs are flat. Distant leaves cost what they did.
            LeafForm form;
            int lsegs = segs;
            if (lod.leaf_segment_div <= 2) form.cup_deg = sp.leaf_cup;
            if (lod.leaf_segment_div == 1 && sp.leaf_wave > 0) {
                form.wave = sp.leaf_wave, form.waves = sp.leaf_waves;
                lsegs = std::max(segs, std::min(4 * sp.leaf_waves, 24));
            }
            add_leaf(lp, l, len, aspect, lsegs, sp.leaf_bend, sp.leaf_shape, sp.leaf_thickness, u0, v0, u0 + cu, v0 + cv, form);
            if (sp.leaf_cross && sp.leaf_thickness <= 0) {  // second card at 90 degrees around the leaf axis
                Leaf l2 = l;
                l2.normal = normalize(cross(l.dir, l.normal), l.normal);
                add_leaf(lp, l2, len, aspect, lsegs, sp.leaf_bend, sp.leaf_shape, 0, u0, v0, u0 + cu, v0 + cv, form);
            }
            if (sp.leaf_atlas_rotate & 3) {  // rotate the cell's texture (quarter turns) for sideways leaf sets
                for (size_t v = first; v < lp.pos.size(); ++v) {
                    float fu = (lp.uv[2 * v] - u0) / cu, fv = (lp.uv[2 * v + 1] - v0) / cv;
                    for (int r = 0; r < (sp.leaf_atlas_rotate & 3); ++r) {
                        const float t = fu;
                        fu = fv, fv = 1.0f - t;
                    }
                    lp.uv[2 * v] = u0 + fu * cu, lp.uv[2 * v + 1] = v0 + fv * cv;
                }
            }
            if (sp.leaf_normal_round > 0 && sp.leaf_thickness <= 0)  // soft canopy: normals lean outward from the crown
                for (size_t v = first; v < lp.pos.size(); ++v)
                    lp.nrm[v] = normalize(lp.nrm[v] * (1.0f - sp.leaf_normal_round) +
                                          normalize(lp.pos[v] - crown, lp.nrm[v]) * sp.leaf_normal_round, lp.nrm[v]);
            fill_flutter(lp, l.pos, len, sp.leaf_thickness > 0 ? 0.0f : 1.0f, hash01(i * 3 + 1));  // solid leaves: rigid
            lift_above_ground(lp, first);
            fill_wind(lp, wt.weight(l.stem, l.stem_t), wt.stem_phase(l.stem, hash01(i)));
            if (sp.leaf_color_var > 0 || sp.ao > 0) {  // one shade per leaf: lightness +-, a little warmer or cooler
                lp.col.resize(lp.pos.size() * 3, 1.0f);
                const float h1 = hash01(i * 2654435761ull + 17), h2 = hash01(i * 40503ull + 5);
                const float light = 1.0f + sp.leaf_color_var * 0.35f * (h1 * 2.0f - 1.0f);
                float warm = sp.leaf_color_var * 0.12f * (h2 * 2.0f - 1.0f);
                if (sp.deciduous && sp.season > 0) warm += 0.35f * sp.season * h2;  // turning leaves: some redder than others
                for (size_t v = first; v < lp.pos.size(); ++v) {
                    lp.col[3 * v] = light * (1.0f + warm), lp.col[3 * v + 1] = light, lp.col[3 * v + 2] = light * (1.0f - warm);
                }
            }
            if (sp.leaf_back > 0 && sp.leaf_thickness <= 0) {  // underside layer: same vertices, flipped normals and winding
                Part& bp = mesh[kLeafBack];
                const uint32_t off = uint32_t(bp.pos.size()) - uint32_t(first);
                for (size_t v = first; v < lp.pos.size(); ++v) {
                    bp.pos.push_back(lp.pos[v]);
                    bp.nrm.push_back(-lp.nrm[v]);
                    bp.uv.push_back(lp.uv[2 * v]), bp.uv.push_back(lp.uv[2 * v + 1]);
                    bp.uv2.push_back(lp.uv2[2 * v]), bp.uv2.push_back(lp.uv2[2 * v + 1]);
                    bp.uv3.push_back(lp.uv3[2 * v]), bp.uv3.push_back(lp.uv3[2 * v + 1]);
                    if (!lp.col.empty()) bp.col.insert(bp.col.end(), {lp.col[3 * v], lp.col[3 * v + 1], lp.col[3 * v + 2]});
                }
                for (size_t k = first_idx; k + 2 < lp.idx.size(); k += 3)
                    bp.idx.insert(bp.idx.end(), {lp.idx[k] + off, lp.idx[k + 2] + off, lp.idx[k + 1] + off});
            }
        }
        const int lon = std::max(5, lod.radial_max * 2 / 3), lat = std::max(3, lod.radial_max / 2);  // 96 tris at LOD0
        for (size_t i = 0; i < sk.fruits.size(); ++i) {
            add_ellipsoid(mesh[sk.fruits[i].kind == 1 ? kFlowerDisc : kFruit], sk.fruits[i], sk.fruits[i].kind == 1 ? std::max(6, lon) : lon,
                          sk.fruits[i].kind == 1 ? std::max(2, lat / 2) : lat);
            const Fruit& f = sk.fruits[i];
            fill_wind(mesh[f.kind == 1 ? kFlowerDisc : kFruit], wt.weight(f.stem, f.stem_t), wt.stem_phase(f.stem, hash01(i + 991)));
        }
    }
    if ((sp.ao > 0 || sp.leaf_color_var > 0) && !lod.billboard) {
        // Baked ambient occlusion: darker toward the middle of the leaf mass and near the ground. Cheap
        // self-shadowing for real-time engines (they multiply COLOR_0 with the material).
        Vec3 c{0, 0, 0};
        size_t n = 0;
        float top = 0;
        for (const Part& p : mesh)
            for (const Vec3& v : p.pos) top = std::max(top, v.y);
        for (int m : {int(kLeaf), int(kLeafBack)})
            for (const Vec3& v : mesh[size_t(m)].pos) c = c + v, ++n;
        if (n) c = c * (1.0f / float(n));
        else c = Vec3{0, 0.6f * top, 0};
        float rad = 1e-3f;
        for (int m : {int(kLeaf), int(kLeafBack)})
            for (const Vec3& v : mesh[size_t(m)].pos) rad = std::max(rad, length(v - c));
        if (!n) rad = std::max(0.5f * top, 1e-3f);
        const float ground_h = std::max(0.05f, 0.12f * top) + sp.elevation;
        for (Part& p : mesh) {
            if (p.material == kImpostor || p.pos.empty()) continue;
            p.col.resize(p.pos.size() * 3, 1.0f);
            for (size_t v = 0; v < p.pos.size(); ++v) {
                const float inner = std::clamp(1.0f - length(p.pos[v] - c) / rad, 0.0f, 1.0f);
                const float ground = std::exp(-std::max(0.0f, p.pos[v].y) / ground_h);
                const float k = (1.0f - sp.ao * 0.55f * std::pow(inner, 1.5f)) * (1.0f - sp.ao * 0.35f * ground);
                for (int ch = 0; ch < 3; ++ch) p.col[3 * v + size_t(ch)] *= k;
            }
        }
    }
    // Leaf tips, petal ends and fruit poles collapse one side of a quad: drop those empty triangles (10-20% of a mesh).
    for (Part& p : mesh) {
        auto same = [&](uint32_t a, uint32_t b) { const Vec3 d = p.pos[a] - p.pos[b]; return dot(d, d) < 1e-12f; };  // a micron
        size_t w = 0;
        for (size_t i = 0; i < p.idx.size(); i += 3) {
            const uint32_t a = p.idx[i], b = p.idx[i + 1], c = p.idx[i + 2];
            if (!same(a, b) && !same(b, c) && !same(c, a)) p.idx[w++] = a, p.idx[w++] = b, p.idx[w++] = c;
        }
        p.idx.resize(w);
    }
    mesh.erase(std::remove_if(mesh.begin(), mesh.end(), [](const Part& p) { return p.idx.empty(); }), mesh.end());
    for (Part& p : mesh) p.uv3.resize(2 * p.pos.size(), 0.0f);  // wood, fruit, impostor: no flutter
    // Keep only the vertices a triangle uses (dropped triangles and hidden faces leave some behind), in their order.
    for (Part& p : mesh) {
        std::vector<uint32_t> to(p.pos.size(), 0);
        for (uint32_t i : p.idx) to[i] = 1;
        uint32_t n = 0;
        auto move = [&](std::vector<float>& a, size_t k, size_t from) {
            for (size_t c = 0; c < k && !a.empty(); ++c) a[n * k + c] = a[from * k + c];
        };
        for (size_t v = 0; v < to.size(); ++v) {
            if (!to[v]) continue;
            p.pos[n] = p.pos[v], p.nrm[n] = p.nrm[v];
            move(p.uv, 2, v), move(p.uv2, 2, v), move(p.uv3, 2, v), move(p.col, 3, v);
            to[v] = n++;
        }
        if (n == to.size()) continue;
        for (uint32_t& i : p.idx) i = to[i];
        p.pos.resize(n), p.nrm.resize(n);
        for (auto* a : {&p.uv, &p.uv2, &p.uv3})
            if (!a->empty()) a->resize(2 * size_t(n));
        if (!p.col.empty()) p.col.resize(3 * size_t(n));
    }
    return mesh;
}

namespace {
// Autumn for photo leaf textures: keep each texel's brightness (veins, detail) but move its colour to the
// autumn colour; every atlas cell turns at its own pace. Multiplying a green texture by a tint cannot make red.
Image autumn_recolor(const Image& src, const Species& sp) {
    Image out = src;
    const int cols = std::max(1, sp.leaf_atlas_cols), rows = std::max(1, sp.leaf_atlas_rows);
    auto lum = [](float r, float g, float b) { return 0.30f * r + 0.59f * g + 0.11f * b; };
    float ac[3];  // autumn colour in sRGB (texels are sRGB)
    for (int c = 0; c < 3; ++c) ac[c] = std::pow(std::clamp(sp.autumn_color[c], 0.0f, 1.0f), 1.0f / 2.2f);
    const float al = std::max(0.05f, lum(ac[0], ac[1], ac[2]));
    for (int y = 0; y < src.height; ++y)
        for (int x = 0; x < src.width; ++x) {
            const int cell = std::min(rows - 1, y * rows / src.height) * cols + std::min(cols - 1, x * cols / src.width);
            const float k = std::clamp(sp.season * (0.55f + 0.9f * hash01(uint64_t(cell) * 977u + sp.seed)), 0.0f, 1.0f);
            uint8_t* p = &out.rgba[(size_t(y) * size_t(src.width) + size_t(x)) * 4];
            const float r = p[0] / 255.0f, g = p[1] / 255.0f, b = p[2] / 255.0f, l = lum(r, g, b);
            const float late = sp.season > 0.8f ? 1.0f - 0.6f * (sp.season - 0.8f) : 1.0f;  // browner when it is late
            for (int c = 0; c < 3; ++c) {
                const float v = std::min(1.0f, ac[c] * l / al * 1.15f) * late;
                p[c] = uint8_t(std::clamp((float(p[c]) / 255.0f * (1.0f - k) + v * k), 0.0f, 1.0f) * 255.0f + 0.5f);
            }
        }
    return out;
}
}  // namespace

// Per-plant wind response (Model::Wind). Sources and calibration: integrations/WIND.md.
static Model::Wind wind_response(const Species& sp, const Mesh& lod0) {
    Model::Wind w;
    w.medium = sp.medium;
    float top = 0;
    for (const Part& p : lod0)
        for (const Vec3& v : p.pos) top = std::max(top, v.y);
    w.height = std::max(0.01f, top);
    float stem_top = 0;
    for (const Part& p : lod0)
        if (p.material == kBark)
            for (const Vec3& v : p.pos) stem_top = std::max(stem_top, v.y);
    w.stem_bend = std::clamp((stem_top / w.height - 0.15f) / 0.25f, 0.0f, 1.0f);
    const float H = w.height, D = 2.0f * std::max(1e-4f, sp.base_radius);
    w.leaf_size = std::max(0.002f, sp.basal_leaves > 0 && sp.basal_leaf_size > 0 ? sp.basal_leaf_size : sp.leaf_size);
    // Natural sway frequency, pendulum-like f ~ 1/sqrt(H): 0.2-0.5 Hz for 14-20 m trees (Jackson et al. 2021,
    // Moore & Maguire 2004), wheat 2.5 Hz at 0.68 m and alfalfa 1.05 Hz (Py et al. 2006).
    w.sway_hz = std::clamp(1.6f / std::sqrt(H), 0.12f, 4.0f);
    // Leaf flutter: cherry leaves 6-8 Hz (Tadrist et al. 2018); big leaves and leaf sprays slower.
    w.flutter_hz = std::clamp(7.0f * std::sqrt(0.12f / w.leaf_size), 1.5f, 8.0f);
    const bool rigid = sp.leaf_thickness > 0 && sp.leaf_arrangement == 2;  // calcified chains (Halimeda)
    if (sp.medium == 1) {
        // Long slender blades and stipes are swept by 0.1-0.3 m/s and go with the flow (Luhar & Nepf 2011: drag over
        // stiffness grows with length cubed; Koehl: kelps). Stocky fleshy algae (Kappaphycus) barely lean; calcified
        // chains (Halimeda) only flex a few degrees at their nodes.
        const float sl = H / D;
        w.lean_speed = rigid ? 1.5f : std::clamp(2.0f / std::sqrt(sl), 0.05f, 1.0f);
        w.max_lean = rigid ? 0.08f : 0.3f + (1.35f - 0.3f) * std::clamp((sl - 25.0f) / 35.0f, 0.0f, 1.0f);
        w.flutter_hz = 0.5f;
    } else {
        // Lean ~ U^2 until saturation: a 15-20 m tree leans ~10 degrees at Beaufort 12, saplings and palms 30-45,
        // grass is flattened between ~15 and 26 m/s (lodging). Interpolated on log height; slender stems lean more.
        const float t = std::clamp((std::log10(H) - std::log10(0.5f)) / (std::log10(15.0f) - std::log10(0.5f)), 0.0f, 1.0f);
        // Stems bend more the more slender they are (H/D). Calibrated on storm leans at Beaufort 10: broadleaf
        // trees 5-10 degrees, palms 5-15, bamboo 20-45, baobab and cacti under 1 (they keep their trunks still while
        // limbs move); woody stems are capped at ~46 degrees.
        const float stiff = H > 2.0f ? std::clamp(H / D / 40.0f, 0.03f, 3.0f) : 1.0f;
        w.max_lean = std::min(H > 2.0f ? 0.8f : 1.3f, (1.3f + (0.28f - 1.3f) * t) * stiff);
        w.lean_speed = std::min(60.0f, (14.0f + (35.0f - 14.0f) * t) / std::sqrt(stiff));
    }
    return w;
}

Model build_model(const Species& sp, int lod_count, const std::string& texture_base) {
    Model m;
    m.name = sp.name;
    m.materials = {
        {sp.name + "_bark", {sp.bark_color[0], sp.bark_color[1], sp.bark_color[2]}, false, false, sp.bark_texture, "", ""},
        {sp.name + "_leaf", {sp.leaf_color[0], sp.leaf_color[1], sp.leaf_color[2]}, true, !sp.leaf_texture.empty(), sp.leaf_texture, "", ""},
        {sp.name + "_impostor", {sp.leaf_color[0], sp.leaf_color[1], sp.leaf_color[2]}, true, false, "", "", ""},
        {sp.name + "_flower", {sp.flower_color[0], sp.flower_color[1], sp.flower_color[2]}, true, !sp.flower_texture.empty(), sp.flower_texture, "", ""},
        {sp.name + "_fruit", {sp.fruit_color[0], sp.fruit_color[1], sp.fruit_color[2]}, false, false, "", "", ""},
        {sp.name + "_leaf_back", {sp.leaf_color[0], sp.leaf_color[1], sp.leaf_color[2]}, false, false, "", "", ""},
        {sp.name + "_flower_disc", {sp.flower_disc_color[0], sp.flower_disc_color[1], sp.flower_disc_color[2]}, false, false, "", "", ""},
    };
    m.materials[kBark].normal_texture = sp.bark_normal;
    m.materials[kLeaf].translucency = m.materials[kLeafBack].translucency = m.materials[kFlower].translucency = sp.leaf_translucency;
    m.materials[kBark].roughness_texture = sp.bark_roughness;
    m.materials[kFruit].translucency = sp.fruit_translucency, m.materials[kFruit].solid = true;
    m.materials[kLeaf].solid = sp.leaf_thickness > 0;
    if (sp.bark_displace > 0 && !sp.bark_height.empty()) m.materials[kBark].height_texture = sp.bark_height, m.materials[kBark].height_m = sp.bark_displace;
    for (Material& mt : m.materials)  // glTF/OBJ multiply texture by colour: textures are untinted unless asked
        if (!mt.texture.empty()) mt.color[0] = mt.color[1] = mt.color[2] = 1.0f;
    for (int c = 0; c < 3; ++c) {
        if (!sp.leaf_texture.empty()) m.materials[kLeaf].color[c] = sp.leaf_tint[c];
        if (!sp.bark_texture.empty()) m.materials[kBark].color[c] = sp.bark_tint[c];
    }
    const int leaf_cell = std::min(512, 4096 / std::max({1, sp.leaf_atlas_cols, sp.leaf_atlas_rows}));  // atlases stay within 4096 px
    bool recolored = false;
    if (sp.deciduous && sp.season > 0 && !sp.leaf_gen && !sp.leaf_texture.empty() && !texture_base.empty()) {
        Image src;
        if (read_image((std::filesystem::path(texture_base) / sp.leaf_texture).string(), src)) {
            m.materials[kLeaf].texture = sp.name + "_leaf_autumn.png";
            for (int c = 0; c < 3; ++c) m.materials[kLeaf].color[c] = sp.leaf_tint[c];
            m.images.push_back({m.materials[kLeaf].texture, autumn_recolor(src, sp)});
            recolored = true;
        } else {
            MIMEA_LOG_WARN("%s: cannot read %s for autumn colours; tinting instead", sp.name.c_str(), sp.leaf_texture.c_str());
        }
    }
    if (sp.deciduous && sp.season > 0 && !recolored) {  // untextured or unreadable: shift the colour / tint toward autumn
        const float g = std::max(1e-3f, sp.leaf_color[1]);
        for (int c = 0; c < 3; ++c) {
            const float target = sp.leaf_texture.empty() ? sp.autumn_color[c] : std::min(1.0f, sp.autumn_color[c] / g * 0.5f);
            m.materials[kLeaf].color[c] += (target - m.materials[kLeaf].color[c]) * std::min(1.0f, sp.season * 1.2f);
        }
    }
    m.lod_settings = default_lods(lod_count);
    Skeleton sk = generate(sp);
    MIMEA_LOG_DEBUG("%s: skeleton %zu stems, %zu leaves, %zu fruits", sp.name.c_str(), sk.stems.size(), sk.leaves.size(), sk.fruits.size());
    for (const LodSettings& l : m.lod_settings) {
        if (l.billboard) set_bounds(sk, m.lods[std::min<size_t>(1, m.lods.size() - 1)]);  // LOD1 is what the billboard shows
        m.lods.push_back(build_lod(sk, sp, l));
    }
    if (!m.lod_settings.back().billboard) set_bounds(sk, m.lods.front());  // rejects non-finite and absurd sizes
    // bark_gen with a bark_texture: the photo wins when it exists on this machine (e.g. a local-only
    // PlantFactory library linked under datasets/proprietary), the generated bark is the fallback.
    auto present = [&](const std::string& rel) {
        std::error_code ec;
        return !rel.empty() && std::filesystem::is_regular_file(texture_base.empty() ? std::filesystem::path(rel) : std::filesystem::path(texture_base) / rel, ec);
    };
    bool use_gen_bark = sp.bark_gen != 0 && !present(sp.bark_texture);
    // The local-only photo wins (its own normal map; no roughness map), except when relief is asked for: it has no
    // height map, so the bark that does have one is used.
    if (present(sp.bark_local) && sp.bark_displace <= 0) {
        Material& bm = m.materials[kBark];
        bm.texture = sp.bark_local, bm.normal_texture = sp.bark_local_normal, bm.roughness_texture.clear();
        for (int c = 0; c < 3; ++c) bm.color[c] = sp.bark_tint[c];
        use_gen_bark = false;
    }
    if (use_gen_bark) {  // procedural bark replaces bark_texture/normal/roughness
        BarkTextures b = make_bark_textures(sp, 512);
        Material& bm = m.materials[kBark];
        bm.texture = sp.name + "_bark.png", bm.normal_texture = sp.name + "_bark_normal.png", bm.roughness_texture = sp.name + "_bark_roughness.png";
        for (int c = 0; c < 3; ++c) bm.color[c] = sp.bark_tint[c];
        m.images.push_back({bm.texture, std::move(b.color)});
        m.images.push_back({bm.normal_texture, std::move(b.normal)});
        m.images.push_back({bm.roughness_texture, std::move(b.roughness)});
        bm.height_texture.clear(), bm.height_m = 0;
        if (sp.bark_displace > 0) {
            bm.height_texture = sp.name + "_bark_height.png", bm.height_m = sp.bark_displace;
            m.images.push_back({bm.height_texture, std::move(b.height)});
        }
    }
    if (sp.leaf_gen) {  // procedural leaf atlas replaces leaf_texture; files are written next to the model
        LeafTextures t = make_leaf_textures(sp, leaf_cell);
        Material& lm = m.materials[kLeaf];
        lm.texture = sp.name + "_leaf.png", lm.normal_texture = sp.name + "_leaf_normal.png";
        lm.alpha_mask = true;
        for (int c = 0; c < 3; ++c) lm.color[c] = sp.leaf_tint[c];
        m.images.push_back({lm.texture, std::move(t.color)});
        m.images.push_back({lm.normal_texture, std::move(t.normal)});
        if (!t.roughness.rgba.empty()) {
            lm.roughness_texture = sp.name + "_leaf_roughness.png";
            m.images.push_back({lm.roughness_texture, std::move(t.roughness)});
        }
    }
    if (sp.leaf_back > 0 && sp.leaf_thickness <= 0) {  // underside: same textures, back colour; both layers single-sided
        Material& front = m.materials[kLeaf];
        Material& back = m.materials[kLeafBack];
        const std::string name = back.name;
        back = front;
        back.name = name;
        front.double_sided = back.double_sided = false;
        for (int c = 0; c < 3; ++c) back.color[c] = front.color[c] + (sp.leaf_back_color[c] - front.color[c]) * sp.leaf_back;
        if (sp.leaf_gen) {  // generated leaves: the underside is drawn in its own colours (same outline and holes),
                            // because tinting the green top texture red only darkens it
            Species sb = sp;
            for (int c = 0; c < 3; ++c) {
                const float k = sp.leaf_back;
                sb.leaf_color[c] = sp.leaf_color[c] + (sp.leaf_back_color[c] - sp.leaf_color[c]) * k;
                sb.leaf_var_color[c] = sp.leaf_var_color[c] + (sp.leaf_back_color[c] * 0.55f - sp.leaf_var_color[c]) * k;
                sb.leaf_vein_color[c] = sp.leaf_vein_color[c] + (std::min(1.0f, sp.leaf_back_color[c] * 1.25f) - sp.leaf_vein_color[c]) * k;
            }
            LeafTextures bt = make_leaf_textures(sb, leaf_cell);
            back.texture = sp.name + "_leaf_back.png";
            for (int c = 0; c < 3; ++c) back.color[c] = sp.leaf_tint[c];
            m.images.push_back({back.texture, std::move(bt.color)});
        }
    }
    if (sp.bark_displace > 0 && m.materials[kBark].height_m <= 0)
        MIMEA_LOG_WARN("%s: bark_displace needs a height map for this bark photo (bark_height); relief is off", sp.name.c_str());
    // Emission keeps the detail of the colour map (veins, petals) by multiplying with it.
    const std::pair<int, float> glows[] = {{kLeaf, sp.leaf_glow}, {kLeafBack, sp.leaf_glow}, {kFlower, sp.flower_glow},
                                           {kFlowerDisc, sp.flower_glow}, {kFruit, sp.fruit_glow}};
    float glow_max = 0;
    for (const auto& [id, k] : glows) {
        if (k <= 0) continue;
        for (int c = 0; c < 3; ++c) m.materials[size_t(id)].emissive[c] = std::clamp(sp.glow_color[c], 0.0f, 1.0f) * k;
        m.materials[size_t(id)].emissive_texture = m.materials[size_t(id)].texture;
        for (const Part& p : m.lods[0]) if (p.material == id) glow_max = std::max(glow_max, k);
    }
    if (m.lod_settings.back().billboard) {
        Species isp = sp;  // the billboard shows the season's colour too
        if (sp.deciduous && sp.season > 0)
            for (int c = 0; c < 3; ++c) isp.leaf_color[c] += (sp.autumn_color[c] - sp.leaf_color[c]) * std::min(1.0f, sp.season * 1.2f);
        Image inrm, iglow;
        m.impostor = bake_impostor(m.lods.size() > 1 ? m.lods[1] : m.lods[0], sk, isp, m, texture_base, std::clamp(sp.impostor_size, 32, 2048),
                                   &inrm, glow_max > 0 ? &iglow : nullptr);
        if (glow_max > 0) {
            m.materials[kImpostor].emissive_texture = sp.name + "_impostor_glow.png";
            for (float& c : m.materials[kImpostor].emissive) c = glow_max;
            m.images.push_back({m.materials[kImpostor].emissive_texture, std::move(iglow)});
        }
        m.materials[kImpostor].double_sided = false;  // each side has its own quad
        for (const Part& p : m.lods[0])
            if (p.material == kLeaf) m.materials[kImpostor].translucency = m.materials[kLeaf].solid ? 0.0f : sp.leaf_translucency;
        m.materials[kImpostor].normal_texture = sp.name + "_impostor_normal.png";
        m.images.push_back({m.materials[kImpostor].normal_texture, std::move(inrm)});
        m.materials[kImpostor].texture = sp.name + "_impostor.png";  // written next to the model
        m.materials[kImpostor].alpha_mask = true;
        m.materials[kImpostor].color[0] = m.materials[kImpostor].color[1] = m.materials[kImpostor].color[2] = 1.0f;
    }
    m.wind = wind_response(sp, m.lods.front());
    return m;
}

}  // namespace mimea
