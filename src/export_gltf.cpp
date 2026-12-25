// glTF 2.0 binary (.glb) writer. One node per LOD named <name>_LOD<i> under a root node whose
// extras carry the suggested LOD screen sizes (read by the Blender/Unity integrations).
#include <cctype>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>

#include "log.h"
#include "mimea.h"

namespace mimea {
namespace {

// Image URIs are RFC 3986 references: percent-encode everything but unreserved characters and '/'
// (a texture path such as "Bark/White Oak Bark.jpg" becomes "Bark/White%20Oak%20Bark.jpg").
std::string uri(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string o;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '.' || c == '_' || c == '~' || c == '/') o += char(c);
        else o += '%', o += hex[c >> 4], o += hex[c & 15];
    }
    return o;
}

std::string esc(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (static_cast<unsigned char>(c) < 0x20) continue;
        o += c;
    }
    return o;
}
std::string num(float v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.9g", double(v));
    return b;
}

struct Builder {
    std::vector<uint8_t> bin;
    std::string views, accessors;
    int view_count = 0, accessor_count = 0;

    int add(const void* data, size_t bytes, int target, int component, size_t count, const char* type,
            const std::string& minmax = "") {
        while (bin.size() % 4) bin.push_back(0);
        size_t off = bin.size();
        bin.resize(off + bytes);
        std::memcpy(bin.data() + off, data, bytes);
        views += std::string(view_count ? "," : "") + "{\"buffer\":0,\"byteOffset\":" + std::to_string(off) +
                 ",\"byteLength\":" + std::to_string(bytes) + ",\"target\":" + std::to_string(target) + "}";
        accessors += std::string(accessor_count ? "," : "") + "{\"bufferView\":" + std::to_string(view_count) +
                     ",\"componentType\":" + std::to_string(component) + ",\"count\":" + std::to_string(count) +
                     ",\"type\":\"" + type + "\"" + minmax + "}";
        ++view_count;
        return accessor_count++;
    }
};

// Per-vertex tangents (xyz + handedness w) from glTF-convention UVs, for normal-mapped parts.
std::vector<float> tangents(const Part& p, const std::vector<float>& uv) {
    std::vector<Vec3> t(p.pos.size()), b(p.pos.size());
    for (size_t i = 0; i + 2 < p.idx.size(); i += 3) {
        const uint32_t a = p.idx[i], c1 = p.idx[i + 1], c2 = p.idx[i + 2];
        const Vec3 e1 = p.pos[c1] - p.pos[a], e2 = p.pos[c2] - p.pos[a];
        const float du1 = uv[2 * c1] - uv[2 * a], dv1 = uv[2 * c1 + 1] - uv[2 * a + 1];
        const float du2 = uv[2 * c2] - uv[2 * a], dv2 = uv[2 * c2 + 1] - uv[2 * a + 1];
        const float det = du1 * dv2 - du2 * dv1;
        if (std::fabs(det) < 1e-12f) continue;
        const float r = 1.0f / det;
        const Vec3 tt = (e1 * dv2 - e2 * dv1) * r, bb = (e2 * du1 - e1 * du2) * r;
        for (uint32_t v : {a, c1, c2}) t[v] = t[v] + tt, b[v] = b[v] + bb;
    }
    std::vector<float> out(p.pos.size() * 4);
    for (size_t v = 0; v < p.pos.size(); ++v) {
        const Vec3 n = p.nrm[v];
        const Vec3 tv = normalize(t[v] - n * dot(n, t[v]), perpendicular(n));  // Gram-Schmidt
        out[4 * v] = tv.x, out[4 * v + 1] = tv.y, out[4 * v + 2] = tv.z;
        out[4 * v + 3] = dot(cross(n, tv), b[v]) < 0 ? -1.0f : 1.0f;
    }
    return out;
}

}  // namespace

