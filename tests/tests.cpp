// Unit + integration + regression + performance checks. No framework: CHECK counts failures.
// Regression baseline: tests/baseline.txt (triangle counts per preset/LOD). After an intended
// geometry change, rerun with MIMEA_UPDATE_BASELINE=1 and commit the diff with a reason.
#include <chrono>
#include <thread>
#include <atomic>
#include <cstdio>
#include <ctime>
#include <set>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <stdexcept>
#include <vector>
#include <sstream>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"

#include "mimea.h"
#include "params.h"
#include "log.h"

#ifdef MIMEA_WITH_FBXSDK
#include <fbxsdk.h>
#endif

namespace fs = std::filesystem;
using namespace mimea;

static int g_fail = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        if (!(c)) {                                                           \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
            ++g_fail;                                                         \
        }                                                                     \
    } while (0)

static const fs::path kSrc = MIMEA_SOURCE_DIR;
// Every preset in presets/ is tested: a new preset cannot skip validation.
static std::vector<std::string> all_presets() {
    std::vector<std::string> v;
    for (const auto& e : fs::recursive_directory_iterator(kSrc / "presets"))  // includes presets/catalog/
        if (e.path().extension() == ".species")
            v.push_back(fs::relative(e.path(), kSrc / "presets").replace_extension().generic_string());
    std::sort(v.begin(), v.end());
    return v;
}
static const std::vector<std::string> kPresets = all_presets();

static Species load(const std::string& name) {
    Species sp;
    std::string err;
    bool ok = load_species((kSrc / "presets" / (name + ".species")).string(), sp, err);
    if (!ok) std::fprintf(stderr, "%s\n", err.c_str());
    CHECK(ok);
    return sp;
}
static std::string read_file(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}
static size_t tris(const Mesh& m) {
    size_t t = 0;
    for (const Part& p : m) t += p.triangle_count();
    return t;
}

static void test_parser() {
    Species s;
    std::string err;
    CHECK(parse_species("height = 5\n[level1]\nbranches = 3 # comment\n", s, err));
    CHECK(s.height == 5 && s.level[1].branches == 3);
    CHECK(!parse_species("hieght = 5\n", s, err) && err.find("line 1") != std::string::npos);  // typo caught
    CHECK(!parse_species("[level9]\n", s, err));
    CHECK(!parse_species("name = ../evil\n", s, err));  // names become file paths
    CHECK(!parse_species("levels = 7\n", s, err));
    // .mimea projects: [project] keys belong to the app and are skipped; sections after it parse normally.
    CHECK(parse_species("height = 7\n[project]\nformat = 1\nexport_formats = glb usda\n[level1]\nbranches = 4\n", s, err) && s.height == 7 &&
          s.level[1].branches == 4);
    CHECK(!parse_species("[projects]\n", s, err));
    CHECK(!parse_species("height = nan\n", s, err));
    CHECK(!parse_species("height = 0\n", s, err));
    CHECK(parse_species("seed = 123456789\n", s, err) && s.seed == 123456789u);  // no float round-trip
    CHECK(!parse_species("[level0]\nbranches = 2.5\n", s, err));
    CHECK(valid_name("oak_LOD-1") && !valid_name("") && !valid_name("a b"));
}

static void test_registry_roundtrip() {
    // Every preset survives parse -> species_to_text -> parse with identical geometry.
    for (const std::string& name : kPresets) {
        Species a = load(name), b;
        std::string err;
        const std::string text = species_to_text(a, {"round-trip"});
        bool ok = parse_species(text, b, err);
        if (!ok) std::fprintf(stderr, "  round-trip %s: %s\n", name.c_str(), err.c_str());
        CHECK(ok);
        if (!ok) continue;
        CHECK(species_to_text(b, {"round-trip"}) == text);
        Model ma = build_model(a, 2), mb = build_model(b, 2);
        CHECK(tris(ma.lods[0]) == tris(mb.lods[0]) && ma.lods[0][0].pos.size() == mb.lods[0][0].pos.size());
        CHECK(std::memcmp(ma.lods[0][0].pos.data(), mb.lods[0][0].pos.data(), ma.lods[0][0].pos.size() * sizeof(Vec3)) == 0);
    }
    // Registry sanity: unique keys per scope, ui range inside hard range, help text present.
    for (const ParamInfo& p : param_registry()) {
        CHECK(find_param(p.key, p.level) == &p);
        CHECK(p.help && *p.help && p.label && *p.label && p.group && *p.group);
        if (p.type == ParamType::Float || p.type == ParamType::Int) CHECK(p.ui_min >= p.min && p.ui_max <= p.max && p.ui_min < p.ui_max);
    }
    Species s;
    std::string err;
    CHECK(!parse_species("crown_flatten = 0.99\n", s, err) && err.find("crown_flatten") != std::string::npos);
    CHECK(!parse_species("[level1]\nheight = 3\n", s, err) && err.find("unknown key 'height' in [level1]") != std::string::npos);
}

