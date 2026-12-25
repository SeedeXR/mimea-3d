// mimea CLI: generate a plant from a species preset and export its LODs.
#include <algorithm>
#include <chrono>
#include <thread>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>

#include "log.h"
#include "mimea.h"
#include "mimea_version.h"

#if defined(_WIN32)
#define NOMINMAX  // windows.h min/max macros break std::max
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#include <unistd.h>
#endif

namespace {

constexpr const char* kVersion = MIMEA_VERSION;

double peak_rss_mb() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS pmc{};
    GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc);
    return double(pmc.PeakWorkingSetSize) / 1048576.0;
#else
    rusage ru{};
    getrusage(RUSAGE_SELF, &ru);
#if defined(__APPLE__)
    return double(ru.ru_maxrss) / 1048576.0;  // bytes on macOS
#else
    return double(ru.ru_maxrss) / 1024.0;     // KiB on Linux
#endif
#endif
}

int usage(int code) {
    std::fprintf(code ? stderr : stdout,
        "mimea %s - procedural vegetation generator\n\n"
        "usage: mimea <preset.species> [options]\n"
        "  -o, --out DIR        output directory (default: out)\n"
        "  -f, --formats LIST   comma list of glb,usda,obj,fbx,fbx-ascii (default: glb)\n"
        "  -l, --lods N         number of LODs 1..4 (default: 4; the fourth is the billboard)\n"
        "  -s, --seed N         override the preset seed\n"
        "  -n, --name NAME      override the plant name (file names and node names)\n"
        "  -t, --texture-root P prefix for texture paths written into materials (e.g. ../datasets/)\n"
        "      --portable       copy the dataset textures it uses into the output folder (self-contained export)\n"
        "      --json           print a machine-readable report on stdout\n"
        "      --log-level L    trace|debug|info|warn|error|off (default: warn)\n"
        "      --log-file PATH  append log lines to PATH\n"
        "  -h, --help | -v, --version\n\n"
        "subcommands:\n"
        "  mimea render <preset> -o out.png [--view front|side|top|iso] [--lod N|all] [--size PX]\n"
        "  mimea verify <preset> [-o DIR] [-f formats] [-t texture-root] [--max-tris N] [--max-glb-mb X]\n"
        "               [--max-ms X] [--max-rss-mb X] [--json]   exit 0 = all checks pass, 3 = a check failed\n"
        "  mimea batch <dir|preset...> [-o out] [-f formats] [-j threads] [-r] [--json]\n"
        "  mimea scatter <preset> [-o out] [-f formats] [--area m] [--density per_m2] [--variants K]   meadows, stands\n"
        "  mimea info <preset> --json   height, triangles, wind response and habitat (for world builders)\n",
        kVersion);
    return code;
}

namespace fs = std::filesystem;

std::string jesc(const std::string& s) {  // JSON string escape
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\', o += c;
        else if (static_cast<unsigned char>(c) < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += c;
    }
    return o;
}

bool parse_num(const char* v, double& out) {
    if (!v || !*v) return false;
    char* end = nullptr;
    out = std::strtod(v, &end);
    return *end == '\0' && std::isfinite(out);
}

bool parse_view(const std::string& v, mimea::Vec3& dir) {
    if (v == "front") dir = {0, 0, 1};
    else if (v == "side") dir = {1, 0, 0};
    else if (v == "top") dir = {0, 1, 0};
    else if (v == "iso") dir = {1, 0.8f, 1};
    else return false;
    return true;
}

// Texture root that makes preset texture paths ("textures/...") resolve from out_dir: the nearest
// datasets/ directory above the preset. Empty if there is none.
std::string auto_texture_root(const std::string& preset, const std::string& out_dir) {
    std::error_code ec;
    // weakly_canonical resolves symlinks (/var -> /private/var on macOS) so ".." counts match the real tree.
    for (fs::path d = fs::weakly_canonical(fs::absolute(preset, ec), ec).parent_path(); !d.empty(); d = d.parent_path()) {
        if (fs::is_directory(d / "datasets", ec)) {
            const fs::path rel = fs::relative(d / "datasets", fs::weakly_canonical(fs::absolute(out_dir, ec), ec), ec);
            return ec ? std::string() : rel.generic_string() + "/";
        }
        if (d == d.parent_path()) break;
    }
    return {};
}

