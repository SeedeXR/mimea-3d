// Mimea Studio entry point: GLFW window + OpenGL 3.3 context, Dear ImGui (docking) frame loop.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#define GLAD_GL_IMPLEMENTATION
#include <glad/gl.h>
#if defined(_WIN32)
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif
#include <GLFW/glfw3.h>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "log.h"
#include "mimea.h"
#include "mimea_version.h"
#include "theme.h"
#include "ui.h"
#include "app_state.h"
#include "dialogs_native.h"
#include "platform.h"
#include "viewport.h"

namespace fs = std::filesystem;

namespace {
std::vector<std::string> g_dropped;

std::string config_dir() {  // per-user settings: layout (imgui.ini) and log file
#if defined(_WIN32)
    const char* base = std::getenv("APPDATA");
    fs::path p = base ? fs::path(base) / "Mimea" : fs::path(".mimea");
#elif defined(__APPLE__)
    const char* home = std::getenv("HOME");
    fs::path p = home ? fs::path(home) / "Library/Application Support/Mimea" : fs::path(".mimea");
#else
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    const char* home = std::getenv("HOME");
    fs::path p = xdg ? fs::path(xdg) / "mimea" : home ? fs::path(home) / ".config/mimea" : fs::path(".mimea");
#endif
    std::error_code ec;
    fs::create_directories(p, ec);
    return p.string();
}

// The running executable, independent of argv[0] (which is just "mimea-studio" when launched from PATH
// or a .desktop file).
fs::path executable_path(const char* argv0) {
#if defined(_WIN32)
    wchar_t buf[32768];
    const DWORD n = GetModuleFileNameW(nullptr, buf, DWORD(std::size(buf)));
    if (n > 0 && n < std::size(buf)) return fs::path(std::wstring(buf, n));
#elif defined(__APPLE__)
    char buf[4096];
    uint32_t size = sizeof buf;
    if (_NSGetExecutablePath(buf, &size) == 0) return fs::weakly_canonical(buf);
#else
    std::error_code ec;
    if (fs::path p = fs::read_symlink("/proc/self/exe", ec); !ec) return p;
#endif
    return fs::absolute(argv0);
}

std::string first_existing(const std::vector<fs::path>& c) {
    for (const fs::path& p : c)
        if (fs::exists(p)) return fs::absolute(p).lexically_normal().string();
    return c.empty() ? "" : c.front().string();
}

// Read-only resources (fonts, icons, presets, bundled datasets) for every layout Mimea ships in:
// macOS bundle (Contents/MacOS -> Contents/Resources), installed prefix (bin -> share/mimea),
// portable folder (next to the exe), and the build tree (MIMEA_REPO_DIR last, for development).
std::vector<fs::path> resource_dirs(const fs::path& exe_dir) {
    return {exe_dir / "../Resources", exe_dir / "../share/mimea", exe_dir};
}

std::string home_dir() {
#if defined(_WIN32)
    const char* h = std::getenv("USERPROFILE");
#else
    const char* h = std::getenv("HOME");
#endif
    return h ? h : fs::current_path().string();
}

// Datasets: first folder that holds textures/. Order: saved choice, MIMEA_DATASETS, bundled copy,
// build tree, ~/Documents/Mimea/datasets, Hugging Face cache (hf download without --local-dir).
std::string find_datasets(const std::string& saved, const fs::path& exe_dir) {
    std::vector<std::string> c{saved};
    if (const char* e = std::getenv("MIMEA_DATASETS")) c.push_back(e);
    for (const fs::path& r : resource_dirs(exe_dir)) c.push_back((r / "datasets").string());
    if (*MIMEA_REPO_DIR) c.push_back((fs::path(MIMEA_REPO_DIR) / "datasets").string());
    const std::string h = home_dir();
    const char* home = h.c_str();
    if (home) c.push_back((fs::path(home) / "Documents/Mimea/datasets").string());
    if (const char* h = std::getenv("HF_HUB_CACHE")) c.push_back(h);
    if (const char* h = std::getenv("HF_HOME")) c.push_back((fs::path(h) / "hub").string());
    if (home) c.push_back((fs::path(home) / ".cache/huggingface/hub").string());
    for (const std::string& p : c)
        if (std::string r = studio::datasets_root(p); !r.empty()) return r;
    return "";
}

void set_window_icon(GLFWwindow* win, const std::string& assets_dir) {
#if defined(__APPLE__)
    studio::mac_set_dock_icon((fs::path(assets_dir) / "mimea-256.png").string());  // unbundled dev runs
    (void)win;
#else
    std::vector<mimea::Image> imgs;
    for (int s : {16, 32, 48, 256}) {
        mimea::Image im;
        if (studio::load_image((fs::path(assets_dir) / ("mimea-" + std::to_string(s) + ".png")).string(), im)) imgs.push_back(std::move(im));
    }
    std::vector<GLFWimage> g;
    for (mimea::Image& im : imgs) g.push_back({im.width, im.height, im.rgba.data()});
    if (!g.empty()) glfwSetWindowIcon(win, int(g.size()), g.data());
#endif
}

int usage(int code) {
    std::fprintf(code ? stderr : stdout,
                 "Mimea Studio %s\nusage: mimea_studio [project.mimea | preset.species] [--presets DIR] [--datasets DIR] [--log-level L]\n"
                 "                    [--log-file PATH] [--frames N] [--screenshot out.png]\n"
                 "  --frames N          run N frames and exit (smoke test)\n"
                 "  --screenshot PATH   save the window as PNG after the last frame (needs --frames)\n"
                 "  --library-grid      start with the thumbnail grid    --compare   start comparing LODs\n"
                 "  --beaufort N        wind force 0..12    --sea N   sea state 0..3    --wind-dir DEG   flow direction\n",
                 MIMEA_VERSION);
    return code;
}
}  // namespace

