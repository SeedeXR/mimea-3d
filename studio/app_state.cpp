#include "app_state.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <map>
#include <sstream>

#include "mimea_version.h"
#include "params.h"

#define STB_IMAGE_IMPLEMENTATION  // single definition for the studio (viewport textures + cached thumbnails)
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb_image.h"

namespace fs = std::filesystem;

namespace studio {

// ---------------------------------------------------------------- library
Library scan_library(const std::string& presets_dir) {
    Library lib;
    std::set<std::string> cats;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(presets_dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() != ".species") continue;
        LibraryEntry e;
        e.name = it->path().stem().string();
        e.path = fs::absolute(it->path()).lexically_normal().string();  // same form as Document::path
        e.catalog = it->path().parent_path().filename() == "catalog";
        std::ifstream f(it->path());
        std::string first;
        std::getline(f, first);
        if (first.rfind("# ", 0) == 0) first = first.substr(2);
        const size_t colon = first.find(':');
        e.category = colon != std::string::npos ? first.substr(0, colon) : "Other";
        e.title = colon != std::string::npos ? first.substr(colon + 1) : first;
        while (!e.title.empty() && e.title.front() == ' ') e.title.erase(0, 1);
        // "Broadleaf Trees (savanna)", "Bushes / Flowers", "Perennials [PC type: Fern]", "Static Plants?" all
        // group under their first, plain category name.
        e.category = e.category.substr(0, e.category.find_first_of("([/?"));
        while (!e.category.empty() && e.category.back() == ' ') e.category.pop_back();
        if (e.category == "Grasses") e.category = "Grasses & Weeds";
        if (e.category.empty() || e.category.size() > 32) e.category = "Other";
        cats.insert(e.category);
        lib.entries.push_back(std::move(e));
    }
    if (ec) MIMEA_LOG_WARN("library scan of %s stopped: %s", presets_dir.c_str(), ec.message().c_str());
    std::sort(lib.entries.begin(), lib.entries.end(), [](const LibraryEntry& a, const LibraryEntry& b) {
        return a.catalog != b.catalog ? !a.catalog : a.name < b.name;
    });
    lib.categories.assign(cats.begin(), cats.end());
    MIMEA_LOG_INFO("library: %zu presets in %zu categories", lib.entries.size(), lib.categories.size());
    return lib;
}

// ---------------------------------------------------------------- log buffer
void LogBuffer::push(mimea::LogLevel l, const std::string& s) {
    std::lock_guard<std::mutex> g(mu_);
    lines_.push_back({l, s});
    while (lines_.size() > cap_) lines_.pop_front();
    ++version_;
}
std::vector<LogLine> LogBuffer::snapshot() const {
    std::lock_guard<std::mutex> g(mu_);
    return {lines_.begin(), lines_.end()};
}
void LogBuffer::clear() {
    std::lock_guard<std::mutex> g(mu_);
    lines_.clear();
    ++version_;
}
size_t LogBuffer::version() const {
    std::lock_guard<std::mutex> g(mu_);
    return version_;
}

// ---------------------------------------------------------------- document
Document::Document() { reset_to(mimea::Species{}, {"New Mimea preset"}, ""); }

void Document::reset_to(const mimea::Species& s, const std::vector<std::string>& hdr, const std::string& p) {
    sp = s;
    header = hdr;
    path = p;
    dirty = false;
    comments.clear();
    history_ = {mimea::species_to_text(sp)};
    cursor_ = 0;
    last_key_.clear();
}

namespace {
bool write_file(const std::string& path, const std::string& text, std::string& err) {
    const std::string tmp = path + ".tmp";
    std::error_code ec;
    std::ofstream f(tmp, std::ios::binary);
    f << text;
    f.close();  // a full disk only shows up here
    if (!f) return fs::remove(tmp, ec), err = "cannot write " + tmp, false;
    fs::rename(tmp, path, ec);  // atomic replace: a crash never leaves a half-written file
    if (ec) return err = "cannot replace " + path + ": " + ec.message(), false;
    return true;
}
}  // namespace