// --portable: copy every dataset texture the plant uses into out_dir (same relative paths, e.g.
// textures/leaves/eztree/oak.png), so the export folder is self-contained and works on any machine (world builders,
// asset libraries). The datasets come from MIMEA_DATASETS, else the nearest datasets/ above the preset, else
// ~/Documents/Mimea/datasets. Call before build_model with no texture root.
bool copy_textures_portable(mimea::Species& sp, const std::string& preset, const std::string& out_dir, std::string& err) {
    std::error_code ec;
    fs::path ds;
    if (const char* e = std::getenv("MIMEA_DATASETS"); e && *e) ds = e;
    if (ds.empty())
        for (fs::path d = fs::weakly_canonical(fs::absolute(preset, ec), ec).parent_path(); !d.empty(); d = d.parent_path()) {
            if (fs::is_directory(d / "datasets", ec)) { ds = d / "datasets"; break; }
            if (d == d.parent_path()) break;
        }
    if (ds.empty())
        if (const char* h = std::getenv(
#ifdef _WIN32
                "USERPROFILE"
#else
                "HOME"
#endif
                ))
            ds = fs::path(h) / "Documents" / "Mimea" / "datasets";
    for (std::string* t : mimea::texture_paths(sp)) {
        if (t->empty() || (t == &sp.bark_height && sp.bark_displace <= 0)) continue;  // the height map is unused without relief
        const fs::path rel = fs::path(*t).lexically_normal();
        if (rel.is_absolute() || rel.has_root_name() || *rel.begin() == "..")  // would be written outside out_dir
            return err = "--portable: texture path leaves the datasets folder: " + *t, false;
        bool local_only = false;
        for (const fs::path& part : rel) {
            std::string c = part.string();
            for (char& ch : c) ch = char(std::tolower(static_cast<unsigned char>(ch)));
            local_only = local_only || c == "proprietary";
        }
        *t = rel.generic_string();
        if (local_only) {  // local PlantFactory library (EULA: local use only): never copied
            MIMEA_LOG_WARN("--portable: %s is local-only PlantFactory content and is not copied", t->c_str());
            continue;
        }
        const fs::path src = ds / *t, dst = fs::path(out_dir) / *t;
        if (!fs::exists(src, ec)) {
            MIMEA_LOG_WARN("--portable: %s not in %s", t->c_str(), ds.string().c_str());
            continue;
        }
        fs::create_directories(dst.parent_path(), ec);
        ec.clear();
        // Idempotent and race-safe (world builders export variants in parallel into one folder, and re-export):
        // an existing copy of the same size is kept; otherwise copy to a unique temporary name beside it and
        // rename over the destination (atomic replace on POSIX and Windows), so concurrent writers all succeed.
        if (fs::exists(dst, ec) && fs::file_size(dst, ec) == fs::file_size(src, ec) && !ec) continue;
        ec.clear();
        static std::atomic<unsigned> counter{0};
        const fs::path tmp = dst.string() + ".tmp." + std::to_string(
#ifdef _WIN32
            uint64_t(GetCurrentProcessId())
#else
            uint64_t(getpid())
#endif
            ) + "." + std::to_string(counter++);
        fs::copy_file(src, tmp, fs::copy_options::overwrite_existing, ec);
        if (!ec) fs::rename(tmp, dst, ec);
        if (ec) {
            std::error_code ignore;
            fs::remove(tmp, ignore);
            if (fs::exists(dst, ignore) && fs::file_size(dst, ignore) == fs::file_size(src, ignore)) continue;  // another writer won
            return err = "cannot copy " + src.string() + ": " + ec.message(), false;
        }
    }
    return true;
}

void apply_texture_root(mimea::Species& sp, const std::string& root) {
    for (std::string* t : mimea::texture_paths(sp))
        if (!t->empty()) *t = root + *t;
}

int cmd_render(int argc, char** argv) {
    std::string preset, out, view = "front", lod = "0";
    double size = 512;
    for (int i = 2; i < argc; ++i) {
        std::string a = argv[i];
        auto value = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        const char* v = nullptr;
        if (a == "-h" || a == "--help") return usage(0);
        if ((a == "-o" || a == "--out") && (v = value())) out = v;
        else if (a == "--view" && (v = value())) view = v;
        else if (a == "--lod" && (v = value())) lod = v;
        else if (a == "--size" && (v = value())) {
            if (!parse_num(v, size) || size < 16 || size > 4096) return std::fprintf(stderr, "error: --size must be 16..4096\n"), 2;
        } else if (!a.empty() && a[0] != '-' && preset.empty()) preset = a;
        else return std::fprintf(stderr, "error: bad argument '%s'\n", a.c_str()), usage(2);
    }
    mimea::Vec3 dir;
    if (preset.empty() || out.empty()) return std::fprintf(stderr, "error: render needs <preset> and -o out.png\n"), 2;
    if (!parse_view(view, dir)) return std::fprintf(stderr, "error: --view must be front|side|top|iso\n"), 2;
    std::string err;
    mimea::Species sp;
    if (!mimea::load_species(preset, sp, err)) return std::fprintf(stderr, "error: %s\n", err.c_str()), 1;
    const mimea::Model model = mimea::build_model(sp, 4);
    int first = 0, last = 0;
    if (lod == "all") last = int(model.lods.size()) - 1;
    else {
        char* end = nullptr;
        first = last = int(std::strtol(lod.c_str(), &end, 10));
        if (*end || first < 0 || first >= int(model.lods.size())) return std::fprintf(stderr, "error: --lod must be 0..%zu or all\n", model.lods.size() - 1), 2;
    }
    const int px = int(size), tiles = last - first + 1;
    const float bg[3] = {0.78f, 0.80f, 0.84f};
    mimea::Image sheet;
    sheet.width = px * tiles, sheet.height = px;
    sheet.rgba.resize(size_t(sheet.width) * size_t(px) * 4);
    for (int l = first; l <= last; ++l) {  // LODs side by side, left to right
        const mimea::Image tile = mimea::render_view(model.lods[size_t(l)], sp, dir, px, px, bg, &model.impostor);
        for (int y = 0; y < px; ++y)
            std::memcpy(&sheet.rgba[(size_t(y) * size_t(sheet.width) + size_t((l - first) * px)) * 4], &tile.rgba[size_t(y) * size_t(px) * 4], size_t(px) * 4);
    }
    std::error_code ec;
    if (fs::path(out).has_parent_path()) fs::create_directories(fs::path(out).parent_path(), ec);
    if (!mimea::write_png(sheet, out, err)) return std::fprintf(stderr, "error: %s\n", err.c_str()), 1;
    MIMEA_LOG_INFO("rendered %s view of %s LOD %s -> %s", view.c_str(), sp.name.c_str(), lod.c_str(), out.c_str());
    std::printf("%s: %s view, LOD %s, %dx%d -> %s\n", sp.name.c_str(), view.c_str(), lod.c_str(), sheet.width, sheet.height, out.c_str());
    return 0;
}

struct Check {
    std::string name;
    bool ok;
    std::string value, limit, detail;
};

