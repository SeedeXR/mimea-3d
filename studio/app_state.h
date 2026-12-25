// Mimea Studio application state: document + undo, preset library, async generation, export, budget checks,
// log buffer, toasts. No UI or GL code here, so all of it is unit-testable headless.
#pragma once
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "downloader.h"
#include "log.h"
#include "mimea.h"

namespace studio {

// ---------------------------------------------------------------- library
struct LibraryEntry {
    std::string name;      // preset name (file stem)
    std::string path;      // absolute path to the .species file
    std::string category;  // "Broadleaf Trees", ... (from the first header line "# Category: title")
    std::string title;     // rest of the first header line
    bool catalog = false;  // presets/catalog/
};
struct Library {
    std::vector<LibraryEntry> entries;
    std::vector<std::string> categories;  // sorted, unique
};
Library scan_library(const std::string& presets_dir);

// ---------------------------------------------------------------- logging
struct LogLine {
    mimea::LogLevel level;
    std::string text;
};
class LogBuffer {  // thread-safe ring buffer fed by a mimea log sink
public:
    explicit LogBuffer(size_t cap = 2000) : cap_(cap) {}
    void push(mimea::LogLevel l, const std::string& s);
    std::vector<LogLine> snapshot() const;
    void clear();
    size_t version() const;  // bumps on every push (for auto-scroll)
private:
    mutable std::mutex mu_;
    std::deque<LogLine> lines_;
    size_t cap_, version_ = 0;
};

// ---------------------------------------------------------------- document + undo
class Document {
public:
    mimea::Species sp;
    std::string path;                 // empty = untitled
    std::vector<std::string> header;  // comment lines kept on save
    std::map<std::string, std::vector<std::string>> comments;  // later comments, by the line they belong to
    bool dirty = false;

