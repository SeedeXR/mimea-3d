// Text exporters: USD ASCII (.usda) and Wavefront OBJ. Streamed through a buffered FILE*
// so memory stays flat regardless of mesh size.
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <memory>

#include "log.h"
#include "mimea.h"
#include "mimea_version.h"

namespace mimea {
namespace {

using File = std::unique_ptr<FILE, int (*)(FILE*)>;
File open(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (f) std::setvbuf(f, nullptr, _IOFBF, 1 << 16);
    return File(f, &std::fclose);
}

// Buffered text can still fail to reach the disk when the file closes (disk full): check then, drop the partial file.
bool finish(File& f, const std::string& path, std::string& err) {
    FILE* o = f.release();
    const bool wrote = !std::ferror(o);
    if (std::fclose(o) == 0 && wrote) return true;
    std::remove(path.c_str());
    return err = "write failed: " + path, false;
}

// USD prim names: [A-Za-z_][A-Za-z0-9_]*
std::string usd_name(const std::string& s) {
    std::string o;
    for (char c : s) o += (std::isalnum(static_cast<unsigned char>(c)) || c == '_') ? c : '_';
    if (o.empty() || std::isdigit(static_cast<unsigned char>(o[0]))) o = "_" + o;
    return o;
}

}  // namespace

bool write_usda(const Model& m, const std::string& path, std::string& err) {
    File f = open(path);
    if (!f) return err = "cannot write " + path, false;
    FILE* o = f.get();
    const std::string root = usd_name(m.name);
    std::fprintf(o, "#usda 1.0\n(\n    defaultPrim = \"%s\"\n    metersPerUnit = 1\n    upAxis = \"Y\"\n)\n\n", root.c_str());
    std::fprintf(o, "def Xform \"%s\" (\n    kind = \"component\"\n    variants = {\n        string lod = \"LOD0\"\n    }\n"
                    "    prepend variantSets = \"lod\"\n    customData = {\n        float[] mimea_lod_screen_sizes = [", root.c_str());
    for (size_t i = 0; i < m.lod_settings.size(); ++i) std::fprintf(o, "%s%g", i ? ", " : "", double(m.lod_settings[i].screen_size));
    const Model::Wind& w = m.wind;
    std::fprintf(o, "]\n        dictionary mimea_wind = {\n            string medium = \"%s\"\n            float height = %g\n"
                    "            float sway_hz = %g\n            float lean_speed = %g\n            float max_lean = %g\n"
                    "            float leaf_size = %g\n            float flutter_hz = %g\n            float stem_bend = %g\n        }\n",
                 w.medium == 1 ? "water" : "air", double(w.height), double(w.sway_hz), double(w.lean_speed), double(w.max_lean),
                 double(w.leaf_size), double(w.flutter_hz), double(w.stem_bend));
    std::fprintf(o, "    }\n)\n{\n    variantSet \"lod\" = {\n");

    std::vector<bool> used(m.materials.size(), false);  // unused materials are not written
    for (const Mesh& lod : m.lods)
        for (const Part& p : lod) used[size_t(p.material)] = true;
    for (size_t li = 0; li < m.lods.size(); ++li) {
        std::fprintf(o, "        \"LOD%zu\" {\n            def Xform \"LOD%zu\"\n            {\n", li, li);
        std::vector<std::string> names;  // unique prim names: two parts sharing a material must not merge
        for (const Part& p : m.lods[li]) {
            const Material& mt = m.materials[size_t(p.material)];
            std::string name = usd_name(mt.name);
            while (std::find(names.begin(), names.end(), name) != names.end()) name += "_" + std::to_string(names.size());
            names.push_back(name);
            Vec3 lo = p.pos.empty() ? Vec3{} : p.pos[0], hi = lo;
            for (const Vec3& v : p.pos)
                lo = {std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)}, hi = {std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)};
            std::fprintf(o, "                def Mesh \"%s\" (\n                    prepend apiSchemas = [\"MaterialBindingAPI\"]\n                )\n                {\n",
                         name.c_str());
            std::fprintf(o, "                    float3[] extent = [(%g, %g, %g), (%g, %g, %g)]\n", double(lo.x), double(lo.y), double(lo.z),
                         double(hi.x), double(hi.y), double(hi.z));
            std::fprintf(o, "                    uniform bool doubleSided = %d\n                    int[] faceVertexCounts = [", mt.double_sided ? 1 : 0);
            for (size_t t = 0; t < p.triangle_count(); ++t) std::fputs(t ? ",3" : "3", o);
            std::fputs("]\n                    int[] faceVertexIndices = [", o);
            for (size_t i = 0; i < p.idx.size(); ++i) std::fprintf(o, i ? ",%u" : "%u", p.idx[i]);
            std::fputs("]\n                    point3f[] points = [", o);
            for (size_t i = 0; i < p.pos.size(); ++i) std::fprintf(o, "%s(%g,%g,%g)", i ? "," : "", double(p.pos[i].x), double(p.pos[i].y), double(p.pos[i].z));
            std::fputs("]\n                    normal3f[] normals = [", o);
            for (size_t i = 0; i < p.nrm.size(); ++i) std::fprintf(o, "%s(%g,%g,%g)", i ? "," : "", double(p.nrm[i].x), double(p.nrm[i].y), double(p.nrm[i].z));
            std::fputs("] (\n                        interpolation = \"vertex\"\n                    )\n                    texCoord2f[] primvars:st = [", o);
            for (size_t i = 0; i < p.vertex_count(); ++i) std::fprintf(o, "%s(%g,%g)", i ? "," : "", double(p.uv[2 * i]), double(p.uv[2 * i + 1]));
            std::fputs("] (\n                        interpolation = \"vertex\"\n                    )\n", o);
            if (p.uv2.size() == 2 * p.vertex_count()) {  // wind weight + phase (float2, not a UV set: DCCs import it as data)
                std::fputs("                    float2[] primvars:mimea_wind = [", o);
                for (size_t i = 0; i < p.vertex_count(); ++i) std::fprintf(o, "%s(%g,%g)", i ? "," : "", double(p.uv2[2 * i]), double(p.uv2[2 * i + 1]));
                std::fputs("] (\n                        interpolation = \"vertex\"\n                    )\n", o);
            }
            if (p.uv3.size() == 2 * p.vertex_count()) {  // leaf flutter weight + leaf phase
                std::fputs("                    float2[] primvars:mimea_flutter = [", o);
                for (size_t i = 0; i < p.vertex_count(); ++i) std::fprintf(o, "%s(%g,%g)", i ? "," : "", double(p.uv3[2 * i]), double(p.uv3[2 * i + 1]));
                std::fputs("] (\n                        interpolation = \"vertex\"\n                    )\n", o);
            }
            if (p.col.size() == 3 * p.vertex_count()) {  // per-leaf variation + baked AO
                std::fputs("                    color3f[] primvars:displayColor = [", o);
                for (size_t i = 0; i < p.vertex_count(); ++i)
                    std::fprintf(o, "%s(%.4g,%.4g,%.4g)", i ? "," : "", double(p.col[3 * i]), double(p.col[3 * i + 1]), double(p.col[3 * i + 2]));
                std::fputs("] (\n                        interpolation = \"vertex\"\n                    )\n", o);
            }
            std::fprintf(o, "                    uniform token subdivisionScheme = \"none\"\n"
                            "                    rel material:binding = </%s/Materials/%s>\n                }\n",
                         root.c_str(), usd_name(mt.name).c_str());
        }
        std::fputs("            }\n        }\n", o);
    }
    std::fprintf(o, "    }\n\n    def Scope \"Materials\"\n    {\n");
    for (size_t mi = 0; mi < m.materials.size(); ++mi) {
        if (!used[mi]) continue;
        const Material& mt = m.materials[mi];
        const std::string n = usd_name(mt.name), base = "/" + root + "/Materials/" + n;
        const bool relief = mt.height_m > 0, glows = std::max({mt.emissive[0], mt.emissive[1], mt.emissive[2]}) > 0;
        std::fprintf(o, "        def Material \"%s\"\n        {\n            token outputs:surface.connect = <%s/Surface.outputs:surface>\n", n.c_str(), base.c_str());
        if (relief) std::fprintf(o, "            token outputs:displacement.connect = <%s/Surface.outputs:displacement>\n", base.c_str());
        if (mt.translucency > 0) std::fprintf(o, "            custom float mimea:translucency = %g\n", double(mt.translucency));  // no UsdPreviewSurface input for it
        std::fputs("\n            def Shader \"Surface\"\n            {\n                uniform token info:id = \"UsdPreviewSurface\"\n"
                   "                float inputs:metallic = 0\n", o);
        if (mt.roughness_texture.empty()) std::fputs("                float inputs:roughness = 0.9\n", o);
        else std::fprintf(o, "                float inputs:roughness.connect = <%s/RoughTex.outputs:r>\n", base.c_str());
        if (mt.texture.empty()) {
            std::fprintf(o, "                color3f inputs:diffuseColor = (%g, %g, %g)\n", double(mt.color[0]), double(mt.color[1]), double(mt.color[2]));
        } else {
            std::fprintf(o, "                color3f inputs:diffuseColor.connect = <%s/Tex.outputs:rgb>\n", base.c_str());
            if (mt.alpha_mask)
                std::fprintf(o, "                float inputs:opacity.connect = <%s/Tex.outputs:a>\n                float inputs:opacityThreshold = 0.5\n", base.c_str());
        }
        if (!mt.normal_texture.empty())
            std::fprintf(o, "                normal3f inputs:normal.connect = <%s/NormalTex.outputs:rgb>\n", base.c_str());
        if (glows && mt.emissive_texture.empty())
            std::fprintf(o, "                color3f inputs:emissiveColor = (%g, %g, %g)\n", double(mt.emissive[0]), double(mt.emissive[1]), double(mt.emissive[2]));
        else if (glows) std::fprintf(o, "                color3f inputs:emissiveColor.connect = <%s/GlowTex.outputs:rgb>\n", base.c_str());
        if (relief) std::fprintf(o, "                float inputs:displacement.connect = <%s/HeightTex.outputs:r>\n                token outputs:displacement\n", base.c_str());
        std::fputs("                token outputs:surface\n            }\n", o);
        // One UsdUVTexture. Wrap is explicit: "useMetadata" falls back to black outside 0..1, and bark tiles.
        bool any_tex = false;
        auto uv_texture = [&](const char* prim, const std::string& file, const char* space, const char* scale_bias, const char* outputs) {
            any_tex = true;
            std::fprintf(o, "\n            def Shader \"%s\"\n            {\n                uniform token info:id = \"UsdUVTexture\"\n"
                            "                asset inputs:file = @%s@\n                token inputs:sourceColorSpace = \"%s\"\n"
                            "                token inputs:wrapS = \"repeat\"\n                token inputs:wrapT = \"repeat\"\n%s"
                            "                float2 inputs:st.connect = <%s/St.outputs:result>\n%s            }\n",
                         prim, file.c_str(), space, scale_bias, base.c_str(), outputs);
        };
        const char *kR = "                float outputs:r\n", *kRgb = "                float3 outputs:rgb\n";
        auto scale = [](const float* c) {  // the material colour tints the texture
            char b[96];
            std::snprintf(b, sizeof b, "                float4 inputs:scale = (%g, %g, %g, 1)\n", double(c[0]), double(c[1]), double(c[2]));
            return std::string(b);
        };
        if (!mt.texture.empty()) uv_texture("Tex", mt.texture, "sRGB", scale(mt.color).c_str(), "                float3 outputs:rgb\n                float outputs:a\n");
        if (!mt.roughness_texture.empty()) uv_texture("RoughTex", mt.roughness_texture, "raw", "", kR);
        if (!mt.normal_texture.empty())  // [0,1] texels -> [-1,1] normals
            uv_texture("NormalTex", mt.normal_texture, "raw",
                       "                float4 inputs:scale = (2, 2, 2, 1)\n                float4 inputs:bias = (-1, -1, -1, 0)\n", kRgb);
        if (glows && !mt.emissive_texture.empty()) uv_texture("GlowTex", mt.emissive_texture, "sRGB", scale(mt.emissive).c_str(), kRgb);
        if (relief) {  // 0..1 -> metres around the mesh surface
            char b[160];
            const double h = double(mt.height_m);
            std::snprintf(b, sizeof b, "                float4 inputs:scale = (%g, %g, %g, 1)\n                float4 inputs:bias = (%g, %g, %g, 0)\n", h, h, h, -h / 2, -h / 2, -h / 2);
            uv_texture("HeightTex", mt.height_texture, "raw", b, kR);
        }
        if (any_tex)
            std::fprintf(o, "\n            def Shader \"St\"\n            {\n                uniform token info:id = \"UsdPrimvarReader_float2\"\n"
                            "                string inputs:varname = \"st\"\n                float2 outputs:result\n            }\n");
        std::fputs("        }\n", o);
    }
    std::fputs("    }\n}\n", o);
    return finish(f, path, err);
}