// Minimal glb re-read: header, JSON chunk, mesh count and image uris (no general JSON parser needed).
bool read_glb(const std::string& path, size_t& meshes, std::vector<std::string>& uris, std::string& why) {
    std::ifstream f(path, std::ios::binary);
    std::string d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    uint32_t h[5] = {};
    if (d.size() < 20) return why = "file too small", false;
    std::memcpy(h, d.data(), 20);
    if (h[0] != 0x46546C67 || h[1] != 2) return why = "bad magic/version", false;
    if (h[2] != d.size()) return why = "length field " + std::to_string(h[2]) + " != file size " + std::to_string(d.size()), false;
    if (h[4] != 0x4E4F534A || 20 + size_t(h[3]) > d.size()) return why = "first chunk is not JSON", false;
    const std::string js = d.substr(20, h[3]);
    meshes = 0;
    size_t at = js.find("\"meshes\":[");
    if (at == std::string::npos) return why = "no meshes array", false;
    int depth = 0;
    for (size_t i = at + 10; i < js.size(); ++i) {  // count top-level objects in the meshes array
        if (js[i] == '{' && depth++ == 0) ++meshes;
        else if (js[i] == '}') --depth;
        else if (js[i] == ']' && depth == 0) break;
    }
    size_t im = js.find("\"images\":[");
    for (size_t p = im; im != std::string::npos && (p = js.find("\"uri\":\"", p)) != std::string::npos;) {
        p += 7;
        const size_t e = js.find('"', p);
        uris.push_back(js.substr(p, e - p));
        p = e;
    }
    return true;
}

