#include "theme.h"

#include <cfloat>
#include <cstdlib>
#include <filesystem>

#include "icons.h"
#include "log.h"

namespace studio {

void apply_theme(float ui_scale) {
    ImGuiStyle& s = ImGui::GetStyle();
    s = ImGuiStyle();
    ImGui::StyleColorsDark(&s);
    s.WindowPadding = ImVec2(10, 10);
    s.FramePadding = ImVec2(8, 5);
    s.ItemSpacing = ImVec2(8, 6);
    s.ItemInnerSpacing = ImVec2(6, 4);
    s.IndentSpacing = 14;
    s.ScrollbarSize = 12;
    s.GrabMinSize = 8;
    s.WindowRounding = tok::kRadius;
    s.ChildRounding = tok::kRadius;
    s.FrameRounding = tok::kRadius;
    s.PopupRounding = tok::kRadius;
    s.ScrollbarRounding = tok::kRadius;
    s.GrabRounding = tok::kRadius;
    s.TabRounding = tok::kRadius;
    s.TabCloseButtonMinWidthSelected = 0.0f;         // close cross only on hover: quieter tab bars
    s.TabCloseButtonMinWidthUnselected = FLT_MAX;
    s.WindowBorderSize = 1;
    s.FrameBorderSize = 0;
    s.PopupBorderSize = 1;
    s.TabBorderSize = 0;
    s.WindowTitleAlign = ImVec2(0.0f, 0.5f);
    s.SeparatorTextBorderSize = 1;
    s.DockingSeparatorSize = 2;

    ImVec4* c = s.Colors;
    auto rgb = [](int r, int g, int b, float a = 1.0f) { return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a); };
    const ImVec4 bg = rgb(22, 24, 29), panel = rgb(29, 32, 39), frame = rgb(38, 42, 51), hover = rgb(47, 53, 65),
                 active = rgb(56, 63, 77), border = rgb(42, 46, 55), text = rgb(230, 232, 238), dim = rgb(150, 158, 172),
                 accent = rgb(74, 222, 128), accent_soft = rgb(74, 222, 128, 0.22f);
    c[ImGuiCol_Text] = text;
    c[ImGuiCol_TextDisabled] = dim;
    c[ImGuiCol_WindowBg] = panel;
    c[ImGuiCol_ChildBg] = rgb(0, 0, 0, 0);
    c[ImGuiCol_PopupBg] = rgb(26, 29, 35, 0.98f);
    c[ImGuiCol_Border] = border;
    c[ImGuiCol_BorderShadow] = rgb(0, 0, 0, 0);
    c[ImGuiCol_FrameBg] = frame;
    c[ImGuiCol_FrameBgHovered] = hover;
    c[ImGuiCol_FrameBgActive] = active;
    c[ImGuiCol_TitleBg] = bg;
    c[ImGuiCol_TitleBgActive] = bg;
    c[ImGuiCol_TitleBgCollapsed] = bg;
    c[ImGuiCol_MenuBarBg] = bg;
    c[ImGuiCol_ScrollbarBg] = rgb(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = frame;
    c[ImGuiCol_ScrollbarGrabHovered] = hover;
    c[ImGuiCol_ScrollbarGrabActive] = active;
    c[ImGuiCol_CheckMark] = accent;
    c[ImGuiCol_SliderGrab] = accent;
    c[ImGuiCol_SliderGrabActive] = rgb(134, 239, 172);
    c[ImGuiCol_Button] = frame;
    c[ImGuiCol_ButtonHovered] = hover;
    c[ImGuiCol_ButtonActive] = active;
    c[ImGuiCol_Header] = accent_soft;
    c[ImGuiCol_HeaderHovered] = rgb(74, 222, 128, 0.30f);
    c[ImGuiCol_HeaderActive] = rgb(74, 222, 128, 0.40f);
    c[ImGuiCol_Separator] = border;
    c[ImGuiCol_SeparatorHovered] = accent;
    c[ImGuiCol_SeparatorActive] = accent;
    c[ImGuiCol_ResizeGrip] = rgb(0, 0, 0, 0);
    c[ImGuiCol_ResizeGripHovered] = accent_soft;
    c[ImGuiCol_ResizeGripActive] = accent;
    c[ImGuiCol_Tab] = bg;
    c[ImGuiCol_TabHovered] = hover;
    c[ImGuiCol_TabSelected] = panel;
    c[ImGuiCol_TabSelectedOverline] = accent;
    c[ImGuiCol_TabDimmed] = bg;
    c[ImGuiCol_TabDimmedSelected] = panel;
    c[ImGuiCol_TabDimmedSelectedOverline] = rgb(74, 222, 128, 0.35f);
    c[ImGuiCol_DockingPreview] = accent_soft;
    c[ImGuiCol_DockingEmptyBg] = bg;
    c[ImGuiCol_PlotHistogram] = accent;
    c[ImGuiCol_TableHeaderBg] = bg;
    c[ImGuiCol_TableBorderStrong] = border;
    c[ImGuiCol_TableBorderLight] = rgb(42, 46, 55, 0.6f);
    c[ImGuiCol_TableRowBgAlt] = rgb(255, 255, 255, 0.025f);
    c[ImGuiCol_TextSelectedBg] = rgb(74, 222, 128, 0.35f);
    c[ImGuiCol_NavCursor] = accent;
    c[ImGuiCol_ModalWindowDimBg] = rgb(0, 0, 0, 0.55f);
    s.ScaleAllSizes(ui_scale);
    // Radii are a design cap, not a size: keep them at kRadius whatever the UI scale.
    s.WindowRounding = s.ChildRounding = s.FrameRounding = s.PopupRounding = s.ScrollbarRounding = s.GrabRounding = s.TabRounding = tok::kRadius;
}

Fonts load_fonts(const std::string& dir, float size_px) {
    namespace fs = std::filesystem;
    ImGuiIO& io = ImGui::GetIO();
    Fonts f;
    const std::string inter = (fs::path(dir) / "InterVariable.ttf").string();
    const std::string lucide = (fs::path(dir) / "lucide.ttf").string();
    if (fs::exists(inter)) {
        static const ImWchar exclude[] = {ICON_MIN_LUCIDE, ICON_MAX_LUCIDE, 0};  // Inter has private-use glyphs too
        ImFontConfig cfg;
        cfg.OversampleH = 2;
        cfg.GlyphExcludeRanges = exclude;
        f.ui = io.Fonts->AddFontFromFileTTF(inter.c_str(), size_px, &cfg);
        f.inter_loaded = f.ui != nullptr;
    }
    if (!f.ui) {
        MIMEA_LOG_WARN("font %s not found: using ImGui's built-in font", inter.c_str());
        ImFontConfig cfg;
        cfg.SizePixels = size_px;
        // Explicit vector font: AddFontDefault() picks vector or bitmap from the size, and two picks with
        // different sizes in one atlas trip an ImGui assertion (seen when Inter failed to download in CI).
        f.ui = io.Fonts->AddFontDefaultVector(&cfg);
    }
    if (fs::exists(lucide)) {
        static const ImWchar ranges[] = {ICON_MIN_LUCIDE, ICON_MAX_LUCIDE, 0};
        ImFontConfig cfg;
        cfg.MergeMode = true;
        cfg.GlyphMinAdvanceX = size_px;  // fixed-width icons align in lists and buttons
        cfg.GlyphOffset = ImVec2(0, 2.0f);
        f.icons_loaded = io.Fonts->AddFontFromFileTTF(lucide.c_str(), size_px, &cfg, ranges) != nullptr;
    }
    if (!f.icons_loaded) MIMEA_LOG_WARN("icon font %s not found: icons will not render", lucide.c_str());
    ImFontConfig mono;
    mono.SizePixels = 13.0f;
    f.mono = io.Fonts->AddFontDefaultBitmap(&mono);  // pixel-clean at 13 px; explicit for the same reason
    return f;
}

}  // namespace studio

// IM_ASSERT handler (imconfig_mimea.h): an ImGui assertion is a bug; log it with context, then abort.
void mimea_imgui_assert(const char* expr, const char* file, int line) {
    MIMEA_LOG_ERROR("ImGui assertion failed: %s (%s:%d)", expr, file, line);
    std::abort();
}