namespace {
std::string trim_ws(std::string s) {
    const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}
// Puts the comments of the loaded file back above the lines they were written for (map: "[section]|key", "" = end).
std::string with_comments(const std::string& text, std::map<std::string, std::vector<std::string>> notes) {
    std::istringstream in(text);
    std::string out, section;
    for (std::string line; std::getline(in, line);) {
        const std::string code = trim_ws(line.substr(0, line.find('#')));
        if (!code.empty()) {
            if (code[0] == '[') section = code;
            if (const auto it = notes.find(section + "|" + trim_ws(code.substr(0, code.find('=')))); it != notes.end()) {
                for (const std::string& c : it->second) out += "# " + c + "\n";
                notes.erase(it);
            }
        }
        out += line + "\n";
    }
    for (const auto& [key, lines] : notes)  // their line is gone (back to its default value)
        for (const std::string& c : lines) out += "# " + c + "\n";
    return out;
}
}  // namespace

bool Document::load(const std::string& p, std::string& err) {
    mimea::Species s;
    if (!mimea::load_species(p, s, err)) return false;
    std::vector<std::string> hdr, pending;
    std::map<std::string, std::vector<std::string>> notes;
    std::ifstream f(p);
    std::string section;
    bool top = true;
    for (std::string line; std::getline(f, line);) {
        const size_t h = line.find('#');
        const std::string code = trim_ws(line.substr(0, h));
        std::string note = h == std::string::npos ? "" : line.substr(h + 1);
        if (!note.empty() && note[0] == ' ') note.erase(0, 1);
        if (!note.empty() && note.back() == '\r') note.pop_back();
        top = top && h == 0;
        if (h != std::string::npos) (top ? hdr : pending).push_back(note);
        if (code.empty()) continue;
        if (code == "[project]") break;  // written by the app
        if (code[0] == '[') section = code;
        if (!pending.empty()) notes[section + "|" + trim_ws(code.substr(0, code.find('=')))].swap(pending);
        pending.clear();
    }
    if (!pending.empty()) notes[""] = pending;
    reset_to(s, hdr, p);
    comments = std::move(notes);
    return true;
}

bool Document::save(const std::string& p, std::string& err, const std::string& extra) {
    const std::string text = with_comments(mimea::species_to_text(sp, header), comments) + extra;
    mimea::Species check;  // never write a file we cannot read back
    if (!mimea::parse_species(text, check, err)) return err = "internal: serialized preset does not parse: " + err, false;
    if (!write_file(p, text, err)) return false;
    path = p;
    dirty = false;
    MIMEA_LOG_INFO("saved preset %s", p.c_str());
    return true;
}

void Document::commit(const std::string& key, double now) {
    const std::string snap = mimea::species_to_text(sp);
    if (snap == history_[size_t(cursor_)]) return;
    const bool coalesce = key == last_key_ && now - last_time_ < 0.75 && cursor_ > 0 && cursor_ + 1 == int(history_.size());
    history_.resize(size_t(cursor_) + 1);
    if (coalesce) history_[size_t(cursor_)] = snap;
    else history_.push_back(snap), ++cursor_;
    if (history_.size() > 200) history_.erase(history_.begin()), --cursor_;
    last_key_ = key;
    last_time_ = now;
    dirty = true;
}

void Document::restore(int index) {
    std::string err;
    mimea::Species s;
    if (!mimea::parse_species(history_[size_t(index)], s, err)) {
        MIMEA_LOG_ERROR("undo snapshot does not parse: %s", err.c_str());
        return;
    }
    sp = s;
    cursor_ = index;
    last_key_.clear();
    dirty = true;
}
bool Document::undo() { return can_undo() ? (restore(cursor_ - 1), true) : false; }
bool Document::redo() { return can_redo() ? (restore(cursor_ + 1), true) : false; }
std::string Document::display_name() const {
    return (path.empty() ? std::string("untitled") : fs::path(path).filename().string()) + (dirty ? " *" : "");
}

