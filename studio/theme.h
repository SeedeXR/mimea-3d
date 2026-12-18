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
constexpr float kRadius = 6.0f;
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