std::string wind_json(const Model::Wind& w) {
    char b[320];
    std::snprintf(b, sizeof b,
                  "{\"medium\":\"%s\",\"height\":%.4g,\"sway_hz\":%.4g,\"lean_speed\":%.4g,\"max_lean\":%.4g,"
                  "\"leaf_size\":%.4g,\"flutter_hz\":%.4g,\"stem_bend\":%.4g}",
                  w.medium == 1 ? "water" : "air", double(w.height), double(w.sway_hz), double(w.lean_speed), double(w.max_lean),
                  double(w.leaf_size), double(w.flutter_hz), double(w.stem_bend));
    return b;
}

bool write_metadata(const Model& m, const std::string& path, std::string& err) {
    FILE* o = std::fopen(path.c_str(), "w");
    if (!o) return err = "cannot write " + path, false;
    std::string sizes;
    for (size_t i = 0; i < m.lod_settings.size(); ++i) {
        char b[32];
        std::snprintf(b, sizeof b, "%s%.4g", i ? "," : "", double(m.lod_settings[i].screen_size));
        sizes += b;
    }
    // Material slots in the order the FBX/glTF use them (only materials some LOD uses), with paths relative to
    // the model file: lets engine scripts build their own materials without parsing the model.
    std::vector<bool> used(m.materials.size(), false);
    for (const Mesh& lod : m.lods)
        for (const Part& p : lod) used[size_t(p.material)] = true;
    auto jstr = [](const std::string& s) {
        std::string r = "\"";
        for (char c : s) r += c == '"' || c == '\\' ? std::string("\\") + c : std::string(1, c);
        return r + "\"";
    };
    std::string mats;
    for (size_t i = 0; i < m.materials.size(); ++i) {
        if (!used[i]) continue;
        const Material& mt = m.materials[i];
        auto rgb = [](const float* c) {
            char b[96];
            std::snprintf(b, sizeof b, "[%.4g,%.4g,%.4g]", double(c[0]), double(c[1]), double(c[2]));
            return std::string(b);
        };
        char extra[96];
        std::snprintf(extra, sizeof extra, ",\"translucency\":%.4g,\"solid\":%s,\"height_m\":%.4g", double(mt.translucency),
                      mt.solid ? "true" : "false", double(mt.height_m));
        mats += std::string(mats.empty() ? "" : ",") + "{\"name\":" + jstr(mt.name) + ",\"color\":" + rgb(mt.color) +
                ",\"alpha_mask\":" + (mt.alpha_mask ? "true" : "false") + ",\"double_sided\":" + (mt.double_sided ? "true" : "false") +
                ",\"texture\":" + jstr(mt.texture) + ",\"normal_texture\":" + jstr(mt.normal_texture) +
                ",\"roughness_texture\":" + jstr(mt.roughness_texture) + extra + ",\"height_texture\":" + jstr(mt.height_texture) +
                ",\"emissive\":" + rgb(mt.emissive) + ",\"emissive_texture\":" + jstr(mt.emissive_texture) + "}";
    }
    std::fprintf(o, "{\"name\":%s,\"generator\":\"mimea %s\",\"lod_screen_sizes\":[%s],\"wind\":%s,\"materials\":[%s]}\n",
                 jstr(m.name).c_str(), MIMEA_VERSION, sizes.c_str(), wind_json(m.wind).c_str(), mats.c_str());
    const bool ok = std::fclose(o) == 0;
    if (!ok) err = "cannot write " + path;
    return ok;
}