// ---------------------------------------------------------------- stats and budgets
Stats compute_stats(const mimea::Model& m, double ms) {
    Stats s;
    s.generate_ms = ms;
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    for (size_t li = 0; li < m.lods.size(); ++li) {
        size_t t = 0, v = 0, bytes = 0;
        for (const mimea::Part& p : m.lods[li]) {
            t += p.triangle_count();
            v += p.vertex_count();
            bytes += p.vertex_count() * (12 + 12 + 8 + 8) + p.idx.size() * (p.vertex_count() <= 65535 ? 2 : 4);
            if (li == 0)
                for (const mimea::Vec3& q : p.pos) {
                    s.finite &= std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z);
                    lo[0] = std::min(lo[0], q.x), lo[1] = std::min(lo[1], q.y), lo[2] = std::min(lo[2], q.z);
                    hi[0] = std::max(hi[0], q.x), hi[1] = std::max(hi[1], q.y), hi[2] = std::max(hi[2], q.z);
                }
        }
        s.tris.push_back(t);
        s.verts.push_back(v);
        s.est_bytes.push_back(bytes);
    }
    if (hi[1] >= lo[1]) {
        s.ymin = lo[1];
        s.height = hi[1] - lo[1];
        s.width = std::max(hi[0] - lo[0], hi[2] - lo[2]);
    }
    return s;
}

std::vector<Check> evaluate(const Stats& s, const Budget& b) {
    std::vector<Check> c;
    char buf[160];
    bool mono = true;
    for (size_t i = 1; i < s.tris.size(); ++i) mono &= s.tris[i] < s.tris[i - 1];
    c.push_back({"LOD chain decreasing", mono ? "each LOD is lighter than the previous" : "a LOD is not lighter than the previous", mono});
    const size_t t0 = s.tris.empty() ? 0 : s.tris[0];
    std::snprintf(buf, sizeof buf, "%s / %s triangles", human_count(t0).c_str(), human_count(b.lod0_max_tris).c_str());
    c.push_back({"LOD0 triangle budget", buf, t0 <= b.lod0_max_tris});
    size_t bytes = 0;
    for (size_t e : s.est_bytes) bytes += e;
    std::snprintf(buf, sizeof buf, "~%s / %.0f MB (geometry estimate)", human_bytes(bytes).c_str(), b.max_glb_mb);
    c.push_back({"glb size budget", buf, double(bytes) <= b.max_glb_mb * 1048576.0});
    std::snprintf(buf, sizeof buf, "%.1f / %.0f ms", s.generate_ms, b.max_generate_ms);
    c.push_back({"Generation time", buf, s.generate_ms <= b.max_generate_ms});
    std::snprintf(buf, sizeof buf, "lowest point %.3f m", double(s.ymin));
    c.push_back({"Above ground", buf, s.ymin >= -1e-3f});
    c.push_back({"Finite geometry", s.finite ? "no NaN or Inf" : "NaN or Inf in vertex positions", s.finite});
    return c;
}

// ---------------------------------------------------------------- export
// ---------------------------------------------------------------- .mimea projects
namespace {
std::string lower_ext(const std::string& p) {
    std::string e = fs::path(p).extension().string();
    std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return e;
}
}  // namespace

bool is_project(const std::string& path) { return lower_ext(path) == kProjectExt; }
bool is_mimea_file(const std::string& path) { return is_project(path) || lower_ext(path) == kPresetExt; }

std::string project_block(const ExportSettings& es, const std::string& project_path) {
    std::string formats;
    for (auto [on, name] : {std::pair{es.glb, "glb"}, {es.usda, "usda"}, {es.fbx, "fbx"}, {es.fbx_ascii, "fbx_ascii"}, {es.obj, "obj"}})
        if (on) formats += (formats.empty() ? "" : " ") + std::string(name);
    // Output folder relative to the project when it lives below it, so a project folder can move as a unit.
    std::string out = es.out_dir;
    std::error_code ec;
    const fs::path base = fs::absolute(project_path).parent_path();
    const fs::path rel = fs::relative(fs::absolute(es.out_dir), base, ec);
    if (!ec && !rel.empty() && rel.begin()->string() != "..") out = rel.generic_string();
    return "\n[project]\nformat = 1\nmimea = " MIMEA_VERSION "\nexport_formats = " + formats + "\nexport_lods = " + std::to_string(es.lods) +
           "\nexport_dir = " + out + "\n";
}

