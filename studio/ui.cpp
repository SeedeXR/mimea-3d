// Mimea Studio panels. Layout: menu bar, toolbar, docked Library | Viewport | Properties+Export, bottom
// Inspect+Console tabs, status bar, toasts, modal dialogs. Design rules: memory/design.md.
#include "ui.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <tuple>
#include <map>

#include "icons.h"
#include "imgui_internal.h"  // DockBuilder*, BeginViewportSideBar
#include "imgui_stdlib.h"
#include "mimea_version.h"
#include "params.h"
#include "widgets.h"

namespace fs = std::filesystem;

namespace studio {
namespace {

constexpr const char* kLibrary = ICON_LIBRARY "  Library###Library";
constexpr const char* kProps = ICON_SLIDERS_HORIZONTAL "  Properties###Properties";
constexpr const char* kViewport = ICON_BOX "  Viewport###Viewport";
constexpr const char* kInspect = ICON_SHIELD_CHECK "  Inspect###Inspect";
constexpr const char* kConsole = ICON_TERMINAL "  Console###Console";
constexpr const char* kExport = ICON_DOWNLOAD "  Export###Export";

ImVec4 v4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

// Square icon button with tooltip; `active` draws it in the accent colour (toggles, current LOD).
bool icon_button(const char* icon, const char* tip, bool active = false, bool enabled = true) {
    if (!enabled) ImGui::BeginDisabled();
    if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(74, 222, 128, 60));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(74, 222, 128, 90));
        ImGui::PushStyleColor(ImGuiCol_Text, tok::kAccent);
    }
    const float h = ImGui::GetFrameHeight();
    const bool pressed = ImGui::Button(icon, ImVec2(h, h));
    if (active) ImGui::PopStyleColor(3);
    if (!enabled) ImGui::EndDisabled();
    if (tip) ImGui::SetItemTooltip("%s", tip);
    return pressed && enabled;
}

void spinner(ImDrawList* dl, ImVec2 c, float r, double t) {
    const float a0 = float(t * 6.0), a1 = a0 + 4.2f;
    dl->PathArcTo(c, r, a0, a1, 24);
    dl->PathStroke(tok::kAccent, 0, 2.5f);
}

void request_open(App& app, UiState& ui, const std::string& path) {
    if (app.doc.dirty) {
        ui.pending_open = path;
        ui.open_discard = true;
    } else {
        app.open(path);
    }
}

// Native dialogs are modal OS windows: they swallow the key-up of the shortcut that opened them, so
// release every key afterwards or ImGui keeps Ctrl "held".
template <class F>
auto native(F&& f) {
    auto r = f();
    ImGui::GetIO().ClearInputKeys();
    ImGui::GetIO().ClearInputMouse();
    return r;
}

std::string doc_dir(const App& app) {
    return app.doc.path.empty() ? app.presets_dir : fs::path(app.doc.path).parent_path().string();
}

// New documents and projects save as .mimea (plant + export settings); an opened .species preset keeps
// its format unless the user picks the other one in the dialog.
std::string default_ext(const App& app) { return app.doc.path.empty() || is_project(app.doc.path) ? kProjectExt : kPresetExt; }

bool save_as(App& app, UiState& ui) {  // true when saved here; false when cancelled, failed or left to the in-app dialog
    if (!ui.dialogs) {  // fallback: in-app path dialog
        ui.save_as_path = app.doc.path.empty() ? (fs::path(app.presets_dir).parent_path() / (app.doc.sp.name + kProjectExt)).string() : app.doc.path;
        ui.open_save_as = true;
        return false;
    }
    if (auto p = native([&] { return ui.dialogs->save_preset(doc_dir(app), app.doc.sp.name + default_ext(app)); })) {
        fs::path path(*p);
        if (!is_mimea_file(path.string())) path += default_ext(app);
        if (app.save(path.string())) {
            app.notify(ToastKind::Success, "Saved " + path.filename().string(), 0);
            app.library = scan_library(app.presets_dir);
            return true;
        }
    }
    return false;
}

void request_open(App& app, UiState& ui, const std::string& path);
void open_dialog(App& app, UiState& ui) {
    if (!ui.dialogs) {
        ui.show_library = true;
        app.notify(ToastKind::Info, "Pick a preset in the Library, or drop a .mimea or .species file on the window", 0);
        return;
    }
    if (auto p = native([&] { return ui.dialogs->open_preset(doc_dir(app)); })) request_open(app, ui, *p);
}

void pick_folder(UiState& ui, std::string& target) {
    if (!ui.dialogs) return;
    if (auto p = native([&] { return ui.dialogs->pick_folder(target); })) target = *p;
}

// In-app dataset download: choose folders and destination, then progress with cancel. On success
// App::update switches to the new folder. Nothing here blocks: curl runs on a worker thread.
void draw_download(App& app, UiState& ui) {
    const auto& groups = dataset_groups();
    if (ui.download_groups.size() != groups.size()) {
        ui.download_groups.clear();
        for (const DatasetGroup& g : groups) ui.download_groups.push_back(g.default_on);
    }
    if (ui.download_dest.empty()) {
        const std::string saved = app.setting("download_dir");
        ui.download_dest = saved.empty() ? default_download_dir() : saved;
    }
    if (std::strlen(MIMEA_DATASET_REPO) == 0) {
        ImGui::TextDisabled(ICON_TERMINAL_SQUARE "  python3 scripts/fetch_datasets.py");
        return;
    }
    const DatasetDownloader::Progress p = app.download.progress();
    using S = DatasetDownloader::State;
    if (p.state == S::Listing || p.state == S::Downloading) {
        const float frac = p.bytes_total ? float(double(p.bytes_done) / double(p.bytes_total)) : 0.0f;
        char overlay[96];
        std::snprintf(overlay, sizeof overlay, "%s", p.state == S::Listing ? "Listing files..." : "");
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, tok::kAccent);
        ImGui::ProgressBar(p.state == S::Listing ? -1.0f * float(ImGui::GetTime()) : frac, ImVec2(-1, 0), overlay);
        ImGui::PopStyleColor();
        if (p.state == S::Downloading)
            ImGui::TextDisabled("%zu / %zu files   %s / %s   %s/s", p.files_done, p.files_total, human_bytes(p.bytes_done).c_str(),
                                human_bytes(p.bytes_total).c_str(), human_bytes(uintmax_t(p.bytes_per_s)).c_str());
        if (ImGui::Button(ICON_CIRCLE_X "  Cancel")) app.download.cancel();
        ImGui::SameLine();
        ImGui::TextDisabled("You can close this dialog; the download continues.");
        return;
    }
    for (size_t i = 0; i < groups.size(); ++i) {
        bool on = ui.download_groups[i];
        char label[160];
        std::snprintf(label, sizeof label, "%s   %s", groups[i].label, groups[i].approx_size);
        if (w::checkbox(label, &on)) ui.download_groups[i] = on;
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 26);
    ImGui::InputText("##dldest", &ui.download_dest);
    ImGui::SetItemTooltip("Download folder (created if missing)");
    ImGui::SameLine(0, 4);
    if (icon_button(ICON_FOLDER_SEARCH, "Choose download folder...", false, ui.dialogs != nullptr)) pick_folder(ui, ui.download_dest);
    std::vector<std::string> chosen;
    for (size_t i = 0; i < groups.size(); ++i)
        if (ui.download_groups[i]) chosen.push_back(groups[i].key);
    const bool can = !chosen.empty() && !ui.download_dest.empty();
    if (!can) ImGui::BeginDisabled();
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(74, 222, 128, 70));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(74, 222, 128, 110));
    const bool go = ImGui::Button(p.state == S::Failed || p.state == S::Cancelled ? ICON_HARD_DRIVE_DOWNLOAD "  Resume download"
                                                                                : ICON_HARD_DRIVE_DOWNLOAD "  Download");
    ImGui::PopStyleColor(2);
    if (!can) ImGui::EndDisabled();
    if (go) {
        app.settings["download_dir"] = ui.download_dest;
        app.save_settings();
        app.download.start(DatasetDownloader::hugging_face(MIMEA_DATASET_REPO, ui.download_dest, chosen));
    }
    ImGui::SameLine();
    ImGui::TextLinkOpenURL("Open dataset page", MIMEA_DATASET_URL);
    if (p.state == S::Failed) ImGui::TextColored(v4(tok::kError), ICON_CIRCLE_X " %s", p.error.c_str());
    else if (p.state == S::Cancelled) ImGui::TextColored(v4(tok::kWarn), ICON_TRIANGLE_ALERT " Cancelled. Resume continues where it stopped.");
    else if (p.state == S::Done) ImGui::TextColored(v4(tok::kOk), ICON_CIRCLE_CHECK " Downloaded to %s", p.dest.c_str());
}

// Applies a datasets folder choice and reports the outcome as a toast.
void apply_datasets(App& app, const std::string& picked) {
    if (picked.empty()) return;
    std::string err;
    if (app.set_datasets_dir(picked, err))
        app.notify(ToastKind::Success, "Datasets ready: " + std::to_string(app.datasets.textures) + " textures", 0);
    else
        app.notify(ToastKind::Error, err, 0);
}

void dataset_status(const App& app) {
    if (app.datasets.root.empty()) {
        ImGui::TextColored(v4(tok::kWarn), ICON_TRIANGLE_ALERT " No textures/ folder found yet");
        return;
    }
    ImGui::TextColored(v4(tok::kOk), ICON_FOLDER_CHECK " %d textures%s%s%s", app.datasets.textures, app.datasets.scans ? ", scans" : "",
                       app.datasets.traits ? ", traits" : "", app.datasets.assets ? ", assets" : "");
    ImGui::SetItemTooltip("%s", app.datasets.root.c_str());
}