static void test_logging() {
    std::vector<std::string> got;
    const int id = add_log_sink([&](LogLevel, const std::string& line) { got.push_back(line); });
    set_log_stderr(false);
    set_log_level(LogLevel::Info);
    MIMEA_LOG_DEBUG("hidden %d", 1);
    MIMEA_LOG_WARN("shown %d", 2);
    set_log_level(LogLevel::Warn);
    set_log_stderr(true);
    remove_log_sink(id);
    CHECK(got.size() == 1 && got[0].find("warn") != std::string::npos && got[0].find("shown 2") != std::string::npos);
    LogLevel l;
    CHECK(parse_log_level("debug", l) && l == LogLevel::Debug && !parse_log_level("loud", l));
}

static std::string slurp(const fs::path& p);
static void test_leaf_textures(const fs::path& out) {
    Species sp;
    sp.name = "leafy";
    sp.leaf_gen = 1;
    sp.leaf_outline = 5;
    sp.leaf_atlas_cols = sp.leaf_atlas_rows = 2;
    sp.leaf_size = 0.3f;
    sp.leaves_per_stem = 6;
    sp.levels = 2;
    sp.level[0].branches = 3;
    auto transparent_inside = [](const Image& img, int cell) {  // holes: transparent texels in the blade's core
        size_t n = 0;
        for (int y = cell / 4; y < cell * 3 / 4; ++y)
            for (int x = cell / 4; x < cell * 3 / 4; ++x) n += img.rgba[(size_t(y) * size_t(img.width) + size_t(x)) * 4 + 3] < 128;
        return n;
    };
    const LeafTextures solid = make_leaf_textures(sp, 128);
    CHECK(solid.color.width == 256 && solid.color.height == 256 && solid.normal.width == 256 && solid.roughness.rgba.empty());
    size_t opaque = 0, clear = 0;
    for (size_t i = 3; i < solid.color.rgba.size(); i += 4) opaque += solid.color.rgba[i] == 255, clear += solid.color.rgba[i] == 0;
    CHECK(opaque > 256u * 256u / 5 && clear > 256u * 256u / 10);  // a leaf with a background
    bool normals_up = true;
    for (size_t i = 2; i < solid.normal.rgba.size(); i += 4) normals_up &= solid.normal.rgba[i] >= 128;
    CHECK(normals_up);  // tangent-space normals point out of the surface
    sp.leaf_holes = 0.9f;
    sp.leaf_gloss = 0.8f;
    const LeafTextures holed = make_leaf_textures(sp, 128);
    CHECK(transparent_inside(holed.color, 128) > transparent_inside(solid.color, 128) + 20);  // fenestrations
    CHECK(holed.roughness.width == 4 && holed.roughness.rgba[1] < 128);                     // glossy: low roughness
    const LeafTextures again = make_leaf_textures(sp, 128);
    CHECK(again.color.rgba == holed.color.rgba);  // deterministic (and cached)
    for (int o = 0; o <= 5; ++o) {  // every outline draws a leaf
        sp.leaf_outline = o;
        sp.leaf_holes = 0;
        const LeafTextures t = make_leaf_textures(sp, 64);
        size_t a = 0;
        for (size_t i = 3; i < t.color.rgba.size(); i += 4) a += t.color.rgba[i] > 128;
        CHECK(a > t.color.rgba.size() / 4 / 8);
    }
    // In a model: the leaf material points at the generated files, which the exporters reference.
    sp.leaf_outline = 1;
    const Model m = build_model(sp, 4);
    CHECK(m.materials[kLeaf].texture == "leafy_leaf.png" && m.materials[kLeaf].normal_texture == "leafy_leaf_normal.png" &&
          m.materials[kLeaf].alpha_mask && m.images.size() == 4);  // leaf colour, normal, roughness + impostor normal
    std::string err;
    CHECK(write_glb(m, (out / "leafy.glb").string(), err));
    const std::string g = slurp(out / "leafy.glb");
    CHECK(g.find("leafy_leaf.png") != std::string::npos && g.find("leafy_leaf_normal.png") != std::string::npos);
}

static void test_render_view() {
    Species sp = load("oak");
    Model m = build_model(sp, 4);
    const float bg[3] = {0, 0, 0};
    const Vec3 views[] = {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}, {1, 0.8f, 1}};
    for (size_t l = 0; l < m.lods.size(); ++l)
        for (Vec3 v : views) {
            Image img = render_view(m.lods[l], sp, v, 96, 64, bg, &m.impostor);
            CHECK(img.width == 96 && img.height == 64 && img.rgba.size() == 96u * 64u * 4u);
            size_t drawn = 0;
            for (size_t k = 0; k < img.rgba.size(); k += 4) drawn += (img.rgba[k] | img.rgba[k + 1] | img.rgba[k + 2]) != 0;
            const bool edge_on = m.lod_settings[l].billboard && v.y > 0.99f;  // crossed vertical quads seen from above
            if (!edge_on && drawn <= 96u * 64u / 50) std::fprintf(stderr, "  render_view LOD%zu view (%g,%g,%g): %zu px\n", l, double(v.x), double(v.y), double(v.z), drawn);
            CHECK(edge_on || drawn > 96u * 64u / 50);  // the plant covers a visible part of the frame
        }
    Image empty = render_view({}, sp, {0, 0, 1}, 8, 8, bg);  // no geometry: background only, no crash
    CHECK(empty.rgba.size() == 8u * 8u * 4u && empty.rgba[3] == 255);
}