int main(int argc, char** argv) {
    std::string preset, presets_dir, datasets_dir, screenshot, log_file;
    int frames = -1;
    bool start_grid = false, start_compare = false;
    float arg_bft = -1, arg_dir = -1;
    int arg_sea = -1;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        const char* v = nullptr;
        if (a == "-h" || a == "--help") return usage(0);
        if (a == "--presets" && (v = next())) presets_dir = v;
        else if (a == "--datasets" && (v = next())) datasets_dir = v;
        else if (a == "--frames" && (v = next())) frames = std::atoi(v);
        else if (a == "--screenshot" && (v = next())) screenshot = v;
        else if (a == "--log-file" && (v = next())) log_file = v;
        else if (a == "--library-grid") start_grid = true;
        else if (a == "--beaufort" && (v = next())) arg_bft = std::clamp(std::strtof(v, nullptr), 0.0f, 12.0f);
        else if (a == "--sea" && (v = next())) arg_sea = std::max(0, std::atoi(v));
        else if (a == "--wind-dir" && (v = next())) arg_dir = std::strtof(v, nullptr);
        else if (a == "--compare") start_compare = true;
        else if (a == "--log-level" && (v = next())) {
            mimea::LogLevel l;
            if (!mimea::parse_log_level(v, l)) return std::fprintf(stderr, "error: bad --log-level %s\n", v), 2;
            mimea::set_log_level(l);
        } else if (!a.empty() && a[0] != '-' && preset.empty()) preset = a;
        else return std::fprintf(stderr, "error: bad argument %s\n", a.c_str()), usage(2);
    }
    // Relative arguments are relative to where the user ran the command: make them absolute now, before
    // anything (GLFW, Finder launches) can change the working directory.
    for (std::string* p : {&preset, &presets_dir, &datasets_dir, &screenshot, &log_file})
        if (!p->empty()) *p = fs::absolute(*p).lexically_normal().string();
    if (mimea::log_level() > mimea::LogLevel::Info) mimea::set_log_level(mimea::LogLevel::Info);  // the console shows info
    const std::string cfg = config_dir();
    std::string err;
    if (!mimea::set_log_file(log_file.empty() ? (fs::path(cfg) / "studio.log").string() : log_file, err)) std::fprintf(stderr, "warning: %s\n", err.c_str());
    MIMEA_LOG_INFO("Mimea Studio %s starting (config %s)", MIMEA_VERSION, cfg.c_str());

    const fs::path exe_dir = executable_path(argv[0]).parent_path();
    std::vector<fs::path> presets_c, assets_c;
    for (const fs::path& r : resource_dirs(exe_dir)) presets_c.push_back(r / "presets"), assets_c.push_back(r / "studio_assets");
    if (*MIMEA_REPO_DIR) presets_c.push_back(fs::path(MIMEA_REPO_DIR) / "presets");
    if (presets_dir.empty()) presets_dir = first_existing(presets_c);
    const std::string assets_dir = first_existing(assets_c);
    MIMEA_LOG_INFO("resources: presets %s, assets %s", presets_dir.c_str(), assets_dir.c_str());

    studio::mac_install_open_handler(&g_dropped);  // Finder double-click on .mimea, before glfwInit

    glfwSetErrorCallback([](int code, const char* desc) { MIMEA_LOG_ERROR("GLFW %d: %s", code, desc); });
    glfwInitHint(GLFW_COCOA_CHDIR_RESOURCES, GLFW_FALSE);  // keep the working directory (GLFW's default moves it into the bundle)
    if (!glfwInit()) return std::fprintf(stderr, "error: GLFW init failed (no display?)\n"), 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
    glfwWindowHintString(GLFW_X11_CLASS_NAME, "mimea");  // matches StartupWMClass in mimea.desktop (taskbar icon)
    glfwWindowHintString(GLFW_X11_INSTANCE_NAME, "mimea");
    GLFWwindow* win = glfwCreateWindow(1600, 960, "Mimea Studio", nullptr, nullptr);
    if (!win) return glfwTerminate(), std::fprintf(stderr, "error: cannot create an OpenGL 3.3 window\n"), 1;
    set_window_icon(win, assets_dir);
    glfwMakeContextCurrent(win);
    glfwSwapInterval(1);
    if (!gladLoadGL(glfwGetProcAddress)) return glfwTerminate(), std::fprintf(stderr, "error: OpenGL loader failed\n"), 1;
    glfwSetDropCallback(win, [](GLFWwindow*, int n, const char** paths) {
        for (int i = 0; i < n; ++i) g_dropped.push_back(paths[i]);
    });

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_DockingEnable;
    static const std::string ini = (fs::path(cfg) / "studio_layout.ini").string();
    io.IniFilename = ini.c_str();
    float xs = 1, ys = 1;
    glfwGetWindowContentScale(win, &xs, &ys);