bool write_obj(const Model& m, const std::string& path, std::string& err) {
    namespace fs = std::filesystem;
    const fs::path p(path);
    const std::string stem = (p.parent_path() / p.stem()).string();
    const std::string mtl_name = p.stem().string() + ".mtl";
    {
        File f = open(stem + ".mtl");
        if (!f) return err = "cannot write " + stem + ".mtl", false;
        for (const Material& mt : m.materials) {
            std::fprintf(f.get(), "newmtl %s\nKd %g %g %g\nKs 0 0 0\n", mt.name.c_str(), double(mt.color[0]), double(mt.color[1]), double(mt.color[2]));
            if (!mt.texture.empty()) std::fprintf(f.get(), "map_Kd %s\n", mt.texture.c_str());
            if (!mt.normal_texture.empty()) std::fprintf(f.get(), "norm %s\n", mt.normal_texture.c_str());
            if (!mt.roughness_texture.empty()) std::fprintf(f.get(), "map_Pr %s\n", mt.roughness_texture.c_str());
            if (std::max({mt.emissive[0], mt.emissive[1], mt.emissive[2]}) > 0) {
                std::fprintf(f.get(), "Ke %g %g %g\n", double(mt.emissive[0]), double(mt.emissive[1]), double(mt.emissive[2]));
                if (!mt.emissive_texture.empty()) std::fprintf(f.get(), "map_Ke %s\n", mt.emissive_texture.c_str());
            }
            if (mt.height_m > 0) std::fprintf(f.get(), "disp -mm %g %g %s\n", double(-mt.height_m / 2), double(mt.height_m), mt.height_texture.c_str());
            std::fputc('\n', f.get());
        }
        if (!finish(f, stem + ".mtl", err)) return false;
    }
    for (size_t li = 0; li < m.lods.size(); ++li) {
        const std::string out = stem + "_LOD" + std::to_string(li) + ".obj";
        File f = open(out);
        if (!f) return err = "cannot write " + out, false;
        FILE* o = f.get();
        std::fprintf(o, "# mimea %s LOD%zu\nmtllib %s\no %s_LOD%zu\n", m.name.c_str(), li, mtl_name.c_str(), m.name.c_str(), li);
        size_t base = 1;
        for (const Part& part : m.lods[li]) {
            for (Vec3 v : part.pos) std::fprintf(o, "v %g %g %g\n", double(v.x), double(v.y), double(v.z));
            for (Vec3 v : part.nrm) std::fprintf(o, "vn %g %g %g\n", double(v.x), double(v.y), double(v.z));
            for (size_t i = 0; i < part.vertex_count(); ++i) std::fprintf(o, "vt %g %g\n", double(part.uv[2 * i]), double(part.uv[2 * i + 1]));
            std::fprintf(o, "usemtl %s\n", m.materials[size_t(part.material)].name.c_str());
            for (size_t i = 0; i < part.idx.size(); i += 3) {
                size_t a = part.idx[i] + base, b = part.idx[i + 1] + base, c = part.idx[i + 2] + base;
                std::fprintf(o, "f %zu/%zu/%zu %zu/%zu/%zu %zu/%zu/%zu\n", a, a, a, b, b, b, c, c, c);
            }
            base += part.vertex_count();
        }
        if (!finish(f, out, err)) return false;
    }
    return true;
}

}  // namespace mimea