void parse_project(const std::string& text, const std::string& project_path, ExportSettings& es) {
    std::istringstream in(text);
    bool inside = false;
    for (std::string line; std::getline(in, line);) {
        line = trim_ws(line);
        // Folder names may contain '#': no trailing comments on export_dir.
        if (const size_t h = line.find('#'); h != std::string::npos && line.rfind("export_dir", 0) != 0) line = trim_ws(line.substr(0, h));
        if (line.empty()) continue;
        if (line.front() == '[') {
            inside = line == "[project]";
            continue;
        }
        const size_t eq = line.find('=');
        if (!inside || eq == std::string::npos) continue;
        const std::string k = trim_ws(line.substr(0, eq)), v = trim_ws(line.substr(eq + 1));
        if (k == "export_formats") {
            es.glb = es.usda = es.fbx = es.fbx_ascii = es.obj = false;
            std::istringstream f(v);
            for (std::string w; f >> w;) {
                if (w == "glb") es.glb = true;
                else if (w == "usda") es.usda = true;
                else if (w == "fbx") es.fbx = true;
                else if (w == "fbx_ascii") es.fbx_ascii = true;
                else if (w == "obj") es.obj = true;
                else MIMEA_LOG_WARN("project: unknown export format '%s' ignored", w.c_str());
            }
        } else if (k == "export_lods") {
            es.lods = std::clamp(std::atoi(v.c_str()), 1, 4);
        } else if (k == "export_dir" && !v.empty()) {
            const fs::path p(v);
            es.out_dir = (p.is_absolute() ? p : fs::absolute(project_path).parent_path() / p).lexically_normal().string();
        } else if (k == "format" && std::atoi(v.c_str()) > 1) {
            MIMEA_LOG_WARN("project format %s is newer than this Mimea understands: unknown settings ignored", v.c_str());
        }
    }
}

// ---------------------------------------------------------------- datasets
std::string datasets_root(const std::string& picked) {
    if (picked.empty()) return "";
    std::error_code ec;
    auto ok = [&](const fs::path& p) { return fs::is_directory(p / "textures", ec); };
    // Newest snapshot of a Hugging Face cache repo dir (datasets--<owner>--mimea-3d-assets/snapshots/<rev>).
    auto newest_snapshot = [&](const fs::path& snaps) -> fs::path {
        fs::path best;
        fs::file_time_type t{};
        for (fs::directory_iterator it(snaps, ec), end; !ec && it != end; it.increment(ec))
            if (ok(it->path()) && (best.empty() || it->last_write_time() > t)) best = it->path(), t = it->last_write_time();
        return best;
    };
    const fs::path p = fs::absolute(picked).lexically_normal();
    for (const fs::path& c : {p, p / "datasets", p / "mimea-3d-assets"})
        if (ok(c)) return c.string();
    if (fs::path s = newest_snapshot(p / "snapshots"); !s.empty()) return s.string();  // picked the repo dir
    if (fs::path s = newest_snapshot(p); !s.empty() && p.filename() == "snapshots") return s.string();
    for (fs::directory_iterator it(p, ec), end; !ec && it != end; it.increment(ec)) {  // picked the hub dir
        const std::string n = it->path().filename().string();
        static const std::string suffix = "--mimea-3d-assets";
        if (n.rfind("datasets--", 0) == 0 && n.size() > suffix.size() && n.compare(n.size() - suffix.size(), suffix.size(), suffix) == 0)
            if (fs::path s = newest_snapshot(it->path() / "snapshots"); !s.empty()) return s.string();
    }
    return "";
}

std::string default_download_dir() {
#if defined(_WIN32)
    const char* home = std::getenv("USERPROFILE");
#else
    const char* home = std::getenv("HOME");
#endif
    return (fs::path(home ? home : ".") / "Documents" / "Mimea" / "datasets").string();
}

bool load_image(const std::string& path, mimea::Image& out) {
    int w = 0, h = 0, n = 0;
    stbi_set_flip_vertically_on_load_thread(0);
    unsigned char* px = stbi_load(path.c_str(), &w, &h, &n, 4);
    if (!px) return false;
    out.width = w, out.height = h;
    out.rgba.assign(px, px + size_t(w) * size_t(h) * 4);
    stbi_image_free(px);
    return true;
}

