// Headless Mimea Studio tests: state logic + every panel drawn through Dear ImGui's null backend
// (no window, no GPU). An ImGui assertion aborts the process, so a passing run also proves no misuse.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <optional>
#include <thread>

#include "app_state.h"
#include "imgui.h"
#include "imgui_internal.h"  // GImGui: inspect the popup stack between frames
#include "imgui_impl_null.h"
#include "params.h"
#include "theme.h"
#include "ui.h"
#include "icons.h"
#include "widgets.h"

namespace fs = std::filesystem;
using namespace studio;

static int g_fail = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        if (!(c)) {                                                           \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
            ++g_fail;                                                         \
        }                                                                     \
    } while (0)

static const fs::path kRepo = MIMEA_TEST_REPO;  // test binary only, never shipped

// The app stores canonical paths (absolute, lexically normal: backslashes on Windows), so compare files, not spellings.
static bool same_file(const std::string& a, const std::string& b) {
    std::error_code ec;
    return fs::equivalent(a, b, ec);
}

static bool wait_for(App& app, double& t, int max_ms = 10000) {  // drive update() until generation settles
    for (int i = 0; i < max_ms / 5; ++i) {
        t += 0.005;
        app.update(t);
        if (!app.busy() && app.model) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
}

static void test_library() {
    Library lib = scan_library((kRepo / "presets").string());
    CHECK(lib.entries.size() >= 230);
    auto has = [&](const char* c) { return std::find(lib.categories.begin(), lib.categories.end(), c) != lib.categories.end(); };
    CHECK(has("Palms") && has("Succulents") && has("Broadleaf Trees") && has("Coniferous"));
    size_t catalog = 0;
    for (auto& e : lib.entries) catalog += e.catalog;
    CHECK(catalog == 187);
    CHECK(scan_library("/nonexistent/dir").entries.empty());  // logged, no crash
}

static void test_document(const fs::path& tmp) {
    Document d;
    std::string err;
    CHECK(d.load((kRepo / "presets/oak.species").string(), err));
    CHECK(!d.dirty && !d.can_undo());
    const float h0 = d.sp.height;
    d.sp.height = 20;
    d.commit("height", 1.0);
    d.sp.height = 21;
    d.commit("height", 1.2);  // same slider drag: coalesced
    d.sp.leaf_size = 0.5f;
    d.commit("leaf_size", 3.0);
    CHECK(d.dirty && d.can_undo());
    CHECK(d.undo() && d.sp.leaf_size != 0.5f && d.sp.height == 21);
    CHECK(d.undo() && d.sp.height == h0 && !d.can_undo());
    CHECK(d.redo() && d.sp.height == 21);
    const fs::path out = tmp / "edited.species";
    CHECK(d.save(out.string(), err) && !d.dirty);
    Document e;
    CHECK(e.load(out.string(), err) && e.sp.height == 21 && e.header == d.header);
    CHECK(!d.save((tmp / "missing_dir/x.species").string(), err) && !err.empty());
    // Comments below the header survive a save, above the line they were written for.
    std::ofstream(tmp / "notes.species") << "# title\nname = notes\n# measured in the field\nheight = 7\nbark_texture = b.jpg  # mine\n";
    CHECK(d.load((tmp / "notes.species").string(), err) && d.save((tmp / "notes2.species").string(), err));
    std::ifstream f(tmp / "notes2.species");
    std::stringstream ss;
    ss << f.rdbuf();
    CHECK(ss.str().rfind("# title\n", 0) == 0 && ss.str().find("# measured in the field\nheight = 7") != std::string::npos);
    CHECK(ss.str().find("# mine\nbark_texture = b.jpg") != std::string::npos);
}

static void test_generator_and_export(const fs::path& tmp) {
    Generator g;
    std::string err;
    mimea::Species a, b;
    CHECK(mimea::load_species((kRepo / "presets/oak.species").string(), a, err));
    CHECK(mimea::load_species((kRepo / "presets/palm.species").string(), b, err));
    g.request(a, 4);
    const uint64_t last = g.request(b, 4);  // latest wins
    Generator::Result r;
    bool got = false;
    for (int i = 0; i < 2000 && !got; ++i) {
        while (g.poll(r)) got = r.serial == last;
        if (!got) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(got && r.model && r.model->name == "palm" && r.stats.tris.size() == 4);
    const std::vector<Check> checks = evaluate(r.stats, Budget{});
    CHECK(checks.size() == 6);
    bool budget_fail = false;
    for (const Check& c : evaluate(r.stats, Budget{10, 500, 16})) budget_fail |= c.name == "LOD0 triangle budget" && !c.ok;
    CHECK(budget_fail);
    ExportSettings es;
    es.glb = es.usda = es.obj = true;
    es.out_dir = (tmp / "export").string();
    ExportResult x = export_species(a, es, (kRepo / "datasets").string());
    CHECK(x.ok && x.files.size() >= 4);
    for (auto& f : x.files) CHECK(fs::exists(f.first) && f.second > 0);
}

// Fakes for the OS layer: scripted dialog answers, and a renderer that records image uploads.
struct FakeDialogs final : FileDialogs {
    std::optional<std::string> open_path, save_path, folder;
    int calls = 0;
    std::optional<std::string> open_preset(const std::string&) override { ++calls; return open_path; }
    std::optional<std::string> save_preset(const std::string&, const std::string&) override { ++calls; return save_path; }
    std::optional<std::string> pick_folder(const std::string&) override { ++calls; return folder; }
};
struct FakeRenderer final : ViewportRenderer {
    int uploads = 0, models = 0, renders = 0;
    void set_model(const mimea::Model*, const mimea::Species&, const std::string&) override { ++models; }
    ImTextureID render(int, int, const ViewState&, double) override { ++renders; return ImTextureID(0); }
    std::string info() const override { return "fake"; }
    ImTextureID upload_image(const mimea::Image& img) override { return img.rgba.empty() ? ImTextureID(0) : ImTextureID(++uploads); }
};
static FakeRenderer* g_renderer = nullptr;

static void test_recent_and_thumbnails(const fs::path& tmp) {
    const fs::path cfg = tmp / "config";
    fs::create_directories(cfg);
    {
        App app((kRepo / "presets").string(), (kRepo / "datasets").string(), MIMEA_ASSETS_DIR);
        app.set_config_dir(cfg.string());
        CHECK(app.recent.empty());
        CHECK(app.open((kRepo / "presets/palm.species").string()));
        CHECK(app.open((kRepo / "presets/oak.species").string()));
        CHECK(app.recent.size() == 2 && fs::path(app.recent[0]).filename() == "oak.species");
        // Thumbnails: render 3, then a fresh cache instance loads them from disk instead of re-rendering.
        std::vector<LibraryEntry> some(app.library.entries.begin(), app.library.entries.begin() + 3);
        app.thumbs->request(some);
        std::string path;
        mimea::Image img;
        int got = 0;
        for (int i = 0; i < 2000 && got < 3; ++i) {
            while (app.thumbs->pop(path, img)) {
                CHECK(img.width == ThumbnailCache::kSize && !img.rgba.empty());
                ++got;
            }
            if (got < 3) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        CHECK(got == 3 && app.thumbs->rendered() == 3);
    }
    App again((kRepo / "presets").string(), (kRepo / "datasets").string(), MIMEA_ASSETS_DIR);
    again.set_config_dir(cfg.string());
    CHECK(again.recent.size() == 2);  // persisted across sessions
    std::vector<LibraryEntry> some(again.library.entries.begin(), again.library.entries.begin() + 3);
    again.thumbs->request(some);
    std::string path;
    mimea::Image img;
    int got = 0;
    for (int i = 0; i < 2000 && got < 3; ++i) {
        while (again.thumbs->pop(path, img)) ++got;
        if (got < 3) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(got == 3 && again.thumbs->cached() == 3 && again.thumbs->rendered() == 0);
    // A recent entry whose file vanished is dropped on load.
    std::ofstream(cfg / "recent.txt", std::ios::app) << (tmp / "gone.species").string() << "\n";
    App third((kRepo / "presets").string(), (kRepo / "datasets").string(), MIMEA_ASSETS_DIR);
    third.set_config_dir(cfg.string());
    CHECK(third.recent.size() == 2);
    third.clear_recent();
    CHECK(third.recent.empty());
}

static void test_projects_and_datasets(const fs::path& tmp) {
    // .mimea: plant + export settings round trip; output folder stored relative to the project.
    const fs::path proj_dir = tmp / "proj";
    fs::create_directories(proj_dir);
    {
        App app((kRepo / "presets").string(), "", MIMEA_ASSETS_DIR);
        CHECK(app.open((kRepo / "presets/baobab.species").string()));
        app.exp.glb = false, app.exp.usda = true, app.exp.obj = true, app.exp.lods = 3;
        app.exp.out_dir = (proj_dir / "exports").string();
        CHECK(app.save((proj_dir / "my_baobab.mimea").string()));
        std::ifstream f(proj_dir / "my_baobab.mimea");
        std::stringstream ss;
        ss << f.rdbuf();
        CHECK(ss.str().find("[project]") != std::string::npos && ss.str().find("export_dir = exports") != std::string::npos);
        mimea::Species sp;  // the core (CLI, MCP) reads projects as plants
        std::string err;
        CHECK(mimea::load_species((proj_dir / "my_baobab.mimea").string(), sp, err) && sp.name == "baobab");
    }
    fs::rename(proj_dir, tmp / "proj_moved");  // a project folder moves as a unit
    {
        App app((kRepo / "presets").string(), "", MIMEA_ASSETS_DIR);
        CHECK(app.open((tmp / "proj_moved/my_baobab.mimea").string()));
        CHECK(!app.exp.glb && app.exp.usda && app.exp.obj && app.exp.lods == 3);
        CHECK(same_file(fs::path(app.exp.out_dir).parent_path().string(), (tmp / "proj_moved").string()) &&
              fs::path(app.exp.out_dir).filename() == "exports");
        CHECK(app.open((kRepo / "presets/oak.species").string()) && app.exp.glb && app.exp.lods == 4);  // back to the user's own settings
        ExportSettings es;  // '#' is legal in folder names
        parse_project("[project]\nexport_dir = /a/b #2  \nexport_lods = 2 # two\n", (tmp / "x.mimea").string(), es);
        CHECK(fs::path(es.out_dir).filename() == "b #2" && es.lods == 2);
        CHECK(is_mimea_file("A.MIMEA") && is_mimea_file("b.species") && !is_mimea_file("c.txt"));
    }
    // Datasets: the folder itself, a parent with datasets/, a Hugging Face cache (hub, repo, snapshots).
    const fs::path ds = tmp / "ds";
    fs::create_directories(ds / "plain/textures/bark");
    std::ofstream(ds / "plain/textures/bark/a.jpg") << "x";
    fs::create_directories(ds / "parent/datasets/textures");
    const fs::path hub = ds / "hub", repo = hub / "datasets--someone--mimea-3d-assets";
    fs::create_directories(repo / "snapshots/abc123/textures");
    fs::create_directories(ds / "nothing");
    CHECK(datasets_root((ds / "plain").string()) == fs::absolute(ds / "plain").lexically_normal().string());
    CHECK(datasets_root((ds / "parent").string()) == fs::absolute(ds / "parent/datasets").lexically_normal().string());
    const std::string snap = fs::absolute(repo / "snapshots/abc123").lexically_normal().string();
    CHECK(datasets_root(hub.string()) == snap && datasets_root(repo.string()) == snap && datasets_root((repo / "snapshots").string()) == snap);
    CHECK(datasets_root((ds / "nothing").string()).empty() && datasets_root((ds / "missing").string()).empty() && datasets_root("").empty());
    CHECK(scan_datasets(datasets_root((ds / "plain").string())).textures == 1);
    // Choosing a folder is remembered in settings.ini across sessions.
    const fs::path cfg = tmp / "cfg_ds";
    fs::create_directories(cfg);
    {
        App app((kRepo / "presets").string(), "", MIMEA_ASSETS_DIR);
        app.set_config_dir(cfg.string());
        std::string err;
        CHECK(!app.set_datasets_dir((ds / "nothing").string(), err) && !err.empty() && app.datasets.root.empty());
        const int gen = app.datasets_gen;
        CHECK(app.set_datasets_dir((ds / "parent").string(), err) && app.datasets_gen == gen + 1);
    }
    App again((kRepo / "presets").string(), "", MIMEA_ASSETS_DIR);
    again.set_config_dir(cfg.string());
    CHECK(again.setting("datasets_dir") == fs::absolute(ds / "parent/datasets").lexically_normal().string());
    CHECK(again.setting("not_set").empty() && again.settings.count("not_set") == 0);  // reading never inserts
}

static std::string file_url(const fs::path& p) {  // file:///C:/... on Windows, file:///tmp/... elsewhere
    std::string g = fs::absolute(p).generic_string();
    return "file://" + std::string(g.rfind('/', 0) == 0 ? "" : "/") + g;
}

static void test_download(const fs::path& tmp) {
    // Parser: files only, nested objects ignored, escapes handled.
    const std::string json = R"([{"type":"directory","oid":"x","size":0,"path":"textures/bark"},
        {"type":"file","oid":"a","size":1541940,"lfs":{"oid":"sha","size":1541940,"pointerSize":132},"path":"textures/bark/A b.jpg"},
        {"type":"file","size":12,"path":"traits\/t.csv","xetHash":"h"}])";
    const auto files = parse_hf_tree(json);
    CHECK(files.size() == 2 && files[0].path == "textures/bark/A b.jpg" && files[0].size == 1541940 && files[1].path == "traits/t.csv");
    CHECK(url_path("textures/bark/A b.jpg") == "textures/bark/A%20b.jpg");
    CHECK(parse_hf_tree("").empty() && parse_hf_tree("[]").empty() && parse_hf_tree("{\"error\":\"x\"}").empty());

    // End to end with the real curl over file:// URLs: a fake dataset repo with a listing per folder.
    const fs::path repo = tmp / "fake_hf", api = tmp / "fake_api", dest = tmp / "downloaded";
    fs::create_directories(repo / "textures/bark");
    fs::create_directories(repo / "traits");
    fs::create_directories(api);
    std::ofstream(repo / "textures/bark/a b.jpg", std::ios::binary) << std::string(70000, 'x');
    std::ofstream(repo / "textures/leaf.png", std::ios::binary) << "leafdata";
    std::ofstream(repo / "traits/t.csv", std::ios::binary) << "h,w\n1,2\n";
    std::ofstream(api / "textures.json") << R"([{"type":"file","size":70000,"path":"textures/bark/a b.jpg"},{"type":"file","size":8,"path":"textures/leaf.png"}])";
    std::ofstream(api / "traits.json") << R"([{"type":"file","size":8,"path":"traits/t.csv"}])";
    DatasetDownloader::Config c;
    c.list_prefix = file_url(api) + "/";
    c.list_suffix = ".json";
    c.file_base = file_url(repo) + "/";
    c.dest = dest.string();
    c.groups = {"textures", "traits"};
    auto run = [&](DatasetDownloader& d) {
        d.start(c);
        for (int i = 0; i < 2000 && d.running(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        return d.progress();
    };
    {
        DatasetDownloader d;
        const auto p = run(d);
        CHECK(p.state == DatasetDownloader::State::Done && p.files_total == 3 && p.files_done == 3 && p.bytes_done == 70016);
        CHECK(d.take_finished() && !d.take_finished());
        CHECK(fs::file_size(dest / "textures/bark/a b.jpg") == 70000 && fs::exists(dest / "traits/t.csv"));
        CHECK(!fs::exists(dest / ".mimea-download") && !fs::exists(dest / "textures/leaf.png.part"));
        CHECK(datasets_root(dest.string()) == fs::absolute(dest).lexically_normal().string());  // picked up as a dataset
    }
    {
        DatasetDownloader d;  // second run: everything already complete, nothing fetched
        const auto p = run(d);
        CHECK(p.state == DatasetDownloader::State::Done && p.files_skipped == 3);
    }
    {
        fs::remove(dest / "traits/t.csv");  // a size mismatch on the server side is reported, not accepted
        std::ofstream(api / "traits.json") << R"([{"type":"file","size":999,"path":"traits/t.csv"}])";
        DatasetDownloader d;
        const auto p = run(d);
        CHECK(p.state == DatasetDownloader::State::Failed && p.error.find("expected 999") != std::string::npos && !fs::exists(dest / "traits/t.csv"));
    }
    {
        std::ofstream(api / "traits.json") << R"([{"type":"file","size":8,"path":"traits/../../evil.csv"}])";
        DatasetDownloader d;
        const auto p = run(d);
        CHECK(p.state == DatasetDownloader::State::Failed && p.error.find("unsafe path") != std::string::npos);
    }
    {
        // Listing failure is an error even though curl 8.14 exits 0 here (--retry + file://), and a stale
        // listing from the previous run must not be reused.
        c.list_prefix = file_url(tmp / "no_such_api") + "/";
        DatasetDownloader d;
        const auto p = run(d);
        CHECK(p.state == DatasetDownloader::State::Failed && p.error.find("listing") != std::string::npos);
    }
}

static void frame(App& app, UiState& ui, double& t) {
    ImGui_ImplNullPlatform_NewFrame();
    ImGui_ImplNullRender_NewFrame();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(1600, 900);
    io.DeltaTime = 1.0f / 60.0f;
    t += 1.0 / 60.0;
    app.update(t);
    ImGui::NewFrame();
    draw_ui(app, ui, g_renderer, t);
    ImGui::Render();
}

static void key(ImGuiKey k, bool ctrl, bool shift = false) {
    ImGuiIO& io = ImGui::GetIO();
    if (ctrl) io.AddKeyEvent(ImGuiMod_Ctrl, true);
    if (shift) io.AddKeyEvent(ImGuiMod_Shift, true);
    io.AddKeyEvent(k, true);
}
static void release(ImGuiKey k) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddKeyEvent(k, false);
    io.AddKeyEvent(ImGuiMod_Ctrl, false);
    io.AddKeyEvent(ImGuiMod_Shift, false);
}

// Components (widgets.h): real clicks through ImGui's input queue, one window, no App.
static void test_widgets() {
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui_ImplNullPlatform_Init();
    ImGui_ImplNullRender_Init();
    apply_theme(1.0f);
    load_fonts(MIMEA_ASSETS_DIR, 15.0f);
    bool box = false, toggle = false, sec_open = false, tree_open = false;
    float f = 0.5f;
    int pick = 0;
    ImVec2 at[4];  // centres of: checkbox, section header, tree header, menu toggle
    auto run = [&](ImVec2 mouse, bool down) {
        ImGui_ImplNullPlatform_NewFrame();
        ImGui_ImplNullRender_NewFrame();
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(800, 600);
        io.DeltaTime = 1.0f / 60.0f;
        io.AddMousePosEvent(mouse.x, mouse.y);
        io.AddMouseButtonEvent(0, down);
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2(800, 600));
        ImGui::Begin("w", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
        auto centre = [] { const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(); return ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f); };
        w::checkbox("Check me", &box);
        at[0] = centre();
        sec_open = w::section(ICON_LEAF, "Leaves", false);
        at[1] = centre();
        tree_open = w::tree_header("Palms  (3)###palms", false, false);
        at[2] = centre();
        w::slider_float("##f", &f, 0.0f, 1.0f);
        const char* items[] = {"a", "b"};
        w::combo("##c", &pick, items, 2);
        w::menu_toggle("Grid", "G", &toggle);  // outside a menu it is a plain selectable row: enough to test the toggle
        at[3] = centre();
        ImGui::End();
        ImGui::Render();
    };
    auto click = [&](int i) {
        const ImVec2 p = at[i];
        run(p, false);
        run(p, true);
        run(p, false);
    };
    run(ImVec2(-1, -1), false);
    run(ImVec2(-1, -1), false);
    CHECK(!box && !sec_open && !tree_open);
    click(0);
    CHECK(box);
    click(0);
    CHECK(!box);
    click(1);
    CHECK(sec_open);
    run(ImVec2(-1, -1), false);
    CHECK(sec_open);  // state persists in window storage across frames
    click(2);
    CHECK(tree_open);
    click(3);
    CHECK(toggle);
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
}

// Fonts missing (offline build, failed download): the studio must still start and draw.
static void test_font_fallback(const fs::path& tmp) {
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    // As on Linux/Windows: with macOS behaviours ImGui assumes Retina at load time and the bug stays hidden.
    ImGui::GetIO().ConfigMacOSXBehaviors = false;
    ImGui_ImplNullPlatform_Init();
    ImGui_ImplNullRender_Init();
    apply_theme(1.0f);
    const Fonts f = load_fonts((tmp / "no_fonts_here").string(), 15.0f);
    CHECK(!f.inter_loaded && !f.icons_loaded && f.ui && f.mono);
    for (int i = 0; i < 4; ++i) {  // ImGui re-checks its default-font choice on frame 2
        ImGui_ImplNullPlatform_NewFrame();
        ImGui_ImplNullRender_NewFrame();
        ImGui::GetIO().DisplaySize = ImVec2(640, 480);
        ImGui::NewFrame();
        ImGui::Begin("fallback");
        ImGui::TextUnformatted("Mimea");
        ImGui::PushFont(f.mono, 0.0f);
        ImGui::TextUnformatted("console");
        ImGui::PopFont();
        ImGui::End();
        ImGui::Render();
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
}

static void test_ui_headless(const fs::path& tmp) {
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    ImGui::GetIO().ConfigMacOSXBehaviors = false;  // deterministic: Ctrl means Ctrl on every OS
    ImGui_ImplNullPlatform_Init();
    ImGui_ImplNullRender_Init();
    apply_theme(1.0f);
    UiState ui;
    FakeDialogs dialogs;
    FakeRenderer renderer;
    g_renderer = &renderer;
    ui.dialogs = &dialogs;
    ui.fonts = load_fonts(MIMEA_ASSETS_DIR, 15.0f);
    CHECK(ui.fonts.inter_loaded && ui.fonts.icons_loaded);
    double t = 1.0;
    {
        App app((kRepo / "presets").string(), (kRepo / "datasets").string(), MIMEA_ASSETS_DIR);
        app.exp.out_dir = (tmp / "ui_export").string();
        CHECK(app.open((kRepo / "presets/oak.species").string()));
        CHECK(wait_for(app, t));
        for (int i = 0; i < 5; ++i) frame(app, ui, t);
        // Every panel and dialog, one after another.
        ui.library_filter = "palm";
        ui.library_scope = 2;
        for (int i = 0; i < 3; ++i) frame(app, ui, t);
        ui.library_filter.clear();
        ui.library_scope = 0;
        auto escape = [&] {  // every dialog closes with Escape, like a user would
            key(ImGuiKey_Escape, false);
            frame(app, ui, t);
            release(ImGuiKey_Escape);
            frame(app, ui, t);
            CHECK(GImGui->OpenPopupStack.Size == 0);  // read state; ImGui queries are invalid between frames
        };
        ui.show_about = true;
        for (int i = 0; i < 3; ++i) frame(app, ui, t);
        escape();
        ui.show_shortcuts = true;
        frame(app, ui, t);
        escape();
        ui.show_prefs = true;
        frame(app, ui, t);
        escape();
        ui.open_save_as = true;
        ui.save_as_path = (tmp / "ui_saved.species").string();
        frame(app, ui, t);
        escape();
        // Ctrl+S saves in place. Point the document at a temp file first: a test must never touch presets/.
        app.doc.path = (tmp / "ui_saved.species").string();
        app.doc.dirty = true;
        key(ImGuiKey_S, true);
        frame(app, ui, t);
        release(ImGuiKey_S);
        frame(app, ui, t);
        CHECK(fs::exists(tmp / "ui_saved.species") && !app.doc.dirty);
        // Edit -> regenerate -> undo through the real shortcut path.
        const float h = app.doc.sp.height;
        app.doc.sp.height = h * 1.5f;
        app.edited("height", t);
        CHECK(wait_for(app, t) && app.doc.dirty);
        key(ImGuiKey_Z, true);
        frame(app, ui, t);
        release(ImGuiKey_Z);
        frame(app, ui, t);
        CHECK(app.doc.sp.height == h);
        // Ctrl+E exports asynchronously; the toast + Inspect "Last export" appear when it lands.
        key(ImGuiKey_E, true);
        frame(app, ui, t);
        release(ImGuiKey_E);
        for (int i = 0; i < 600 && (ui.exporting || app.last_export.files.empty()); ++i) {
            frame(app, ui, t);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        CHECK(app.last_export.ok && !app.last_export.files.empty());
        for (auto& f : app.last_export.files) CHECK(fs::file_size(f.first) > 0);
        // Native dialogs (faked): Ctrl+O opens the chosen preset, Ctrl+Shift+S saves to the chosen path.
        dialogs.open_path = (kRepo / "presets/palm.species").string();
        CHECK(app.doc.dirty);  // the undo above left unsaved changes
        key(ImGuiKey_O, true);
        frame(app, ui, t);
        release(ImGuiKey_O);
        frame(app, ui, t);
        CHECK(ui.pending_open == *dialogs.open_path && GImGui->OpenPopupStack.Size == 1);  // "Discard changes?" guards the edit
        escape();
        CHECK(ui.pending_open.empty() && app.doc.sp.name == "oak");  // Escape = cancel: nothing lost
        app.doc.dirty = false;
        key(ImGuiKey_O, true);
        frame(app, ui, t);
        release(ImGuiKey_O);
        CHECK(wait_for(app, t) && app.doc.sp.name == "palm" && same_file(app.doc.path, *dialogs.open_path));
        dialogs.save_path = (tmp / "via_dialog").string();  // no extension: the UI adds .species
        key(ImGuiKey_S, true, true);
        frame(app, ui, t);
        release(ImGuiKey_S);
        frame(app, ui, t);
        CHECK(fs::exists(tmp / "via_dialog.species") && same_file(app.doc.path, (tmp / "via_dialog.species").string()));
        dialogs.open_path.reset();  // cancel: nothing changes
        key(ImGuiKey_O, true);
        frame(app, ui, t);
        release(ImGuiKey_O);
        CHECK(same_file(app.doc.path, (tmp / "via_dialog.species").string()));
        // Library: grid view with thumbnails uploaded through the renderer.
        app.set_config_dir((tmp / "ui_config").string());
        ui.library_grid = true;
        for (int i = 0; i < 400 && renderer.uploads < 20; ++i) {
            frame(app, ui, t);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        CHECK(renderer.uploads >= 20);
        ui.library_grid = false;
        frame(app, ui, t);
        // Compare all LODs side by side.
        app.view.compare = true;
        frame(app, ui, t);
        app.view.compare = false;
        // Viewport overlays: every LOD, auto LOD, wireframe; console with filters.
        for (int l = 0; l < 4; ++l) app.view.lod = l, frame(app, ui, t);
        app.view.auto_lod = true;
        app.view.distance = 500;
        frame(app, ui, t);
        CHECK(app.view.lod == 3);  // far away: billboard
        ui.console_filter = "export";
        frame(app, ui, t);
        // Error path: a broken preset raises an error toast and keeps the previous model.
        const fs::path bad = tmp / "bad.species";
        std::ofstream(bad) << "height = -1\n";
        CHECK(!app.open(bad.string()) && !app.last_error.empty() && app.model);
        for (int i = 0; i < 3; ++i) frame(app, ui, t);
        // Catalog preset with fruit, flowers and spray textures renders through all panels.
        CHECK(app.open((kRepo / "presets/catalog/royal_poinciana.species").string()) && wait_for(app, t));
        for (int i = 0; i < 3; ++i) frame(app, ui, t);
        ui.reset_layout = true;
        frame(app, ui, t);
    }
    ImGui_ImplNullRender_Shutdown();
    ImGui_ImplNullPlatform_Shutdown();
    ImGui::DestroyContext();
}

int main() {
    const fs::path tmp = fs::temp_directory_path() / "mimea_studio_tests";
    fs::remove_all(tmp);
    fs::create_directories(tmp);
    mimea::set_log_level(mimea::LogLevel::Warn);
    test_library();
    test_document(tmp);
    test_generator_and_export(tmp);
    test_recent_and_thumbnails(tmp);
    test_projects_and_datasets(tmp);
    test_download(tmp);
    test_widgets();
    test_font_fallback(tmp);
    test_ui_headless(tmp);
    std::printf(g_fail ? "%d studio check(s) FAILED\n" : "all studio checks passed\n", g_fail);
    return g_fail ? 1 : 0;
}