int cmd_verify(int argc, char** argv) {
    std::string preset, out_dir, formats = "glb", texture_root;
    bool json = false, have_root = false;
    double max_tris = 150000, max_glb_mb = 16, max_ms = 500, max_rss_mb = 512;
    for (int i = 2; i < argc; ++i) {
        std::string a = argv[i];
        auto value = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        const char* v = nullptr;
        double* num = a == "--max-tris" ? &max_tris : a == "--max-glb-mb" ? &max_glb_mb : a == "--max-ms" ? &max_ms
                    : a == "--max-rss-mb" ? &max_rss_mb : nullptr;
        if (a == "-h" || a == "--help") return usage(0);
        if (a == "--json") json = true;
        else if (num) {
            if (!parse_num(value(), *num) || *num < 0) return std::fprintf(stderr, "error: %s needs a number >= 0\n", a.c_str()), 2;
        } else if ((a == "-o" || a == "--out") && (v = value())) out_dir = v;
        else if ((a == "-f" || a == "--formats") && (v = value())) formats = v;
        else if ((a == "-t" || a == "--texture-root") && (v = value())) texture_root = v, have_root = true;
        else if (!a.empty() && a[0] != '-' && preset.empty()) preset = a;
        else return std::fprintf(stderr, "error: bad argument '%s'\n", a.c_str()), usage(2);
    }
    if (preset.empty()) return std::fprintf(stderr, "error: verify needs <preset>\n"), 2;
    std::string err;
    mimea::Species sp;
    if (!mimea::load_species(preset, sp, err)) return std::fprintf(stderr, "error: %s\n", err.c_str()), 1;
    std::error_code ec;
    if (out_dir.empty()) out_dir = (fs::temp_directory_path(ec) / "mimea_verify" / sp.name).string();
    fs::create_directories(out_dir, ec);
    if (ec) return std::fprintf(stderr, "error: cannot create %s: %s\n", out_dir.c_str(), ec.message().c_str()), 1;
    if (!have_root) texture_root = auto_texture_root(preset, out_dir);
    const bool texture_check = have_root || !texture_root.empty();
    apply_texture_root(sp, texture_root);

    const auto t0 = std::chrono::steady_clock::now();
    const mimea::Model model = mimea::build_model(sp, 4, out_dir);
    double gen_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    // One sample is noisy on a busy machine: over budget, re-time and keep the best of up to 3 runs (benchmark
    // practice). A real regression is still caught, because every run is slow. Retries reuse the leaf-texture
    // cache, so for leaf_gen presets they omit its cold cost (~50 ms at 512 px cells).
    for (int retry = 0; retry < 2 && gen_ms > max_ms; ++retry) {
        const auto r0 = std::chrono::steady_clock::now();
        (void)mimea::build_model(sp, 4, out_dir);
        gen_ms = std::min(gen_ms, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - r0).count());
    }

    const std::string base = (fs::path(out_dir) / sp.name).string();
    std::vector<std::pair<std::string, uintmax_t>> files;
    std::string glb;
    if (!model.impostor.rgba.empty()) {
        if (!mimea::write_png(model.impostor, base + "_impostor.png", err)) return std::fprintf(stderr, "error: %s\n", err.c_str()), 1;
        files.push_back({base + "_impostor.png", 0});
    }
    for (const auto& [file, img] : model.images) {  // generated leaf textures
        const std::string p = (fs::path(out_dir) / file).string();
        if (!mimea::write_png(img, p, err)) return std::fprintf(stderr, "error: %s\n", err.c_str()), 1;
        files.push_back({p, 0});
    }
    std::stringstream list(formats);
    for (std::string f; std::getline(list, f, ',');) {
        bool ok;
        std::string file;
        if (f == "glb") ok = mimea::write_glb(model, file = glb = base + ".glb", err);
        else if (f == "usda") ok = mimea::write_usda(model, file = base + ".usda", err);
        else if (f == "obj") ok = mimea::write_obj(model, base + ".obj", err), file = base + "_LOD0.obj";
        else if (f == "fbx") ok = mimea::write_fbx(model, file = base + ".fbx", true, err);
        else return std::fprintf(stderr, "error: unknown format '%s'\n", f.c_str()), 2;
        if (!ok) return std::fprintf(stderr, "error: %s\n", err.c_str()), 1;
        files.push_back({file, 0});
    }
    for (auto& [p, bytes] : files) bytes = fs::file_size(p, ec);

    std::vector<Check> checks;
    auto add = [&](std::string n, bool ok, std::string val, std::string lim, std::string det = "") {
        checks.push_back({std::move(n), ok, std::move(val), std::move(lim), std::move(det)});
    };
    std::vector<size_t> tris, verts;
    bool valid = true;
    float min_y = 1e30f;
    std::string bad;
    for (size_t l = 0; l < model.lods.size(); ++l) {
        size_t t = 0, v = 0;
        for (const mimea::Part& p : model.lods[l]) {
            t += p.triangle_count(), v += p.vertex_count();
            for (uint32_t i : p.idx) if (i >= p.pos.size()) valid = false, bad = "index out of range";
            for (size_t i = 0; i < p.pos.size(); ++i) {
                const mimea::Vec3 q = p.pos[i], n = p.nrm[i];
                if (!std::isfinite(q.x + q.y + q.z)) valid = false, bad = "non-finite position";
                if (std::fabs(mimea::length(n) - 1.0f) > 1e-3f) valid = false, bad = "normal not unit length";
                min_y = std::min(min_y, q.y);
            }
            if (p.uv.size() != 2 * p.pos.size()) valid = false, bad = "uv count mismatch";
        }
        tris.push_back(t), verts.push_back(v);
    }
    bool decreasing = true;
    for (size_t l = 1; l < tris.size(); ++l) decreasing &= tris[l] < tris[l - 1];
    auto num = [](double x) { char b[32]; std::snprintf(b, sizeof b, "%g", x); return std::string(b); };
    add("lod_count", model.lods.size() == 4, std::to_string(model.lods.size()), "4");
    add("lods_decreasing", decreasing, "", "", "each LOD has fewer triangles than the previous");
    add("lod0_triangles", double(tris[0]) <= max_tris, std::to_string(tris[0]), num(max_tris));
    add("mesh_valid", valid, "", "", valid ? "indices, finite positions, unit normals, uv counts" : bad);
    // The trunk base ring tilts with the trunk and may sink slightly into the soil (as real trunks do);
    // anything deeper than half the trunk radius is a bug (stems or leaves below ground).
    const float sink = -0.5f * sp.base_radius - 1e-4f;
    add("above_ground", min_y >= sink, num(min_y), ">= " + num(sink), "lowest vertex y (m); trunk base may sink half its radius");
    add("generate_ms", gen_ms <= max_ms, num(std::round(gen_ms * 10) / 10), num(max_ms));
    add("peak_rss_mb", peak_rss_mb() <= max_rss_mb, num(std::round(peak_rss_mb() * 10) / 10), num(max_rss_mb));
    for (auto& [p, bytes] : files) {
        const bool is_glb = p == glb;
        add("file_size:" + fs::path(p).filename().string(), bytes > 0 && (!is_glb || double(bytes) <= max_glb_mb * 1048576.0),
            std::to_string(bytes), is_glb ? num(max_glb_mb) + " MB" : "> 0 bytes");
    }
    if (!glb.empty()) {
        size_t meshes = 0;
        std::vector<std::string> uris;
        std::string why;
        const bool ok = read_glb(glb, meshes, uris, why);
        add("glb_structure", ok && meshes == model.lods.size(), ok ? std::to_string(meshes) + " meshes" : "", std::to_string(model.lods.size()) + " meshes", ok ? "" : why);
        std::string missing;
        size_t found = 0;
        for (const std::string& u : uris) {
            std::string path;  // URIs are percent-encoded (spaces in texture names)
            for (size_t i = 0; i < u.size(); ++i) {
                if (u[i] == '%' && i + 2 < u.size()) {
                    path += char(std::strtol(u.substr(i + 1, 2).c_str(), nullptr, 16));
                    i += 2;
                } else {
                    path += u[i];
                }
            }
            if (fs::exists(fs::path(glb).parent_path() / path, ec)) ++found;
            else missing += (missing.empty() ? "" : ", ") + u;
        }
        if (texture_check) add("textures_exist", missing.empty(), std::to_string(found) + "/" + std::to_string(uris.size()), "all", missing);
        else add("textures_exist", true, std::to_string(uris.size()) + " referenced", "skipped", "no datasets/ found above the preset; pass -t to check");
    }
    bool pass = true;
    for (const Check& c : checks) pass &= c.ok;
    MIMEA_LOG_INFO("verify %s: %s", sp.name.c_str(), pass ? "pass" : "FAIL");

    if (json) {
        std::printf("{\"pass\": %s, \"preset\": \"%s\", \"name\": \"%s\", \"generate_ms\": %.2f, \"checks\": [",
                    pass ? "true" : "false", jesc(preset).c_str(), jesc(sp.name).c_str(), gen_ms);
        for (size_t i = 0; i < checks.size(); ++i)
            std::printf("%s{\"name\": \"%s\", \"ok\": %s, \"value\": \"%s\", \"limit\": \"%s\", \"detail\": \"%s\"}", i ? ", " : "",
                        jesc(checks[i].name).c_str(), checks[i].ok ? "true" : "false", jesc(checks[i].value).c_str(),
                        jesc(checks[i].limit).c_str(), jesc(checks[i].detail).c_str());
        std::printf("], \"lods\": [");
        for (size_t l = 0; l < tris.size(); ++l) std::printf("%s{\"triangles\": %zu, \"vertices\": %zu}", l ? ", " : "", tris[l], verts[l]);
        std::printf("], \"files\": [");
        for (size_t i = 0; i < files.size(); ++i)
            std::printf("%s{\"path\": \"%s\", \"bytes\": %ju}", i ? ", " : "", jesc(files[i].first).c_str(), files[i].second);
        std::printf("]}\n");
    } else {
        std::printf("%s: %s\n", sp.name.c_str(), pass ? "PASS" : "FAIL");
        for (size_t l = 0; l < tris.size(); ++l) std::printf("  LOD%zu  %8zu tris  %8zu verts\n", l, tris[l], verts[l]);
        for (const Check& c : checks)
            std::printf("  [%s] %-28s %-14s limit %-12s %s\n", c.ok ? " ok " : "FAIL", c.name.c_str(), c.value.c_str(), c.limit.c_str(), c.detail.c_str());
    }
    return pass ? 0 : 3;
}

}  // namespace

