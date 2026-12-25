// Impostor baking (tiny CPU rasterizer) and a dependency-free PNG writer.
#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <numeric>

#include "mimea.h"
#include "stb_image_write.h"

namespace mimea {

namespace {
// sRGB <-> linear by table: images are stored in sRGB, blending and tinting happen in linear light.
struct Srgb {
    std::array<float, 256> to_linear;
    std::array<uint8_t, 4097> to_srgb;
    Srgb() {
        for (int i = 0; i < 256; ++i) {
            const float c = float(i) / 255.0f;
            to_linear[size_t(i)] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
        }
        for (int i = 0; i <= 4096; ++i) {
            const float c = float(i) / 4096.0f;
            to_srgb[size_t(i)] = uint8_t((c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f) * 255.0f + 0.5f);
        }
    }
    uint8_t encode(float c) const { return to_srgb[size_t(std::clamp(c, 0.0f, 1.0f) * 4096.0f + 0.5f)]; }
};
const Srgb& srgb() {
    static const Srgb t;
    return t;
}

using Mips = std::vector<Image>;  // level 0 is at most 512 px: billboards never need more
Image half(const Image& a) {      // 2x2 box, colours weighted by alpha (no dark fringes)
    Image o;
    o.width = std::max(1, a.width / 2), o.height = std::max(1, a.height / 2);
    o.rgba.resize(size_t(o.width) * size_t(o.height) * 4);
    const Srgb& t = srgb();
    for (int y = 0; y < o.height; ++y)
        for (int x = 0; x < o.width; ++x) {
            float c[3] = {0, 0, 0}, flat[3] = {0, 0, 0}, w = 0;
            for (int k = 0; k < 4; ++k) {
                const int sx = std::min(a.width - 1, 2 * x + (k & 1)), sy = std::min(a.height - 1, 2 * y + (k >> 1));
                const uint8_t* q = &a.rgba[(size_t(sy) * size_t(a.width) + size_t(sx)) * 4];
                const float al = float(q[3]) / 255.0f;
                for (int ch = 0; ch < 3; ++ch) c[ch] += t.to_linear[q[ch]] * al, flat[ch] += t.to_linear[q[ch]] * 0.25f;
                w += al;
            }
            uint8_t* q = &o.rgba[(size_t(y) * size_t(o.width) + size_t(x)) * 4];
            for (int ch = 0; ch < 3; ++ch) q[ch] = t.encode(w > 0 ? c[ch] / w : flat[ch]);
            q[3] = uint8_t(w * 0.25f * 255.0f + 0.5f);
        }
    return o;
}
std::shared_ptr<const Mips> make_mips(Image img) {
    while (std::max(img.width, img.height) > 512) img = half(img);
    auto m = std::make_shared<Mips>();
    m->push_back(std::move(img));
    while (std::max(m->back().width, m->back().height) > 1) m->push_back(half(m->back()));
    // Averaged alpha falls under the cutoff where leaflets are thinner than a texel, so far fronds would vanish:
    // scale each level's alpha until as much of it passes the cutoff as at level 0.
    auto count = [](const Image& a) {
        std::array<size_t, 256> h{};
        for (size_t i = 3; i < a.rgba.size(); i += 4) ++h[a.rgba[i]];
        return h;
    };
    const auto top = count(m->front());
    const size_t total = m->front().rgba.size() / 4;
    const size_t opaque = std::accumulate(top.begin() + 128, top.end(), size_t(0));
    if (opaque == total || opaque == 0) return m;
    for (size_t l = 1; l < m->size(); ++l) {
        Image& a = (*m)[l];
        const auto h = count(a);
        const size_t want = std::max<size_t>(1, opaque * (a.rgba.size() / 4) / total);
        int cut = 255;
        for (size_t n = h[255]; n < want && cut > 1;) n += h[size_t(--cut)];
        for (size_t i = 3; i < a.rgba.size(); i += 4) a.rgba[i] = uint8_t(std::min(255, (a.rgba[i] * 128 + cut - 1) / cut));
    }
    return m;
}
// Texture files are decoded once and kept small (at most 12 x ~1.4 MB): the studio rebuilds the plant on every edit.
std::shared_ptr<const Mips> file_mips(const std::string& path) {
    std::error_code ec;
    const auto time = std::filesystem::last_write_time(path, ec);
    if (ec) return nullptr;
    const std::string key = path + "|" + std::to_string(static_cast<long long>(time.time_since_epoch().count()));
    static std::mutex mu;
    static std::map<std::string, std::shared_ptr<const Mips>> cache;
    {
        std::lock_guard<std::mutex> lk(mu);
        if (auto it = cache.find(key); it != cache.end()) return it->second;
    }
    Image img;
    if (!read_image(path, img) || img.rgba.empty()) return nullptr;
    auto m = make_mips(std::move(img));
    std::lock_guard<std::mutex> lk(mu);
    if (cache.size() >= 12) cache.clear();
    return cache[key] = m;
}

struct Surface {  // how one material's triangles are drawn
    float color[3] = {1, 1, 1};
    std::shared_ptr<const Mips> tex;  // null: flat colour
    bool alpha = false;               // the texture's alpha cuts the outline
    float glow = 0;                   // emission relative to the brightest material
    float glow_color[3] = {0, 0, 0};
};

// Rasterizer shared by the impostor bake (lit = false: base colour) and render_view (lit = true: flat shaded).
// `proj` maps a world point to (screen x, screen y, depth); larger depth = nearer the camera. nbuf (optional, same
// size as img) receives the surface normal of the written texel (leaves flipped to face `view`, the direction toward
// the camera); glow (optional) the emission.
template <class Proj>
void rasterize(const Mesh& mesh, const Species& sp, const std::array<Surface, kMaterialCount>& surf, bool lit, Image& img,
               std::vector<float>& depth, Proj proj, const Image* impostor = nullptr, std::vector<Vec3>* nbuf = nullptr,
               Image* glow = nullptr, Vec3 view = Vec3{0, 0, 1}, int x_off = 0, int x_span = -1) {
    const int W = img.width, H = img.height;
    const int XL = x_off, XR = x_span < 0 ? W - 1 : x_off + x_span - 1;  // atlas cell columns this view may write
    const Vec3 light = normalize(Vec3{0.35f, 0.8f, 0.5f});
    const Srgb& enc = srgb();
    for (const Part& p : mesh) {
        const Surface& sf = surf[size_t(p.material)];
        const bool leaf = p.material == kLeaf || p.material == kLeafBack || p.material == kFlower;  // two-sided lighting
        // Leaf cards whose texture is not available: cut the cell to an ellipse so leaves are not squares.
        const bool cut = !sf.tex && (p.material == kLeaf || p.material == kLeafBack) && sp.leaf_shape == 0;
        const bool spray = cut && sp.leaf_atlas_cols * sp.leaf_atlas_rows == 1 && !sp.leaf_texture.empty();
        const bool has_col = p.col.size() == 3 * p.vertex_count();
        for (size_t t = 0; t < p.idx.size(); t += 3) {
            const uint32_t i0 = p.idx[t], i1 = p.idx[t + 1], i2 = p.idx[t + 2];
            const Vec3 A = proj(p.pos[i0]), B = proj(p.pos[i1]), Q = proj(p.pos[i2]);
            const float ax = A.x, ay = A.y, bx = B.x, by = B.y, qx = Q.x, qy = Q.y;
            const float area = (bx - ax) * (qy - ay) - (by - ay) * (qx - ax);
            if (std::fabs(area) < 1e-9f) continue;
            const int x0 = std::max(XL, int(std::floor(std::min({ax, bx, qx}))));
            const int x1 = std::min(XR, int(std::ceil(std::max({ax, bx, qx}))));
            const int y0 = std::max(0, int(std::floor(std::min({ay, by, qy}))));
            const int y1 = std::min(H - 1, int(std::ceil(std::max({ay, by, qy}))));
            const Vec3 n = normalize(p.nrm[i0] + p.nrm[i1] + p.nrm[i2], p.nrm[i0]);
            const float shade = lit ? 0.35f + 0.65f * (leaf ? std::fabs(dot(n, light)) : std::max(0.0f, dot(n, light))) : 1.0f;
            float base[3];  // constant part of the colour: material x vertex colour (per-leaf shade, AO) x light
            for (size_t ch = 0; ch < 3; ++ch)
                base[ch] = sf.color[ch] * shade * (has_col ? (p.col[3 * i0 + ch] + p.col[3 * i1 + ch] + p.col[3 * i2 + ch]) / 3.0f : 1.0f);
            const float* uv0 = &p.uv[2 * i0];
            const float* uv1 = &p.uv[2 * i1];
            const float* uv2 = &p.uv[2 * i2];
            const Image* mip = nullptr;
            if (sf.tex) {  // the mip level where one texel covers about one pixel
                const Image& top = sf.tex->front();
                const float ta = std::fabs((uv1[0] - uv0[0]) * (uv2[1] - uv0[1]) - (uv1[1] - uv0[1]) * (uv2[0] - uv0[0])) *
                                 float(top.width) * float(top.height);
                const float l = 0.5f * std::log2(std::max(1.0f, ta / std::fabs(area)));
                mip = &(*sf.tex)[size_t(std::clamp(int(l + 0.5f), 0, int(sf.tex->size()) - 1))];
            }
            // Edge functions are linear in (px, py): one reciprocal per triangle, additions per pixel.
            const float inv = 1.0f / area;
            const float a0 = (by - qy) * inv, b0 = (qx - bx) * inv, c0 = (bx * qy - by * qx) * inv;
            const float a1 = (qy - ay) * inv, b1 = (ax - qx) * inv, c1 = (qx * ay - qy * ax) * inv;
            for (int y = y0; y <= y1; ++y) {
                const float py = float(y) + 0.5f;
                float w0 = c0 + a0 * (float(x0) + 0.5f) + b0 * py, w1 = c1 + a1 * (float(x0) + 0.5f) + b1 * py;
                for (int x = x0; x <= x1; ++x, w0 += a0, w1 += a1) {
                    const float w2 = 1.0f - w0 - w1;
                    if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                    const float z = w0 * A.z + w1 * B.z + w2 * Q.z;  // depth first: hidden texels skip the rest
                    const size_t k = size_t(y) * size_t(W) + size_t(x);
                    if (z <= depth[k]) continue;
                    const float u = w0 * uv0[0] + w1 * uv1[0] + w2 * uv2[0], v = w0 * uv0[1] + w1 * uv1[1] + w2 * uv2[1];
                    if (cut) {
                        float lu = u * float(sp.leaf_atlas_cols), lv = v * float(sp.leaf_atlas_rows);
                        const float fu = lu - std::floor(lu), fv = lv - std::floor(lv);
                        lu = (fu - 0.5f) / 0.38f;
                        lv = (fv - 0.5f) / 0.48f;
                        if (lu * lu + lv * lv > 1.0f) continue;
                        // One image per card = a spray of leaves: dither into leaf-sized specks, not a solid blob.
                        if (spray && hash01(uint64_t(fu * 10.0f) * 131u + uint64_t(fv * 10.0f) + t * 7919u) > 0.55f) continue;
                    }
                    const uint8_t* tex = nullptr;
                    if (mip) {  // repeat, v up
                        const float fu = u - std::floor(u), fv = 1.0f - (v - std::floor(v));
                        const int tx = std::clamp(int(fu * float(mip->width)), 0, mip->width - 1);
                        const int ty = std::clamp(int(fv * float(mip->height)), 0, mip->height - 1);
                        tex = &mip->rgba[(size_t(ty) * size_t(mip->width) + size_t(tx)) * 4];
                        if (sf.alpha && tex[3] < 128) continue;
                    }
                    if (p.material == kImpostor && impostor && impostor->width > 0) {  // billboard LOD: the baked impostor
                        const int tx = std::clamp(int(u * float(impostor->width)), 0, impostor->width - 1);
                        const int ty = std::clamp(int((1.0f - v) * float(impostor->height)), 0, impostor->height - 1);
                        tex = &impostor->rgba[(size_t(ty) * size_t(impostor->width) + size_t(tx)) * 4];
                        if (tex[3] < 128) continue;
                    }
                    depth[k] = z;
                    if (nbuf) (*nbuf)[k] = (leaf && dot(n, view) < 0) ? -n : n;
                    for (size_t ch = 0; ch < 3; ++ch) img.rgba[k * 4 + ch] = enc.encode(tex ? base[ch] * enc.to_linear[tex[ch]] : base[ch]);
                    img.rgba[k * 4 + 3] = 255;
                    if (glow)  // written for every texel: dark parts in front hide the glow behind them
                        for (size_t ch = 0; ch < 3; ++ch)
                            glow->rgba[k * 4 + ch] = enc.encode(sf.glow * sf.glow_color[ch] * (tex ? enc.to_linear[tex[ch]] : 1.0f));
                }
            }
        }
    }
}

std::array<Surface, kMaterialCount> flat_surfaces(const Species& sp) {
    const float* base[kMaterialCount] = {sp.bark_color, sp.leaf_color, nullptr, sp.flower_color, sp.fruit_color, sp.leaf_color, sp.flower_disc_color};
    std::array<Surface, kMaterialCount> s;
    for (size_t i = 0; i < s.size(); ++i)
        if (base[i]) std::copy(base[i], base[i] + 3, s[i].color);
    return s;
}
}  // namespace

Image render_view(const Mesh& mesh, const Species& sp, Vec3 view_dir, int width, int height, const float bg[3], const Image* impostor) {
    Image img;
    img.width = std::max(1, width), img.height = std::max(1, height);
    img.rgba.resize(size_t(img.width) * size_t(img.height) * 4);
    for (size_t k = 0; k < img.rgba.size(); k += 4)
        for (int ch = 0; ch < 4; ++ch) img.rgba[k + size_t(ch)] = ch < 3 ? uint8_t(std::clamp(bg[ch], 0.0f, 1.0f) * 255.0f) : 255;
    std::vector<float> depth(size_t(img.width) * size_t(img.height), -1e30f);
    // Camera basis: f points at the camera; looking straight down uses up = -Z so +X stays right.
    const Vec3 f = normalize(view_dir, Vec3{0, 0, 1});
    const Vec3 hint = std::fabs(f.y) > 0.99f ? Vec3{0, 0, -1} : Vec3{0, 1, 0};
    const Vec3 right = normalize(cross(hint, f)), up = cross(f, right);
    float u0 = 1e30f, u1 = -1e30f, v0 = 1e30f, v1 = -1e30f;
    for (const Part& p : mesh)
        for (Vec3 q : p.pos) {
            const float u = dot(q, right), v = dot(q, up);
            u0 = std::min(u0, u), u1 = std::max(u1, u), v0 = std::min(v0, v), v1 = std::max(v1, v);
        }
    if (u0 > u1) return img;  // empty mesh: background only
    const float s = std::min(float(img.width) / std::max(1e-6f, (u1 - u0) * 1.1f), float(img.height) / std::max(1e-6f, (v1 - v0) * 1.1f));
    const float uc = 0.5f * (u0 + u1), vc = 0.5f * (v0 + v1);
    rasterize(mesh, sp, flat_surfaces(sp), true, img, depth, [&](Vec3 q) {
        return Vec3{0.5f * float(img.width) + (dot(q, right) - uc) * s, 0.5f * float(img.height) - (dot(q, up) - vc) * s, dot(q, f)};
    }, impostor);
    return img;
}

Image bake_impostor(const Mesh& mesh, const Skeleton& sk, const Species& sp, const Model& m, const std::string& texture_base, int size,
                    Image* normal_map, Image* glow) {
    // Three views, one per crossed billboard (azimuth 0, 60, 120 degrees), side by side in a 3:1 atlas.
    // Each is orthographic along its quad's normal and framed exactly like the quad in build_lod.
    constexpr int kViews = 3;
    std::array<Surface, kMaterialCount> surf = flat_surfaces(sp);
    float glow_max = 0;
    for (const Material& mt : m.materials)
        if (&mt != &m.materials[kImpostor])
            for (float c : mt.emissive) glow_max = std::max(glow_max, c);
    for (size_t i = 0; i < surf.size() && i < m.materials.size(); ++i) {
        const Material& mt = m.materials[i];
        if (i == kImpostor) continue;
        if (glow_max > 0) {
            surf[i].glow = 1.0f;
            for (size_t c = 0; c < 3; ++c) surf[i].glow_color[c] = mt.emissive[c] / glow_max;
        }
        if (mt.texture.empty()) {
            std::copy(mt.color, mt.color + 3, surf[i].color);
            continue;
        }
        for (const auto& [name, img] : m.images)
            if (name == mt.texture) surf[i].tex = make_mips(img);
        if (!surf[i].tex && !texture_base.empty()) surf[i].tex = file_mips((std::filesystem::path(texture_base) / mt.texture).string());
        if (surf[i].tex) std::copy(mt.color, mt.color + 3, surf[i].color), surf[i].alpha = mt.alpha_mask;
    }
    Image img;
    img.width = size * kViews, img.height = size;
    img.rgba.assign(size_t(img.width) * size_t(size) * 4, 0);
    if (glow) {
        *glow = {img.width, img.height, std::vector<uint8_t>(img.rgba.size(), 0)};
        for (size_t k = 3; k < glow->rgba.size(); k += 4) glow->rgba[k] = 255;
    }
    std::vector<float> depth(size_t(img.width) * size_t(size), -1e30f);
    std::vector<Vec3> nbuf(normal_map ? depth.size() : 0, Vec3{0, 0, 0});
    const float w = 0.5f * std::max(sk.bmax.x - sk.bmin.x, sk.bmax.z - sk.bmin.z);
    const Vec3 o{0.5f * (sk.bmin.x + sk.bmax.x), sk.bmin.y, 0.5f * (sk.bmin.z + sk.bmax.z)};
    const float h = std::max(1e-3f, sk.bmax.y - sk.bmin.y);
    const float sx = float(size) / (2.0f * std::max(w, 1e-3f)), sy = float(size) / h;
    for (int i = 0; i < kViews; ++i) {
        const float a = kPi * float(i) / float(kViews);
        const Vec3 side{std::cos(a), 0, std::sin(a)}, nrm = cross(side, Vec3{0, 1, 0});  // quad normal = toward the camera
        rasterize(mesh, sp, surf, false, img, depth, [&](Vec3 q) {
            const Vec3 d = q - o;
            return Vec3{float(i * size) + (dot(d, side) + w) * sx, (sk.bmax.y - q.y) * sy, dot(d, nrm)};
        }, nullptr, normal_map ? &nbuf : nullptr, glow, nrm, i * size, size);
        if (normal_map) {  // tangent space of this quad's vertices: T = side (u), N = billboard_normal, B = N x T (v)
            const Vec3 vn = billboard_normal(nrm), vb = cross(vn, side);
            if (i == 0) *normal_map = {img.width, img.height, std::vector<uint8_t>(img.rgba.size(), 0)};
            for (int y = 0; y < size; ++y)
                for (int x = i * size; x < (i + 1) * size; ++x) {
                    const size_t k = size_t(y) * size_t(img.width) + size_t(x);
                    const Vec3 n = nbuf[k];
                    const bool hit = img.rgba[k * 4 + 3] != 0;
                    const Vec3 t = hit ? Vec3{dot(n, side), dot(n, vb), std::max(0.05f, dot(n, vn))} : Vec3{0, 0, 1};
                    const Vec3 tn = normalize(t, Vec3{0, 0, 1});
                    uint8_t* px = &normal_map->rgba[k * 4];
                    px[0] = uint8_t((tn.x * 0.5f + 0.5f) * 255.0f + 0.5f), px[1] = uint8_t((tn.y * 0.5f + 0.5f) * 255.0f + 0.5f);
                    px[2] = uint8_t((tn.z * 0.5f + 0.5f) * 255.0f + 0.5f), px[3] = 255;
                }
        }
    }
    // Transparent texels take the average colour of the nearest opaque ones, so mipmaps keep each part's own colour
    // (thin palm leaves stay green instead of fading to the colour of the trunk). Summed 2x2 pyramid, looked up upwards.
    struct Sum { float c[3], n; };
    std::vector<std::vector<Sum>> pyr;
    for (int w2 = img.width, h2 = img.height; w2 > 1 || h2 > 1;) {
        const int pw = w2, ph = h2;
        w2 = (w2 + 1) / 2, h2 = (h2 + 1) / 2;
        std::vector<Sum> cur(size_t(w2) * size_t(h2), Sum{});
        for (int y = 0; y < ph; ++y)
            for (int x = 0; x < pw; ++x) {
                Sum& s = cur[size_t(y / 2) * size_t(w2) + size_t(x / 2)];
                const size_t k = size_t(y) * size_t(pw) + size_t(x);
                if (!pyr.empty()) {
                    const Sum& f = pyr.back()[k];
                    for (int ch = 0; ch < 3; ++ch) s.c[ch] += f.c[ch];
                    s.n += f.n;
                } else if (img.rgba[k * 4 + 3]) {
                    for (int ch = 0; ch < 3; ++ch) s.c[ch] += img.rgba[k * 4 + size_t(ch)];
                    s.n += 1;
                }
            }
        pyr.push_back(std::move(cur));
    }
    for (int y = 0; y < img.height; ++y)
        for (int x = 0; x < img.width; ++x) {
            uint8_t* px = &img.rgba[(size_t(y) * size_t(img.width) + size_t(x)) * 4];
            if (px[3]) continue;
            for (size_t l = 0, w2 = size_t(img.width + 1) / 2; l < pyr.size(); ++l, w2 = (w2 + 1) / 2) {
                const Sum& s = pyr[l][(size_t(y) >> (l + 1)) * w2 + (size_t(x) >> (l + 1))];
                if (s.n <= 0) continue;
                for (int ch = 0; ch < 3; ++ch) px[ch] = uint8_t(s.c[ch] / s.n + 0.5f);
                break;
            }
        }
    return img;
}

// Deflate-compressed PNG via stb_image_write (level 9: these files ship inside game projects).
bool write_png(const Image& img, const std::string& path, std::string& err) {
    if (img.width <= 0 || img.height <= 0 || img.rgba.size() != size_t(img.width) * size_t(img.height) * 4)
        return err = "invalid image for " + path, false;
    std::ofstream f(path, std::ios::binary);
    if (!f) return err = "cannot write " + path, false;
    static const bool level_set = (stbi_write_png_compression_level = 9, true);  // once, thread-safe: small files ship in games
    (void)level_set;
    auto sink = [](void* ctx, void* data, int size) { static_cast<std::ofstream*>(ctx)->write(static_cast<const char*>(data), size); };
    if (!stbi_write_png_to_func(sink, &f, img.width, img.height, 4, img.rgba.data(), img.width * 4))
        return err = "png encoding failed: " + path, false;
    f.close();
    return f.good() || (err = "write failed: " + path, false);
}

}  // namespace mimea
