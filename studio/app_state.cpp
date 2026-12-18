#include "app_state.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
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
    history_ = {mimea::species_to_text(sp)};
    cursor_ = 0;
    last_key_.clear();
}

bool Document::load(const std::string& p, std::string& err) {
    mimea::Species s;
    if (!mimea::load_species(p, s, err)) return false;
    std::vector<std::string> hdr;
    std::ifstream f(p);
    for (std::string line; std::getline(f, line) && line.rfind("#", 0) == 0;)
        hdr.push_back(line.size() > 1 && line[1] == ' ' ? line.substr(2) : line.substr(1));
    reset_to(s, hdr, p);
    return true;
}

bool Document::save(const std::string& p, std::string& err) {
    const std::string text = mimea::species_to_text(sp, header);
    mimea::Species check;  // never write a file we cannot read back
    if (!mimea::parse_species(text, check, err)) return err = "internal: serialized preset does not parse: " + err, false;
    const std::string tmp = p + ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary);
        if (!(f << text)) return err = "cannot write " + tmp, false;
    }
    std::error_code ec;
    fs::rename(tmp, p, ec);  // atomic replace: a crash never leaves a half-written preset
    if (ec) return err = "cannot replace " + p + ": " + ec.message(), false;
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
ExportResult export_species(const mimea::Species& in, const ExportSettings& es, const std::string& datasets_dir) {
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
    for (std::string* t : {&sp.bark_texture, &sp.leaf_texture, &sp.flower_texture, &sp.bark_normal, &sp.bark_roughness})
        if (!t->empty()) *t = root + *t;
    const mimea::Model m = mimea::build_model(sp, std::clamp(es.lods, 1, 4));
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
uint64_t Generator::request(const mimea::Species& sp, int lods) {
    std::lock_guard<std::mutex> g(mu_);
    job_ = sp;  // replaces any queued job: latest request wins
    job_lods_ = lods;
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
    return has_job_ || working_;
}
void Generator::run() {
    for (;;) {
        mimea::Species sp;
        int lods;
        uint64_t serial;
        {
            std::unique_lock<std::mutex> lk(mu_);
            cv_.wait(lk, [&] { return stop_ || has_job_; });
            if (stop_) return;
            sp = job_, lods = job_lods_, serial = job_serial_;
            has_job_ = false;
            working_ = true;
        }
        Result r;
        r.serial = serial;
        try {
            const auto t0 = std::chrono::steady_clock::now();
            auto m = std::make_shared<mimea::Model>(mimea::build_model(sp, lods));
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
    std::ifstream f(fs::path(dir) / "recent.txt");
    for (std::string line; std::getline(f, line);)
        if (!line.empty() && fs::exists(line) && recent.size() < 10) recent.push_back(line);
    thumbs = std::make_unique<ThumbnailCache>((fs::path(dir) / "thumbnails").string());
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
    if (!doc.load(p, err)) {
        last_error = err;
        notify(ToastKind::Error, "Could not open preset: " + err, 0);
        return false;
    }
    view.frame_request = true;
    regenerate_now();
    push_recent(p);
    MIMEA_LOG_INFO("opened %s", p.c_str());
    return true;
}

bool App::save(const std::string& p) {
    std::string err;
    if (!doc.save(p, err)) {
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
    requested_serial = gen.request(doc.sp, 4);
    regen_at = -1;
}

void App::update(double now) {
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
