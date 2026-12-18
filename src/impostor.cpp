// Impostor baking (tiny CPU rasterizer) and a dependency-free PNG writer.
#include <algorithm>
#include <array>
#include <cstdio>
#include <fstream>

#include "mimea.h"
#include "stb_image_write.h"

namespace mimea {

namespace {
// Flat-shaded rasterizer shared by the impostor bake and render_view. `proj` maps a world point to
// (screen x, screen y, depth); larger depth = nearer the camera.
template <class Proj>
void rasterize(const Mesh& mesh, const Species& sp, Image& img, std::vector<float>& depth, Proj proj, const Image* impostor = nullptr) {
    const int W = img.width, H = img.height;
    const Vec3 light = normalize(Vec3{0.35f, 0.8f, 0.5f});
    for (const Part& p : mesh) {
        const bool leaf = p.material == kLeaf || p.material == kLeafBack || p.material == kFlower;  // two-sided lighting
        const bool cut = (p.material == kLeaf || p.material == kLeafBack) && sp.leaf_shape == 0;  // atlas cards: cut to ellipses
        const bool spray = cut && sp.leaf_atlas_cols * sp.leaf_atlas_rows == 1 && !sp.leaf_texture.empty();
        const float* base = p.material == kFlower ? sp.flower_color : (p.material == kLeaf || p.material == kLeafBack) ? sp.leaf_color
                          : p.material == kFruit ? sp.fruit_color : p.material == kFlowerDisc ? sp.flower_disc_color : sp.bark_color;
        for (size_t t = 0; t < p.idx.size(); t += 3) {
            const uint32_t i0 = p.idx[t], i1 = p.idx[t + 1], i2 = p.idx[t + 2];
            const Vec3 A = proj(p.pos[i0]), B = proj(p.pos[i1]), Q = proj(p.pos[i2]);
            const float ax = A.x, ay = A.y, bx = B.x, by = B.y, qx = Q.x, qy = Q.y;
            const float area = (bx - ax) * (qy - ay) - (by - ay) * (qx - ax);
            if (std::fabs(area) < 1e-9f) continue;
            const int x0 = std::max(0, int(std::floor(std::min({ax, bx, qx}))));
            const int x1 = std::min(W - 1, int(std::ceil(std::max({ax, bx, qx}))));
            const int y0 = std::max(0, int(std::floor(std::min({ay, by, qy}))));
            const int y1 = std::min(H - 1, int(std::ceil(std::max({ay, by, qy}))));
            const Vec3 n = normalize(p.nrm[i0] + p.nrm[i1] + p.nrm[i2], p.nrm[i0]);
            float lit = 0.35f + 0.65f * (leaf ? std::fabs(dot(n, light)) : std::max(0.0f, dot(n, light)));
            if (p.col.size() == 3 * p.vertex_count())  // vertex colours (AO, per-leaf shade): luminance of the triangle's mean
                lit *= (p.col[3 * i0] + p.col[3 * i0 + 1] + p.col[3 * i0 + 2] + p.col[3 * i1] + p.col[3 * i1 + 1] + p.col[3 * i1 + 2] +
                        p.col[3 * i2] + p.col[3 * i2 + 1] + p.col[3 * i2 + 2]) / 9.0f;
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    const float px = float(x) + 0.5f, py = float(y) + 0.5f;
                    float w0 = ((bx - px) * (qy - py) - (by - py) * (qx - px)) / area;
                    float w1 = ((qx - px) * (ay - py) - (qy - py) * (ax - px)) / area;
                    float w2 = 1.0f - w0 - w1;
                    if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                    if (cut) {  // cut the leaf cell to an ellipse so leaves are not squares
                        float u = w0 * p.uv[2 * i0] + w1 * p.uv[2 * i1] + w2 * p.uv[2 * i2];
                        float v = w0 * p.uv[2 * i0 + 1] + w1 * p.uv[2 * i1 + 1] + w2 * p.uv[2 * i2 + 1];
                        float lu = u * float(sp.leaf_atlas_cols), lv = v * float(sp.leaf_atlas_rows);
                        const float fu = lu - std::floor(lu), fv = lv - std::floor(lv);
                        lu = (fu - 0.5f) / 0.38f;
                        lv = (fv - 0.5f) / 0.48f;
                        if (lu * lu + lv * lv > 1.0f) continue;
                        // One image per card = a spray of leaves: dither into leaf-sized specks, not a solid blob.
                        if (spray && hash01(uint64_t(fu * 10.0f) * 131u + uint64_t(fv * 10.0f) + t * 7919u) > 0.55f) continue;
                    }
                    const uint8_t* tex = nullptr;  // billboard LOD: sample the baked impostor (nearest, v up)
                    if (p.material == kImpostor && impostor && impostor->width > 0) {
                        const float u = w0 * p.uv[2 * i0] + w1 * p.uv[2 * i1] + w2 * p.uv[2 * i2];
                        const float v = w0 * p.uv[2 * i0 + 1] + w1 * p.uv[2 * i1 + 1] + w2 * p.uv[2 * i2 + 1];
                        const int tx = std::clamp(int(u * float(impostor->width)), 0, impostor->width - 1);
                        const int ty = std::clamp(int((1.0f - v) * float(impostor->height)), 0, impostor->height - 1);
                        tex = &impostor->rgba[(size_t(ty) * size_t(impostor->width) + size_t(tx)) * 4];
                        if (tex[3] < 128) continue;
                    }
                    const float z = w0 * A.z + w1 * B.z + w2 * Q.z;
                    const size_t k = size_t(y) * size_t(W) + size_t(x);
                    if (z <= depth[k]) continue;
                    depth[k] = z;
                    for (int ch = 0; ch < 3; ++ch)
                        img.rgba[k * 4 + size_t(ch)] = tex ? tex[ch] : uint8_t(std::clamp(base[ch] * lit * 255.0f, 0.0f, 255.0f));
                    img.rgba[k * 4 + 3] = 255;
                }
        }
    }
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
    rasterize(mesh, sp, img, depth, [&](Vec3 q) {
        return Vec3{0.5f * float(img.width) + (dot(q, right) - uc) * s, 0.5f * float(img.height) - (dot(q, up) - vc) * s, dot(q, f)};
    }, impostor);
    return img;
}

Image bake_impostor(const Mesh& mesh, const Skeleton& sk, const Species& sp, int size) {
    Image img;
    img.width = img.height = size;
    img.rgba.assign(size_t(size) * size_t(size) * 4, 0);
    std::vector<float> depth(size_t(size) * size_t(size), -1e30f);
    // Same framing as the billboard quads in build_lod (quad 0 lies in the XY plane, faces +Z).
    const float w = 0.5f * std::max(sk.bmax.x - sk.bmin.x, sk.bmax.z - sk.bmin.z);
    const float cx = 0.5f * (sk.bmin.x + sk.bmax.x), h = std::max(1e-3f, sk.bmax.y - sk.bmin.y);
    const float sx = float(size) / (2.0f * std::max(w, 1e-3f)), sy = float(size) / h;
    rasterize(mesh, sp, img, depth, [&](Vec3 q) { return Vec3{(q.x - cx + w) * sx, (sk.bmax.y - q.y) * sy, q.z}; });
    // Fill transparent texels with the mean opaque colour so mipmaps do not bleed black edges.
    double sum[3] = {0, 0, 0};
    size_t opaque = 0;
    for (size_t k = 0; k < depth.size(); ++k)
        if (img.rgba[k * 4 + 3]) {
            for (int ch = 0; ch < 3; ++ch) sum[ch] += img.rgba[k * 4 + size_t(ch)];
            ++opaque;
        }
    if (opaque)
        for (size_t k = 0; k < depth.size(); ++k)
            if (!img.rgba[k * 4 + 3])
                for (int ch = 0; ch < 3; ++ch) img.rgba[k * 4 + size_t(ch)] = uint8_t(sum[ch] / double(opaque));
    return img;
}

namespace {
}  // namespace

// ponytail: stored (uncompressed) deflate blocks, ~1 MB for 512x512. Swap in zlib/miniz deflate
// if impostor file size matters.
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
    return f.good() || (err = "write failed: " + path, false);
}

}  // namespace mimea