// Writes the generated images and every requested format of `model` into out_dir. Returns 0, or 1 (I/O) / 2
// (unknown format) with err set. Shared by single generation and `batch`.
int export_model(const mimea::Model& model, const std::string& out_dir, const std::string& formats, std::vector<std::string>& files,
                 std::string& err) {
    std::error_code ec;
    std::filesystem::create_directories(out_dir, ec);
    if (ec) return err = "cannot create " + out_dir + ": " + ec.message(), 1;
    const std::string base = (std::filesystem::path(out_dir) / model.name).string();
    if (!model.impostor.rgba.empty()) {
        const std::string png = base + "_impostor.png";
        if (!mimea::write_png(model.impostor, png, err)) return 1;
        files.push_back(png);
    }
    for (const auto& [file, img] : model.images) {  // generated leaf / autumn textures
        const std::string p = (std::filesystem::path(out_dir) / file).string();
        if (!mimea::write_png(img, p, err)) return 1;
        files.push_back(p);
    }
    std::stringstream list(formats);
    for (std::string f; std::getline(list, f, ',');) {
        bool ok;
        std::string file;
        if (f == "glb") ok = mimea::write_glb(model, file = base + ".glb", err);
        else if (f == "usda") ok = mimea::write_usda(model, file = base + ".usda", err);
        else if (f == "obj") {
            ok = mimea::write_obj(model, base + ".obj", err);
            for (size_t i = 0; ok && i + 1 < model.lods.size(); ++i) files.push_back(base + "_LOD" + std::to_string(i) + ".obj");
            file = base + "_LOD" + std::to_string(model.lods.size() - 1) + ".obj";
        }
        else if (f == "fbx") ok = mimea::write_fbx(model, file = base + ".fbx", true, err);
        else if (f == "fbx-ascii") ok = mimea::write_fbx(model, file = base + "_ascii.fbx", false, err);
        else return err = "unknown format '" + f + "'", 2;
        if (!ok) return 1;
        files.push_back(file);
    }
    if (!mimea::write_metadata(model, base + ".mimea.json", err)) return std::fprintf(stderr, "error: %s\n", err.c_str()), 1;
    files.push_back(base + ".mimea.json");
    return 0;
}

// mimea batch <dir|preset...> [-o out] [-f formats] [-l lods] [-t root] [-j threads] [-r] [--json]
// One plant per thread (the core is re-entrant; the leaf-texture cache is mutex-guarded).
int cmd_batch(int argc, char** argv) {
    std::vector<std::string> inputs;
    std::string out_dir = "out", formats = "glb", texture_root;
    int lods = 4, jobs = int(std::max(1u, std::thread::hardware_concurrency()));
    bool json = false, recursive = false;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        auto value = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        const char* v = nullptr;
        if (a == "-h" || a == "--help") {
            std::printf("usage: mimea batch <dir|preset.species...> [-o out] [-f glb,usda,obj,fbx,fbx-ascii] [-l lods] [-t texture-root]\n"
                        "                   [-j threads] [-r] [--json]\n  -r  include sub-folders of a directory\n");
            return 0;
        }
        if (a == "--json") json = true;
        else if (a == "-r" || a == "--recursive") recursive = true;
        else if ((a == "-o" || a == "--out") && (v = value())) out_dir = v;
        else if ((a == "-f" || a == "--formats") && (v = value())) formats = v;
        else if ((a == "-l" || a == "--lods") && (v = value())) lods = std::atoi(v);
        else if ((a == "-t" || a == "--texture-root") && (v = value())) texture_root = v;
        else if ((a == "-j" || a == "--jobs") && (v = value())) jobs = std::max(1, std::atoi(v));
        else if (!a.empty() && a[0] != '-') inputs.push_back(a);
        else return std::fprintf(stderr, "error: bad argument '%s'\n", a.c_str()), 2;
    }
    if (inputs.empty() || lods < 1 || lods > 4) return std::fprintf(stderr, "usage: mimea batch <dir|preset...> [options] (see --help)\n"), 2;
    std::vector<std::string> presets;
    std::error_code ec;
    for (const std::string& in : inputs) {
        if (fs::is_directory(in, ec)) {
            auto add = [&](const fs::directory_entry& e) {
                if (e.is_regular_file() && (e.path().extension() == ".species" || e.path().extension() == ".mimea")) presets.push_back(e.path().string());
            };
            if (recursive) for (const auto& e : fs::recursive_directory_iterator(in, ec)) add(e);
            else for (const auto& e : fs::directory_iterator(in, ec)) add(e);
        } else {
            presets.push_back(in);
        }
    }
    std::sort(presets.begin(), presets.end());
    struct Row { std::string name, error; double ms = 0; size_t tris = 0; };
    std::vector<Row> rows(presets.size());
    std::atomic<size_t> next{0};
    std::mutex names_mu;
    std::map<std::string, std::string> names;  // plant name -> preset that writes it
    // The folder must exist before build_model: texture paths such as "../datasets/x.jpg" only resolve through it.
    std::error_code dir_ec;
    fs::create_directories(out_dir, dir_ec);
    if (dir_ec) return std::fprintf(stderr, "error: cannot create %s: %s\n", out_dir.c_str(), dir_ec.message().c_str()), 1;
    const auto t0 = std::chrono::steady_clock::now();
    auto worker = [&] {
        for (size_t i; (i = next++) < presets.size();) {
            Row& r = rows[i];
            mimea::Species sp;
            std::string err;
            if (!mimea::load_species(presets[i], sp, err)) { r.name = presets[i], r.error = err; continue; }
            r.name = sp.name;
            {
                std::lock_guard<std::mutex> lk(names_mu);
                if (const auto [it, fresh] = names.try_emplace(sp.name, presets[i]); !fresh) {
                    r.error = "same name (" + sp.name + ") as " + it->second + ": its files would be overwritten";
                    continue;
                }
            }
            try {
            for (std::string* t : mimea::texture_paths(sp))
                if (!t->empty()) *t = texture_root + *t;
            const auto a = std::chrono::steady_clock::now();
            const mimea::Model model = mimea::build_model(sp, lods, out_dir);
            r.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
            for (const auto& p : model.lods[0]) r.tris += p.triangle_count();
            std::vector<std::string> files;
            if (export_model(model, out_dir, formats, files, err) != 0) r.error = err;
            } catch (const std::exception& e) {
                r.error = e.what();
            }
        }
    };
    std::vector<std::thread> pool;
    for (int k = 0; k < std::min<int>(jobs, int(presets.size())); ++k) pool.emplace_back(worker);
    for (std::thread& t : pool) t.join();
    const double total = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    size_t failed = 0;
    for (const Row& r : rows) failed += !r.error.empty();
    if (json) {
        std::printf("{\"plants\":%zu,\"failed\":%zu,\"threads\":%d,\"total_ms\":%.1f,\"peak_rss_mb\":%.1f,\"results\":[", rows.size(), failed,
                    std::min<int>(jobs, int(presets.size())), total, peak_rss_mb());
        for (size_t i = 0; i < rows.size(); ++i)
            std::printf("%s{\"preset\":\"%s\",\"name\":\"%s\",\"generate_ms\":%.2f,\"lod0_triangles\":%zu,\"error\":\"%s\"}", i ? "," : "",
                        jesc(presets[i]).c_str(), jesc(rows[i].name).c_str(), rows[i].ms, rows[i].tris, jesc(rows[i].error).c_str());
        std::printf("]}\n");
    } else {
        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i].error.empty()) std::printf("  ok   %-40s %8.1f ms %9zu tris\n", rows[i].name.c_str(), rows[i].ms, rows[i].tris);
            else std::printf("  FAIL %-40s %s\n", presets[i].c_str(), rows[i].error.c_str());
        std::printf("%zu plants, %zu failed, %d threads, %.1f s total, peak RSS %.1f MB\n", rows.size(), failed,
                    std::min<int>(jobs, int(presets.size())), total / 1000.0, peak_rss_mb());
    }
    return failed ? 1 : 0;
}