void reveal(App& app, const std::string& path) {
    std::string err;
    if (!reveal_in_file_manager(path, err)) app.notify(ToastKind::Error, "Reveal failed: " + err, 0);
}

void save_or_save_as(App& app, UiState& ui) {
    if (app.doc.path.empty()) {
        save_as(app, ui);
    } else if (app.save(app.doc.path)) {
        app.notify(ToastKind::Success, "Saved " + fs::path(app.doc.path).filename().string(), 0);
    }
}

void start_export(App& app, UiState& ui) {
    if (ui.exporting) return;
    if (!app.exp.glb && !app.exp.usda && !app.exp.fbx && !app.exp.fbx_ascii && !app.exp.obj) {
        app.notify(ToastKind::Warning, "Select at least one export format", 0);
        return;
    }
    ui.export_job = std::async(std::launch::async, export_species, app.doc.sp, app.exp, app.datasets_dir);
    ui.exporting = true;
    MIMEA_LOG_INFO("export started: %s -> %s", app.doc.sp.name.c_str(), app.exp.out_dir.c_str());
}

void frame_camera(ViewState& v, const Stats& s) {
    const float size = std::max({s.height, s.width, 0.1f});
    v.target[0] = 0, v.target[1] = s.ymin + s.height * 0.5f, v.target[2] = 0;
    v.distance = size * 1.7f;
    v.frame_request = false;
}

// ------------------------------------------------------------------ shortcuts
void handle_shortcuts(App& app, UiState& ui, double now) {
    const ImGuiInputFlags g = ImGuiInputFlags_RouteGlobal;
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, g)) save_or_save_as(app, ui);
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S, g)) save_as(app, ui);
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_O, g)) open_dialog(app, ui);
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z, g | ImGuiInputFlags_Repeat)) app.undo(now);
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, g | ImGuiInputFlags_Repeat) ||
        ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y, g | ImGuiInputFlags_Repeat))
        app.redo(now);
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_E, g)) start_export(app, ui);
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_R, g)) {
        app.doc.sp.seed = (app.doc.sp.seed * 2654435761ull + 12345) % 100000;
        app.edited("seed", now);
    }
    if (ImGui::Shortcut(ImGuiKey_F5, g)) app.regenerate_now();
    if (ImGui::Shortcut(ImGuiKey_F1, g)) ui.show_shortcuts = true;
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Q, g)) ui.want_quit = true;
}

// ------------------------------------------------------------------ menu + toolbar + status bar
void draw_menu(App& app, UiState& ui, double now) {
    if (!ImGui::BeginMainMenuBar()) return;
    if (ui.logo) {
        const float s = ImGui::GetFontSize() * 1.15f;
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (ImGui::GetFrameHeight() - s) * 0.5f - 1.0f);
        ImGui::Image(ImTextureRef(ui.logo), ImVec2(s, s));
        ImGui::SameLine(0, 6);
    }
    ImGui::PushStyleColor(ImGuiCol_Text, tok::kAccent);
    ImGui::TextUnformatted(ui.logo ? "Mimea" : ICON_SPROUT " Mimea");
    ImGui::PopStyleColor();
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem(ICON_FILE_PLUS "  New preset")) {
            if (app.doc.dirty) ui.pending_open = "<new>", ui.open_discard = true;
            else app.new_document();
        }
        if (ImGui::MenuItem(ICON_FOLDER_OPEN "  Open...", "Ctrl+O")) open_dialog(app, ui);
        if (ImGui::BeginMenu(ICON_HISTORY "  Open recent", !app.recent.empty())) {
            for (const std::string& r : std::vector<std::string>(app.recent)) {  // copy: opening reorders the list
                if (ImGui::MenuItem(fs::path(r).filename().string().c_str())) request_open(app, ui, r);
                ImGui::SetItemTooltip("%s", r.c_str());
            }
            ImGui::Separator();
            if (ImGui::MenuItem(ICON_TRASH_2 "  Clear recent")) app.clear_recent();
            ImGui::EndMenu();
        }
        ImGui::Separator();
        if (ImGui::MenuItem(ICON_SAVE "  Save", "Ctrl+S")) save_or_save_as(app, ui);
        if (ImGui::MenuItem(ICON_SAVE_ALL "  Save as...", "Ctrl+Shift+S")) save_as(app, ui);
        ImGui::Separator();
        if (ImGui::MenuItem(ICON_DOWNLOAD "  Export", "Ctrl+E", false, !ui.exporting)) start_export(app, ui);
        ImGui::Separator();
        if (ImGui::MenuItem(ICON_REFRESH_CW "  Rescan library")) app.library = scan_library(app.presets_dir);
        if (ImGui::MenuItem(ICON_SETTINGS "  Preferences...")) ui.show_prefs = true;
        ImGui::Separator();
        if (ImGui::MenuItem(ICON_X "  Quit", "Ctrl+Q")) ui.want_quit = true;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
        if (ImGui::MenuItem(ICON_UNDO_2 "  Undo", "Ctrl+Z", false, app.doc.can_undo())) app.undo(now);
        if (ImGui::MenuItem(ICON_REDO_2 "  Redo", "Ctrl+Shift+Z", false, app.doc.can_redo())) app.redo(now);
        ImGui::Separator();
        if (ImGui::MenuItem(ICON_DICES "  New seed", "Ctrl+R")) {
            app.doc.sp.seed = (app.doc.sp.seed * 2654435761ull + 12345) % 100000;
            app.edited("seed", now);
        }
        if (ImGui::MenuItem(ICON_REFRESH_CW "  Regenerate", "F5")) app.regenerate_now();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
        w::menu_toggle(ICON_LIBRARY "  Library", nullptr, &ui.show_library);
        w::menu_toggle(ICON_SLIDERS_HORIZONTAL "  Properties", nullptr, &ui.show_properties);
        w::menu_toggle(ICON_SHIELD_CHECK "  Inspect", nullptr, &ui.show_inspect);
        w::menu_toggle(ICON_DOWNLOAD "  Export", nullptr, &ui.show_export);
        w::menu_toggle(ICON_TERMINAL "  Console", nullptr, &ui.show_console);
        ImGui::Separator();
        w::menu_toggle(ICON_BOX_SELECT "  Wireframe", "W", &app.view.wireframe);
        w::menu_toggle(ICON_WIND "  Wind preview", "Space", &app.view.wind);
        w::menu_toggle(ICON_GRID_3X3 "  Grid", "G", &app.view.grid);
        w::menu_toggle(ICON_SUN "  Bloom", "B", &app.view.bloom);
        w::menu_toggle(ICON_COLUMNS_3 "  Compare LODs", "C", &app.view.compare);
        if (ImGui::MenuItem(ICON_SCAN "  Frame plant", "F")) app.view.frame_request = true;
        ImGui::Separator();
        if (ImGui::MenuItem(ICON_ROTATE_CCW "  Reset layout")) ui.reset_layout = true;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help")) {
        if (ImGui::MenuItem(ICON_KEYBOARD "  Shortcuts", "F1")) ui.show_shortcuts = true;
        if (ImGui::MenuItem(ICON_DATABASE "  Set up datasets...")) ui.show_datasets = true;
        if (ImGui::MenuItem(ICON_INFO "  About Mimea")) ui.show_about = true;
        w::menu_toggle(ICON_BUG "  ImGui demo (developer)", nullptr, &ui.show_demo);
        ImGui::EndMenu();
    }
    ImGui::EndMainMenuBar();
}

void draw_toolbar(App& app, UiState& ui, double now) {
    ImGuiViewport* vp = ImGui::GetMainViewport();
    const float h = ImGui::GetFrameHeight() + ImGui::GetStyle().WindowPadding.y * 2.0f - 4.0f;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8, 4));
    if (ImGui::BeginViewportSideBar("##Toolbar", vp, ImGuiDir_Up, h, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings)) {
        if (icon_button(ICON_FILE_PLUS, "New preset")) {
            if (app.doc.dirty) ui.pending_open = "<new>", ui.open_discard = true;
            else app.new_document();
        }
        ImGui::SameLine();
        if (icon_button(ICON_SAVE, "Save (Ctrl+S)", false, app.doc.dirty || app.doc.path.empty())) save_or_save_as(app, ui);
        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        if (icon_button(ICON_UNDO_2, "Undo (Ctrl+Z)", false, app.doc.can_undo())) app.undo(now);
        ImGui::SameLine();
        if (icon_button(ICON_REDO_2, "Redo (Ctrl+Shift+Z)", false, app.doc.can_redo())) app.redo(now);
        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        if (icon_button(ICON_DICES, "New random seed (Ctrl+R)")) {
            app.doc.sp.seed = (app.doc.sp.seed * 2654435761ull + 12345) % 100000;
            app.edited("seed", now);
        }
        ImGui::SameLine();
        if (icon_button(ICON_REFRESH_CW, "Regenerate (F5)")) app.regenerate_now();
        ImGui::SameLine();
        if (icon_button(ICON_DOWNLOAD, "Export (Ctrl+E)", false, !ui.exporting)) start_export(app, ui);
        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        if (icon_button(ICON_BOX_SELECT, "Wireframe (W)", app.view.wireframe)) app.view.wireframe = !app.view.wireframe;
        ImGui::SameLine();
        if (icon_button(ICON_WIND, "Wind preview (Space)", app.view.wind)) app.view.wind = !app.view.wind;
        ImGui::SameLine();
        if (icon_button(ICON_GRID_3X3, "Grid (G)", app.view.grid)) app.view.grid = !app.view.grid;
        ImGui::SameLine();
        if (icon_button(ICON_SUN, "Bloom around glowing parts (B)", app.view.bloom)) app.view.bloom = !app.view.bloom;
        ImGui::SameLine();
        if (icon_button(ICON_SCAN, "Frame plant (F)")) app.view.frame_request = true;
        // Document title, centred.
        const std::string title = app.doc.display_name();
        const float tw = ImGui::CalcTextSize(title.c_str()).x;
        ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 16.0f, (ImGui::GetWindowWidth() - tw) * 0.5f));
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(title.c_str());
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

