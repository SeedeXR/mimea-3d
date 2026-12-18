// Mimea Studio application state: document + undo, preset library, async generation, export, budget checks,
// log buffer, toasts. No UI or GL code here, so all of it is unit-testable headless.
#pragma once
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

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
    bool dirty = false;

    Document();
    bool load(const std::string& path, std::string& err);
    bool save(const std::string& path, std::string& err);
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
struct ExportResult {
    bool ok = false;
    std::string error;
    std::vector<std::pair<std::string, uintmax_t>> files;  // path, bytes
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
    uint64_t request(const mimea::Species& sp, int lods);  // returns the request serial
    bool poll(Result& out);                                 // newest finished result, if any
    bool busy() const;

private:
    void run();
    mutable std::mutex mu_;
    std::condition_variable cv_;
    bool stop_ = false, has_job_ = false, working_ = false, has_result_ = false;
    mimea::Species job_;
    int job_lods_ = 4;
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
    bool compare = false;  // all LODs side by side
    float wind_strength = 0.6f;
    bool frame_request = true;  // re-frame the camera on the next model
};

struct App {
    std::string presets_dir, datasets_dir, assets_dir;
    std::string config_dir;            // per-user settings; empty = no persistence (tests)
    std::vector<std::string> recent;   // most recent first, at most 10
    std::unique_ptr<ThumbnailCache> thumbs;
    Library library;
    Document doc;
    LogBuffer log;
    Generator gen;
    ExportSettings exp;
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
    void edited(const std::string& key, double now);  // after any parameter change
    void undo(double now);
    void redo(double now);
    void regenerate_now();
    void update(double now);  // poll generator, fire debounced regeneration, expire toasts
    void notify(ToastKind k, const std::string& text, double now, double seconds = 4.0);
    void set_config_dir(const std::string& dir);  // loads recent files, enables the thumbnail cache
    void push_recent(const std::string& path);
    void clear_recent();
    bool busy() const { return gen.busy() || regen_at >= 0; }

private:
    int log_sink_ = 0;
};

std::string human_bytes(uintmax_t b);
std::string human_count(size_t n);

}  // namespace studio