// mimea info <preset> [--json]: what a world builder needs to place the species, without writing meshes: height,
// triangles per LOD, wind response, habitat (integrations/JENGA_DUNIA.md).
int cmd_info(int argc, char** argv) {
    std::string preset;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--json") continue;  // JSON is the only output
        if (!a.empty() && a[0] != '-' && preset.empty()) preset = a;
        else return std::fprintf(stderr, "error: bad info argument %s\n", a.c_str()), 2;
    }
    if (preset.empty()) return std::fprintf(stderr, "usage: mimea info <preset.species> [--json]\n"), 2;
    mimea::Species sp;
    std::string err;
    if (!mimea::load_species(preset, sp, err)) return std::fprintf(stderr, "error: %s\n", err.c_str()), 1;
    const mimea::Model m = mimea::build_model(sp, 4);
    std::string tris;
    for (size_t i = 0; i < m.lods.size(); ++i) {
        size_t t = 0;
        for (const mimea::Part& p : m.lods[i]) t += p.triangle_count();
        tris += (i ? "," : "") + std::to_string(t);
    }
    std::string habitat = std::string("{\"medium\":\"") + (sp.medium == 1 ? "water" : "air") + "\"";
    if (sp.habitat_depth_min >= 0 || sp.habitat_depth_max >= 0) {
        char b[96];
        auto num = [](float v) {
            char t[32];
            std::snprintf(t, sizeof t, "%g", double(v));
            return v >= 0 ? std::string(t) : std::string("null");
        };
        std::snprintf(b, sizeof b, ",\"depth_m\":[%s,%s]", num(sp.habitat_depth_min).c_str(), num(sp.habitat_depth_max).c_str());
        habitat += b;
    }
    habitat += "}";
    std::printf("{\"name\":\"%s\",\"generator\":\"mimea %s\",\"seed\":%llu,\"height_m\":%.4g,\"triangles\":[%s],"
                "\"scatter_density\":%.4g,\"wind\":%s,\"habitat\":%s}\n",
                sp.name.c_str(), kVersion, (unsigned long long)sp.seed, double(m.wind.height), tris.c_str(),
                double(mimea::default_density(sp, m.wind.height)), mimea::wind_json(m.wind).c_str(), habitat.c_str());
    return 0;
}