void draw_status(App& app, UiState& ui, double now) {
    ImGuiViewport* vp = ImGui::GetMainViewport();
    const float h = ImGui::GetFrameHeight();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10, 3));
    if (ImGui::BeginViewportSideBar("##Status", vp, ImGuiDir_Down, h, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings)) {
        if (app.busy()) {
            const ImVec2 p = ImGui::GetCursorScreenPos();
            spinner(ImGui::GetWindowDrawList(), ImVec2(p.x + 7, p.y + h * 0.5f - 3), 5.0f, now);
            ImGui::Dummy(ImVec2(16, 1));
            ImGui::SameLine();
            ImGui::TextUnformatted("Generating...");
        } else if (!app.last_error.empty()) {
            ImGui::TextColored(v4(tok::kError), ICON_CIRCLE_X " %s", app.last_error.c_str());
        } else if (app.model) {
            ImGui::TextColored(v4(tok::kOk), ICON_CIRCLE_CHECK);
            ImGui::SameLine();
            ImGui::Text("Ready  %.1f ms", app.stats.generate_ms);
        }
        ImGui::SameLine();
        ImGui::TextDisabled("  |  ");
        ImGui::SameLine();
        if (!app.stats.tris.empty())
            ImGui::Text(ICON_TRIANGLE " %s tris  " ICON_SHAPES " %s verts (LOD%d)", human_count(app.stats.tris[size_t(std::min(app.view.lod, int(app.stats.tris.size()) - 1))]).c_str(),
                        human_count(app.stats.verts[size_t(std::min(app.view.lod, int(app.stats.verts.size()) - 1))]).c_str(), app.view.lod);
        ImGui::SameLine();
        ImGui::TextDisabled("  |  ");
        ImGui::SameLine();
        if (app.download.running()) {
            const auto dp = app.download.progress();
            ImGui::TextColored(v4(tok::kAccent), ICON_HARD_DRIVE_DOWNLOAD " Downloading datasets %.0f%%",
                               dp.bytes_total ? 100.0 * double(dp.bytes_done) / double(dp.bytes_total) : 0.0);
            ImGui::SetItemTooltip("%zu / %zu files. Click for details.", dp.files_done, dp.files_total);
        } else if (app.datasets.root.empty()) {
            ImGui::TextColored(v4(tok::kWarn), ICON_DATABASE " No datasets");
            ImGui::SetItemTooltip("Plants generate without textures. Click to set up the dataset folder.");
        } else {
            ImGui::TextDisabled(ICON_DATABASE " %d textures", app.datasets.textures);
            ImGui::SetItemTooltip("Datasets: %s\nClick to change.", app.datasets.root.c_str());
        }
        if (ImGui::IsItemClicked()) ui.show_datasets = true;
        char right[96];
        std::snprintf(right, sizeof right, "%.0f FPS   Mimea %s", ui.fps, MIMEA_VERSION);
        ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::CalcTextSize(right).x - 12.0f);
        ImGui::TextDisabled("%s", right);
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

// ------------------------------------------------------------------ library
void pump_thumbnails(App& app, UiState& ui, ViewportRenderer* vr) {
    if (!app.thumbs) return;
    app.thumbs->request(app.library.entries);  // de-duplicated inside: cheap every frame
    std::string path;
    mimea::Image img;
    for (int n = 0; n < 16 && app.thumbs->pop(path, img); ++n)  // bounded GPU uploads per frame
        ui.thumbs[path] = vr ? vr->upload_image(img) : ImTextureID(0);
}

void draw_library(App& app, UiState& ui, ViewportRenderer* vr) {
    pump_thumbnails(app, ui, vr);
    if (!ImGui::Begin(kLibrary, &ui.show_library)) return ImGui::End();
    ImGui::SetNextItemWidth(-ImGui::GetFrameHeight() * 2 - 8);
    ImGui::InputTextWithHint("##search", ICON_SEARCH "  Search presets", &ui.library_filter);
    ImGui::SameLine(0, 4);
    if (icon_button(ICON_LIST, "List view", !ui.library_grid)) ui.library_grid = false;
    ImGui::SameLine(0, 4);
    if (icon_button(ICON_LAYOUT_GRID, "Thumbnail grid", ui.library_grid)) ui.library_grid = true;
    const char* scopes[] = {"All", "Core", "Catalog"};
    for (int i = 0; i < 3; ++i) {
        if (i) ImGui::SameLine(0, 2);
        const bool sel = ui.library_scope == i;
        if (sel) ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(74, 222, 128, 60));
        if (ImGui::Button(scopes[i], ImVec2((ImGui::GetContentRegionAvail().x - 4) / float(3 - i), 0))) ui.library_scope = i;
        if (sel) ImGui::PopStyleColor();
    }
    std::string q = ui.library_filter;
    std::transform(q.begin(), q.end(), q.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    ImGui::BeginChild("##list", ImVec2(0, 0), ImGuiChildFlags_None);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    auto thumb_of = [&](const LibraryEntry& e) {
        auto it = ui.thumbs.find(e.path);
        return it == ui.thumbs.end() ? ImTextureID(0) : it->second;
    };
    size_t shown = 0;
    for (const std::string& cat : app.library.categories) {
        std::vector<const LibraryEntry*> items;
        for (const LibraryEntry& e : app.library.entries) {
            if (e.category != cat || (ui.library_scope == 1 && e.catalog) || (ui.library_scope == 2 && !e.catalog)) continue;
            if (!q.empty()) {
                std::string hay = e.name + " " + e.title + " " + e.category;
                std::transform(hay.begin(), hay.end(), hay.begin(), [](unsigned char c) { return char(std::tolower(c)); });
                if (hay.find(q) == std::string::npos) continue;
            }
            items.push_back(&e);
        }
        if (items.empty()) continue;
        shown += items.size();
        char label[128];
        std::snprintf(label, sizeof label, "%s  (%zu)###cat_%s", cat.c_str(), items.size(), cat.c_str());
        bool has_current = false;
        for (const LibraryEntry* e : items) has_current |= e->path == app.doc.path;
        // Searching shows every match; otherwise the category holding the open preset starts expanded.
        if (!w::tree_header(label, has_current, !q.empty())) continue;
        ImGui::Indent(ImGui::GetFontSize());
        if (ui.library_grid) {  // thumbnail cards, wrapping to the panel width
            const float cell = float(ThumbnailCache::kSize), label_h = ImGui::GetTextLineHeight() + 4;
            const float avail = ImGui::GetContentRegionAvail().x;
            const int per_row = std::max(1, int((avail + 6) / (cell + 6)));
            for (size_t i = 0; i < items.size(); ++i) {
                const LibraryEntry& e = *items[i];
                if (i % size_t(per_row)) ImGui::SameLine(0, 6);
                ImGui::PushID(e.path.c_str());
                const ImVec2 p0 = ImGui::GetCursorScreenPos();
                if (ImGui::Selectable("##card", e.path == app.doc.path, 0, ImVec2(cell, cell + label_h))) request_open(app, ui, e.path);
                ImGui::SetItemTooltip("%s\n%s", e.title.c_str(), e.path.c_str());
                const ImTextureID t = thumb_of(e);
                if (t) dl->AddImageRounded(ImTextureRef(t), p0, ImVec2(p0.x + cell, p0.y + cell), ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, tok::kRadius);
                else dl->AddRectFilled(p0, ImVec2(p0.x + cell, p0.y + cell), tok::kViewportBg, tok::kRadius);
                std::string name = e.name.size() > 14 ? e.name.substr(0, 13) + "..." : e.name;
                dl->AddText(ImVec2(p0.x + 2, p0.y + cell + 2), ImGui::GetColorU32(ImGuiCol_Text), name.c_str());
                ImGui::PopID();
            }
        } else {  // compact rows with a small thumbnail
            const float row = ImGui::GetTextLineHeight() * 1.9f;
            for (const LibraryEntry* e : items) {
                ImGui::PushID(e->path.c_str());
                const ImVec2 p0 = ImGui::GetCursorScreenPos();
                if (ImGui::Selectable("##row", e->path == app.doc.path, 0, ImVec2(0, row))) request_open(app, ui, e->path);
                ImGui::SetItemTooltip("%s\n%s", e->title.c_str(), e->path.c_str());
                const ImTextureID t = thumb_of(*e);
                if (t) dl->AddImageRounded(ImTextureRef(t), p0, ImVec2(p0.x + row, p0.y + row), ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, tok::kRadius);
                else dl->AddText(ImVec2(p0.x + row * 0.25f, p0.y + row * 0.25f), tok::kTextDim, e->catalog ? ICON_PACKAGE : ICON_SPROUT);
                dl->AddText(ImVec2(p0.x + row + 8, p0.y + (row - ImGui::GetTextLineHeight()) * 0.5f), ImGui::GetColorU32(ImGuiCol_Text), e->name.c_str());
                ImGui::PopID();
            }
        }
        ImGui::Unindent(ImGui::GetFontSize());
    }
    if (shown == 0) ImGui::TextDisabled("No presets match \"%s\".", ui.library_filter.c_str());
    if (app.thumbs && !app.thumbs->idle()) ImGui::TextDisabled(ICON_LOADER " Rendering thumbnails...");
    ImGui::EndChild();
    ImGui::End();
}

