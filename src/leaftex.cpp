// Procedural leaf textures for hero foliage and houseplants (Monstera, pothos, Alocasia, fiddle-leaf fig,
// snake plant...): an RGBA atlas with the outline in alpha, a tangent-space normal map and a roughness map.
//
// Every pixel is evaluated in "vein space": x across the blade in half-widths, y along it (base 0, tip 1),
// and the secondary-vein coordinate obtained by following a vein from the pixel back to the midrib. Outline,
// veins, margin splits, fenestrations, variegation streaks and the quilted normal relief all derive from
// these, so they stay consistent with one another. Shapes follow botanical terms (cordate, sagittate,
// lanceolate, obovate); the review of adremeaux's GPL generator only informed which features matter, no
// code was taken. Cost: ~10-25 ms per 512 px cell on one core; results are cached by parameters.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>

#include "mimea.h"

namespace mimea {
namespace {

constexpr float kPiF = 3.14159265358979f;

float hash2(int x, int y, uint32_t seed) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xFFFFFF) / float(0xFFFFFF);
}
float smooth(float t) { return t * t * (3.0f - 2.0f * t); }
float noise(float x, float y, uint32_t seed) {  // value noise, [0,1]
    const int ix = int(std::floor(x)), iy = int(std::floor(y));
    const float fx = smooth(x - float(ix)), fy = smooth(y - float(iy));
    const float a = hash2(ix, iy, seed), b = hash2(ix + 1, iy, seed), c = hash2(ix, iy + 1, seed), d = hash2(ix + 1, iy + 1, seed);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
float fbm(float x, float y, uint32_t seed) {
    return 0.55f * noise(x, y, seed) + 0.3f * noise(2.1f * x, 2.1f * y, seed + 7) + 0.15f * noise(4.3f * x, 4.3f * y, seed + 13);
}
float sstep(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Half-width of the blade at y (fraction of the cell half-width), and for cordate/sagittate the inner edge of
// the basal sinus (blade exists where inner <= |x| <= outer).
struct Span {
    float outer = 0, inner = 0;
};
Span blade(int outline, float y) {
    Span s;
    if (y <= 0.0f || y >= 1.0f) return s;
    switch (outline) {
        case 11:  // strip: the whole cell is leaf; the mesh (leaf_shape 1/2: blades, leaflets, succulent leaves) gives the outline
            s.outer = 1.0f;
            return s;
        case 1: {  // cordate: two rounded basal lobes either side of a sinus, acuminate tip
            const float ya = 0.2f;
            if (y >= ya) {
                const float t = (y - ya) / (1.0f - ya);
                s.outer = 0.96f * std::pow(std::cos(0.5f * kPiF * t), 0.9f) * (1.0f - 0.08f * t);
            } else {
                const float t = (ya - y) / ya;  // 0 at the insertion, 1 at the bottom of the lobes
                s.outer = 0.96f * std::sqrt(std::max(0.0f, 1.0f - t * t * t * t));
                s.inner = 0.16f * std::pow(t, 1.2f);
            }
            break;
        }
        case 2: {  // sagittate: straight-sided blade to the tip, two pointed lobes reaching down and out
            const float ya = 0.26f;
            if (y >= ya) {
                s.outer = 0.95f * std::pow(1.0f - (y - ya) / (1.0f - ya), 0.8f);
            } else {
                const float t = (ya - y) / ya;
                s.outer = 0.95f - 0.25f * t * t;
                s.inner = 0.62f * std::pow(t, 1.1f);
            }
            break;
        }
        case 3:  // lanceolate: long, parallel-sided, pointed (snake plant, peace lily)
            s.outer = 0.95f * std::min(1.0f, std::pow(std::max(0.0f, 1.0f - y) / 0.3f, 1.1f)) * std::min(1.0f, std::pow(y / 0.08f, 0.6f));
            break;
        case 4:  // obovate / fiddle: widest near the tip, slight waist, blunt apex
            s.outer = 0.95f * std::pow(std::sin(kPiF * std::pow(y, 1.7f)), 0.55f) * (1.0f - 0.10f * std::exp(-std::pow((y - 0.42f) / 0.1f, 2.0f)));
            break;
        case 5: {  // Monstera: broad cordate-ovate blade
            const float ya = 0.14f;
            if (y >= ya) {
                const float t = (y - ya) / (1.0f - ya);
                s.outer = 0.97f * std::pow(std::cos(0.5f * kPiF * t), 0.42f);
            } else {
                const float t = (ya - y) / ya;
                s.outer = 0.97f * std::sqrt(std::max(0.0f, 1.0f - t * t * t));
                s.inner = 0.18f * t;
            }
            break;
        }
        case 6:  // oblique (Begonia 'angel wing'): handled per side in draw_cell; this is the wide side
            s.outer = 0.96f * std::pow(std::sin(kPiF * std::pow(y, 0.62f)), 0.75f);
            break;
        default:  // elliptic / ovate
            s.outer = 0.95f * std::pow(std::sin(kPiF * std::pow(y, 0.85f)), 0.75f);
    }
    return s;
}

struct Key {
    std::string text;
    int cell;
    bool operator<(const Key& o) const { return cell != o.cell ? cell < o.cell : text < o.text; }
};

// Needle spray (conifers): a twig up the middle and needles on both sides at needle_angle, drawn as
// anti-aliased capsules in card space (x across in half-widths scaled to length units, y along).
void draw_needles(const Species& sp, int cell, uint32_t seed, int ox, int oy, int atlas_w, std::vector<float>& height,
                  std::vector<uint8_t>& rgba) {
    struct Seg { float ax, ay, bx, by, w; };
    std::vector<Seg> segs;
    const float aspect = std::max(0.05f, sp.leaf_aspect);  // card width / length: work in length units
    const float half_w = 0.5f * aspect;
    // outline 12, leafy spray: small broad leaves in opposite pairs (olive, privet...) instead of needles.
    const bool leafy = sp.leaf_outline == 12;
    const int per_side = leafy ? std::max(3, sp.leaf_veins * 2) : std::max(3, sp.leaf_veins * 7);
    const float len = std::clamp(sp.needle_length, 0.01f, 1.0f), ang = sp.needle_angle * kPiF / 180.0f;
    // Needles are drawn wider than life: a 1-2 px needle vanishes in the mip chain at game distances (alpha
    // averages below the cut-off). Width scales with the card, so coverage stays ~35-45% of the spray.
    // Leafy sprays: half-width of each leaf (lanceolate, ~1:5 like olive), scaled by leaf_vein_width.
    const float nw = leafy ? 0.1f * len * std::max(0.2f, sp.leaf_vein_width) : 0.0135f * std::max(0.2f, sp.leaf_vein_width);
    // Twigs: the main shoot up the middle plus alternating side shoots (a spray, as on real conifer branches).
    struct Twig { float ax, ay, bx, by; };
    std::vector<Twig> twigs{{0, 0.03f, 0, 0.97f}};
    const int sides = aspect > 0.45f ? 5 : 0;  // wide cards hold a spray; narrow ones a single shoot
    for (int i = 0; i < sides; ++i) {
        const float y = 0.15f + 0.7f * (float(i) + 0.5f) / float(sides), dir = (i & 1) ? 1.0f : -1.0f;
        const float l = (0.42f - 0.25f * float(i) / float(sides)) * std::min(1.0f, half_w * 2.0f);
        twigs.push_back({0, y, dir * l * 0.8f, y + l * 0.6f});
    }
    for (const Twig& tw : twigs) segs.push_back({tw.ax, tw.ay, tw.bx, tw.by, 0.007f});
    const size_t n_twigs = segs.size();
    for (size_t ti = 0; ti < twigs.size(); ++ti) {
        const Twig& tw = twigs[ti];
        const float tx = tw.bx - tw.ax, ty = tw.by - tw.ay, tl = std::hypot(tx, ty);
        const float ux = tx / tl, uy = ty / tl;
        const int n = std::max(3, int(float(per_side) * tl / 0.94f));
        for (int side = -1; side <= 1; side += 2)
            for (int i = 0; i < n; ++i) {
                // Leafy sprays: opposite pairs (same position on both sides); needles: scattered.
                const float f = 0.03f + 0.95f * (float(i) + 0.5f * hash2(i + int(ti) * 97, leafy ? 0 : side, seed)) / float(n);
                const float a = ang + 0.25f * (hash2(i + int(ti) * 97, side + 7, seed) - 0.5f);
                const float l = len * (0.75f + 0.5f * hash2(i + int(ti) * 97, side + 13, seed)) * (f > 0.9f ? 1.0f - (f - 0.9f) * 5.0f : 1.0f);
                const float ca = std::cos(a), sa = std::sin(a) * float(side);  // rotate the twig direction by +-a
                const float dx = ux * ca - uy * sa, dy = ux * sa + uy * ca;
                const float bx = tw.ax + tx * f, by = tw.ay + ty * f;
                segs.push_back({bx, by, bx + dx * l, by + dy * l, nw});
            }
    }
    // Spatial bins along y: each pixel row only tests the segments that can reach it (thousands of needles).
    constexpr int kBins = 64;
    std::vector<std::vector<uint32_t>> bins(kBins);
    for (size_t k = 0; k < segs.size(); ++k) {
        const float lo = std::min(segs[k].ay, segs[k].by) - segs[k].w - 0.01f, hi = std::max(segs[k].ay, segs[k].by) + segs[k].w + 0.01f;
        for (int b = std::max(0, int(lo * kBins)); b <= std::min(kBins - 1, int(hi * kBins)); ++b) bins[size_t(b)].push_back(uint32_t(k));
    }
    for (int j = 0; j < cell; ++j) {
        const float y = 1.0f - (float(j) + 0.5f) / float(cell);
        const std::vector<uint32_t>& row = bins[size_t(std::clamp(int(y * kBins), 0, kBins - 1))];
        for (int i = 0; i < cell; ++i) {
            const float x = ((float(i) + 0.5f) / float(cell) * 2.0f - 1.0f) * half_w;
            float best = 1e9f, along = 0, across = 0;
            uint32_t best_k = 0;
            bool twig = false;
            for (uint32_t k : row) {
                const Seg& s = segs[k];
                if (x < std::min(s.ax, s.bx) - s.w - 0.01f || x > std::max(s.ax, s.bx) + s.w + 0.01f) continue;
                const float dx = s.bx - s.ax, dy = s.by - s.ay, l2 = dx * dx + dy * dy;
                const float t = l2 > 0 ? std::clamp(((x - s.ax) * dx + (y - s.ay) * dy) / l2, 0.0f, 1.0f) : 0.0f;
                const bool is_twig = k < n_twigs;
                const float r = std::hypot(x - (s.ax + dx * t), y - (s.ay + dy * t));
                // Leaves: lanceolate width profile (0 at base and tip, widest a little below the middle).
                const float prof = (leafy && !is_twig) ? std::pow(std::sin(kPiF * std::pow(t, 0.85f)), 0.8f) : (is_twig ? 1.0f - 0.5f * t : 1.0f - 0.6f * t);
                const float d = r - s.w * prof;
                if (d < best) best = d, along = t, twig = is_twig, best_k = k, across = s.w * prof > 0 ? r / (s.w * prof) : 1.0f;
            }
            const float px = 1.0f / float(cell);
            const float a = std::clamp(0.5f - best / px, 0.0f, 1.0f);
            const size_t o = size_t(oy + j) * size_t(atlas_w) + size_t(ox + i);
            float c[3];
            const float var = 0.85f + 0.3f * hash2(int(best_k), 3, seed);  // leaf-to-leaf shade
            for (int ch = 0; ch < 3; ++ch) {
                if (twig) c[ch] = sp.bark_color[ch];
                else if (leafy)  // pale midrib, darker margin, per-leaf variation
                    c[ch] = sp.leaf_color[ch] * var * (0.8f + 0.2f * (1.0f - across)) + (across < 0.12f ? 0.12f : 0.0f);
                else c[ch] = sp.leaf_color[ch] * (0.85f + 0.3f * along);  // tips catch more light
            }
            uint8_t* p = &rgba[o * 4];
            for (int ch = 0; ch < 3; ++ch) p[ch] = uint8_t(std::pow(std::clamp(c[ch], 0.0f, 1.0f), 1.0f / 2.2f) * 255.0f + 0.5f);
            p[3] = uint8_t(a * 255.0f + 0.5f);
            height[o] = a * (twig ? 0.6f : 0.4f);
        }
    }
}

void draw_cell(const Species& sp, int cell, uint32_t seed, int ox, int oy, int atlas_w, std::vector<float>& height,
               std::vector<uint8_t>& rgba) {
    if (sp.leaf_outline == 7 || sp.leaf_outline == 12) return draw_needles(sp, cell, seed, ox, oy, atlas_w, height, rgba);
    const int outline = std::clamp(sp.leaf_outline, 0, 12);
    const float aspect = std::max(0.05f, sp.leaf_aspect);  // card width / length: keeps spots round in 3D
    const int veins = std::max(0, sp.leaf_veins);
    const float spacing = veins > 0 ? 0.85f / float(veins) : 1.0f;  // along y between secondary veins
    const float rise = outline == 3 ? 0.04f : 0.16f;  // how far a vein climbs toward the tip as it reaches the margin
    const float jit = 0.25f * (hash2(1, 2, seed) - 0.5f);
    const float px = 2.0f / float(cell);  // one pixel in half-width units
    const float vw = std::max(0.0f, sp.leaf_vein_width);
    for (int j = 0; j < cell; ++j) {
        const float y = 0.02f + 0.96f * (1.0f - (float(j) + 0.5f) / float(cell));  // row 0 = tip (top of image)
        const Span s0 = blade(outline, y);
        // Oblique blades: the narrow side is shorter at the base and reaches less far out.
        Span narrow = s0;
        if (outline == 6) narrow.outer = 0.62f * std::pow(std::sin(kPiF * std::pow(std::max(0.0f, (y - 0.12f) / 0.88f), 0.55f)), 0.9f);
        for (int i = 0; i < cell; ++i) {
            const float x = (float(i) + 0.5f) / float(cell) * 2.0f - 1.0f, ax = std::abs(x);
            const Span& s = (outline == 6 && x > 0) ? narrow : s0;
            const size_t o = (size_t(oy + j) * size_t(atlas_w) + size_t(ox + i));
            // Toothed margins (aloe, agave, hibiscus, holly): forward-pointing serrations cut into the outline.
            float outer = s.outer;
            if (sp.leaf_teeth > 0 && outline < 8) {  // (not strips: the mesh owns their edge)
                const float tp = y * float(sp.leaf_teeth) - std::floor(y * float(sp.leaf_teeth));
                outer *= 1.0f - std::clamp(sp.leaf_tooth_size, 0.0f, 0.4f) * (1.0f - tp);
            }
            // Coverage with a one-pixel soft edge (alpha-to-coverage and mipmaps stay clean).
            float a = std::clamp((outer - ax) / px + 0.5f, 0.0f, 1.0f);
            if (s.inner > 0) a = std::min(a, std::clamp((ax - s.inner) / px + 0.5f, 0.0f, 1.0f));
            // Vein space: r = 0 at the midrib .. 1 at the margin; y0 = where this point's vein leaves the midrib.
            const float hw = std::max(s.outer, 0.05f);
            float r = std::clamp(ax / hw, 0.0f, 1.0f);
            const float y0 = y - rise * std::pow(r, 1.3f);
            float vpos = (y0 - 0.12f) / spacing + (x < 0 ? 0.5f * jit : jit);  // sides slightly offset (alternate)
            float vfrac = vpos - std::floor(vpos);                              // 0 / 1 on a vein, 0.5 between
            float vdist = std::min(vfrac, 1.0f - vfrac) * spacing / px;        // pixels to the nearest vein (approx.)
            bool in_vein_zone = veins > 0 && y0 > 0.08f && vpos < float(veins) + 0.3f;
            bool radial = false;
            if (outline >= 8 && outline <= 10) {  // polar outlines: palmate-lobed (8, fig/maple), notched round (9, water lily), peltate (10, lotus)
                radial = true;
                const float cy = outline == 8 ? 0.36f : 0.5f;  // where the petiole meets the blade
                // x spans 2 units across the cell, y spans 1: halve x so distances are isotropic (height units).
                const float hpx = 0.5f * px, dx = 0.5f * x, dy = y - cy, dist = std::hypot(dx, dy), phi = std::atan2(dx, dy);  // phi 0 = toward the tip
                float R;
                if (outline == 8) {
                    const int L = std::max(3, sp.leaf_lobes);
                    // Lobes fan over +-100 degrees; side lobes shorter; rounded sinuses (cos profile) and a cordate base.
                    const float spread = 0.56f * kPiF, lw = 2.0f * spread / float(L - 1);
                    float d = 1e9f;
                    for (int l = 0; l < L; ++l) d = std::min(d, std::fabs(phi - (-spread + lw * float(l))));
                    const float tt = std::clamp(d / (0.5f * lw), 0.0f, 1.0f);
                    const float lobe = 0.5f + 0.5f * std::cos(tt * kPiF);  // 1 on a lobe axis, 0 in a sinus
                    const float side = 1.0f - 0.45f * std::pow(std::fabs(phi) / kPiF, 1.3f);
                    R = 0.58f * side * (0.45f + 0.55f * lobe);
                    if (std::fabs(phi) > spread + 0.5f * lw) R *= std::max(0.0f, 1.0f - (std::fabs(phi) - spread - 0.5f * lw) / (0.25f * kPiF));  // basal sinus
                } else {
                    R = 0.47f;
                    if (outline == 9 && kPiF - std::fabs(phi) < 0.09f) R = 0.0f;  // the V notch to the petiole
                }
                if (sp.leaf_teeth > 0) R *= 1.0f - std::clamp(sp.leaf_tooth_size, 0.0f, 0.4f) * 0.5f *
                                                (1.0f - std::fabs(std::fmod(phi / kPiF * float(sp.leaf_teeth) + 8.0f, 1.0f) * 2.0f - 1.0f));
                a = std::clamp((R - dist) / hpx + 0.5f, 0.0f, 1.0f);
                r = std::clamp(dist / std::max(R, 0.05f), 0.0f, 1.0f);
                const int nv = std::max(5, veins * 2);  // radial veins from the petiole
                vpos = (phi / kPiF * 0.5f + 0.5f) * float(nv);
                vfrac = vpos - std::floor(vpos);
                vdist = std::min(vfrac, 1.0f - vfrac) * (2.0f * kPiF / float(nv)) * dist / hpx;
                in_vein_zone = veins > 0 && dist > 0.03f;
            } else if (sp.leaf_venation == 1) {  // parallel (monocots: grasses, palms, agave): veins run the length, meet at the tip
                const float n_par = float(2 * std::max(1, veins) + 1);
                vpos = (x / hw * 0.5f + 0.5f) * n_par;
                vfrac = vpos - std::floor(vpos);
                vdist = std::min(vfrac, 1.0f - vfrac) * (2.0f * hw / n_par) / px;
                in_vein_zone = veins > 0;
            }
            const float sec_w = vw * (1.6f - 1.0f * r) * (cell / 512.0f);
            float vein = in_vein_zone ? 1.0f - sstep(0.0f, std::max(0.6f, sec_w), vdist) : 0.0f;
            const float mid_w = vw * (3.2f - 2.0f * y) * (cell / 512.0f);
            if (!radial) vein = std::max(vein, 1.0f - sstep(0.0f, std::max(0.8f, mid_w), ax / px));
            vein *= sstep(0.98f, 0.85f, r);  // veins fade before the margin
            if (outline == 2 && in_vein_zone && r > 0.85f) a *= std::clamp((1.0f - r) / 0.02f + 3.5f * std::abs(vfrac - 0.5f) - 0.4f, 0.0f, 1.0f);
            // Monstera: margin splits between veins and fenestrations (holes) near the midrib, grown with leaf_holes.
            if (sp.leaf_holes > 0 && in_vein_zone) {
                const float gap = std::abs(vfrac - 0.5f);  // 0 midway between veins
                const float k = std::floor(vpos);
                const float depth = sp.leaf_holes * (0.45f + 0.35f * hash2(int(k), x < 0 ? 7 : 9, seed));  // split reaches this far in
                const float split_w = 0.04f + 0.10f * sp.leaf_holes;
                if (r > 1.0f - depth && gap < split_w * (0.25f + 0.75f * r * r)) a = 0;
                const float hole_r = 0.28f + 0.12f * hash2(int(k), 11, seed), hole_len = 0.10f * sp.leaf_holes;
                if (sp.leaf_holes > 0.3f && hash2(int(k), x < 0 ? 3 : 5, seed) < sp.leaf_holes &&
                    std::pow((r - hole_r) / hole_len, 2.0f) + std::pow(gap / (0.18f * sp.leaf_holes), 2.0f) < 1.0f)
                    a = 0;
            }
            // Colour: base with a slightly darker margin and fine mottling, veins, variegation.
            float c[3];
            const float mott = 0.94f + 0.12f * fbm(x * 9.0f, y * 9.0f, seed);
            for (int ch = 0; ch < 3; ++ch) c[ch] = sp.leaf_color[ch] * mott * (1.0f - 0.10f * r * r);
            if (sp.leaf_variegation > 0) {
                float v = 0;
                if (sp.leaf_var_type == 1) {  // cross bands following the leaf (snake plant)
                    const float b = std::sin((y * 18.0f + 1.5f * fbm(x * 2.0f, y * 6.0f, seed)) * kPiF);
                    v = sstep(1.0f - 2.0f * sp.leaf_variegation, 1.0f - 2.0f * sp.leaf_variegation + 0.25f, b * 0.5f + 0.5f);
                } else if (sp.leaf_var_type == 2) {  // margin band
                    v = sstep(1.0f - 0.35f * sp.leaf_variegation - 0.03f, 1.0f - 0.35f * sp.leaf_variegation, r);
                } else if (sp.leaf_var_type == 3) {  // feathered (Calathea): ovals between veins, long/short alternating
                    const float k = std::floor(vpos), along = std::abs(vfrac - 0.5f);
                    const bool longer = (int(k) & 1) == 0;
                    const float len = (longer ? 0.62f : 0.38f) * sp.leaf_variegation + 0.1f, cen = 0.08f + 0.5f * len;
                    const float e = std::pow((r - cen) / (0.5f * len), 2.0f) + std::pow(along / 0.33f, 2.0f);
                    v = in_vein_zone ? 1.0f - sstep(0.85f, 1.0f, e) : 0.0f;
                    v = std::max(v, in_vein_zone ? (1.0f - sstep(0.0f, 1.5f, vdist)) * sstep(0.95f, 0.6f, r) * 0.8f : 0.0f);  // feather lines
                    v = std::max(v, sstep(0.90f, 0.95f, r));  // dark margin band (G. makoyana)
                } else if (sp.leaf_var_type == 4) {  // spots (Begonia maculata): round silver dots on a jittered grid
                    const float gs = 16.0f;  // cells along the blade; across, scaled by the card's aspect (round spots)
                    const float gx = (x + 1.0f) * 0.5f * aspect * gs, gy = y * gs;
                    float best = 1e9f;
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx) {
                            const int cx = int(std::floor(gx)) + dx, cy = int(std::floor(gy)) + dy;
                            if (hash2(cx, cy, seed + 77) > 0.35f + 0.6f * sp.leaf_variegation) continue;  // density
                            const float px2 = float(cx) + 0.2f + 0.6f * hash2(cx, cy, seed + 5), py2 = float(cy) + 0.2f + 0.6f * hash2(cx, cy, seed + 9);
                            const float rad = 0.16f + 0.12f * hash2(cx, cy, seed + 3);
                            best = std::min(best, std::hypot(gx - px2, gy - py2) / rad);
                        }
                    v = 1.0f - sstep(0.85f, 1.0f, best);
                } else {  // marbled streaks running with the veins (pothos)
                    const float n = fbm(r * 4.0f + (x < 0 ? 17.0f : 0.0f), vpos * 1.3f + y * 3.0f, seed + 101);  // sides differ
                    v = sstep(1.0f - sp.leaf_variegation, 1.0f - sp.leaf_variegation + 0.08f, n);
                }
                for (int ch = 0; ch < 3; ++ch) c[ch] += (sp.leaf_var_color[ch] - c[ch]) * v;
            }
            for (int ch = 0; ch < 3; ++ch) c[ch] += (sp.leaf_vein_color[ch] - c[ch]) * vein;
            // Height for the normal map: sunken veins, gently domed panels between them (quilted look).
            height[o] = -0.9f * vein + 0.35f * std::sin(kPiF * std::clamp(vfrac, 0.0f, 1.0f)) * r * (in_vein_zone ? 1.0f : 0.0f);
            uint8_t* p = &rgba[o * 4];
            for (int ch = 0; ch < 3; ++ch) p[ch] = uint8_t(std::clamp(std::pow(std::clamp(c[ch], 0.0f, 1.0f), 1.0f / 2.2f), 0.0f, 1.0f) * 255.0f + 0.5f);
            p[3] = uint8_t(a * 255.0f + 0.5f);
        }
    }
}

}  // namespace