DatasetInfo scan_datasets(const std::string& root) {
    DatasetInfo d;
    std::error_code ec;
    if (root.empty() || !fs::is_directory(fs::path(root) / "textures", ec)) return d;
    d.root = root;
    for (fs::recursive_directory_iterator it(fs::path(root) / "textures", ec), end; !ec && it != end; it.increment(ec)) {
        const std::string e = lower_ext(it->path().string());
        if (e == ".png" || e == ".jpg" || e == ".jpeg") ++d.textures;
    }
    d.scans = fs::is_directory(fs::path(root) / "scans", ec);
    d.traits = fs::is_directory(fs::path(root) / "traits", ec);
    d.assets = fs::is_directory(fs::path(root) / "assets", ec);
    return d;
}

ExportResult export_species(const mimea::Species& in, const ExportSettings& es, const std::string& datasets_dir) try {
    ExportResult r;
    const auto t0 = std::chrono::steady_clock::now();
    std::error_code ec;
    fs::create_directories(es.out_dir, ec);
    if (ec) return r.error = "cannot create " + es.out_dir + ": " + ec.message(), r;
    mimea::Species sp = in;
    // Texture paths in presets are relative to datasets/: rebase them relative to the output folder.
    std::string root = fs::relative(fs::absolute(datasets_dir), fs::absolute(es.out_dir), ec).generic_string();
    if (ec || root.empty()) root = fs::absolute(datasets_dir).generic_string();
    root += "/";
    for (std::string* t : mimea::texture_paths(sp))
        if (!t->empty()) {
            if (datasets_dir.empty() || !fs::exists(fs::path(datasets_dir) / *t, ec)) r.missing.push_back(*t);
            *t = root + *t;
        }
    const mimea::Model m = mimea::build_model(sp, std::clamp(es.lods, 1, 4), es.out_dir);
    const std::string base = (fs::path(es.out_dir) / sp.name).string();
    std::string err;
    auto add = [&](const std::string& p) {
        std::error_code e2;
        r.files.push_back({p, fs::file_size(p, e2)});
    };
    if (!m.impostor.rgba.empty()) {
        if (!mimea::write_png(m.impostor, base + "_impostor.png", err)) return r.error = err, r;
        add(base + "_impostor.png");
    }
    for (const auto& [file, img] : m.images) {  // generated leaf textures
        const std::string p = (fs::path(es.out_dir) / file).string();
        if (!mimea::write_png(img, p, err)) return r.error = err, r;
        add(p);
    }
    if (!mimea::write_metadata(m, base + ".mimea.json", err)) return r.error = err, r;  // wind + LOD data for engines
    add(base + ".mimea.json");
    if (es.glb && !mimea::write_glb(m, base + ".glb", err)) return r.error = err, r;
    if (es.glb) add(base + ".glb");
    if (es.usda && !mimea::write_usda(m, base + ".usda", err)) return r.error = err, r;
    if (es.usda) add(base + ".usda");
    if (es.fbx && !mimea::write_fbx(m, base + ".fbx", true, err)) return r.error = err, r;
    if (es.fbx) add(base + ".fbx");
    if (es.fbx_ascii && !mimea::write_fbx(m, base + "_ascii.fbx", false, err)) return r.error = err, r;
    if (es.fbx_ascii) add(base + "_ascii.fbx");
    if (es.obj) {
        if (!mimea::write_obj(m, base + ".obj", err)) return r.error = err, r;
        add(base + ".mtl");
        for (size_t i = 0; i < m.lods.size(); ++i) add(base + "_LOD" + std::to_string(i) + ".obj");
    }
    r.ok = true;
    r.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    MIMEA_LOG_INFO("exported %s: %zu files in %.1f ms", sp.name.c_str(), r.files.size(), r.ms);
    for (const std::string& t : r.missing) MIMEA_LOG_WARN("export: texture not found: %s", t.c_str());
    return r;
} catch (const std::exception& e) {  // e.g. out of memory, a plant over the size limits, an unusable folder name
    ExportResult r;
    r.error = e.what();
    return r;
}