// ------------------------------------------------------------------ properties
const std::vector<std::string>& texture_files(const std::string& datasets_dir, int gen) {
    static std::map<std::string, std::vector<std::string>> cache;  // per folder and rescan generation
    const std::string key = datasets_dir + '\n' + std::to_string(gen);
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    std::vector<std::string>& v = cache[key];
    std::error_code ec;
    const fs::path root = fs::path(datasets_dir) / "textures";
    for (fs::recursive_directory_iterator d(root, ec), end; !ec && d != end; d.increment(ec)) {
        const std::string ext = d->path().extension().string();
        if (ext == ".png" || ext == ".jpg") v.push_back(fs::relative(d->path(), datasets_dir).generic_string());
    }
    std::sort(v.begin(), v.end());
    return v;
}

const char* const* enum_names(const char* key, int& count) {
    static const char* crown[] = {"Conical", "Spherical", "Cylindrical", "Tapered", "Flame", "Umbrella"};
    static const char* shape[] = {"Card (atlas)", "Ellipse", "Blade"};
    static const char* arrange[] = {"Spiral", "Pinnate"};
    if (!std::strcmp(key, "crown_shape")) return count = 6, crown;
    if (!std::strcmp(key, "leaf_shape")) return count = 3, shape;
    if (!std::strcmp(key, "leaf_arrangement")) return count = 2, arrange;
    return count = 0, nullptr;
}

// One property row: label (tooltip: help, key, range) | widget | reset-to-default.
void param_row(App& app, const mimea::ParamInfo& p, int level, double now) {
    mimea::Species& sp = app.doc.sp;
    static const mimea::Species def;
    mimea::Species& d = const_cast<mimea::Species&>(def);  // registry accessors take non-const; never written
    ImGui::PushID(p.key);
    ImGui::PushID(level);
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    bool is_default = true;
    switch (p.type) {
        case mimea::ParamType::Float: is_default = *mimea::param_float(sp, p, level) == *mimea::param_float(d, p, level); break;
        case mimea::ParamType::Int: is_default = *mimea::param_int(sp, p, level) == *mimea::param_int(d, p, level); break;
        case mimea::ParamType::Color: is_default = !std::memcmp(mimea::param_color(sp, p), mimea::param_color(d, p), sizeof(float) * 3); break;
        case mimea::ParamType::Text: is_default = *mimea::param_text(sp, p) == *mimea::param_text(d, p); break;
        case mimea::ParamType::Seed: is_default = sp.seed == d.seed; break;
    }
    ImGui::AlignTextToFramePadding();
    if (is_default) ImGui::TextDisabled("%s", p.label);
    else ImGui::TextUnformatted(p.label);
    if (ImGui::BeginItemTooltip()) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 22);
        ImGui::TextUnformatted(p.help);
        ImGui::TextDisabled("key: %s%s", p.key, p.level ? " (in [levelN])" : "");
        if (p.type == mimea::ParamType::Float || p.type == mimea::ParamType::Int) ImGui::TextDisabled("slider %g .. %g", double(p.ui_min), double(p.ui_max));
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
    ImGui::TableNextColumn();
    const float reset_w = ImGui::GetFrameHeight() + 4;
    ImGui::SetNextItemWidth(-reset_w);
    bool changed = false;
    switch (p.type) {
        case mimea::ParamType::Float: {
            float* v = mimea::param_float(sp, p, level);
            changed = w::slider_float("##v", v, p.ui_min, p.ui_max, "%.3g");
            *v = std::clamp(*v, p.min, p.max);
            break;
        }
        case mimea::ParamType::Int: {
            int* v = mimea::param_int(sp, p, level);
            int n = 0;
            const char* const* names = enum_names(p.key, n);
            if (p.min == 0 && p.max == 1 && !names) {
                bool b = *v != 0;
                if ((changed = w::checkbox("##v", &b))) *v = b ? 1 : 0;
            } else if (names) {
                changed = w::combo("##v", v, names, n);
            } else if (!std::strcmp(p.key, "fruit_level")) {
                const char* lv[] = {"Last level", "Trunk", "Level 1", "Level 2", "Level 3"};
                int idx = *v + 1;
                if ((changed = w::combo("##v", &idx, lv, 5))) *v = idx - 1;
            } else {
                changed = w::slider_int("##v", v, int(p.ui_min), int(p.ui_max));
            }
            *v = std::clamp(*v, int(p.min), int(p.max));
            break;
        }
        case mimea::ParamType::Color: {
            float* c = mimea::param_color(sp, p);
            if (!std::strcmp(p.key, "force")) changed = ImGui::DragFloat3("##v", c, 0.01f, -1.0f, 1.0f, "%.2f");
            else changed = ImGui::ColorEdit3("##v", c, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_DisplayHex);
            break;
        }
        case mimea::ParamType::Text: {
            std::string* s = mimea::param_text(sp, p);
            if (p.s == &mimea::Species::name) {
                std::string tmp = *s;
                const bool ok = mimea::valid_name(tmp);
                if (!ok) ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(120, 40, 40, 255));
                if (ImGui::InputText("##v", &tmp) && mimea::valid_name(tmp)) *s = tmp, changed = true;
                if (!ok) ImGui::PopStyleColor();
                ImGui::SetItemTooltip("Letters, digits, _ and - (it becomes file and node names)");
            } else {
                const auto& files = texture_files(app.datasets_dir, app.datasets_gen);
                if (w::begin_combo("##v", s->empty() ? "(none)" : s->c_str(), ImGuiComboFlags_HeightLarge)) {
                    if (ImGui::Selectable("(none)", s->empty())) s->clear(), changed = true;
                    for (const std::string& f : files)
                        if (ImGui::Selectable(f.c_str(), f == *s)) *s = f, changed = true;
                    ImGui::EndCombo();
                }
                std::error_code ec;
                if (!s->empty() && !fs::exists(fs::path(app.datasets_dir) / *s, ec)) {
                    ImGui::SameLine(0, 2);
                    ImGui::TextColored(v4(tok::kWarn), ICON_TRIANGLE_ALERT);
                    ImGui::SetItemTooltip("Not found under %s - set up datasets in Preferences", app.datasets_dir.c_str());
                }
            }
            break;
        }
        case mimea::ParamType::Seed: {
            int seed = int(sp.seed);
            const float bw = ImGui::GetFrameHeight();
            ImGui::SetNextItemWidth(-(bw + 4) * 3);
            if (ImGui::InputInt("##v", &seed, 0, 0)) sp.seed = uint64_t(std::max(0, seed)), changed = true;
            ImGui::SameLine(0, 4);
            if (icon_button(ICON_MINUS, "Previous seed", false, sp.seed > 0)) --sp.seed, changed = true;
            ImGui::SameLine(0, 4);
            if (icon_button(ICON_PLUS, "Next seed")) ++sp.seed, changed = true;
            ImGui::SameLine(0, 4);
            if (icon_button(ICON_DICES, "New random seed (Ctrl+R)")) sp.seed = (sp.seed * 2654435761ull + 12345) % 100000, changed = true;
            break;
        }
    }
    if (!is_default && p.type != mimea::ParamType::Seed) {
        ImGui::SameLine(0, 4);
        if (icon_button(ICON_ROTATE_CCW, "Reset to default")) {
            switch (p.type) {
                case mimea::ParamType::Float: *mimea::param_float(sp, p, level) = *mimea::param_float(d, p, level); break;
                case mimea::ParamType::Int: *mimea::param_int(sp, p, level) = *mimea::param_int(d, p, level); break;
                case mimea::ParamType::Color: std::memcpy(mimea::param_color(sp, p), mimea::param_color(d, p), sizeof(float) * 3); break;
                case mimea::ParamType::Text: *mimea::param_text(sp, p) = *mimea::param_text(d, p); break;
                case mimea::ParamType::Seed: break;
            }
            changed = true;
        }
    }
    if (changed) app.edited(p.key, now);
    ImGui::PopID();
    ImGui::PopID();
}

bool begin_param_table() {
    if (!ImGui::BeginTable("##params", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX)) return false;
    ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthStretch, 0.42f);
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 0.58f);
    return true;
}