LeafTextures make_leaf_textures(const Species& sp, int cell) {
    cell = std::clamp(cell, 32, 2048);
    const int cols = std::max(1, sp.leaf_atlas_cols), rows = std::max(1, sp.leaf_atlas_rows);
    // Cache by every parameter that affects the image (the studio regenerates on each edit).
    char buf[512];
    std::snprintf(buf, sizeof buf, "%d %d %d %g %g %g %g %g %g %d %g %g %g %g %g %g %g %g %d %d %llu %g %g %g %g", sp.leaf_outline, sp.leaf_veins,
                  cell, sp.leaf_vein_width, sp.leaf_holes, sp.leaf_variegation, sp.leaf_color[0], sp.leaf_color[1], sp.leaf_color[2],
                  sp.leaf_var_type, sp.leaf_var_color[0], sp.leaf_var_color[1], sp.leaf_var_color[2], sp.leaf_vein_color[0],
                  sp.leaf_vein_color[1], sp.leaf_vein_color[2], sp.leaf_gloss, sp.leaf_aspect, cols, rows, (unsigned long long)sp.seed,
                  sp.needle_length, sp.needle_angle, sp.bark_color[0], sp.bark_color[1] + sp.bark_color[2] + (sp.deciduous ? sp.season * 1000.0f + sp.autumn_color[0] * 10.0f + sp.autumn_color[1] : 0.0f) +
                      float(sp.leaf_venation) * 3e4f + float(sp.leaf_lobes) * 3e5f + float(sp.leaf_teeth) * 3e6f + sp.leaf_tooth_size * 7e7f);
    static std::mutex mu;
    static std::map<Key, LeafTextures> cache;
    {
        std::lock_guard<std::mutex> lk(mu);
        auto it = cache.find({buf, cell});
        if (it != cache.end()) return it->second;
    }
    LeafTextures t;
    const int w = cols * cell, h = rows * cell;
    t.color = {w, h, std::vector<uint8_t>(size_t(w) * size_t(h) * 4, 0)};
    std::vector<float> height(size_t(w) * size_t(h), 0.0f);
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) {
            const uint32_t cs = uint32_t(sp.seed * 31u + uint32_t(r * cols + c) * 977u + 1u);
            Species cell_sp = sp;  // season: every atlas variant turns at its own pace (mixed canopy colours)
            if (sp.deciduous && sp.season > 0) {
                const float k = std::clamp(sp.season * (0.55f + 0.9f * hash2(r, c, cs)), 0.0f, 1.0f);
                for (int ch = 0; ch < 3; ++ch) {
                    cell_sp.leaf_color[ch] += (sp.autumn_color[ch] - sp.leaf_color[ch]) * k;
                    cell_sp.leaf_vein_color[ch] += (sp.autumn_color[ch] * 1.1f - sp.leaf_vein_color[ch]) * k;
                }
            }
            draw_cell(cell_sp, cell, cs, c * cell, r * cell, w, height, t.color.rgba);
        }
    // Fully transparent texels take the leaf colour so mipmaps never fringe dark.
    for (size_t i = 0; i < size_t(w) * size_t(h); ++i)
        if (t.color.rgba[i * 4 + 3] == 0)
            for (int ch = 0; ch < 3; ++ch)
                t.color.rgba[i * 4 + size_t(ch)] = uint8_t(std::pow(std::clamp(sp.leaf_color[ch], 0.0f, 1.0f), 1.0f / 2.2f) * 255.0f);
    // Normal map from the height field (tangent space: +X = +u, +Y = +v up the image's flipped rows).
    t.normal = {w, h, std::vector<uint8_t>(size_t(w) * size_t(h) * 4, 255)};
    const float strength = 2.5f * float(cell) / 512.0f;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            auto H = [&](int xx, int yy) { return height[size_t(std::clamp(yy, 0, h - 1)) * size_t(w) + size_t(std::clamp(xx, 0, w - 1))]; };
            const float dx = (H(x + 1, y) - H(x - 1, y)) * strength, dy = (H(x, y - 1) - H(x, y + 1)) * strength;
            const float l = std::sqrt(dx * dx + dy * dy + 1.0f);
            uint8_t* p = &t.normal.rgba[(size_t(y) * size_t(w) + size_t(x)) * 4];
            p[0] = uint8_t((-dx / l * 0.5f + 0.5f) * 255.0f + 0.5f);
            p[1] = uint8_t((-dy / l * 0.5f + 0.5f) * 255.0f + 0.5f);
            p[2] = uint8_t((1.0f / l * 0.5f + 0.5f) * 255.0f + 0.5f);
        }
    if (sp.leaf_gloss > 0) {  // glTF metallic-roughness: G = roughness, B = metallic
        const uint8_t rough = uint8_t(std::clamp(0.85f - 0.6f * sp.leaf_gloss, 0.05f, 1.0f) * 255.0f);
        t.roughness = {4, 4, std::vector<uint8_t>(64, 0)};
        // Roughness in R and G (glTF reads G, USD/FBX read R), metallic B = 0.
        for (size_t i = 0; i < 16; ++i) t.roughness.rgba[i * 4] = t.roughness.rgba[i * 4 + 1] = rough, t.roughness.rgba[i * 4 + 3] = 255;
    }
    std::lock_guard<std::mutex> lk(mu);
    if (cache.size() > 16) cache.clear();  // bounded: a session edits a handful of leaf designs
    cache[{buf, cell}] = t;
    return t;
}

}  // namespace mimea