static void test_mesh_validity_and_lods(int shard = 0, int shards = 1) {
    int index = 0;
    for (const std::string& name : kPresets) {
        if (index++ % shards != shard) continue;
        Species sp = load(name);
        Model m = build_model(sp, 4);
        CHECK(m.lods.size() == 4);
        for (const Mesh& mesh : m.lods)
            for (const Part& p : mesh) {
                CHECK(p.nrm.size() == p.pos.size() && p.uv.size() == 2 * p.pos.size());
                CHECK(p.uv2.size() == 2 * p.pos.size());  // wind weights on every vertex
                CHECK(p.uv3.size() == 2 * p.pos.size());  // flutter on every vertex
                CHECK(p.idx.size() % 3 == 0);
                bool ok = true;
                for (uint32_t i : p.idx) ok &= i < p.pos.size();
                for (Vec3 n : p.nrm) ok &= std::fabs(length(n) - 1.0f) < 1e-3f;
                for (Vec3 v : p.pos) ok &= std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
                if (!ok) std::fprintf(stderr, "  invalid mesh data in %s\n", name.c_str());
                CHECK(ok);
            }
        for (size_t i = 1; i < m.lods.size(); ++i) {
            if (tris(m.lods[i]) >= tris(m.lods[i - 1])) std::fprintf(stderr, "  %s: LOD%zu not lighter\n", name.c_str(), i);
            CHECK(tris(m.lods[i]) < tris(m.lods[i - 1]));
        }
        CHECK(tris(m.lods[3]) == 12);  // billboard: 3 crossed cards, one quad per side
        struct { Vec3 bmin{1e9f, 1e9f, 1e9f}, bmax{-1e9f, -1e9f, -1e9f}; } sk, low;
        size_t empty_tris = 0;
        for (size_t l = 0; l < m.lods.size(); ++l)
            for (const Part& p : m.lods[l]) {
                auto& b = l == 0 ? sk : low;
                if (l == 0 || l == 3)
                    for (Vec3 v : p.pos) {
                        b.bmin.x = std::min(b.bmin.x, v.x), b.bmin.y = std::min(b.bmin.y, v.y);
                        b.bmax.x = std::max(b.bmax.x, v.x), b.bmax.y = std::max(b.bmax.y, v.y);
                    }
                for (size_t i = 0; i < p.idx.size(); i += 3) {
                    const Vec3 &a = p.pos[p.idx[i]], &c = p.pos[p.idx[i + 1]], &d = p.pos[p.idx[i + 2]];
                    empty_tris += length(a - c) == 0 || length(c - d) == 0 || length(d - a) == 0;
                }
            }
        if (empty_tris) std::fprintf(stderr, "  %s: %zu empty triangles\n", name.c_str(), empty_tris);
        CHECK(empty_tris == 0);
        for (const Stem& s : generate(sp).stems)
            for (Vec3 p : s.points)
                if (p.y < -1e-4f) { CHECK(!"stem centre line below ground"); break; }
        const float h0 = sk.bmax.y - sk.bmin.y, h3 = low.bmax.y - low.bmin.y;
        if (h3 < 0.8f * h0 || h3 > 1.25f * h0) std::fprintf(stderr, "  %s: billboard %.3f m tall, plant %.3f m\n", name.c_str(), double(h3), double(h0));
        CHECK(h3 >= 0.8f * h0 && h3 <= 1.25f * h0);  // the billboard neither clips nor inflates the plant
        if (sp.trunks > 0 && !sp.planar && sp.level[0].gravity < 60 && sp.trunk_spread < 60 && sk.bmax.y <= 0.5f * sp.height)
            std::fprintf(stderr, "  %s: bmax.y %.3f <= half height\n", name.c_str(), double(sk.bmax.y));
        if (sk.bmin.y < -2e-3f) std::fprintf(stderr, "  %s: bmin.y %.4f below ground\n", name.c_str(), double(sk.bmin.y));
        if (sp.trunks > 0 && !sp.planar && sp.level[0].gravity < 60 && sp.trunk_spread < 60)  // not creepers
            CHECK(sk.bmax.y > 0.5f * sp.height);  // upright plants actually grow up
        CHECK(sk.bmin.y >= -2e-3f);  // nothing below ground (2 mm: rounded undersides of roots and leaves resting on it)
    }
}

static std::array<double, 3> mean_linear(const Image& img) {  // of the texels that pass the alpha cutoff
    std::array<double, 3> s{};
    size_t n = 0;
    for (size_t i = 0; i < img.rgba.size(); i += 4) {
        if (img.rgba[i + 3] < 128) continue;
        ++n;
        for (size_t c = 0; c < 3; ++c) {
            const double v = img.rgba[i + c] / 255.0;
            s[c] += v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
        }
    }
    for (double& v : s) v /= double(std::max<size_t>(1, n));
    return s;
}