void draw_properties(App& app, UiState& ui, double now) {
    if (!ImGui::Begin(kProps, &ui.show_properties)) return ImGui::End();
    struct G { const char* name; const char* icon; bool open; };
    static const G groups[] = {{"Plant", ICON_SPROUT, true},       {"Crown", ICON_TREE_DECIDUOUS, false}, {"Branching", ICON_GIT_BRANCH, true},
                               {"Leaves", ICON_LEAF, true},         {"Rosette", ICON_FLOWER_2, false},     {"Flowers", ICON_FLOWER, false},
                               {"Fruit", ICON_CHERRY, false},       {"Forces", ICON_COMPASS, false},       {"Materials", ICON_PALETTE, false},
                               {"Leaf texture", ICON_LAYOUT_GRID, false}};
    for (const G& g : groups) {
        if (!w::section(g.icon, g.name, g.open)) continue;
        if (!std::strcmp(g.name, "Branching")) {
            if (ImGui::BeginTabBar("##levels", ImGuiTabBarFlags_FittingPolicyShrink)) {
                const char* tabs[] = {"Trunk", "Branch 1", "Branch 2", "Branch 3"};
                for (int l = 0; l < mimea::kMaxLevels; ++l) {
                    const bool used = l < app.doc.sp.levels;
                    if (!used) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                    const bool open = ImGui::BeginTabItem(tabs[l]);
                    if (!used) ImGui::PopStyleColor();
                    if (!open) continue;
                    if (!used) ImGui::TextDisabled(ICON_INFO " Unused: raise Plant > Branch levels to %d.", l + 1);
                    if (begin_param_table()) {
                        for (const mimea::ParamInfo& p : mimea::param_registry())
                            if (p.level) param_row(app, p, l, now);
                        ImGui::EndTable();
                    }
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            continue;
        }
        ImGui::PushID(g.name);
        if (begin_param_table()) {
            for (const mimea::ParamInfo& p : mimea::param_registry())
                if (!p.level && !std::strcmp(p.group, g.name)) param_row(app, p, 0, now);
            ImGui::EndTable();
        }
        ImGui::PopID();
    }
    ImGui::End();
}

// ------------------------------------------------------------------ viewport
void draw_viewport(App& app, UiState& ui, ViewportRenderer* vr, double now) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    const bool open = ImGui::Begin(kViewport, nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();
    if (!open) return ImGui::End();
    ViewState& v = app.view;
    if (app.model && (ui.uploaded_serial != app.shown_serial || ui.uploaded_datasets_gen != app.datasets_gen)) {
        if (vr) vr->set_model(app.model.get(), app.doc.sp, app.datasets_dir);
        ui.uploaded_serial = app.shown_serial;
        ui.uploaded_datasets_gen = app.datasets_gen;
    }
    // Wait for the plant that was asked for: framing the previous one would leave the camera at the wrong size.
    if (v.frame_request && app.model && (app.shown_serial == app.requested_serial || !app.last_error.empty())) frame_camera(v, app.stats);

    const float ui_k = ImGui::GetFontSize() / 15.0f;  // overlay sizes follow the UI scale
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImVec2 size = ImGui::GetContentRegionAvail();
    size.x = std::max(size.x, 32.0f), size.y = std::max(size.y, 32.0f);
    ImGui::SetNextItemAllowOverlap();
    ImGui::InvisibleButton("##canvas", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered(), active = ImGui::IsItemActive();
    ImGuiIO& io = ImGui::GetIO();
    if (active) {  // LMB orbit, RMB / MMB / Shift+LMB pan
        const ImVec2 d = io.MouseDelta;
        const bool pan = ImGui::IsMouseDown(ImGuiMouseButton_Right) || ImGui::IsMouseDown(ImGuiMouseButton_Middle) ||
                         (ImGui::IsMouseDown(ImGuiMouseButton_Left) && io.KeyShift);
        if (pan) {
            const float k = v.distance * 0.0015f;
            const float cy = std::cos(v.yaw), sy = std::sin(v.yaw);
            v.target[0] -= (cy * d.x) * k;
            v.target[2] -= (-sy * d.x) * k;
            v.target[1] += d.y * k;
        } else {
            v.yaw -= d.x * 0.008f;
            v.pitch = std::clamp(v.pitch + d.y * 0.008f, -1.45f, 1.45f);
        }
    }
    if (hovered && io.MouseWheel != 0) v.distance = std::clamp(v.distance * std::pow(0.88f, io.MouseWheel), 0.05f, 5000.0f);
    if ((hovered || ImGui::IsWindowFocused()) && !io.WantTextInput) {
        if (ImGui::IsKeyPressed(ImGuiKey_F, false)) v.frame_request = true;
        if (ImGui::IsKeyPressed(ImGuiKey_W, false)) v.wireframe = !v.wireframe;
        if (ImGui::IsKeyPressed(ImGuiKey_G, false)) v.grid = !v.grid;
        if (ImGui::IsKeyPressed(ImGuiKey_B, false)) v.bloom = !v.bloom;
        if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) v.wind = !v.wind;
        for (int i = 0; i < 4; ++i)
            if (ImGui::IsKeyPressed(ImGuiKey(ImGuiKey_1 + i), false)) v.lod = i, v.auto_lod = false;
        if (ImGui::IsKeyPressed(ImGuiKey_0, false)) v.auto_lod = !v.auto_lod;
        if (ImGui::IsKeyPressed(ImGuiKey_C, false)) v.compare = !v.compare;
    }
    // Auto LOD: projected height vs the model's switch thresholds (what an engine LOD group would pick).
    if (v.auto_lod && app.model) {
        const float screen = app.stats.height / std::max(1e-3f, 2.0f * v.distance * std::tan(0.5f * 0.7f));
        int pick = int(app.model->lod_settings.size()) - 1;
        for (size_t i = 0; i < app.model->lod_settings.size(); ++i)
            if (screen >= app.model->lod_settings[i].screen_size) { pick = int(i); break; }
        v.lod = pick;
    }
    if (app.model) v.lod = std::clamp(v.lod, 0, int(app.model->lods.size()) - 1);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float fb = io.DisplayFramebufferScale.x > 0 ? io.DisplayFramebufferScale.x : 1.0f;
    ImTextureID tex = vr && app.model ? vr->render(int(size.x * fb), int(size.y * fb), v, now) : ImTextureID(0);
    if (tex) dl->AddImage(ImTextureRef(tex), origin, ImVec2(origin.x + size.x, origin.y + size.y), ImVec2(0, 1), ImVec2(1, 0));
    else dl->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), tok::kViewportBg);
    if (!app.model) {
        const char* msg = app.busy() ? "Generating..." : "Pick a preset in the Library to begin";
        const ImVec2 ts = ImGui::CalcTextSize(msg);
        dl->AddText(ImVec2(origin.x + (size.x - ts.x) * 0.5f, origin.y + (size.y - ts.y) * 0.5f), tok::kTextDim, msg);
    }

    // Overlay: stats card (top-left).
    if (app.model && !app.stats.tris.empty()) {
        ImGui::SetCursorScreenPos(ImVec2(origin.x + 12, origin.y + 12));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(18, 20, 25, 210));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, tok::kRadius);
        if (ImGui::BeginChild("##stats", ImVec2(230 * ui_k, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding,
                              ImGuiWindowFlags_NoScrollbar)) {
            const size_t l = size_t(v.lod);
            ImGui::Text(ICON_TRIANGLE " %s", human_count(app.stats.tris[l]).c_str());
            ImGui::SameLine(110 * ui_k);
            ImGui::Text(ICON_SHAPES " %s", human_count(app.stats.verts[l]).c_str());
            ImGui::TextDisabled("LOD%zu%s  %.1f ms  %.1f m", l, v.auto_lod ? " (auto)" : "", app.stats.generate_ms, double(app.stats.height));
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }
    // Overlay: LOD segmented control + toggles (top-right).
    if (app.model) {
        const float bw = ImGui::GetFrameHeight();
        const int n = int(app.model->lods.size());
        const float w = (n + 2) * (bw + 2) + 4 * (bw + 2) + 22;
        ImGui::SetCursorScreenPos(ImVec2(origin.x + size.x - w - 12, origin.y + 12));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2, 2));
        if (v.compare) ImGui::BeginDisabled();
        for (int i = 0; i < n; ++i) {
            char lbl[8], tip[48];
            std::snprintf(lbl, sizeof lbl, "%d", i);
            std::snprintf(tip, sizeof tip, "Show LOD%d (key %d)%s", i, i + 1, i == n - 1 ? " - billboard" : "");
            if (icon_button(lbl, tip, !v.auto_lod && v.lod == i)) v.lod = i, v.auto_lod = false;
            ImGui::SameLine();
        }
        if (icon_button(ICON_EYE, "Auto LOD by distance (key 0)", v.auto_lod)) v.auto_lod = !v.auto_lod;
        if (v.compare) ImGui::EndDisabled();
        ImGui::SameLine();
        if (icon_button(ICON_COLUMNS_3, "Compare all LODs side by side (C)", v.compare)) v.compare = !v.compare;
        ImGui::SameLine(0, 10);
        if (icon_button(ICON_BOX_SELECT, "Wireframe (W)", v.wireframe)) v.wireframe = !v.wireframe;
        ImGui::SameLine();
        if (icon_button(ICON_WIND, "Wind preview (Space)", v.wind)) v.wind = !v.wind;
        ImGui::SameLine();
        if (icon_button(ICON_GRID_3X3, "Grid (G)", v.grid)) v.grid = !v.grid;
        ImGui::SameLine();
        if (icon_button(ICON_SCAN, "Frame plant (F)")) v.frame_request = true;
        ImGui::PopStyleVar();
    }
    if (v.compare && app.model) {  // column labels: LOD, triangles, share of LOD0
        const int n = int(app.model->lods.size());
        for (int i = 0; i < n; ++i) {
            char t[96];
            std::snprintf(t, sizeof t, "LOD%d  %s tris  %.0f%%%s", i, human_count(app.stats.tris[size_t(i)]).c_str(),
                          app.stats.tris[0] ? 100.0 * double(app.stats.tris[size_t(i)]) / double(app.stats.tris[0]) : 0.0, i == n - 1 ? "  billboard" : "");
            const ImVec2 ts = ImGui::CalcTextSize(t);
            const float cx = origin.x + size.x * (float(i) + 0.5f) / float(n);
            const ImVec2 a(cx - ts.x * 0.5f - 8, origin.y + size.y - ts.y - 22), b(cx + ts.x * 0.5f + 8, origin.y + size.y - 10);
            dl->AddRectFilled(a, b, IM_COL32(18, 20, 25, 210), tok::kRadius);
            dl->AddText(ImVec2(a.x + 8, a.y + 6), i == v.lod ? tok::kAccent : IM_COL32(230, 232, 238, 255), t);
            if (i > 0) dl->AddLine(ImVec2(origin.x + size.x * float(i) / float(n), origin.y), ImVec2(origin.x + size.x * float(i) / float(n), origin.y + size.y), IM_COL32(255, 255, 255, 30));
        }
    }
    // Overlay: weather card (bottom-left) while the wind preview runs. Air plants: Beaufort force with what it does
    // to plants; underwater plants: sea state with the computed near-bed water speed (integrations/WIND.md).
    if (app.model && v.wind && !v.compare) {
        const bool water = app.model->wind.medium == 1;
        const float cw = 340.0f * ui_k;
        ImGui::SetCursorScreenPos(ImVec2(origin.x + 12, origin.y + size.y - (water ? 112.0f : 140.0f) * ui_k));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(18, 20, 25, 210));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, tok::kRadius);
        if (ImGui::BeginChild("##weather", ImVec2(cw, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding,
                              ImGuiWindowFlags_NoScrollbar)) {
            if (water) {
                int n = 0;
                const mimea::SeaState* ss = mimea::sea_states(n);
                const char* names[8];
                for (int i = 0; i < n && i < 8; ++i) names[i] = ss[i].name;
                ImGui::TextUnformatted(ICON_WAVES "  Sea");
                ImGui::SameLine(70 * ui_k);
                ImGui::SetNextItemWidth(cw - 90 * ui_k);
                w::combo("##sea", &v.sea_state, names, std::min(n, 8));
                const mimea::SeaState& s = ss[std::clamp(v.sea_state, 0, n - 1)];
                float ub = 0, L = 1;
                mimea::wave_at_bed(s.wave_height, s.period, s.depth, ub, L);
                ImGui::TextDisabled("waves %.1f m / %.0f s at %.1f m depth", double(s.wave_height), double(s.period), double(s.depth));
                ImGui::TextDisabled("water at the bed %.2f m/s, current %.2f m/s", double(ub), double(s.current));
            } else {
                const int b = int(std::lround(v.beaufort));
                ImGui::TextUnformatted(ICON_WIND "  Wind");
                ImGui::SameLine(70 * ui_k);
                ImGui::SetNextItemWidth(cw - 90 * ui_k);
                char fmt[32];
                std::snprintf(fmt, sizeof fmt, "Force %d  %.1f m/s", b, double(mimea::beaufort_speed(float(b))));
                if (w::slider_float("##bft", &v.beaufort, 0.0f, 12.0f, fmt)) v.beaufort = std::round(v.beaufort);
                if (ImGui::IsItemDeactivatedAfterEdit()) app.settings["beaufort"] = std::to_string(v.beaufort), app.save_settings();
                ImGui::TextDisabled("%s", mimea::beaufort_text(b));
                ImGui::SetNextItemWidth((cw - 30 * ui_k) * 0.5f);
                w::slider_float("##dir", &v.wind_dir_deg, 0.0f, 360.0f, "from %.0f deg");
                ImGui::SameLine();
                ImGui::SetNextItemWidth((cw - 30 * ui_k) * 0.5f);
                w::slider_float("##gust", &v.gustiness, 0.0f, 1.0f, "gusts %.2f");
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }
    if (app.busy()) spinner(dl, ImVec2(origin.x + 24, origin.y + size.y - 24), 9.0f, now);
    if (!vr) {
        const char* msg = "No renderer (headless)";
        dl->AddText(ImVec2(origin.x + 12, origin.y + size.y - 28), tok::kTextDim, msg);
    }
    ImGui::End();
}

// ------------------------------------------------------------------ inspect (asset report)
void draw_inspect(App& app, UiState& ui) {
    if (!ImGui::Begin(kInspect, &ui.show_inspect)) return ImGui::End();
    if (!app.model) {
        ImGui::TextDisabled("Nothing generated yet.");
        return ImGui::End();
    }
    size_t passed = 0;
    for (const Check& c : app.checks) passed += c.ok;
    const bool all = passed == app.checks.size();
    ImGui::TextColored(v4(all ? tok::kOk : tok::kWarn), "%s  %zu / %zu checks passed", all ? ICON_CIRCLE_CHECK : ICON_TRIANGLE_ALERT, passed, app.checks.size());
    if (ImGui::BeginTable("##lods", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("LOD");
        ImGui::TableSetupColumn("Triangles");
        ImGui::TableSetupColumn("Vertices");
        ImGui::TableSetupColumn("% of LOD0");
        ImGui::TableSetupColumn("Est. size");
        ImGui::TableSetupColumn("Switch below");
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < app.stats.tris.size(); ++i) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (ImGui::Selectable(("LOD" + std::to_string(i)).c_str(), app.view.lod == int(i), ImGuiSelectableFlags_SpanAllColumns))
                app.view.lod = int(i), app.view.auto_lod = false;
            ImGui::TableNextColumn();
            ImGui::Text("%s", human_count(app.stats.tris[i]).c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%s", human_count(app.stats.verts[i]).c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%.1f%%", app.stats.tris[0] ? 100.0 * double(app.stats.tris[i]) / double(app.stats.tris[0]) : 0.0);
            ImGui::TableNextColumn();
            ImGui::Text("%s", human_bytes(app.stats.est_bytes[i]).c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%.0f%% screen", 100.0 * double(app.model->lod_settings[i].screen_size));
        }
        ImGui::EndTable();
    }
    ImGui::SeparatorText("Checks");
    for (const Check& c : app.checks) {
        ImGui::TextColored(v4(c.ok ? tok::kOk : tok::kError), "%s", c.ok ? ICON_CIRCLE_CHECK : ICON_CIRCLE_X);
        ImGui::SameLine();
        ImGui::TextUnformatted(c.name.c_str());
        ImGui::SameLine(ImGui::GetContentRegionAvail().x * 0.45f + ImGui::GetCursorPosX() * 0.0f + 200);
        ImGui::TextDisabled("%s", c.detail.c_str());
    }
    if (ImGui::TreeNode(ICON_GAUGE "  Budgets")) {
        int tris = int(app.budget.lod0_max_tris);
        bool ch = w::slider_int("LOD0 max triangles", &tris, 1000, 500000);
        float ms = float(app.budget.max_generate_ms), mb = float(app.budget.max_glb_mb);
        ch |= w::slider_float("Max generation ms", &ms, 10, 2000, "%.0f");
        ch |= w::slider_float("Max glb MB", &mb, 1, 64, "%.0f");
        if (ch) {
            app.budget = {size_t(tris), double(ms), double(mb)};
            app.checks = evaluate(app.stats, app.budget);
        }
        ImGui::TreePop();
    }
    if (!app.last_export.files.empty()) {
        ImGui::SeparatorText("Last export");
        for (const auto& [path, bytes] : app.last_export.files) {
            ImGui::TextUnformatted(ICON_FILE_TEXT);
            ImGui::SameLine();
            ImGui::TextUnformatted(fs::path(path).filename().string().c_str());
            ImGui::SetItemTooltip("%s", path.c_str());
            ImGui::SameLine(ImGui::GetWindowWidth() * 0.6f);
            ImGui::TextDisabled("%s", human_bytes(bytes).c_str());
            ImGui::SameLine();
            ImGui::PushID(path.c_str());
            if (ImGui::SmallButton(ICON_EXTERNAL_LINK)) reveal(app, path);
            ImGui::SetItemTooltip("Show in file manager");
            ImGui::PopID();
        }
    }
    ImGui::End();
}

// ------------------------------------------------------------------ export
void draw_export(App& app, UiState& ui) {
    if (!ImGui::Begin(kExport, &ui.show_export)) return ImGui::End();
    const ExportSettings before = app.exp;
    ImGui::SeparatorText("Formats");
    w::checkbox("glTF binary (.glb)", &app.exp.glb);
    ImGui::SetItemTooltip("Blender, Unreal, Unity (glTFast), three.js");
    w::checkbox("USD (.usda)", &app.exp.usda);
    ImGui::SetItemTooltip("Maya, Houdini, Omniverse; LODs as a variant set");
    const bool fbx_ok = mimea::fbx_available();
    if (!fbx_ok) ImGui::BeginDisabled();
    w::checkbox("FBX binary", &app.exp.fbx);
    ImGui::SameLine();
    w::checkbox("FBX ascii", &app.exp.fbx_ascii);
    if (!fbx_ok) {
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Built without the Autodesk FBX SDK (-DMIMEA_WITH_FBXSDK=ON)");
    }
    w::checkbox("OBJ (one file per LOD)", &app.exp.obj);
    ImGui::SeparatorText("Options");
    ImGui::SetNextItemWidth(-1);
    w::slider_int("##lods", &app.exp.lods, 1, 4, "%d LODs");
    ImGui::SetItemTooltip("The last LOD is a billboard with a baked impostor texture");
    ImGui::SetNextItemWidth(-ImGui::GetFrameHeight() - 6);
    ImGui::InputTextWithHint("##out", "output folder", &app.exp.out_dir);
    ImGui::SetItemTooltip("Output folder (created if missing). Texture paths are written relative to it.");
    ImGui::SameLine(0, 4);
    if (icon_button(ICON_FOLDER_SEARCH, ui.dialogs ? "Choose folder..." : "Type a folder path (native dialogs unavailable)", false, ui.dialogs != nullptr))
        pick_folder(ui, app.exp.out_dir);
    const auto fields = [](const ExportSettings& e) { return std::tie(e.glb, e.usda, e.fbx, e.fbx_ascii, e.obj, e.lods, e.out_dir); };
    if (is_project(app.doc.path) && fields(before) != fields(app.exp)) app.doc.dirty = true;  // they are part of the project
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(40, 120, 72, 255));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(52, 150, 90, 255));
    const char* label = ui.exporting ? ICON_CLOCK "  Exporting..." : ICON_DOWNLOAD "  Export  (Ctrl+E)";
    if (ui.exporting) ImGui::BeginDisabled();
    if (ImGui::Button(label, ImVec2(-1, ImGui::GetFrameHeight() * 1.3f))) start_export(app, ui);
    if (ui.exporting) ImGui::EndDisabled();
    ImGui::PopStyleColor(2);
    if (!app.last_export.error.empty()) ImGui::TextColored(v4(tok::kError), ICON_CIRCLE_X " %s", app.last_export.error.c_str());
    else if (app.last_export.ok) {
        ImGui::TextColored(v4(tok::kOk), ICON_CIRCLE_CHECK " %zu files in %.0f ms", app.last_export.files.size(), app.last_export.ms);
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_EXTERNAL_LINK " Reveal") && !app.last_export.files.empty()) reveal(app, app.last_export.files.back().first);
    }
    ImGui::End();
}

