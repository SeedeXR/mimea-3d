// Procedural bark textures: seamless, tileable colour + tangent-space normal + roughness for species whose
// bark no open photo texture covers (birch lenticels, palm leaf-scar rings, pine plates, peeling camo bark,
// smooth fig/olive/beech grey). The texture repeats every `bark_tile` metres on stems (see add_tube).
// All noise is periodic over the image, so the texture tiles with no seam in either direction.
#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <string>

#include "mimea.h"

namespace mimea {
namespace {

constexpr float kTau = 6.2831853f;

float h2(int x, int y, uint32_t s) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xFFFFFF) / float(0xFFFFFF);
}
float sm(float t) { return t * t * (3.0f - 2.0f * t); }
// Value noise periodic with period (px, py) cells: lattice coordinates wrap.
float pnoise(float x, float y, int px, int py, uint32_t s) {
    const int ix = int(std::floor(x)), iy = int(std::floor(y));
    const float fx = sm(x - float(ix)), fy = sm(y - float(iy));
    auto at = [&](int a, int b) { return h2(((a % px) + px) % px, ((b % py) + py) % py, s); };
    const float a = at(ix, iy), b = at(ix + 1, iy), c = at(ix, iy + 1), d = at(ix + 1, iy + 1);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
// Periodic fbm over the unit square (u, v in [0,1)), base frequency fx x fy cells.
float pfbm(float u, float v, int fx, int fy, uint32_t s) {
    float sum = 0, amp = 0.55f, norm = 0;
    for (int o = 0; o < 4; ++o) {
        sum += amp * pnoise(u * float(fx), v * float(fy), fx, fy, s + uint32_t(o) * 31u);
        norm += amp;
        fx *= 2, fy *= 2, amp *= 0.5f;
    }
    return sum / norm;
}
// Periodic Voronoi (F1, F2 distances) on a cx x cy cell grid; returns the nearest cell's id hash too.
void pvoronoi(float u, float v, int cx, int cy, uint32_t s, float& f1, float& f2, float& id) {
    const float x = u * float(cx), y = v * float(cy);
    const int ix = int(std::floor(x)), iy = int(std::floor(y));
    f1 = f2 = 1e9f;
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            const int gx = ix + i, gy = iy + j, wx = ((gx % cx) + cx) % cx, wy = ((gy % cy) + cy) % cy;
            const float px = float(gx) + h2(wx, wy, s), py = float(gy) + h2(wx, wy, s + 7u);
            const float d = std::hypot(x - px, y - py);
            if (d < f1) f2 = f1, f1 = d, id = h2(wx, wy, s + 13u);
            else if (d < f2) f2 = d;
        }
}
float sstep(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

}  // namespace