// Material features: billboard colour, emission, relief, noise displacement, scattering.
static void test_materials() {
    Species sp;
    std::string err;
    CHECK(parse_species("name = lamp\nheight = 6\nbase_radius = 0.3\nlevels = 2\nbark_gen = 1\nleaf_color = 0.1 0.4 0.05\n"
                        "bark_color = 0.1 0.4 0.05\nleaf_color_var = 0\nao = 0\nleaves_per_stem = 30\nleaf_size = 0.3\n"
                        "[level0]\nbranches = 12\nstart = 0.3\n", sp, err));
    sp.bark_gen = 0;
    Model a = build_model(sp, 4);
    const auto c = mean_linear(a.impostor);  // unlit base colour, stored as sRGB
    for (size_t i = 0; i < 3; ++i) CHECK(std::fabs(c[i] - double(sp.leaf_color[i])) < 0.01);
    for (const Material& mt : a.materials) CHECK(mt.emissive[0] == 0 && mt.height_m == 0);  // everything new is off by default

    sp.leaf_glow = 4, sp.glow_color[0] = 0.5f, sp.glow_color[1] = 1, sp.glow_color[2] = 0;
    Model g = build_model(sp, 4);
    CHECK(g.materials[kLeaf].emissive[0] == 2.0f && g.materials[kLeaf].emissive[1] == 4.0f && g.materials[kBark].emissive[1] == 0);
    CHECK(!g.materials[kImpostor].emissive_texture.empty() && g.materials[kImpostor].emissive[0] == 4.0f);  // the billboard glows too
    CHECK(g.impostor.rgba == a.impostor.rgba);

    sp.bark_gen = 1, sp.bark_displace = 0.04f;
    Model h = build_model(sp, 2);
    CHECK(h.materials[kBark].height_m == 0.04f);
    bool found = false;
    for (const auto& [file, img] : h.images)
        if (file == h.materials[kBark].height_texture) {
            uint8_t lo = 255, hi = 0;
            for (size_t i = 0; i < img.rgba.size(); i += 4) lo = std::min(lo, img.rgba[i]), hi = std::max(hi, img.rgba[i]);
            found = lo == 0 && hi == 255;  // full range: height_m is the real depth
        }
    CHECK(found);

    sp.bark_noise = 0.3f;  // moves the wood by at most 30% of its radius, the same way in every build
    Model n1 = build_model(sp, 2), n2 = build_model(sp, 2);
    bool same = true, unit = true;
    float moved = 0;
    for (const Part& p : n1.lods[0]) {
        if (p.material != kBark) continue;
        for (const Part& q : n2.lods[0])
            if (q.material == kBark) for (size_t i = 0; i < p.pos.size(); ++i) same &= length(p.pos[i] - q.pos[i]) == 0;
        for (Vec3 v : p.nrm) unit &= std::fabs(length(v) - 1) < 1e-3f;
        for (Vec3 v : p.pos) if (v.y < 1.0f) moved = std::max(moved, std::fabs(std::hypot(v.x, v.z) - sp.base_radius));
    }
    CHECK(same && unit);
    CHECK(moved > 0.02f && moved < 0.45f * sp.base_radius + 0.15f);

    Species heavy = sp;  // refused with a message instead of eating the memory
    heavy.levels = 4;
    for (LevelParams& l : heavy.level) l.branches = 500;
    bool refused = false;
    try { (void)build_model(heavy, 1); } catch (const std::length_error&) { refused = true; }
    CHECK(refused);

    for (int shape : {0, 1, 2}) {  // solid leaves are closed at the tip: the only open edges are the 4 at a leaf's base
        Species s = load("aloe");
        s.leaf_shape = shape;
        const Model solid = build_model(s, 1);
        for (const Part& p : solid.lods[0]) {
            if (p.material != kLeaf) continue;
            using Key = std::array<long, 3>;
            auto key = [&](uint32_t i) { return Key{std::lround(p.pos[i].x * 1e5f), std::lround(p.pos[i].y * 1e5f), std::lround(p.pos[i].z * 1e5f)}; };
            std::map<std::pair<Key, Key>, int> edges;
            for (size_t i = 0; i < p.idx.size(); ++i) {
                Key a1 = key(p.idx[i]), b1 = key(p.idx[i % 3 == 2 ? i - 2 : i + 1]);
                ++edges[{std::min(a1, b1), std::max(a1, b1)}];
            }
            size_t open = 0;
            for (const auto& e : edges) open += e.second == 1;
            CHECK(open == (shape == 1 ? 0u : 4 * generate(s).leaves.size()));  // shape 1 is pointed at both ends
        }
    }

    Species l1 = load("oak"), l2;  // the leaf cache tells every colour apart
    l1.leaf_gen = 1, l1.deciduous = 1, l1.season = 0.8f, l2 = l1, l2.autumn_color[2] += 0.3f;
    CHECK(make_leaf_textures(l1, 64).color.rgba != make_leaf_textures(l2, 64).color.rgba);
}