// ------------------------------------------------------------------ console
void draw_console(App& app, UiState& ui) {
    if (!ImGui::Begin(kConsole, &ui.show_console)) return ImGui::End();
    const char* names[] = {"trace", "debug", "info", "warn", "error"};
    for (int i = 1; i < 5; ++i) {
        w::checkbox(names[i], &ui.console_levels[i]);
        ImGui::SameLine();
    }
    ImGui::SetNextItemWidth(160);
    ImGui::InputTextWithHint("##filter", ICON_FILTER " filter", &ui.console_filter);
    ImGui::SameLine();
    w::checkbox("Auto-scroll", &ui.console_autoscroll);
    ImGui::SameLine();
    const std::vector<LogLine> lines = app.log.snapshot();
    if (icon_button(ICON_COPY, "Copy all")) {
        std::string all;
        for (const LogLine& l : lines) all += l.text + "\n";
        ImGui::SetClipboardText(all.c_str());
    }
    ImGui::SameLine();
    if (icon_button(ICON_TRASH_2, "Clear")) app.log.clear();
    ImGui::Separator();
    ImGui::BeginChild("##log", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    if (ui.fonts.mono) ImGui::PushFont(ui.fonts.mono, 0.0f);
    std::vector<const LogLine*> vis;
    for (const LogLine& l : lines)
        if (ui.console_levels[std::min(int(l.level), 4)] && (ui.console_filter.empty() || l.text.find(ui.console_filter) != std::string::npos))
            vis.push_back(&l);
    ImGuiListClipper clip;
    clip.Begin(int(vis.size()));
    while (clip.Step())
        for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
            const LogLine& l = *vis[size_t(i)];
            const ImU32 c = l.level >= mimea::LogLevel::Error ? tok::kError : l.level == mimea::LogLevel::Warn ? tok::kWarn
                          : l.level <= mimea::LogLevel::Debug ? tok::kTextDim : IM_COL32(220, 224, 232, 255);
            ImGui::TextColored(v4(c), "%s", l.text.c_str());
        }
    if (ui.fonts.mono) ImGui::PopFont();
    const size_t ver = app.log.version();
    if (ui.console_autoscroll && ver != ui.console_seen) ImGui::SetScrollHereY(1.0f);
    ui.console_seen = ver;
    ImGui::EndChild();
    ImGui::End();
}