#if defined(__APPLE__)
    xs = 1;  // macOS reports Retina via the framebuffer scale; ImGui coordinates stay in points
#endif
    studio::apply_theme(xs);
    ImGui::GetStyle().FontScaleDpi = xs;
    studio::UiState ui;
    ui.fonts = studio::load_fonts(assets_dir, 15.0f);
    ImGui_ImplGlfw_InitForOpenGL(win, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    studio::GlViewport viewport;
    if (!viewport.init(err)) {
        MIMEA_LOG_ERROR("viewport disabled: %s", err.c_str());
    }
    studio::NativeDialogs dialogs;  // after the window exists (macOS needs NSApplication)
    ui.dialogs = dialogs.ok() ? &dialogs : nullptr;
    {
        mimea::Image logo;
        if (studio::load_image((fs::path(assets_dir) / "mimea-128.png").string(), logo)) ui.logo = viewport.upload_image(logo);
    }
    int rc = 0;
    try {
        studio::App app(presets_dir, "", assets_dir);
        app.set_config_dir(cfg);  // recent files, thumbnail cache, settings.ini
        // Datasets: --datasets, else the remembered folder, else auto-discovery (see find_datasets).
        const std::string found = datasets_dir.empty() ? find_datasets(app.setting("datasets_dir"), exe_dir) : datasets_dir;
        if (!found.empty() && !app.set_datasets_dir(found, err, false)) MIMEA_LOG_WARN("%s", err.c_str());
        if (app.datasets.root.empty() && app.setting("datasets_prompt") != "off" && frames < 0) ui.show_datasets = true;
        if (float s = std::strtof(app.setting("ui_scale").c_str(), nullptr); s >= 0.75f && s <= 2.0f) ui.ui_scale = s, ImGui::GetStyle().FontScaleMain = s;
        if (const std::string b = app.setting("beaufort"); !b.empty()) app.view.beaufort = std::clamp(std::round(std::strtof(b.c_str(), nullptr)), 0.0f, 12.0f);
        if (arg_bft >= 0) app.view.beaufort = arg_bft;
        if (arg_sea >= 0) app.view.sea_state = arg_sea;
        if (arg_dir >= 0) app.view.wind_dir_deg = arg_dir;
        ui.library_grid = start_grid;
        app.view.compare = start_compare;
        // Exports default to the user's documents: an app started from Finder/Explorer has no useful working
        // directory (often "/"), and installed app folders are read-only.
        app.exp.out_dir = (fs::path(home_dir()) / "Documents" / "Mimea" / "out").string();
        if (preset.empty()) preset = (fs::path(presets_dir) / "oak.species").string();
        std::error_code ec;
        if (fs::exists(preset, ec)) app.open(preset);
        double last = glfwGetTime();
        int frame = 0;
        while (true) {
            if (glfwWindowShouldClose(win) || ui.want_quit) {
                if (app.doc.dirty && !ui.quit_confirmed) {  // ask before losing work
                    glfwSetWindowShouldClose(win, GLFW_FALSE);
                    ui.want_quit = false;
                    ui.pending_open = "<quit>";
                    ui.open_discard = true;
                } else {
                    break;
                }
            }
            // Idle: sleep on events (near-zero CPU). Animating (wind, generation, toasts, export): poll.
            const bool hidden = glfwGetWindowAttrib(win, GLFW_ICONIFIED) != 0;
            const bool animating = (app.view.wind && !hidden) || app.busy() || ui.exporting || app.download.running() || !app.toasts.empty() || frames >= 0;
            if (animating) glfwPollEvents();
            else glfwWaitEventsTimeout(0.5);
            for (const std::string& p : g_dropped)
                if (studio::is_mimea_file(p)) {
                    if (app.doc.dirty) ui.pending_open = p, ui.open_discard = true;
                    else app.open(p);
                }
            g_dropped.clear();
            const double now = glfwGetTime();
            ui.fps = 0.9 * ui.fps + 0.1 * (1.0 / std::max(1e-4, now - last));
            last = now;
            app.update(now);
            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplGlfw_NewFrame();
            ImGui::NewFrame();
            studio::draw_ui(app, ui, &viewport, now);
            ImGui::Render();
            int fw = 0, fh = 0;
            glfwGetFramebufferSize(win, &fw, &fh);
            glViewport(0, 0, fw, fh);
            glClearColor(0.086f, 0.094f, 0.114f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            if (frames >= 0 && ++frame >= frames) {
                if (!screenshot.empty()) {  // "eyes" for CI and agents: the whole window as PNG
                    mimea::Image img;
                    img.width = fw, img.height = fh;
                    img.rgba.resize(size_t(fw) * size_t(fh) * 4);
                    glReadPixels(0, 0, fw, fh, GL_RGBA, GL_UNSIGNED_BYTE, img.rgba.data());
                    std::vector<uint8_t> row(size_t(fw) * 4);
                    for (int y = 0; y < fh / 2; ++y) {  // GL rows are bottom-up
                        std::swap_ranges(img.rgba.begin() + std::ptrdiff_t(size_t(y) * row.size()), img.rgba.begin() + std::ptrdiff_t(size_t(y + 1) * row.size()),
                                         img.rgba.begin() + std::ptrdiff_t(size_t(fh - 1 - y) * row.size()));
                    }
                    for (size_t i = 3; i < img.rgba.size(); i += 4) img.rgba[i] = 255;
                    if (!mimea::write_png(img, screenshot, err)) MIMEA_LOG_ERROR("%s", err.c_str()), rc = 1;
                    else MIMEA_LOG_INFO("screenshot %s (%dx%d)", screenshot.c_str(), fw, fh);
                }
                break;
            }
            glfwSwapBuffers(win);
        }
    } catch (const std::exception& e) {
        MIMEA_LOG_ERROR("fatal: %s", e.what());
        rc = 1;
    }
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(win);
    glfwTerminate();
    MIMEA_LOG_INFO("Mimea Studio exited (%d)", rc);
    return rc;
}