// Wind data: limbs move as units (leaves share their branch's phase, no per-leaf drift), weights are continuous
// 0..1, wood never flutters, leaf tips do.
static void test_wind_hierarchy() {
    Species sp = load("oak");
    const Skeleton sk = generate(sp);
    Model m = build_model(sp, 4);
    size_t limbs = 0;
    for (const Stem& s : sk.stems) limbs += s.parent >= 0 && sk.stems[size_t(s.parent)].parent < 0;
    for (const Part& p : m.lods[0]) {
        bool range = true;
        for (float x : p.uv2) range &= x >= 0.0f && x <= 1.0f;
        for (float x : p.uv3) range &= x >= 0.0f && x <= 1.0f;
        CHECK(range);
        if (p.material == kBark) {
            float fl = 0;
            for (size_t i = 0; i < p.uv3.size(); i += 2) fl = std::max(fl, p.uv3[i]);
            CHECK(fl == 0.0f);
        }
        if (p.material == kLeaf) {
            std::set<float> phases;
            float fl = 0;
            for (size_t i = 0; i < p.uv2.size(); i += 2) phases.insert(p.uv2[i + 1]), fl = std::max(fl, p.uv3[i]);
            if (phases.size() > limbs + 1) std::fprintf(stderr, "  wind: %zu leaf phases for %zu limbs\n", phases.size(), limbs);
            CHECK(phases.size() <= limbs + 1);
            CHECK(fl > 0.9f);
        }
    }
    for (const Stem& s : sk.stems) CHECK(s.parent < 0 || size_t(s.parent) < size_t(&s - sk.stems.data()));  // parents first
}

// World flow and per-plant wind response (integrations/WIND.md): research values, stiffness order, metadata.
static void test_flow() {
    CHECK(std::fabs(beaufort_speed(5) - 9.4f) < 1e-4f && std::fabs(beaufort_speed(12) - 35.0f) < 1e-4f);
    CHECK(std::fabs(beaufort_speed(4.5f) - 0.5f * (6.7f + 9.4f)) < 1e-4f);
    float ub = 0, L = 0;
    wave_at_bed(0.3f, 8.0f, 1.5f, ub, L);  // reef flat: 0.37 m/s (Airy, research table)
    CHECK(std::fabs(ub - 0.37f) < 0.02f && L > 25 && L < 35);
    wave_at_bed(1.0f, 8.0f, 5.0f, ub, L);  // exposed monsoon coast: 0.63 m/s
    CHECK(std::fabs(ub - 0.63f) < 0.03f);
    int n = 0;
    CHECK(sea_states(n) && n == 4);
    auto wind = [](const char* name) { return build_model(load(name), 2).wind; };
    const Model::Wind baobab = wind("baobab"), oak = wind("oak"), bamboo = wind("bamboo"), grass = wind("grass");
    CHECK(baobab.max_lean < 0.05f && baobab.max_lean < oak.max_lean && oak.max_lean < bamboo.max_lean);  // trunk stiffness
    CHECK(grass.stem_bend < 0.5f && oak.stem_bend > 0.5f);  // grass bends blade by blade
    CHECK(oak.sway_hz > 0.2f && oak.sway_hz < 0.6f && grass.sway_hz > 1.0f);  // 14-20 m trees 0.2-0.5 Hz; grass faster
    std::string err;
    const Model::Wind sea = wind("marine/zostera_marina");
    CHECK(sea.medium == 1 && sea.lean_speed < 0.3f && sea.max_lean > 1.0f);  // swept by 0.1-0.3 m/s
    const fs::path out = fs::temp_directory_path() / "mimea_flow_test";
    fs::create_directories(out);
    Model m = build_model(load("oak"), 2);
    CHECK(write_metadata(m, (out / "oak.mimea.json").string(), err));
    const std::string meta = read_file(out / "oak.mimea.json");
    CHECK(meta.find("\"wind\":{\"medium\":\"air\"") != std::string::npos && meta.find("\"materials\":[{") != std::string::npos);
    CHECK(write_glb(m, (out / "oak.glb").string(), err));
    CHECK(read_file(out / "oak.glb").find("\"mimea_wind\":{") != std::string::npos);
    fs::remove_all(out);
    // Unity needs the shared shader core beside its shaders: the copy must stay identical.
    const fs::path src(MIMEA_SOURCE_DIR);
    CHECK(read_file(src / "integrations" / "shaders" / "MimeaFlow.hlsl") == read_file(src / "integrations" / "unity" / "Shaders" / "MimeaFlow.hlsl"));
}

// Scatter: count matches density x area, blue-noise spacing, deterministic, inside the square, all variants used.
static void test_scatter() {
    const auto a = scatter_points(4.0f, 25.0f, 3, 42, 100000), b = scatter_points(4.0f, 25.0f, 3, 42, 100000);
    CHECK(a.size() >= 360 && a.size() <= 400);  // 400 asked; dart throwing may stop a little short
    bool same = a.size() == b.size(), inside = true, spaced = true;
    int used[3] = {0, 0, 0};
    for (size_t i = 0; i < a.size(); ++i) {
        same &= a[i].x == b[i].x && a[i].z == b[i].z && a[i].variant == b[i].variant;
        inside &= std::fabs(a[i].x) <= 2.0f && std::fabs(a[i].z) <= 2.0f && a[i].scale >= 0.85f && a[i].scale <= 1.15f;
        used[a[i].variant]++;
        for (size_t j = i + 1; j < a.size(); ++j)
            spaced &= (a[i].x - a[j].x) * (a[i].x - a[j].x) + (a[i].z - a[j].z) * (a[i].z - a[j].z) >= 0.0143f;  // (0.6 * 0.2 m)^2
    }
    CHECK(same && inside && spaced && used[0] && used[1] && used[2]);
    CHECK(scatter_points(4.0f, 25.0f, 3, 42, 50).size() == 50);  // --max caps the count
    CHECK(scatter_points(4.0f, 25.0f, 3, 43, 100000)[0].x != a[0].x);  // another seed, another meadow
    CHECK(std::fabs(default_density(load("marine/thalassia_hemprichii"), 0.3f) * 7.0f - 996.0f) < 2.0f);  // Gazi Bay
}