// ------------------------------------------------------------------ toasts + dialogs
void draw_toasts(App& app) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    float y = vp->WorkPos.y + vp->WorkSize.y - 16;
    int i = 0;
    for (auto it = app.toasts.rbegin(); it != app.toasts.rend(); ++it, ++i) {
        const Toast& t = *it;
        const ImU32 c = t.kind == ToastKind::Error ? tok::kError : t.kind == ToastKind::Warning ? tok::kWarn
                      : t.kind == ToastKind::Success ? tok::kOk : tok::kAccent;
        const char* icon = t.kind == ToastKind::Error ? ICON_CIRCLE_X : t.kind == ToastKind::Warning ? ICON_TRIANGLE_ALERT
                         : t.kind == ToastKind::Success ? ICON_CIRCLE_CHECK : ICON_INFO;
        ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x - 16, y), ImGuiCond_Always, ImVec2(1, 1));
        ImGui::SetNextWindowBgAlpha(0.96f);
        char id[24];
        std::snprintf(id, sizeof id, "##toast%d", i);
        ImGui::Begin(id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing |
                                      ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored(v4(c), "%s", icon);
        ImGui::SameLine();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 360);
        ImGui::TextUnformatted(t.text.c_str());
        ImGui::PopTextWrapPos();
        y -= ImGui::GetWindowHeight() + 8;
        ImGui::End();
    }
}

// What was waiting for "save or discard?": quit, a new plant, or opening a file.
void run_pending(App& app, UiState& ui) {
    if (ui.pending_open == "<quit>") ui.quit_confirmed = true, ui.want_quit = true;
    else if (ui.pending_open == "<new>") app.new_document();
    else if (!ui.pending_open.empty()) app.open(std::string(ui.pending_open));
    ui.pending_open.clear();
}