    Document();
    bool load(const std::string& path, std::string& err);
    // `extra` is appended after the plant (the [project] block of a .mimea file).
    bool save(const std::string& path, std::string& err, const std::string& extra = "");
    void reset_to(const mimea::Species& s, const std::vector<std::string>& hdr, const std::string& p);
    // Record the current state as an undo step. Repeated edits of the same `key` within a short window
    // (one slider drag) collapse into one step.
    void commit(const std::string& key, double now);
    bool undo();
    bool redo();
    bool can_undo() const { return cursor_ > 0; }
    bool can_redo() const { return cursor_ + 1 < int(history_.size()); }
    std::string display_name() const;

private:
    std::vector<std::string> history_;  // species_to_text snapshots
    int cursor_ = 0;
    std::string last_key_;
    double last_time_ = -1;
    void restore(int index);
};

// ---------------------------------------------------------------- stats and budgets
struct Stats {
    std::vector<size_t> tris, verts;
    std::vector<size_t> est_bytes;  // estimated glb bytes per LOD (geometry only)
    double generate_ms = 0;
    float ymin = 0, height = 0, width = 0;
    bool finite = true;
    size_t leaves = 0;
};
Stats compute_stats(const mimea::Model& m, double generate_ms);

struct Budget {
    size_t lod0_max_tris = 150000;
    double max_generate_ms = 500;
    double max_glb_mb = 16;
};
struct Check {
    std::string name, detail;
    bool ok = true;
};
std::vector<Check> evaluate(const Stats& s, const Budget& b);

// ---------------------------------------------------------------- export
struct ExportSettings {
    bool glb = true, usda = false, fbx = false, fbx_ascii = false, obj = false;
    int lods = 4;
    std::string out_dir = "out";
};
// ---- .mimea projects: a plant (same keys as .species) plus a trailing [project] block with the studio's
// export settings. Format 1. The core parser skips [project], so the CLI and MCP read projects too.
constexpr const char* kProjectExt = ".mimea";
constexpr const char* kPresetExt = ".species";
bool is_project(const std::string& path);
bool is_mimea_file(const std::string& path);  // .mimea or .species
std::string project_block(const ExportSettings& es, const std::string& project_path);
void parse_project(const std::string& text, const std::string& project_path, ExportSettings& es);

// ---- datasets: a folder with textures/ (and optionally scans/, traits/, assets/). Accepts the folder
// itself, a parent holding datasets/ or mimea-3d-assets/, or a Hugging Face cache (hub dir, repo dir or
// snapshots dir). Returns the resolved root, or "" when no textures/ folder is found.
std::string datasets_root(const std::string& picked);
struct DatasetInfo {
    std::string root;  // empty: none
    int textures = 0;  // .png/.jpg under textures/
    bool scans = false, traits = false, assets = false;
};
DatasetInfo scan_datasets(const std::string& root);

// RGBA8 PNG/JPG from disk, top row first (UI images: logo, window icons). False when unreadable.
bool load_image(const std::string& path, mimea::Image& out);
// ~/Documents/Mimea/datasets: where the in-app download goes by default (also searched at startup).
std::string default_download_dir();

struct ExportResult {
    bool ok = false;
    std::string error;
    std::vector<std::pair<std::string, uintmax_t>> files;  // path, bytes
    std::vector<std::string> missing;                       // textures the preset names but the datasets folder lacks
    double ms = 0;
};
// Rebuilds the model with texture paths rewritten relative to out_dir, writes the impostor PNG and every
// selected format. Pure function: safe on a worker thread.
ExportResult export_species(const mimea::Species& sp, const ExportSettings& es, const std::string& datasets_dir);

// ---------------------------------------------------------------- async generation (latest request wins)
class Generator {
public:
    struct Result {
        std::shared_ptr<const mimea::Model> model;
        Stats stats;
        uint64_t serial = 0;
        std::string error;
    };
    Generator();
    ~Generator();
    Generator(const Generator&) = delete;
    Generator& operator=(const Generator&) = delete;
    // texture_base: folder the species' texture paths are relative to (datasets), for texture-reading features.
    uint64_t request(const mimea::Species& sp, int lods, const std::string& texture_base = "");  // returns the request serial
    bool poll(Result& out);                                 // newest finished result, if any
    bool busy() const;

private:
    void run();
    mutable std::mutex mu_;
    std::condition_variable cv_;
    bool stop_ = false, has_job_ = false, working_ = false, has_result_ = false;
    mimea::Species job_;
    int job_lods_ = 4;
    std::string job_base_;
    uint64_t serial_ = 0, job_serial_ = 0;
    Result result_;
    std::thread worker_;
};

// ---------------------------------------------------------------- library thumbnails
// Renders a small iso view of each preset (LOD1, CPU render_view) on a worker thread and caches it as PNG
// under cache_dir, keyed by a hash of the preset text + Mimea version (edits and upgrades re-render).
class ThumbnailCache {
public:
    static constexpr int kSize = 96;
    explicit ThumbnailCache(std::string cache_dir);
    ~ThumbnailCache();
    ThumbnailCache(const ThumbnailCache&) = delete;
    ThumbnailCache& operator=(const ThumbnailCache&) = delete;
    void request(const std::vector<LibraryEntry>& entries);  // queue every entry not yet done or queued
    bool pop(std::string& preset_path, mimea::Image& img);    // main thread: next finished thumbnail
    bool idle() const;
    size_t rendered() const { return rendered_; }
    size_t cached() const { return cached_; }

private:
    void run();
    std::string dir_;
    mutable std::mutex mu_;
    std::condition_variable cv_;
    std::deque<std::string> queue_;
    std::deque<std::pair<std::string, mimea::Image>> done_;
    std::vector<std::string> seen_;
    bool stop_ = false, working_ = false;
    size_t rendered_ = 0, cached_ = 0;
    std::thread worker_;
};

// ---------------------------------------------------------------- toasts
enum class ToastKind { Info, Success, Warning, Error };
struct Toast {
    std::string text;
    ToastKind kind;
    double expires;
};

// ---------------------------------------------------------------- application
struct ViewState {
    float yaw = 0.6f, pitch = 0.25f, distance = 20.0f;
    float target[3] = {0, 5, 0};
    int lod = 0;
    bool auto_lod = false, wireframe = false, wind = true, grid = true, show_impostor_bounds = false;
    bool bloom = true;     // glow around emissive parts (costs nothing when nothing glows)
    bool compare = false;  // all LODs side by side
    float beaufort = 4.0f;      // wind force 0..12 (air plants)
    float wind_dir_deg = 0.0f;  // flow direction in the ground plane, from +X toward +Z
    float gustiness = 0.3f;     // 0 steady .. 1 very gusty (peaks ~1.4x the mean at 0.3)
    int sea_state = 1;          // mimea::sea_states() index (underwater plants)
    bool frame_request = true;  // re-frame the camera on the next model
};

struct App {
    std::string presets_dir, datasets_dir, assets_dir;
    std::string config_dir;            // per-user settings; empty = no persistence (tests)
    std::map<std::string, std::string> settings;  // <config>/settings.ini: datasets_dir, ui_scale, ...
    DatasetInfo datasets;              // what datasets_dir holds (textures found, ...)
    int datasets_gen = 0;              // bumps when datasets_dir changes: texture lists and GPU textures reload
    DatasetDownloader download;        // in-app dataset download; on success the app switches to it
    std::vector<std::string> recent;   // most recent first, at most 10
    std::unique_ptr<ThumbnailCache> thumbs;
    Library library;
    Document doc;
    LogBuffer log;
    Generator gen;
    ExportSettings exp, own_exp;  // current; the user's own while a project's settings are active
    Budget budget;
    ViewState view;
    std::shared_ptr<const mimea::Model> model;
    Stats stats;
    std::vector<Check> checks;
    ExportResult last_export;
    std::vector<Toast> toasts;
    std::string last_error;
    uint64_t shown_serial = 0, requested_serial = 0;
    double regen_at = -1;  // scheduled regeneration time (debounce), -1 = none

    App(std::string presets, std::string datasets, std::string assets);
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    bool open(const std::string& path);  // loads and regenerates; toasts on error
    bool save(const std::string& path);
    void new_document();
    void edited(const std::string& key, double now);  // after any parameter change
    void undo(double now);
    void redo(double now);
    void regenerate_now();
    void update(double now);  // poll generator, fire debounced regeneration, expire toasts
    void notify(ToastKind k, const std::string& text, double now, double seconds = 4.0);
    void set_config_dir(const std::string& dir);  // loads recent files, enables the thumbnail cache
    void push_recent(const std::string& path);
    void clear_recent();
    void save_settings() const;
    // Read a setting without creating it (map::operator[] would insert empty keys into settings.ini).
    std::string setting(const std::string& key) const {
        const auto it = settings.find(key);
        return it == settings.end() ? std::string() : it->second;
    }
    // Points the app at a datasets folder (resolved with datasets_root) and remembers it. False + err when
    // the folder has no textures/. remember = false: use it for this session only.
    bool set_datasets_dir(const std::string& picked, std::string& err, bool remember = true);
    bool busy() const { return gen.busy() || regen_at >= 0; }

private:
    int log_sink_ = 0;
};

std::string human_bytes(uintmax_t b);
std::string human_count(size_t n);

}  // namespace studio