BarkTextures make_bark_textures(const Species& sp, int size) {
    size = std::clamp(size, 64, 2048);
    char key[256];
    std::snprintf(key, sizeof key, "%d %d %g %g %g %g %g %g %g %llu", sp.bark_pattern, size, sp.bark_color[0], sp.bark_color[1],
                  sp.bark_color[2], sp.bark_color2[0], sp.bark_color2[1], sp.bark_color2[2], sp.bark_scale, (unsigned long long)sp.seed);
    static std::mutex mu;
    static std::map<std::string, BarkTextures> cache;
    {
        std::lock_guard<std::mutex> lk(mu);
        auto it = cache.find(key);
        if (it != cache.end()) return it->second;
    }
    const uint32_t s = uint32_t(sp.seed * 2654435761u + 99u);
    const int k = std::max(1, int(std::lround(sp.bark_scale)));  // feature density: repeats across the tile
    std::vector<float> height(size_t(size) * size_t(size));
    BarkTextures t;
    t.color = {size, size, std::vector<uint8_t>(size_t(size) * size_t(size) * 4, 255)};
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            const float u = (float(x) + 0.5f) / float(size), v = (float(y) + 0.5f) / float(size);
            const float n = pfbm(u, v, 4 * k, 4 * k, s);
            float hgt = 0, mix2 = 0;  // height (relief) and share of the second colour
            switch (sp.bark_pattern) {
                case 1: {  // smooth (fig, olive young, beech): mottling and sparse horizontal lenticels
                    hgt = 0.25f * n;
                    const float len = pnoise(u * float(3 * k), v * float(40 * k), 3 * k, 40 * k, s + 5u);
                    mix2 = 0.35f * sstep(0.55f, 0.8f, pfbm(u, v, 2 * k, 2 * k, s + 3u)) + 0.6f * sstep(0.86f, 0.92f, len);
                    break;
                }
                case 2: {  // birch: white, horizontal dark lenticel dashes, dark patches near branch scars
                    const float dash = pnoise(u * float(5 * k), v * float(60 * k), 5 * k, 60 * k, s + 9u);
                    const float patch = pfbm(u, v, 2 * k, 3 * k, s + 21u);
                    mix2 = std::max(sstep(0.80f, 0.86f, dash), 0.9f * sstep(0.70f, 0.80f, patch));
                    hgt = 0.15f * n - 0.5f * mix2;
                    break;
                }
                case 3: {  // ringed (palm trunk): wavy leaf-scar bands, slightly bulging between, vertical cracks
                    const float wob = 0.35f * (pfbm(u, v, 3 * k, 6 * k, s) - 0.5f);
                    const float ring = std::fmod(v * float(6 * k) + wob + 1.0f, 1.0f);  // 6k bands per tile, wavy
                    const float band = 1.0f - sstep(0.06f, 0.22f, std::min(ring, 1.0f - ring));  // scar band ~1/4 of the spacing
                    const float bulge = std::sin(ring * kTau * 0.5f);
                    const float crack = sstep(0.82f, 0.9f, pnoise(u * float(24 * k), v * float(3 * k), 24 * k, 3 * k, s + 4u));
                    hgt = 0.45f * bulge * (1.0f - band) - 0.35f * band - 0.25f * crack + 0.15f * n;
                    mix2 = std::max(0.85f * band, 0.6f * crack);
                    break;
                }
                case 4: {  // plated (pine, ponderosa): irregular plates separated by dark fissures
                    float f1, f2, id;
                    pvoronoi(u, v, 5 * k, 2 * k, s + 17u, f1, f2, id);  // plates ~2.5x taller than wide (fewer cells in v: stays seamless)
                    const float fiss = 1.0f - sstep(0.02f, 0.12f, f2 - f1);
                    hgt = (1.0f - fiss) * (0.5f + 0.3f * id + 0.2f * n);
                    mix2 = std::max(fiss, 0.25f * id);
                    break;
                }
                case 5: {  // peeling / camouflage (eucalyptus, plane, guava): rounded blotches of a fresher layer
                    const float blob = pfbm(u, v, 3 * k, 4 * k, s + 23u);
                    mix2 = sstep(0.50f, 0.54f, blob);                 // crisp but rounded edges
                    const float rim = 1.0f - sstep(0.0f, 0.03f, std::fabs(blob - 0.52f));  // peeled lip
                    hgt = 0.15f * n + 0.35f * rim - 0.15f * mix2;
                    break;
                }
                default: {  // furrowed (oak, ash, generic): broad ridges split into blocks by deep furrows
                    float f1, f2, id;
                    pvoronoi(u, v, 6 * k, k, s + 1u, f1, f2, id);  // long blocks (fewer cells in v: stays seamless)
                    const float furrow = 1.0f - sstep(0.10f, 0.42f, f2 - f1);       // wide, deep furrows
                    const float bark = pfbm(u, v, 6 * k, 2 * k, s + 2u);       // fibrous relief on the ridges
                    hgt = (1.0f - furrow) * (0.55f + 0.25f * id + 0.25f * bark) - 0.2f * furrow;
                    mix2 = std::max(0.95f * furrow, 0.2f * (1.0f - bark));
                }
            }
            height[size_t(y) * size_t(size) + size_t(x)] = hgt;
            uint8_t* p = &t.color.rgba[(size_t(y) * size_t(size) + size_t(x)) * 4];
            const float shade = 0.85f + 0.3f * n;
            for (int c = 0; c < 3; ++c) {
                const float lin = (sp.bark_color[c] + (sp.bark_color2[c] - sp.bark_color[c]) * mix2) * shade;
                p[c] = uint8_t(std::pow(std::clamp(lin, 0.0f, 1.0f), 1.0f / 2.2f) * 255.0f + 0.5f);
            }
        }
    t.normal = {size, size, std::vector<uint8_t>(size_t(size) * size_t(size) * 4, 255)};
    t.roughness = {size, size, std::vector<uint8_t>(size_t(size) * size_t(size) * 4, 255)};
    const float strength = 3.0f * float(size) / 512.0f;
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            auto H = [&](int xx, int yy) { return height[size_t((yy + size) % size) * size_t(size) + size_t((xx + size) % size)]; };  // wraps: seamless
            const float dx = (H(x + 1, y) - H(x - 1, y)) * strength, dy = (H(x, y - 1) - H(x, y + 1)) * strength;
            const float l = std::sqrt(dx * dx + dy * dy + 1.0f);
            const size_t o = (size_t(y) * size_t(size) + size_t(x)) * 4;
            t.normal.rgba[o] = uint8_t((-dx / l * 0.5f + 0.5f) * 255.0f + 0.5f);
            t.normal.rgba[o + 1] = uint8_t((-dy / l * 0.5f + 0.5f) * 255.0f + 0.5f);
            t.normal.rgba[o + 2] = uint8_t((1.0f / l * 0.5f + 0.5f) * 255.0f + 0.5f);
            // Rough in crevices, smoother on raised bark (R and G: USD/FBX read R, glTF G; B metallic 0)
            const uint8_t r = uint8_t(std::clamp(0.95f - 0.25f * height[o / 4], 0.4f, 1.0f) * 255.0f);
            t.roughness.rgba[o] = t.roughness.rgba[o + 1] = r, t.roughness.rgba[o + 2] = 0;
        }
    // Height map, stretched to the full 0..1 range (Material::height_m gives the depth).
    const auto [lo, hi] = std::minmax_element(height.begin(), height.end());
    const float base = *lo, inv = 1.0f / std::max(1e-6f, *hi - *lo);
    t.height = {size, size, std::vector<uint8_t>(size_t(size) * size_t(size) * 4, 255)};
    for (size_t i = 0; i < height.size(); ++i)
        t.height.rgba[4 * i] = t.height.rgba[4 * i + 1] = t.height.rgba[4 * i + 2] = uint8_t((height[i] - base) * inv * 255.0f + 0.5f);
    std::lock_guard<std::mutex> lk(mu);
    if (cache.size() > 16) cache.clear();
    cache[key] = t;
    return t;
}

}  // namespace mimea