// ---------------------------------------------------------------- generator
Generator::Generator() : worker_([this] { run(); }) {}
Generator::~Generator() {
    {
        std::lock_guard<std::mutex> g(mu_);
        stop_ = true;
    }
    cv_.notify_all();
    worker_.join();
}
uint64_t Generator::request(const mimea::Species& sp, int lods, const std::string& texture_base) {
    std::lock_guard<std::mutex> g(mu_);
    job_ = sp;  // replaces any queued job: latest request wins
    job_lods_ = lods;
    job_base_ = texture_base;
    job_serial_ = ++serial_;
    has_job_ = true;
    cv_.notify_one();
    return job_serial_;
}
bool Generator::poll(Result& out) {
    std::lock_guard<std::mutex> g(mu_);
    if (!has_result_) return false;
    out = std::move(result_);
    has_result_ = false;
    return true;
}
bool Generator::busy() const {
    std::lock_guard<std::mutex> g(mu_);
    return has_job_ || working_ || has_result_;  // until the result is picked up
}
void Generator::run() {
    for (;;) {
        mimea::Species sp;
        int lods;
        uint64_t serial;
        std::string base;
        {
            std::unique_lock<std::mutex> lk(mu_);
            cv_.wait(lk, [&] { return stop_ || has_job_; });
            if (stop_) return;
            sp = job_, lods = job_lods_, serial = job_serial_, base = job_base_;
            has_job_ = false;
            working_ = true;
        }
        Result r;
        r.serial = serial;
        try {
            const auto t0 = std::chrono::steady_clock::now();
            auto m = std::make_shared<mimea::Model>(mimea::build_model(sp, lods, base));
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            r.stats = compute_stats(*m, ms);
            r.model = std::move(m);
        } catch (const std::exception& e) {  // e.g. bad_alloc on an absurd preset: report, keep the UI alive
            r.error = std::string("generation failed: ") + e.what();
        }
        std::lock_guard<std::mutex> g(mu_);
        working_ = false;
        if (r.serial == serial_) {  // drop results that a newer request already superseded
            result_ = std::move(r);
            has_result_ = true;
        }
    }
}

// ---------------------------------------------------------------- thumbnails
namespace {
uint64_t fnv1a(const std::string& s) {
    uint64_t h = 1469598103934665603ull;
    for (unsigned char ch : s) h = (h ^ ch) * 1099511628211ull;
    return h;
}
}  // namespace