static void test_determinism() {
    Species sp = load("oak");
    Model a = build_model(sp, 2), b = build_model(sp, 2);
    CHECK(a.lods[0][0].pos.size() == b.lods[0][0].pos.size());
    CHECK(std::memcmp(a.lods[0][0].pos.data(), b.lods[0][0].pos.data(), a.lods[0][0].pos.size() * sizeof(Vec3)) == 0);
    sp.seed += 1;
    Model c = build_model(sp, 1);
    CHECK(c.lods[0][0].pos.size() != a.lods[0][0].pos.size() ||
          std::memcmp(c.lods[0][0].pos.data(), a.lods[0][0].pos.data(), a.lods[0][0].pos.size() * sizeof(Vec3)) != 0);
}

static std::string slurp(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

static void test_exporters(const fs::path& out) {
    Species sp = load("oak");
    sp.leaf_texture = "leaf.png";
    Model m = build_model(sp, 4);
    std::string err;

    const fs::path glb = out / "oak.glb";
    CHECK(write_glb(m, glb.string(), err));
    std::string g = slurp(glb);
    CHECK(g.size() > 20 && g.compare(0, 4, "glTF") == 0);
    uint32_t total = 0;
    if (g.size() >= 12) std::memcpy(&total, g.data() + 8, 4);
    CHECK(total == g.size());
    CHECK(g.find("\"oak_LOD3\"") != std::string::npos && g.find("\"alphaMode\":\"MASK\"") != std::string::npos);
    CHECK(g.find("\"normalTexture\"") != std::string::npos);  // oak preset sets bark_normal
    CHECK(g.find("\"TEXCOORD_1\"") != std::string::npos);      // wind weights for engine shaders

    const fs::path usda = out / "oak.usda";
    CHECK(write_usda(m, usda.string(), err));
    std::string u = slurp(usda);
    CHECK(u.rfind("#usda 1.0", 0) == 0 && u.find("variantSet \"lod\"") != std::string::npos);
    CHECK(u.find("UsdUVTexture") != std::string::npos);

    CHECK(write_obj(m, (out / "oak.obj").string(), err));
    for (int i = 0; i < 4; ++i) CHECK(fs::exists(out / ("oak_LOD" + std::to_string(i) + ".obj")));
    CHECK(fs::exists(out / "oak.mtl"));

    {  // tint, tiling, scattering, emission and relief reach every format
        Species s2 = sp;
        s2.name = "glow", s2.leaf_tint[0] = 0.5f, s2.leaf_glow = 3, s2.bark_displace = 0.02f, s2.bark_height = "h.png", s2.bark_texture = "b.png";
        s2.bark_gen = 0, s2.bark_local.clear();
        const Model gm = build_model(s2, 4);
        CHECK(write_glb(gm, (out / "glow.glb").string(), err) && write_usda(gm, (out / "glow.usda").string(), err));
        CHECK(write_obj(gm, (out / "glow.obj").string(), err) && write_metadata(gm, (out / "glow.mimea.json").string(), err));
        const std::string gg = slurp(out / "glow.glb"), gu = slurp(out / "glow.usda"), go = slurp(out / "glow.mtl"), gj = slurp(out / "glow.mimea.json");
        for (const char* k : {"diffuseTransmissionColorTexture", "emissiveTexture", "\"emissiveStrength\":2.8", "mimea_height_texture",
                              "\"extensionsUsed\":[\"KHR_materials_diffuse_transmission\",\"KHR_materials_emissive_strength\"]"})
            CHECK(gg.find(k) != std::string::npos);
        for (const char* k : {"inputs:scale = (0.5, 1, 1, 1)", "wrapS = \"repeat\"", "GlowTex.outputs:rgb", "outputs:displacement.connect",
                              "inputs:bias = (-0.01, -0.01, -0.01, 0)", "mimea:translucency"})
            CHECK(gu.find(k) != std::string::npos);
        CHECK(go.find("map_Ke leaf.png") != std::string::npos && go.find("disp -mm -0.01 0.02 h.png") != std::string::npos);
        for (const char* k : {"\"translucency\":", "\"height_m\":0.02", "\"height_texture\":\"h.png\"", "\"emissive_texture\":\"leaf.png\""})
            CHECK(gj.find(k) != std::string::npos);
        {   // a local-only bark photo has no height map: it wins, unless relief is asked for
            std::ofstream(out / "local.jpg") << "x";
            Species s3 = s2;
            s3.bark_local = (out / "local.jpg").string();
            CHECK(build_model(s3, 1).materials[0].height_texture == "h.png");
            s3.bark_displace = 0;
            CHECK(build_model(s3, 1).materials[0].texture == s3.bark_local);
        }
        for (const char* k : {"emissive", "mimea_height", "KHR_materials_emissive_strength"})  // plants without them stay as they were
            CHECK(g.find(k) == std::string::npos);
    }
    CHECK(m.impostor.width == 3 * 512 && m.impostor.height == 512 && m.impostor.rgba.size() == 3u * 512u * 512u * 4u);  // 3 views
    size_t opaque = 0;
    for (size_t i = 3; i < m.impostor.rgba.size(); i += 4) opaque += m.impostor.rgba[i] == 255;
    CHECK(opaque > 3u * 512u * 512u / 50 && opaque < 3u * 512u * 512u);  // something drawn, background clear
    {  // the three views are different projections of the plant, not one image repeated
        auto cell = [&](int c) {
            std::vector<uint8_t> a;
            for (int y = 0; y < 512; ++y) a.insert(a.end(), m.impostor.rgba.begin() + (y * 1536 + c * 512) * 4, m.impostor.rgba.begin() + (y * 1536 + c * 512 + 512) * 4);
            return a;
        };
        CHECK(cell(0) != cell(1) && cell(1) != cell(2));
        const Image* nm = nullptr;
        for (const auto& [f, img] : m.images) if (f == "oak_impostor_normal.png") nm = &img;
        CHECK(nm && nm->width == 1536 && m.materials[kImpostor].normal_texture == "oak_impostor_normal.png");
        bool facing = nm != nullptr;
        for (size_t i = 2; nm && i < nm->rgba.size(); i += 4) facing &= nm->rgba[i] >= 128;  // normals face the camera
        CHECK(facing);
    }
    CHECK(write_png(m.impostor, (out / "oak_impostor.png").string(), err));
    std::string png = slurp(out / "oak_impostor.png");
    CHECK(png.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0 && png.size() < 3u * 512u * 512u * 4u / 2);  // deflate-compressed
    {  // decodes to exactly the pixels written
        int w = 0, h = 0, n = 0;
        unsigned char* px = stbi_load((out / "oak_impostor.png").string().c_str(), &w, &h, &n, 4);
        CHECK(px && w == 1536 && h == 512 && std::memcmp(px, m.impostor.rgba.data(), m.impostor.rgba.size()) == 0);
        stbi_image_free(px);
    }

#ifdef MIMEA_WITH_FBXSDK
    {   // batch and the studio export from several threads; the SDK itself is not thread-safe.
        std::atomic<int> bad{0};
        std::vector<std::thread> pool;
        for (int t = 0; t < 6; ++t)
            pool.emplace_back([&, t] {
                std::string e;
                for (int k = 0; k < 12; ++k) bad += !write_fbx(m, (out / ("par" + std::to_string(t) + ".fbx")).string(), true, e);
            });
        for (std::thread& t : pool) t.join();
        CHECK(bad == 0);
    }
    for (bool binary : {true, false}) {
        const fs::path fbx = out / (binary ? "oak.fbx" : "oak_ascii.fbx");
        CHECK(write_fbx(m, fbx.string(), binary, err));
        // Read back with the SDK: the authoritative check that the file is valid FBX.
        FbxManager* mgr = FbxManager::Create();
        mgr->SetIOSettings(FbxIOSettings::Create(mgr, IOSROOT));
        FbxImporter* im = FbxImporter::Create(mgr, "");
        FbxScene* scene = FbxScene::Create(mgr, "check");
        CHECK(im->Initialize(fbx.string().c_str(), -1, mgr->GetIOSettings()) && im->Import(scene));
        FbxNode* root = scene->GetRootNode()->FindChild("oak", false);
        CHECK(root && root->GetNodeAttribute() &&
              root->GetNodeAttribute()->GetAttributeType() == FbxNodeAttribute::eLODGroup);
        if (root) {
            CHECK(root->GetChildCount() == 4);
            for (int i = 0; i < root->GetChildCount(); ++i) {
                FbxMesh* mesh = root->GetChild(i)->GetMesh();
                CHECK(mesh && size_t(mesh->GetPolygonCount()) == tris(m.lods[size_t(i)]));
                CHECK(root->GetChild(i)->GetMaterialCount() == int(m.lods[size_t(i)].size()));
                CHECK(mesh && mesh->GetElementUVCount() == 3);  // map1 + mimea_wind + mimea_flutter
                CHECK(mesh && mesh->GetElementUV(2) && std::string(mesh->GetElementUV(2)->GetName()) == "mimea_flutter");
                // Per-polygon materials on layer 0: Unity reads only that layer (one submesh per LOD otherwise).
                const FbxLayerElementMaterial* lm = mesh ? mesh->GetLayer(0)->GetMaterials() : nullptr;
                CHECK(lm && lm->GetMappingMode() == FbxLayerElement::eByPolygon);
                // ...one material element, one index per polygon, and the last part's polygons use the last slot
                // (Unreal import showed every polygon on slot 0 before the layer fix).
                CHECK(mesh && mesh->GetElementMaterialCount() == 1 && lm &&
                      lm->GetIndexArray().GetCount() == mesh->GetPolygonCount() &&
                      lm->GetIndexArray().GetAt(mesh->GetPolygonCount() - 1) == int(m.lods[size_t(i)].size()) - 1);
            }
        }
        // Texture RelativeFilename = the path Mimea wrote (relative to the FBX), whatever the process's working
        // directory (ctest runs in build/, the FBX is in a temp dir); it used to climb up from the working
        // directory. The SDK writes same-folder files with one leading '/' ("/oak_bark.png"), accepted here.
        // FileName is the absolute path.
        const int ntex = scene->GetSrcObjectCount<FbxFileTexture>();
        CHECK(ntex > 0);
        for (int i = 0; i < ntex; ++i) {
            const FbxFileTexture* t = scene->GetSrcObject<FbxFileTexture>(i);
            std::string rel = t->GetRelativeFileName();
            if (!rel.empty() && rel[0] == '/' && rel.find('/', 1) == std::string::npos) rel.erase(0, 1);
            bool known = false;
            for (const Material& mt : m.materials) known |= rel == mt.texture || rel == mt.normal_texture;
            CHECK(known);
            if (!known) std::fprintf(stderr, "  fbx texture %s: RelativeFilename %s FileName %s (fbx %s)\n", t->GetName(), rel.c_str(), t->GetFileName(), fbx.string().c_str());
            CHECK(fs::path(t->GetFileName()).is_absolute());
        }
        mgr->Destroy();
    }
#else
    CHECK(!fbx_available() && !write_fbx(m, (out / "x.fbx").string(), true, err));
#endif
}

// shard/shards: checks every shards-th preset, so ctest can run the shards side by side.
static void test_regression_and_perf(int shard = 0, int shards = 1) {
    const fs::path base = kSrc / "tests" / "baseline.txt";
    std::map<std::string, size_t> expected;
    {
        std::ifstream f(base);
        std::string key;
        size_t v;
        while (f >> key >> v) expected[key] = v;
    }
    const bool update = shards == 1 && std::getenv("MIMEA_UPDATE_BASELINE") != nullptr;
    std::ostringstream fresh;
    int index = 0;
    for (const std::string& name : kPresets) {
        if (index++ % shards != shard) continue;
        Species sp = load(name);
        const double t0 = cpu_ms();
        Model m = build_model(sp, 4);
        double ms = cpu_ms() - t0;
        for (int retry = 0; retry < 2 && ms > 1500.0; ++retry) {  // noisy machine: best of 3; a real slowdown fails them all
            const double r0 = cpu_ms();
            (void)build_model(sp, 4);
            ms = std::min(ms, cpu_ms() - r0);
        }
        std::printf("  perf %-44s all LODs %7.1f ms  LOD0 %7zu tris\n", name.c_str(), ms, tris(m.lods[0]));
        CHECK(ms < 1500.0);  // budget per plant, all LODs, Release build (see test.md)
        CHECK(tris(m.lods[0]) < 400000);  // LOD0 triangle budget
        for (size_t i = 0; i < m.lods.size(); ++i) {
            std::string key = name + "_LOD" + std::to_string(i);
            fresh << key << " " << tris(m.lods[i]) << "\n";
            if (!update) {
                bool match = expected.count(key) && expected[key] == tris(m.lods[i]);
                if (!match)
                    std::fprintf(stderr, "  regression %s: baseline %zu, now %zu\n", key.c_str(),
                                 expected.count(key) ? expected[key] : size_t(0), tris(m.lods[i]));
                CHECK(match);
            }
        }
    }
    if (update) std::ofstream(base) << fresh.str(), std::printf("  baseline updated: %s\n", base.string().c_str());
}

// mimea_tests            everything (also the only mode that updates the baseline)
// mimea_tests core|mesh|export|validity K N|regression K N   one group; ctest runs the groups in parallel
int main(int argc, char** argv) {
    const std::string group = argc > 1 ? argv[1] : "all";
    const bool all = group == "all";
    const int shard = argc > 3 ? std::atoi(argv[2]) : 0, shards = argc > 3 ? std::max(1, std::atoi(argv[3])) : 1;
    const fs::path out = fs::temp_directory_path() / ("mimea_tests_" + group);  // groups never share files
    fs::create_directories(out);
    int ran = 0;
    if (all || group == "core") {
        ++ran;
        test_parser();
        test_registry_roundtrip();
        test_logging();
        test_flow();
        test_scatter();
        test_leaf_textures(out);
    }
    if (all || group == "mesh") {
        ++ran;
        test_render_view();
        test_wind_hierarchy();
        test_materials();
        test_determinism();
    }
    if (all || group == "validity") ++ran, test_mesh_validity_and_lods(shard, shards);
    if (all || group == "export") ++ran, test_exporters(out);
    if (all || group == "regression") ++ran, test_regression_and_perf(shard, shards);
    if (!ran || shard >= shards) return std::fprintf(stderr, "unknown test group %s\n", group.c_str()), 2;
    std::printf(g_fail ? "%d check(s) FAILED\n" : "all checks passed\n", g_fail);
    return g_fail ? 1 : 0;
}
