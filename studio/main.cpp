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
#include <GLFW/glfw3.h>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "log.h"
#include "mimea.h"
#include "mimea_version.h"
#include "theme.h"
#include "ui.h"
#include "dialogs_native.h"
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

std::string first_existing(const std::vector<fs::path>& c) {
    for (const fs::path& p : c)
        if (fs::exists(p)) return fs::absolute(p).string();
    return c.empty() ? "" : c.front().string();
}

int usage(int code) {
    std::fprintf(code ? stderr : stdout,
                 "Mimea Studio %s\nusage: mimea_studio [preset.species] [--presets DIR] [--datasets DIR] [--log-level L]\n"
                 "                    [--log-file PATH] [--frames N] [--screenshot out.png]\n"
                 "  --frames N          run N frames and exit (smoke test)\n"
                 "  --screenshot PATH   save the window as PNG after the last frame (needs --frames)\n"
                 "  --library-grid      start with the thumbnail grid    --compare   start comparing LODs\n",
                 MIMEA_VERSION);
    return code;
}
}  // namespace

int main(int argc, char** argv) {
    std::string preset, presets_dir, datasets_dir, screenshot, log_file;
    int frames = -1;
    bool start_grid = false, start_compare = false;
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
        else if (a == "--compare") start_compare = true;
        else if (a == "--log-level" && (v = next())) {
            mimea::LogLevel l;
            if (!mimea::parse_log_level(v, l)) return std::fprintf(stderr, "error: bad --log-level %s\n", v), 2;
            mimea::set_log_level(l);
        } else if (!a.empty() && a[0] != '-' && preset.empty()) preset = a;
        else return std::fprintf(stderr, "error: bad argument %s\n", a.c_str()), usage(2);
    }
    if (mimea::log_level() > mimea::LogLevel::Info) mimea::set_log_level(mimea::LogLevel::Info);  // the console shows info
    const std::string cfg = config_dir();
    std::string err;
    if (!mimea::set_log_file(log_file.empty() ? (fs::path(cfg) / "studio.log").string() : log_file, err)) std::fprintf(stderr, "warning: %s\n", err.c_str());
    MIMEA_LOG_INFO("Mimea Studio %s starting (config %s)", MIMEA_VERSION, cfg.c_str());

    const fs::path exe_dir = fs::absolute(fs::path(argv[0])).parent_path();
    if (presets_dir.empty()) presets_dir = first_existing({fs::path(MIMEA_REPO_DIR) / "presets", exe_dir / "../share/mimea/presets", exe_dir / "presets"});
    if (datasets_dir.empty()) datasets_dir = first_existing({fs::path(MIMEA_REPO_DIR) / "datasets", exe_dir / "../share/mimea/datasets", exe_dir / "datasets"});
    const std::string assets_dir = (exe_dir / "studio_assets").string();

    glfwSetErrorCallback([](int code, const char* desc) { MIMEA_LOG_ERROR("GLFW %d: %s", code, desc); });
    if (!glfwInit()) return std::fprintf(stderr, "error: GLFW init failed (no display?)\n"), 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
    GLFWwindow* win = glfwCreateWindow(1600, 960, "Mimea Studio", nullptr, nullptr);
    if (!win) return glfwTerminate(), std::fprintf(stderr, "error: cannot create an OpenGL 3.3 window\n"), 1;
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
    int rc = 0;
    try {
        studio::App app(presets_dir, datasets_dir, assets_dir);
        app.set_config_dir(cfg);  // recent files + thumbnail cache
        ui.library_grid = start_grid;
        app.view.compare = start_compare;
        app.exp.out_dir = (fs::current_path() / "out").string();
        if (preset.empty()) preset = (fs::path(presets_dir) / "oak.species").string();
        if (fs::exists(preset)) app.open(preset);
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
            const bool animating = app.view.wind || app.busy() || ui.exporting || !app.toasts.empty() || frames >= 0;
            if (animating) glfwPollEvents();
            else glfwWaitEventsTimeout(0.5);
            for (const std::string& p : g_dropped)
                if (fs::path(p).extension() == ".species") {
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
