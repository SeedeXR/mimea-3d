// Mimea Studio UI: every panel, drawn with Dear ImGui. GL-free: the viewport image comes from a
// ViewportRenderer (OpenGL in the app, a null renderer in the headless tests).
#pragma once
#include <future>
#include <map>
#include <string>

#include "app_state.h"
#include "imgui.h"
#include "platform.h"
#include "theme.h"

namespace studio {

class ViewportRenderer {
public:
    virtual ~ViewportRenderer() = default;
    // Upload a new model (main thread). Texture paths resolve against datasets_dir.
    virtual void set_model(const mimea::Model* m, const mimea::Species& sp, const std::string& datasets_dir) = 0;
    // Render into an offscreen target of w x h pixels; returns the texture to show (0 = unavailable).
    virtual ImTextureID render(int w, int h, const ViewState& v, double time) = 0;
    virtual std::string info() const = 0;  // e.g. "OpenGL 4.1 Metal - 89.0"
    // Upload an RGBA image for UI use (library thumbnails). Returns 0 when unsupported.
    virtual ImTextureID upload_image(const mimea::Image& img) = 0;
};

struct UiState {
    bool show_library = true, show_properties = true, show_inspect = true, show_console = true, show_export = true;
    bool show_about = false, show_shortcuts = false, show_prefs = false, show_demo = false;
    bool reset_layout = false, want_quit = false, quit_confirmed = false;
    bool open_save_as = false, open_discard = false;
    bool show_datasets = false;                // "Set up datasets" dialog (first run, status bar, Preferences)
    ImTextureID logo = ImTextureID(0);         // Mimea logo (menu bar, About, datasets dialog); 0 = icon fallback
    int uploaded_datasets_gen = -1;            // datasets folder the viewport textures were loaded from
    std::vector<bool> download_groups;         // dataset folders ticked for download (dataset_groups() order)
    std::string download_dest;                 // where the in-app download goes
    std::string pending_open;      // preset waiting for "discard changes?" confirmation
    std::string save_as_path;
    std::string library_filter;
    int library_scope = 0;         // 0 all, 1 core, 2 catalog
    std::string console_filter;
    bool console_levels[5] = {false, true, true, true, true};  // trace..error
    bool console_autoscroll = true;
    size_t console_seen = 0;
    float ui_scale = 1.0f;
    Fonts fonts;
    FileDialogs* dialogs = nullptr;            // native dialogs; nullptr -> in-app fallbacks
    bool library_grid = false;                 // thumbnail grid instead of the category list
    std::map<std::string, ImTextureID> thumbs; // preset path -> uploaded thumbnail
    std::future<ExportResult> export_job;
    bool exporting = false;
    uint64_t uploaded_serial = 0;  // model serial last given to the renderer
    double fps = 0;
};

// Draws one frame of UI. `now` = seconds (monotonic). Handles shortcuts, dialogs and async export.
void draw_ui(App& app, UiState& ui, ViewportRenderer* vr, double now);

}  // namespace studio
