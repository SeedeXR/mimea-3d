// Mimea Studio look: dark theme design tokens + font loading (Inter + Lucide icons merged).
#pragma once
#include <string>

#include "imgui.h"

namespace studio {

// Design tokens (linear-ish sRGB). One place to tune the whole UI; see memory/design.md.
namespace tok {
constexpr ImU32 kAccent = IM_COL32(74, 222, 128, 255);       // Mimea green: primary actions, selection
constexpr ImU32 kAccentDim = IM_COL32(40, 120, 72, 255);
constexpr ImU32 kWarn = IM_COL32(251, 191, 36, 255);
constexpr ImU32 kError = IM_COL32(248, 113, 113, 255);
constexpr ImU32 kOk = IM_COL32(74, 222, 128, 255);
constexpr ImU32 kTextDim = IM_COL32(150, 158, 172, 255);
constexpr ImU32 kViewportBg = IM_COL32(30, 33, 40, 255);
constexpr ImU32 kText = IM_COL32(230, 232, 238, 255);
constexpr ImU32 kFrame = IM_COL32(38, 42, 51, 255);           // input and control fill
constexpr ImU32 kFrameHover = IM_COL32(47, 53, 65, 255);
constexpr ImU32 kFrameActive = IM_COL32(56, 63, 77, 255);
constexpr ImU32 kSection = IM_COL32(34, 38, 46, 255);         // Properties group header bar
constexpr ImU32 kBorderStrong = IM_COL32(74, 81, 96, 255);    // unchecked checkbox outline
constexpr ImU32 kBorderHover = IM_COL32(110, 120, 138, 255);
constexpr ImU32 kFill = IM_COL32(74, 222, 128, 46);         // slider value bar
constexpr ImU32 kFillHover = IM_COL32(74, 222, 128, 66);
constexpr ImU32 kAccentHover = IM_COL32(134, 239, 172, 255);
constexpr ImU32 kOnAccent = IM_COL32(8, 28, 16, 255);         // glyphs drawn on the accent fill
// Corner radius for every surface: windows, frames, popups, tabs, cards, overlays. Design cap is 2.5 px.
constexpr float kRadius = 2.5f;
}  // namespace tok

struct Fonts {
    ImFont* ui = nullptr;      // Inter + Lucide merged
    ImFont* mono = nullptr;    // console (ImGui's built-in ProggyClean)
    bool inter_loaded = false;
    bool icons_loaded = false;
};

void apply_theme(float ui_scale);
// Loads fonts from assets_dir (InterVariable.ttf, lucide.ttf). Falls back to ImGui's default font and logs
// a warning when a file is missing, so the studio still runs (icons then render as '?').
Fonts load_fonts(const std::string& assets_dir, float size_px);

}  // namespace studio