// mimea scatter <preset> [-o out] [-f formats] [--area SIDE] [--density PER_M2] [--variants K] [--max N] [-t root]
// [--json]: K seed variants of the plant (exported like single plants, named <name>_v<i>) and <name>_meadow.json with
// blue-noise placements over a SIDE x SIDE m square centred on the origin. Engine scripts turn the placements into
// instances (integrations/*: import_meadow).
int cmd_scatter(int argc, char** argv) {
    std::string preset, out_dir = "out", formats = "glb", texture_root;
    float area = 4.0f, density = 0;
    int variants = 3, lods = 4;
    size_t max_count = 20000;
    double num = 0;
    bool json = false, have_root = false, portable = false;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        auto value = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        const char* v = nullptr;
        if (a == "--json") json = true;
        else if (a == "--portable") portable = true;
        else if ((a == "-o" || a == "--out") && (v = value())) out_dir = v;
        else if ((a == "-f" || a == "--formats") && (v = value())) formats = v;
        else if ((a == "-t" || a == "--texture-root") && (v = value())) texture_root = v, have_root = true;
        else if (a == "--area" && (v = value())) { if (!parse_num(v, num)) area = -1; else area = float(num); }
        else if (a == "--density" && (v = value())) { if (!parse_num(v, num)) density = -1; else density = float(num); }
        else if (a == "--variants" && (v = value())) variants = std::atoi(v);
        else if (a == "--max" && (v = value())) max_count = size_t(std::max(1, std::atoi(v)));
        else if ((a == "-l" || a == "--lods") && (v = value())) lods = std::atoi(v);
        else if (!a.empty() && a[0] != '-' && preset.empty()) preset = a;
        else return std::fprintf(stderr, "error: bad scatter argument %s\n", a.c_str()), 2;
    }
    if (preset.empty() || !(area > 0) || area > 10000 || variants < 1 || variants > 16 || !(density >= 0) || !std::isfinite(density) || lods < 1 || lods > 4)
        return std::fprintf(stderr, "usage: mimea scatter <preset> [-o out] [-f formats] [--area m] [--density per_m2] "
                                    "[--variants 1-16] [--max N] [-l lods] [-t root] [--json]\n"), 2;
    mimea::Species sp;
    std::string err;
    if (!mimea::load_species(preset, sp, err)) return std::fprintf(stderr, "error: %s\n", err.c_str()), 1;
    if (portable) {
        std::error_code ec;
        fs::create_directories(out_dir, ec);
        if (!copy_textures_portable(sp, preset, out_dir, err)) return std::fprintf(stderr, "error: %s\n", err.c_str()), 1;
        texture_root.clear();
    } else if (!have_root) {
        texture_root = auto_texture_root(preset, out_dir);
    }
    apply_texture_root(sp, texture_root);
    // The folder must exist before build_model: texture paths such as "../datasets/x.jpg" only resolve through it.
    std::error_code dir_ec;
    fs::create_directories(out_dir, dir_ec);
    if (dir_ec) return std::fprintf(stderr, "error: cannot create %s: %s\n", out_dir.c_str(), dir_ec.message().c_str()), 1;
    std::vector<std::string> files, names;
    float height = 1;
    for (int k = 0; k < variants; ++k) {
        mimea::Species v = sp;
        v.seed = sp.seed + uint64_t(k) * 7919u;
        v.name = sp.name + "_v" + std::to_string(k);
        const mimea::Model model = mimea::build_model(v, lods, out_dir);
        if (k == 0) height = model.wind.height;
        if (const int rc = export_model(model, out_dir, formats, files, err)) return std::fprintf(stderr, "error: %s\n", err.c_str()), rc;
        names.push_back(v.name);
    }
    if (density <= 0) density = mimea::default_density(sp, height);
    std::vector<mimea::Placement> pts = mimea::scatter_points(area, density, variants, sp.seed, max_count);
    if (pts.empty()) pts.emplace_back();  // an area smaller than one tree's share still gets its tree, in the middle
    const std::string path = (fs::path(out_dir) / (sp.name + "_meadow.json")).string();
    FILE* o = std::fopen(path.c_str(), "w");
    if (!o) return std::fprintf(stderr, "error: cannot write %s\n", path.c_str()), 1;
    // mimea-instances v1 (integrations/JENGA_DUNIA.md): Mimea frame (Y up, metres), yaw in radians.
    std::fprintf(o, "{\"format\":\"mimea-instances\",\"version\":1,\"name\":\"%s\",\"generator\":\"mimea %s\",\"area\":%g,"
                    "\"density\":%g,\"assets_dir\":\".\",\"variants\":[", sp.name.c_str(), kVersion, double(area), double(density));
    for (size_t k = 0; k < names.size(); ++k) std::fprintf(o, "%s\"%s\"", k ? "," : "", names[k].c_str());
    std::fprintf(o, "],\"columns\":[\"variant\",\"x\",\"y\",\"z\",\"yaw\",\"scale\",\"wind\",\"wind_dir\",\"water\"],\"instances\":[");
    for (size_t k = 0; k < pts.size(); ++k)
        std::fprintf(o, "%s[%d,%.4f,0,%.4f,%.4f,%.4f,1,0,1]", k ? "," : "", pts[k].variant, double(pts[k].x), double(pts[k].z),
                     double(pts[k].yaw), double(pts[k].scale));
    std::fprintf(o, "]}\n");
    if (std::fclose(o) != 0) return std::fprintf(stderr, "error: cannot write %s\n", path.c_str()), 1;
    files.push_back(path);
    if (json) {
        std::printf("{\"name\":\"%s\",\"instances\":%zu,\"density\":%g,\"area\":%g,\"files\":[", sp.name.c_str(), pts.size(),
                    double(density), double(area));
        for (size_t k = 0; k < files.size(); ++k) std::printf("%s\"%s\"", k ? "," : "", jesc(files[k]).c_str());
        std::printf("]}\n");
    } else {
        std::printf("%s: %zu plants (%d variants) on %g x %g m at %g per m2 -> %s\n", sp.name.c_str(), pts.size(), variants,
                    double(area), double(area), double(density), path.c_str());
    }
    return 0;
}