ThumbnailCache::ThumbnailCache(std::string dir) : dir_(std::move(dir)), worker_([this] { run(); }) {
    std::error_code ec;
    fs::create_directories(dir_, ec);
}
ThumbnailCache::~ThumbnailCache() {
    {
        std::lock_guard<std::mutex> g(mu_);
        stop_ = true;
    }
    cv_.notify_all();
    worker_.join();
}
void ThumbnailCache::request(const std::vector<LibraryEntry>& entries) {
    std::lock_guard<std::mutex> g(mu_);
    for (const LibraryEntry& e : entries)
        if (std::find(seen_.begin(), seen_.end(), e.path) == seen_.end()) seen_.push_back(e.path), queue_.push_back(e.path);
    cv_.notify_one();
}
bool ThumbnailCache::pop(std::string& path, mimea::Image& img) {
    std::lock_guard<std::mutex> g(mu_);
    if (done_.empty()) return false;
    path = std::move(done_.front().first);
    img = std::move(done_.front().second);
    done_.pop_front();
    return true;
}
bool ThumbnailCache::idle() const {
    std::lock_guard<std::mutex> g(mu_);
    return queue_.empty() && !working_;
}
void ThumbnailCache::run() {
    for (;;) {
        std::string path;
        {
            std::unique_lock<std::mutex> lk(mu_);
            cv_.wait(lk, [&] { return stop_ || !queue_.empty(); });
            if (stop_) return;
            path = queue_.front();
            queue_.pop_front();
            working_ = true;
        }
        mimea::Image img;
        bool from_cache = false;
        try {
        std::ifstream f(path, std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        char key[32];
        std::snprintf(key, sizeof key, "%016llx", static_cast<unsigned long long>(fnv1a(ss.str() + MIMEA_VERSION)));
        const std::string cache = (fs::path(dir_) / (fs::path(path).stem().string() + "-" + key + ".png")).string();
        int w = 0, h = 0, n = 0;
        stbi_set_flip_vertically_on_load_thread(0);
        if (unsigned char* px = stbi_load(cache.c_str(), &w, &h, &n, 4)) {
            img.width = w, img.height = h;
            img.rgba.assign(px, px + size_t(w) * size_t(h) * 4);
            stbi_image_free(px);
            from_cache = true;
        } else {
            mimea::Species sp;
            std::string err;
            if (mimea::parse_species(ss.str(), sp, err)) {
                const mimea::Skeleton sk = mimea::generate(sp);
                const mimea::Mesh mesh = mimea::build_lod(sk, sp, mimea::default_lods(4)[1]);
                const float bg[3] = {0.118f, 0.129f, 0.157f};
                img = mimea::render_view(mesh, sp, mimea::normalize(mimea::Vec3{1.0f, 0.55f, 1.0f}), kSize, kSize, bg);
                if (!mimea::write_png(img, cache, err)) MIMEA_LOG_WARN("thumbnail cache: %s", err.c_str());
            } else {
                MIMEA_LOG_WARN("thumbnail skipped: %s", err.c_str());
            }
        }
        } catch (const std::exception& e) {
            MIMEA_LOG_WARN("thumbnail of %s failed: %s", path.c_str(), e.what());
        }
        std::lock_guard<std::mutex> g(mu_);
        working_ = false;
        if (!img.rgba.empty()) {
            done_.push_back({path, std::move(img)});
            ++(from_cache ? cached_ : rendered_);
        }
    }
}

// ---------------------------------------------------------------- app
App::App(std::string presets, std::string datasets, std::string assets)
    : presets_dir(std::move(presets)), datasets_dir(std::move(datasets)), assets_dir(std::move(assets)) {
    log_sink_ = mimea::add_log_sink([this](mimea::LogLevel l, const std::string& s) { log.push(l, s); });
    library = scan_library(presets_dir);
    this->datasets = scan_datasets(datasets_root(datasets_dir));  // `datasets` alone is the constructor argument
    if (!this->datasets.root.empty()) datasets_dir = this->datasets.root;
}
App::~App() { mimea::remove_log_sink(log_sink_); }

void App::notify(ToastKind k, const std::string& text, double now, double seconds) {
    // now <= 0: raised outside the frame loop (open/save): expiry starts at the next update().
    toasts.push_back({text, k, now > 0 ? now + seconds : -seconds});
    if (toasts.size() > 4) toasts.erase(toasts.begin());
    if (k == ToastKind::Error) MIMEA_LOG_ERROR("%s", text.c_str());
}

void App::set_config_dir(const std::string& dir) {
    config_dir = dir;
    recent.clear();
    std::error_code ec;  // an unmounted drive or a denied folder must not stop the app
    std::ifstream f(fs::path(dir) / "recent.txt");
    for (std::string line; std::getline(f, line);)
        if (!line.empty() && fs::exists(line, ec) && recent.size() < 10) recent.push_back(line);
    thumbs = std::make_unique<ThumbnailCache>((fs::path(dir) / "thumbnails").string());
    settings.clear();
    std::ifstream s(fs::path(dir) / "settings.ini");
    for (std::string line; std::getline(s, line);)
        if (const size_t eq = line.find('='); eq != std::string::npos) settings[trim_ws(line.substr(0, eq))] = trim_ws(line.substr(eq + 1));
}

void App::save_settings() const {
    if (config_dir.empty()) return;
    std::string text = "# Mimea Studio settings (written by the app)\n", err;
    for (const auto& [k, v] : settings) text += k + " = " + v + "\n";
    if (!write_file((fs::path(config_dir) / "settings.ini").string(), text, err)) MIMEA_LOG_WARN("cannot save settings: %s", err.c_str());
}

bool App::set_datasets_dir(const std::string& picked, std::string& err, bool remember) {
    const std::string root = datasets_root(picked);
    if (root.empty()) return err = "no textures/ folder in " + picked + " (pick the downloaded dataset folder)", false;
    datasets_dir = root;
    datasets = scan_datasets(root);
    ++datasets_gen;
    regenerate_now();
    if (remember) settings["datasets_dir"] = root, save_settings();
    MIMEA_LOG_INFO("datasets: %s (%d textures)", root.c_str(), datasets.textures);
    return true;
}
void App::push_recent(const std::string& p) {
    const std::string abs = fs::absolute(p).lexically_normal().string();
    recent.erase(std::remove(recent.begin(), recent.end(), abs), recent.end());
    recent.insert(recent.begin(), abs);
    if (recent.size() > 10) recent.resize(10);
    if (config_dir.empty()) return;
    std::ofstream f(fs::path(config_dir) / "recent.txt");
    for (const std::string& r : recent) f << r << "\n";
}
void App::clear_recent() {
    recent.clear();
    if (!config_dir.empty()) std::ofstream(fs::path(config_dir) / "recent.txt");
}

bool App::open(const std::string& p_in) {
    // One canonical form for every path the app holds, so library selection and recent files match.
    const std::string p = fs::absolute(p_in).lexically_normal().string();
    std::string err;
    const bool was_project = is_project(doc.path);
    if (!doc.load(p, err)) {
        last_error = err;
        notify(ToastKind::Error, "Could not open preset: " + err, 0);
        return false;
    }
    if (was_project) exp = own_exp;  // a project's export settings end with the project
    if (is_project(p)) {
        own_exp = exp;
        std::ifstream f(p, std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        exp = ExportSettings{};
        exp.out_dir = own_exp.out_dir;
        parse_project(ss.str(), p, exp);
    }
    view.frame_request = true;
    regenerate_now();
    push_recent(p);
    MIMEA_LOG_INFO("opened %s", p.c_str());
    return true;
}

void App::new_document() {
    if (is_project(doc.path)) exp = own_exp;
    doc.reset_to(mimea::Species{}, {"New Mimea preset"}, "");
    view.frame_request = true;
    regenerate_now();
}

bool App::save(const std::string& p_in) {
    const std::string p = fs::absolute(p_in).lexically_normal().string();
    std::string err;
    if (is_project(p) && !is_project(doc.path)) own_exp = exp;
    if (!doc.save(p, err, is_project(p) ? project_block(exp, p) : std::string())) {
        last_error = err;
        notify(ToastKind::Error, "Could not save: " + err, 0);
        return false;
    }
    push_recent(p);
    return true;
}

void App::edited(const std::string& key, double now) {
    doc.commit(key, now);
    regen_at = now + 0.08;  // debounce slider drags; generation is ~5-50 ms
}
void App::undo(double now) {
    if (doc.undo()) regen_at = now;
}
void App::redo(double now) {
    if (doc.redo()) regen_at = now;
}
void App::regenerate_now() {
    requested_serial = gen.request(doc.sp, 4, datasets_dir);
    regen_at = -1;
}

void App::update(double now) {
    if (download.take_finished()) {  // downloaded: use it right away, and remember it
        std::string err;
        const auto p = download.progress();
        if (set_datasets_dir(p.dest, err))
            notify(ToastKind::Success, "Datasets downloaded: " + std::to_string(datasets.textures) + " textures ready", now);
        else
            notify(ToastKind::Error, err, now);
    }
    if (regen_at >= 0 && now >= regen_at) regenerate_now();
    Generator::Result r;
    if (gen.poll(r)) {
        if (!r.error.empty()) {
            last_error = r.error;
            notify(ToastKind::Error, r.error, now);
        } else {
            model = std::move(r.model);
            stats = r.stats;
            checks = evaluate(stats, budget);
            shown_serial = r.serial;
            last_error.clear();
        }
    }
    for (Toast& t : toasts)
        if (t.expires < 0) t.expires = now - t.expires;
    toasts.erase(std::remove_if(toasts.begin(), toasts.end(), [&](const Toast& t) { return now > t.expires; }), toasts.end());
}

std::string human_bytes(uintmax_t b) {
    char s[32];
    if (b < 1024) std::snprintf(s, sizeof s, "%ju B", b);
    else if (b < 1048576) std::snprintf(s, sizeof s, "%.1f KB", double(b) / 1024.0);
    else std::snprintf(s, sizeof s, "%.2f MB", double(b) / 1048576.0);
    return s;
}
std::string human_count(size_t n) {
    char s[32];
    if (n < 1000) std::snprintf(s, sizeof s, "%zu", n);
    else if (n < 1000000) std::snprintf(s, sizeof s, "%.1fk", double(n) / 1000.0);
    else std::snprintf(s, sizeof s, "%.2fM", double(n) / 1e6);
    return s;
}

}  // namespace studio