void draw_dialogs(App& app, UiState& ui, double now) {
    if (ui.open_save_as) ImGui::OpenPopup("Save preset as"), ui.open_save_as = false;
    if (ui.open_discard) ImGui::OpenPopup("Discard changes?"), ui.open_discard = false;
    if (ui.show_about) ImGui::OpenPopup("About Mimea"), ui.show_about = false;
    if (ui.show_shortcuts) ImGui::OpenPopup("Keyboard shortcuts"), ui.show_shortcuts = false;
    if (ui.show_prefs) ImGui::OpenPopup("Preferences"), ui.show_prefs = false;
    const ImVec2 center = ImGui::GetMainViewport()->GetCenter();

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Save preset as", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Project (.mimea: plant + export settings) or preset (.species: plant only):");
        ImGui::SetNextItemWidth(520);
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        const bool enter = ImGui::InputText("##path", &ui.save_as_path, ImGuiInputTextFlags_EnterReturnsTrue);
        const fs::path p(ui.save_as_path);
        std::error_code ec;
        const bool dir_ok = !p.parent_path().empty() && fs::is_directory(p.parent_path(), ec);
        const bool ext_ok = is_mimea_file(p.string());
        if (!dir_ok) ImGui::TextColored(v4(tok::kError), ICON_CIRCLE_X " Folder does not exist");
        else if (!ext_ok) ImGui::TextColored(v4(tok::kWarn), ICON_TRIANGLE_ALERT " Use .mimea or .species");
        else if (fs::exists(p, ec)) ImGui::TextColored(v4(tok::kWarn), ICON_TRIANGLE_ALERT " The file exists and will be replaced");
        const bool can = dir_ok && ext_ok;
        if (!can) ImGui::BeginDisabled();
        if (ImGui::Button(ICON_SAVE "  Save", ImVec2(120, 0)) || (enter && can)) {
            if (app.save(ui.save_as_path)) {
                app.notify(ToastKind::Success, "Saved " + p.filename().string(), now);
                app.library = scan_library(app.presets_dir);
                run_pending(app, ui);
            }
            ui.pending_open.clear();
            ImGui::CloseCurrentPopup();
        }
        if (!can) ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ui.pending_open.clear(), ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Discard changes?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text(ICON_TRIANGLE_ALERT "  \"%s\" has unsaved changes.", app.doc.display_name().c_str());
        ImGui::Spacing();
        auto proceed = [&] {
            run_pending(app, ui);
            ImGui::CloseCurrentPopup();
        };
        if (ImGui::Button(ICON_SAVE "  Save first", ImVec2(130, 0))) {
            if (!app.doc.path.empty() && app.save(app.doc.path)) proceed();
            else if (ImGui::CloseCurrentPopup(), save_as(app, ui)) run_pending(app, ui);
            else if (!ui.open_save_as) ui.pending_open.clear();  // cancelled: stay on this plant
        }
        ImGui::SameLine();
        if (ImGui::Button(ICON_TRASH_2 "  Discard", ImVec2(130, 0))) proceed();
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(110, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ui.pending_open.clear(), ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("About Mimea", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (ui.logo) {
            ImGui::Image(ImTextureRef(ui.logo), ImVec2(56, 56));
            ImGui::SameLine(0, 12);
            ImGui::BeginGroup();
            ImGui::Dummy(ImVec2(0, 8));
        }
        ImGui::TextColored(v4(tok::kAccent), "%sMimea %s", ui.logo ? "" : ICON_SPROUT "  ", MIMEA_VERSION);
        if (ui.logo) ImGui::TextDisabled("Procedural vegetation studio"), ImGui::EndGroup();
        ImGui::TextUnformatted("Procedural vegetation with proper LODs for Unity, Unreal, Maya and Blender.");
        ImGui::TextDisabled("Code: Apache-2.0. Clean-room implementation.");
        ImGui::SeparatorText("Third-party");
        ImGui::BulletText("Dear ImGui (MIT), GLFW (zlib), glad (MIT), stb_image (public domain)");
        ImGui::BulletText("Lucide icons (ISC), Inter font (OFL-1.1), nativefiledialog-extended (zlib)");
        ImGui::BulletText("Autodesk FBX SDK (proprietary, optional): %s", mimea::fbx_available() ? "linked" : "not built");
        if (mimea::fbx_available()) {  // FBX SDK licence section 1.1.5: required notice in the About box
            ImGui::PushTextWrapPos(ImGui::GetFontSize() * 34);
            ImGui::TextDisabled("%s", mimea::fbx_notice());
            ImGui::PopTextWrapPos();
        }
        ImGui::TextLinkOpenURL("github.com/SeedeXR/mimea-3d", "https://github.com/SeedeXR/mimea-3d");
        if (ImGui::Button("Close", ImVec2(120, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Keyboard shortcuts", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        static const char* rows[][2] = {{"Ctrl+S / Ctrl+Shift+S", "Save / Save as"}, {"Ctrl+Z / Ctrl+Shift+Z", "Undo / Redo"},
                                        {"Ctrl+R", "New random seed"},               {"F5", "Regenerate"},
                                        {"Ctrl+E", "Export"},                        {"Ctrl+Q", "Quit"},
                                        {"Left drag", "Orbit (viewport)"},           {"Right / middle / Shift+left drag", "Pan"},
                                        {"Wheel", "Zoom"},                           {"F", "Frame plant"},
                                        {"1 - 4 / 0", "Show LOD / auto LOD"},        {"W / G / Space", "Wireframe / grid / wind"},
                                        {"C", "Compare all LODs side by side"},     {"Ctrl+O", "Open preset (native dialog)"},
                                        {"F1", "This list"}};
        if (ImGui::BeginTable("##keys", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
            for (auto& r : rows) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextColored(v4(tok::kAccent), "%s", r[0]);
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(r[1]);
            }
            ImGui::EndTable();
        }
        ImGui::TextDisabled("On macOS, Ctrl is Cmd.");
        if (ImGui::Button("Close", ImVec2(120, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Preferences", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::SetNextItemWidth(420);
        static std::string typed;
        if (ImGui::IsWindowAppearing()) typed = app.datasets_dir;
        if (ImGui::InputText("##datasets", &typed, ImGuiInputTextFlags_EnterReturnsTrue)) apply_datasets(app, typed);
        ImGui::SameLine(0, 4);
        if (icon_button(ICON_FOLDER_SEARCH, "Choose datasets folder...", false, ui.dialogs != nullptr)) {
            pick_folder(ui, typed);
            apply_datasets(app, typed);
        }
        ImGui::SameLine();
        ImGui::TextUnformatted("Datasets folder");
        ImGui::SetItemTooltip("Textures referenced by presets resolve here. Pick the downloaded dataset folder\n"
                              "(or its parent, or a Hugging Face cache folder): Mimea finds textures/ inside.");
        dataset_status(app);
        ImGui::SetNextItemWidth(420);
        if (ImGui::InputText("##presets", &app.presets_dir, ImGuiInputTextFlags_EnterReturnsTrue)) app.library = scan_library(app.presets_dir);
        ImGui::SameLine(0, 4);
        if (icon_button(ICON_FOLDER_SEARCH, "Choose presets folder...", false, ui.dialogs != nullptr)) {
            pick_folder(ui, app.presets_dir);
            app.library = scan_library(app.presets_dir);
        }
        ImGui::SameLine();
        ImGui::TextUnformatted("Presets folder");
        ImGui::SetNextItemWidth(200);
        if (w::slider_float("UI scale", &ui.ui_scale, 0.75f, 2.0f, "%.2f")) {
            ImGui::GetStyle().FontScaleMain = ui.ui_scale;
        }
        if (ImGui::Button("Close", ImVec2(120, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            app.settings["ui_scale"] = std::to_string(ui.ui_scale);
            app.settings["beaufort"] = std::to_string(app.view.beaufort);
            app.save_settings();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // First run (no textures found) and on demand: where the dataset comes from and where it is.
    if (ui.show_datasets) ImGui::OpenPopup("Set up datasets"), ui.show_datasets = false;
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Set up datasets", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const float wrap = ImGui::GetFontSize() * 32;
        if (ui.logo) ImGui::Image(ImTextureRef(ui.logo), ImVec2(40, 40)), ImGui::SameLine(0, 12);
        ImGui::BeginGroup();
        ImGui::TextUnformatted("Bark and leaf textures, scans and trait data");
        ImGui::TextDisabled("Plants generate without them; textures make them look real.");
        ImGui::EndGroup();
        ImGui::Spacing();
        ImGui::PushTextWrapPos(wrap);
        ImGui::SeparatorText("Download");
        ImGui::PopTextWrapPos();
        draw_download(app, ui);
        ImGui::PushTextWrapPos(wrap);
        ImGui::SeparatorText("Or use a folder you already have");
        ImGui::TextUnformatted("Mimea finds textures/ inside the folder, in a datasets/ subfolder, or in a "
                               "Hugging Face cache, and remembers it.");
        ImGui::PopTextWrapPos();
        if (ImGui::Button(ICON_FOLDER_SEARCH "  Choose folder...", ImVec2(0, 0)) && ui.dialogs) {
            std::string picked = app.datasets_dir;
            pick_folder(ui, picked);
            if (picked != app.datasets_dir) apply_datasets(app, picked);
        }
        ImGui::SameLine();
        dataset_status(app);
        ImGui::Spacing();
        bool dont_ask = app.setting("datasets_prompt") == "off";
        if (w::checkbox("Don't show at startup", &dont_ask)) app.settings["datasets_prompt"] = dont_ask ? "off" : "on", app.save_settings();
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 110);
        if (ImGui::Button(app.datasets.root.empty() ? "Later" : "Done", ImVec2(120, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

// No per-node window-menu triangle or duplicate close cross: tabs carry their own (on hover).
constexpr ImGuiDockNodeFlags kDockFlags = ImGuiDockNodeFlags(ImGuiDockNodeFlags_NoWindowMenuButton | ImGuiDockNodeFlags_NoCloseButton);

void build_layout(ImGuiID id) {
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::DockBuilderRemoveNode(id);
    ImGui::DockBuilderAddNode(id, ImGuiDockNodeFlags_DockSpace | kDockFlags);
    ImGui::DockBuilderSetNodeSize(id, vp->WorkSize);
    ImGuiID center = id;
    ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.26f, nullptr, &center);
    ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.22f, nullptr, &center);
    ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.28f, nullptr, &center);
    ImGuiID right_bottom = ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, 0.30f, nullptr, &right);
    ImGui::DockBuilderDockWindow(kLibrary, left);
    ImGui::DockBuilderDockWindow(kViewport, center);
    ImGui::DockBuilderDockWindow(kProps, right);
    ImGui::DockBuilderDockWindow(kExport, right_bottom);
    ImGui::DockBuilderDockWindow(kInspect, bottom);
    ImGui::DockBuilderDockWindow(kConsole, bottom);
    ImGui::DockBuilderFinish(id);
}

}  // namespace

void draw_ui(App& app, UiState& ui, ViewportRenderer* vr, double now) {
    if (ui.exporting && ui.export_job.valid() && ui.export_job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        app.last_export = ui.export_job.get();
        ui.exporting = false;
        if (app.last_export.ok) {
            uintmax_t total = 0;
            for (auto& f : app.last_export.files) total += f.second;
            app.notify(ToastKind::Success, "Exported " + std::to_string(app.last_export.files.size()) + " files (" + human_bytes(total) + ") to " + app.exp.out_dir, now);
            if (const size_t n = app.last_export.missing.size())
                app.notify(ToastKind::Warning, std::to_string(n) + " textures not found: " + (app.datasets.root.empty() ? "use \"Set up datasets...\" in the menu" : "see the Console"), now, 8.0);
        } else {
            app.notify(ToastKind::Error, "Export failed: " + app.last_export.error, now);
        }
    }
    handle_shortcuts(app, ui, now);
    draw_menu(app, ui, now);
    draw_toolbar(app, ui, now);
    draw_status(app, ui, now);
    const ImGuiID dock = ImGui::GetID("MimeaDockSpace");
    if (ui.reset_layout || !ImGui::DockBuilderGetNode(dock)) build_layout(dock), ui.reset_layout = false;
    ImGui::DockSpaceOverViewport(dock, ImGui::GetMainViewport(), kDockFlags);
    if (ui.show_library) draw_library(app, ui, vr);
    else pump_thumbnails(app, ui, vr);
    draw_viewport(app, ui, vr, now);
    if (ui.show_properties) draw_properties(app, ui, now);
    if (ui.show_inspect) draw_inspect(app, ui);
    if (ui.show_export) draw_export(app, ui);
    if (ui.show_console) draw_console(app, ui);
    if (ui.show_demo) ImGui::ShowDemoWindow(&ui.show_demo);
    draw_toasts(app);
    draw_dialogs(app, ui, now);
}

}  // namespace studio