bool write_glb(const Model& m, const std::string& path, std::string& err) {
    Builder b;
    std::string meshes, materials, images, textures;
    int tex_count = 0;
    bool uses_transmission = false, uses_strength = false;
    std::map<std::string, int> tex_index;  // each file is written once, however many slots use it
    auto tex = [&](const std::string& file) {
        const auto [it, fresh] = tex_index.try_emplace(file, tex_count);
        if (fresh) {
            images += std::string(tex_count ? "," : "") + "{\"uri\":\"" + esc(uri(file)) + "\"}";
            textures += std::string(tex_count ? "," : "") + "{\"source\":" + std::to_string(tex_count) + "}";
            ++tex_count;
        }
        return "{\"index\":" + std::to_string(it->second) + "}";
    };
    // Only materials some part uses are written (no UNUSED_OBJECT); `remap` maps MaterialId -> glTF index.
    std::vector<int> remap(m.materials.size(), -1);
    int written = 0;
    for (const Mesh& lod : m.lods)
        for (const Part& p : lod) remap[size_t(p.material)] = 0;
    for (size_t i = 0; i < m.materials.size(); ++i) {
        if (remap[i] < 0) continue;
        remap[i] = written++;
        const Material& mt = m.materials[i];
        auto rgb = [](const float* c, float k) { return "[" + num(c[0] * k) + "," + num(c[1] * k) + "," + num(c[2] * k) + "]"; };
        std::string pbr = "\"baseColorFactor\":[" + num(mt.color[0]) + "," + num(mt.color[1]) + "," + num(mt.color[2]) +
                          ",1],\"metallicFactor\":0,\"roughnessFactor\":" + (mt.roughness_texture.empty() ? "0.9" : "1.0");
        if (!mt.texture.empty()) pbr += ",\"baseColorTexture\":" + tex(mt.texture);
        if (!mt.roughness_texture.empty()) pbr += ",\"metallicRoughnessTexture\":" + tex(mt.roughness_texture);  // G; metallic B x 0
        std::string normal, ext, extras;
        if (!mt.normal_texture.empty()) normal = ",\"normalTexture\":" + tex(mt.normal_texture);
        const float glow = std::max({mt.emissive[0], mt.emissive[1], mt.emissive[2]});
        if (glow > 0) {  // emissiveFactor is limited to 1: the rest goes into KHR_materials_emissive_strength
            normal += ",\"emissiveFactor\":" + rgb(mt.emissive, 1.0f / std::max(1.0f, glow));
            if (!mt.emissive_texture.empty()) normal += ",\"emissiveTexture\":" + tex(mt.emissive_texture);
            if (glow > 1) ext += "\"KHR_materials_emissive_strength\":{\"emissiveStrength\":" + num(glow) + "}", uses_strength = true;
        }
        if (mt.translucency > 0) {  // light passing through a leaf takes the leaf's own colour, a little brighter
            const float k = std::min(1.2f, 1.0f / std::max({1e-3f, mt.color[0], mt.color[1], mt.color[2]}));
            ext += std::string(ext.empty() ? "" : ",") + "\"KHR_materials_diffuse_transmission\":{\"diffuseTransmissionFactor\":" + num(mt.translucency) +
                   ",\"diffuseTransmissionColorFactor\":" + rgb(mt.color, k) +
                   (mt.texture.empty() ? "" : ",\"diffuseTransmissionColorTexture\":" + tex(mt.texture)) + "}";
            uses_transmission = true;
        }
        if (!ext.empty()) ext = ",\"extensions\":{" + ext + "}";
        if (mt.height_m > 0)  // glTF has no height map: Mimea's importers read it from here
            extras = ",\"extras\":{\"mimea_height_texture\":\"" + esc(uri(mt.height_texture)) + "\",\"mimea_height_m\":" + num(mt.height_m) + "}";
        materials += std::string(remap[i] ? "," : "") + "{\"name\":\"" + esc(mt.name) + "\",\"pbrMetallicRoughness\":{" +
                     pbr + "}" + normal + ",\"doubleSided\":" + (mt.double_sided ? "true" : "false") +
                     (mt.alpha_mask ? ",\"alphaMode\":\"MASK\"" : "") + ext + extras + "}";
    }

    std::string nodes = "{\"name\":\"" + esc(m.name) + "\",\"children\":[";
    std::string lod_nodes, screen;
    for (size_t li = 0; li < m.lods.size(); ++li) {
        std::string prims;
        for (const Part& p : m.lods[li]) {
            Vec3 lo = p.pos[0], hi = p.pos[0];
            for (Vec3 v : p.pos) {
                lo = {std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)};
                hi = {std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)};
            }
            const size_t n = p.vertex_count();
            int pos = b.add(p.pos.data(), n * 12, 34962, 5126, n, "VEC3",
                            ",\"min\":[" + num(lo.x) + "," + num(lo.y) + "," + num(lo.z) + "],\"max\":[" +
                                num(hi.x) + "," + num(hi.y) + "," + num(hi.z) + "]");
            int nrm = b.add(p.nrm.data(), n * 12, 34962, 5126, n, "VEC3");
            std::vector<float> uvf(p.uv);  // glTF UV origin is top-left
            for (size_t i = 1; i < uvf.size(); i += 2) uvf[i] = 1.0f - uvf[i];
            int uv = b.add(uvf.data(), n * 8, 34962, 5126, n, "VEC2");
            std::string uv2;
            // Wind sets hold 0..1 values: normalized uint16 (core glTF 2.0 for TEXCOORD) at half the size of floats.
            auto q16 = [&](const std::vector<float>& v) {
                std::vector<uint16_t> q(v.size());
                for (size_t i = 0; i < v.size(); ++i) q[i] = uint16_t(std::lround(std::clamp(v[i], 0.0f, 1.0f) * 65535.0f));
                return std::to_string(b.add(q.data(), q.size() * 2, 34962, 5123, n, "VEC2", ",\"normalized\":true"));
            };
            if (p.uv2.size() == 2 * n) uv2 = ",\"TEXCOORD_1\":" + q16(p.uv2);
            if (p.uv2.size() == 2 * n && p.uv3.size() == 2 * n) uv2 += ",\"TEXCOORD_2\":" + q16(p.uv3);  // sets stay contiguous
            std::string color;
            if (p.col.size() == 3 * n) {  // COLOR_0 as normalized RGBA8 (glTF multiplies it with baseColor)
                std::vector<uint8_t> c8(n * 4, 255);
                for (size_t i = 0; i < n; ++i)
                    for (int ch = 0; ch < 3; ++ch) c8[i * 4 + size_t(ch)] = uint8_t(std::clamp(p.col[i * 3 + size_t(ch)], 0.0f, 1.0f) * 255.0f + 0.5f);
                color = ",\"COLOR_0\":" + std::to_string(b.add(c8.data(), n * 4, 34962, 5121, n, "VEC4", ",\"normalized\":true"));
            }
            std::string tangent;
            if (!m.materials[size_t(p.material)].normal_texture.empty()) {
                const std::vector<float> tan = tangents(p, uvf);
                tangent = ",\"TANGENT\":" + std::to_string(b.add(tan.data(), n * 16, 34962, 5126, n, "VEC4"));
            }
            int idx;
            if (n <= 65535) {  // 16-bit indices halve index memory for most parts
                std::vector<uint16_t> i16(p.idx.size());
                std::transform(p.idx.begin(), p.idx.end(), i16.begin(), [](uint32_t i) { return uint16_t(i); });  // n <= 65535
                idx = b.add(i16.data(), i16.size() * 2, 34963, 5123, i16.size(), "SCALAR");
            } else {
                idx = b.add(p.idx.data(), p.idx.size() * 4, 34963, 5125, p.idx.size(), "SCALAR");
            }
            prims += std::string(prims.empty() ? "" : ",") + "{\"attributes\":{\"POSITION\":" + std::to_string(pos) +
                     ",\"NORMAL\":" + std::to_string(nrm) + tangent + color + ",\"TEXCOORD_0\":" + std::to_string(uv) + uv2 +
                     "},\"indices\":" + std::to_string(idx) + ",\"material\":" + std::to_string(remap[size_t(p.material)]) + "}";
        }
        meshes += std::string(li ? "," : "") + "{\"name\":\"" + esc(m.name) + "_LOD" + std::to_string(li) +
                  "\",\"primitives\":[" + prims + "]}";
        nodes += std::string(li ? "," : "") + std::to_string(li + 1);
        lod_nodes += ",{\"name\":\"" + esc(m.name) + "_LOD" + std::to_string(li) + "\",\"mesh\":" + std::to_string(li) + "}";
        screen += std::string(li ? "," : "") + num(m.lod_settings[li].screen_size);
    }
    nodes += "],\"extras\":{\"mimea_lod_screen_sizes\":[" + screen + "],\"mimea_wind\":" + wind_json(m.wind) + "}}" + lod_nodes;
    while (b.bin.size() % 4) b.bin.push_back(0);

    std::string json = "{\"asset\":{\"version\":\"2.0\",\"generator\":\"mimea\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],"
                       "\"nodes\":[" + nodes + "],\"meshes\":[" + meshes + "],\"materials\":[" + materials + "],"
                       "\"accessors\":[" + b.accessors + "],\"bufferViews\":[" + b.views + "],"
                       "\"buffers\":[{\"byteLength\":" + std::to_string(b.bin.size()) + "}]";
    if (tex_count) json += ",\"images\":[" + images + "],\"textures\":[" + textures + "]";
    if (uses_transmission || uses_strength)
        json += std::string(",\"extensionsUsed\":[") + (uses_transmission ? "\"KHR_materials_diffuse_transmission\"" : "") +
                (uses_transmission && uses_strength ? "," : "") + (uses_strength ? "\"KHR_materials_emissive_strength\"" : "") + "]";
    json += "}";
    while (json.size() % 4) json += ' ';

    auto u32 = [](std::ofstream& f, uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };  // LE hosts only
    std::ofstream f(path, std::ios::binary);
    if (!f) return err = "cannot write " + path, false;
    u32(f, 0x46546C67);  // "glTF"
    u32(f, 2);
    u32(f, uint32_t(12 + 8 + json.size() + 8 + b.bin.size()));
    u32(f, uint32_t(json.size()));
    u32(f, 0x4E4F534A);  // "JSON"
    f.write(json.data(), std::streamsize(json.size()));
    u32(f, uint32_t(b.bin.size()));
    u32(f, 0x004E4942);  // "BIN\0"
    f.write(reinterpret_cast<const char*>(b.bin.data()), std::streamsize(b.bin.size()));
    f.close();
    if (!f.good()) return err = "write failed: " + path, false;
    MIMEA_LOG_INFO("wrote %s (%zu bytes, %zu LODs)", path.c_str(), size_t(12 + 8 + json.size() + 8 + b.bin.size()), m.lods.size());
    return true;
}

}  // namespace mimea
