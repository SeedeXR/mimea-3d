// Impostor baking (tiny CPU rasterizer) and a dependency-free PNG writer.
#include <algorithm>
#include <array>
#include <cstdio>
#include <fstream>

#include "mimea.h"

namespace mimea {

Image bake_impostor(const Mesh& mesh, const Skeleton& sk, const Species& sp, int size) {
    Image img;
    img.width = img.height = size;
    img.rgba.assign(size_t(size) * size_t(size) * 4, 0);
    std::vector<float> depth(size_t(size) * size_t(size), -1e30f);

    // Same framing as the billboard quads in build_lod (quad 0 lies in the XY plane, faces +Z).
    const float w = 0.5f * std::max(sk.bmax.x - sk.bmin.x, sk.bmax.z - sk.bmin.z);
    const float cx = 0.5f * (sk.bmin.x + sk.bmax.x), h = std::max(1e-3f, sk.bmax.y - sk.bmin.y);
    const float sx = float(size) / (2.0f * std::max(w, 1e-3f)), sy = float(size) / h;
    const Vec3 light = normalize(Vec3{0.35f, 0.8f, 0.5f});

    for (const Part& p : mesh) {
        const bool leaf = p.material == kLeaf || p.material == kFlower;  // two-sided lighting
        const bool cut = p.material == kLeaf && sp.leaf_shape == 0;     // atlas cards: cut to ellipses
        const bool spray = cut && sp.leaf_atlas_cols * sp.leaf_atlas_rows == 1 && !sp.leaf_texture.empty();
        const float* base = p.material == kFlower ? sp.flower_color : p.material == kLeaf ? sp.leaf_color
                          : p.material == kFruit ? sp.fruit_color : sp.bark_color;
        for (size_t t = 0; t < p.idx.size(); t += 3) {
            const uint32_t i0 = p.idx[t], i1 = p.idx[t + 1], i2 = p.idx[t + 2];
            const Vec3 a = p.pos[i0], b = p.pos[i1], c = p.pos[i2];
            // screen space: px = (x - (cx - w)) * sx, py = (ymax - y) * sy
            const float ax = (a.x - cx + w) * sx, ay = (sk.bmax.y - a.y) * sy;
            const float bx = (b.x - cx + w) * sx, by = (sk.bmax.y - b.y) * sy;
            const float qx = (c.x - cx + w) * sx, qy = (sk.bmax.y - c.y) * sy;
            const float area = (bx - ax) * (qy - ay) - (by - ay) * (qx - ax);
            if (std::fabs(area) < 1e-9f) continue;
            const int x0 = std::max(0, int(std::floor(std::min({ax, bx, qx}))));
            const int x1 = std::min(size - 1, int(std::ceil(std::max({ax, bx, qx}))));
            const int y0 = std::max(0, int(std::floor(std::min({ay, by, qy}))));
            const int y1 = std::min(size - 1, int(std::ceil(std::max({ay, by, qy}))));
            const Vec3 n = normalize(p.nrm[i0] + p.nrm[i1] + p.nrm[i2], p.nrm[i0]);
            const float lit = 0.35f + 0.65f * (leaf ? std::fabs(dot(n, light)) : std::max(0.0f, dot(n, light)));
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
                    const float z = w0 * a.z + w1 * b.z + w2 * c.z;
                    const size_t k = size_t(y) * size_t(size) + size_t(x);
                    if (z <= depth[k]) continue;
                    depth[k] = z;
                    for (int ch = 0; ch < 3; ++ch)
                        img.rgba[k * 4 + size_t(ch)] = uint8_t(std::clamp(base[ch] * lit * 255.0f, 0.0f, 255.0f));
                    img.rgba[k * 4 + 3] = 255;
                }
        }
    }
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
uint32_t crc32(const uint8_t* d, size_t n, uint32_t c = 0) {
    static const std::array<uint32_t, 256> table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t v = i;
            for (int k = 0; k < 8; ++k) v = (v & 1) ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            t[i] = v;
        }
        return t;
    }();
    c = ~c;
    for (size_t i = 0; i < n; ++i) c = table[(c ^ d[i]) & 0xFF] ^ (c >> 8);
    return ~c;
}
void be32(std::vector<uint8_t>& o, uint32_t v) {
    for (int s = 24; s >= 0; s -= 8) o.push_back(uint8_t(v >> s));
}
void chunk(std::ofstream& f, const char* type, const std::vector<uint8_t>& data) {
    std::vector<uint8_t> c;
    be32(c, uint32_t(data.size()));
    c.insert(c.end(), type, type + 4);
    c.insert(c.end(), data.begin(), data.end());
    be32(c, crc32(c.data() + 4, c.size() - 4));
    f.write(reinterpret_cast<const char*>(c.data()), std::streamsize(c.size()));
}
}  // namespace

// ponytail: stored (uncompressed) deflate blocks, ~1 MB for 512x512. Swap in zlib/miniz deflate
// if impostor file size matters.
bool write_png(const Image& img, const std::string& path, std::string& err) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return err = "cannot write " + path, false;
    f.write("\x89PNG\r\n\x1a\n", 8);
    std::vector<uint8_t> ihdr;
    be32(ihdr, uint32_t(img.width));
    be32(ihdr, uint32_t(img.height));
    ihdr.insert(ihdr.end(), {8, 6, 0, 0, 0});  // 8-bit RGBA
    chunk(f, "IHDR", ihdr);

    std::vector<uint8_t> raw;  // filter byte 0 + row
    const size_t row = size_t(img.width) * 4;
    for (int y = 0; y < img.height; ++y) {
        raw.push_back(0);
        raw.insert(raw.end(), img.rgba.begin() + std::ptrdiff_t(size_t(y) * row), img.rgba.begin() + std::ptrdiff_t(size_t(y + 1) * row));
    }
    std::vector<uint8_t> z = {0x78, 0x01};
    for (size_t off = 0; off < raw.size() || off == 0; off += 65535) {
        const size_t n = std::min<size_t>(65535, raw.size() - off);
        z.push_back(off + n >= raw.size() ? 1 : 0);
        z.insert(z.end(), {uint8_t(n), uint8_t(n >> 8), uint8_t(~n), uint8_t(~n >> 8)});
        z.insert(z.end(), raw.begin() + std::ptrdiff_t(off), raw.begin() + std::ptrdiff_t(off + n));
        if (raw.empty()) break;
    }
    uint32_t s1 = 1, s2 = 0;  // Adler-32
    for (uint8_t b : raw) s1 = (s1 + b) % 65521, s2 = (s2 + s1) % 65521;
    be32(z, (s2 << 16) | s1);
    chunk(f, "IDAT", z);
    chunk(f, "IEND", {});
    return f.good() || (err = "write failed: " + path, false);
}

}  // namespace mimea