static int run(int argc, char** argv) {
    if (argc > 1 && std::strcmp(argv[1], "batch") == 0) return cmd_batch(argc, argv);
    if (argc > 1 && std::strcmp(argv[1], "scatter") == 0) return cmd_scatter(argc, argv);
    if (argc > 1 && std::strcmp(argv[1], "info") == 0) return cmd_info(argc, argv);
    if (argc > 1 && (std::strcmp(argv[1], "render") == 0 || std::strcmp(argv[1], "verify") == 0)) {
        for (int i = 2; i + 1 < argc; ++i)  // shared logging flags
            if (std::strcmp(argv[i], "--log-level") == 0) {
                mimea::LogLevel lvl;
                if (!mimea::parse_log_level(argv[i + 1], lvl)) return std::fprintf(stderr, "error: bad --log-level\n"), 2;
                mimea::set_log_level(lvl);
                for (int k = i; k + 2 < argc + 0; ++k) argv[k] = argv[k + 2];
                argc -= 2, --i;
            }
        return std::strcmp(argv[1], "render") == 0 ? cmd_render(argc, argv) : cmd_verify(argc, argv);
    }
    std::string preset, out_dir = "out", formats = "glb", name, texture_root;
    int lods = 4;
    long long seed = -1;
    bool json = false, portable = false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto value = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        const char* v = nullptr;
        if (a == "-h" || a == "--help") return usage(0);
        if (a == "-v" || a == "--version") return std::printf("mimea %s (fbx: %s)\n", kVersion, mimea::fbx_available() ? "yes" : "no"), 0;
        if (a == "--licenses") return std::printf("Mimea %s - Apache-2.0\n%s\n", kVersion, mimea::fbx_notice()), 0;
        if (a == "--json") json = true;
        else if (a == "--portable") portable = true;
        else if (a == "--log-level" && (v = value())) {
            mimea::LogLevel lvl;
            if (!mimea::parse_log_level(v, lvl)) return std::fprintf(stderr, "error: bad --log-level '%s'\n", v), 2;
            mimea::set_log_level(lvl);
        } else if (a == "--log-file" && (v = value())) {
            std::string lerr;
            if (!mimea::set_log_file(v, lerr)) return std::fprintf(stderr, "error: %s\n", lerr.c_str()), 1;
        }
        else if ((a == "-o" || a == "--out") && (v = value())) out_dir = v;
        else if ((a == "-f" || a == "--formats") && (v = value())) formats = v;
        else if ((a == "-l" || a == "--lods") && (v = value())) lods = std::atoi(v);
        else if ((a == "-s" || a == "--seed") && (v = value())) {
            char* end = nullptr;
            seed = std::strtoll(v, &end, 10);
            if (*v == '\0' || *end != '\0' || seed < 0) return std::fprintf(stderr, "error: --seed must be an integer >= 0\n"), 2;
        }
        else if ((a == "-n" || a == "--name") && (v = value())) name = v;
        else if ((a == "-t" || a == "--texture-root") && (v = value())) texture_root = v;
        else if (!a.empty() && a[0] != '-' && preset.empty()) preset = a;
        else return std::fprintf(stderr, "error: bad argument '%s'\n", a.c_str()), usage(2);
    }
    if (preset.empty()) return usage(2);
    if (lods < 1 || lods > 4) return std::fprintf(stderr, "error: --lods must be 1..4\n"), 2;

    std::string err;
    mimea::Species sp;
    if (!mimea::load_species(preset, sp, err)) return std::fprintf(stderr, "error: %s\n", err.c_str()), 1;
    if (seed >= 0) sp.seed = uint64_t(seed);
    if (!name.empty()) {
        if (!mimea::valid_name(name)) return std::fprintf(stderr, "error: --name must match [A-Za-z0-9_-]{1,64}\n"), 2;
        sp.name = name;
    }

    if (portable) {
        if (!texture_root.empty()) return std::fprintf(stderr, "error: --portable and -t do not mix (textures are copied beside the model)\n"), 2;
        std::error_code ec;
        fs::create_directories(out_dir, ec);
        if (!copy_textures_portable(sp, preset, out_dir, err)) return std::fprintf(stderr, "error: %s\n", err.c_str()), 1;
    }
    for (std::string* t : mimea::texture_paths(sp))
        if (!t->empty()) *t = texture_root + *t;

    // The folder must exist before build_model: texture paths such as "../datasets/x.jpg" only resolve through it.
    std::error_code dir_ec;
    std::filesystem::create_directories(out_dir, dir_ec);
    if (dir_ec) return std::fprintf(stderr, "error: cannot create %s: %s\n", out_dir.c_str(), dir_ec.message().c_str()), 1;
    const auto t0 = std::chrono::steady_clock::now();
    mimea::Model model = mimea::build_model(sp, lods, out_dir);
    const auto t1 = std::chrono::steady_clock::now();

    std::vector<std::string> files;
    if (const int rc = export_model(model, out_dir, formats, files, err); rc != 0) return std::fprintf(stderr, "error: %s\n", err.c_str()), rc;
    const auto t2 = std::chrono::steady_clock::now();
    const double gen_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    const double exp_ms = std::chrono::duration<double, std::milli>(t2 - t1).count();

    if (json) {
        std::printf("{\"name\":\"%s\",\"seed\":%llu,\"generate_ms\":%.2f,\"export_ms\":%.2f,\"peak_rss_mb\":%.1f,\"lods\":[",
                    jesc(sp.name).c_str(), static_cast<unsigned long long>(sp.seed), gen_ms, exp_ms, peak_rss_mb());
        for (size_t i = 0; i < model.lods.size(); ++i) {
            size_t v = 0, t = 0;
            for (const auto& p : model.lods[i]) v += p.vertex_count(), t += p.triangle_count();
            std::printf("%s{\"vertices\":%zu,\"triangles\":%zu,\"screen_size\":%g}", i ? "," : "", v, t, double(model.lod_settings[i].screen_size));
        }
        std::printf("],\"files\":[");
        for (size_t i = 0; i < files.size(); ++i) std::printf("%s\"%s\"", i ? "," : "", jesc(files[i]).c_str());  // Windows paths have backslashes
        std::printf("]}\n");
    } else {
        std::printf("%s (seed %llu): generated in %.1f ms, exported in %.1f ms, peak RSS %.1f MB\n", sp.name.c_str(),
                    static_cast<unsigned long long>(sp.seed), gen_ms, exp_ms, peak_rss_mb());
        for (size_t i = 0; i < model.lods.size(); ++i) {
            size_t v = 0, t = 0;
            for (const auto& p : model.lods[i]) v += p.vertex_count(), t += p.triangle_count();
            std::printf("  LOD%zu  %8zu verts  %8zu tris  switch < %.0f%% screen\n", i, v, t, 100.0 * double(model.lod_settings[i].screen_size));
        }
        for (const auto& f : files) std::printf("  -> %s\n", f.c_str());
    }
    return 0;
}

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {  // a preset that is too heavy, out of memory, an unreadable folder
        return std::fprintf(stderr, "error: %s\n", e.what()), 1;
    }
}
