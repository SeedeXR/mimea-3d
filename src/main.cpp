// mimea CLI: generate a plant from a species preset and export its LODs.
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <sstream>

#include "log.h"
#include "mimea.h"
#include "mimea_version.h"

#if defined(_WIN32)
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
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
        "  -l, --lods N         number of LODs 1..4 (default: 4, last is a billboard)\n"
        "  -s, --seed N         override the preset seed\n"
        "  -n, --name NAME      override the plant name (file names and node names)\n"
        "  -t, --texture-root P prefix for texture paths written into materials (e.g. ../datasets/)\n"
        "      --json           print a machine-readable report on stdout\n"
        "      --log-level L    trace|debug|info|warn|error|off (default: warn)\n"
        "      --log-file PATH  append log lines to PATH\n"
        "  -h, --help | -v, --version\n",
        kVersion);
    return code;
}

}  // namespace

int main(int argc, char** argv) {
    std::string preset, out_dir = "out", formats = "glb", name, texture_root;
    int lods = 4;
    long long seed = -1;
    bool json = false;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto value = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        const char* v = nullptr;
        if (a == "-h" || a == "--help") return usage(0);
        if (a == "-v" || a == "--version") return std::printf("mimea %s (fbx: %s)\n", kVersion, mimea::fbx_available() ? "yes" : "no"), 0;
        if (a == "--json") json = true;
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

    for (std::string* t : {&sp.bark_texture, &sp.leaf_texture, &sp.flower_texture, &sp.bark_normal, &sp.bark_roughness})
        if (!t->empty()) *t = texture_root + *t;

    const auto t0 = std::chrono::steady_clock::now();
    mimea::Model model = mimea::build_model(sp, lods);
    const auto t1 = std::chrono::steady_clock::now();

    std::error_code ec;
    std::filesystem::create_directories(out_dir, ec);
    if (ec) return std::fprintf(stderr, "error: cannot create %s: %s\n", out_dir.c_str(), ec.message().c_str()), 1;
    const std::string base = (std::filesystem::path(out_dir) / sp.name).string();

    std::vector<std::string> files;
    if (!model.impostor.rgba.empty()) {
        const std::string png = (std::filesystem::path(out_dir) / (sp.name + "_impostor.png")).string();
        if (!mimea::write_png(model.impostor, png, err)) return std::fprintf(stderr, "error: %s\n", err.c_str()), 1;
        files.push_back(png);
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
        else return std::fprintf(stderr, "error: unknown format '%s'\n", f.c_str()), 2;
        if (!ok) return std::fprintf(stderr, "error: %s\n", err.c_str()), 1;
        files.push_back(file);
    }
    const auto t2 = std::chrono::steady_clock::now();
    const double gen_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    const double exp_ms = std::chrono::duration<double, std::milli>(t2 - t1).count();

    if (json) {
        std::printf("{\"name\":\"%s\",\"seed\":%llu,\"generate_ms\":%.2f,\"export_ms\":%.2f,\"peak_rss_mb\":%.1f,\"lods\":[",
                    sp.name.c_str(), static_cast<unsigned long long>(sp.seed), gen_ms, exp_ms, peak_rss_mb());
        for (size_t i = 0; i < model.lods.size(); ++i) {
            size_t v = 0, t = 0;
            for (const auto& p : model.lods[i]) v += p.vertex_count(), t += p.triangle_count();
            std::printf("%s{\"vertices\":%zu,\"triangles\":%zu,\"screen_size\":%g}", i ? "," : "", v, t, double(model.lod_settings[i].screen_size));
        }
        std::printf("],\"files\":[");
        for (size_t i = 0; i < files.size(); ++i) std::printf("%s\"%s\"", i ? "," : "", files[i].c_str());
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
