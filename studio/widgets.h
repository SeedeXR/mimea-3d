// Mimea Studio components: the few ImGui widgets whose stock drawing does not fit the design system
// (checkbox, section and tree headers, combo, menu toggles), redrawn with design tokens and Lucide glyphs.
// Behaviour (IDs, keyboard navigation, disabled state, IsItemEdited) stays ImGui's. See memory/design.md.
#pragma once
#include "imgui.h"

namespace studio::w {

// Checkbox: 2.5 px rounded square, Lucide check on the accent fill. Returns true when toggled.
bool checkbox(const char* label, bool* v);
// Properties group header: full-width bar with a Lucide chevron, a group icon and the label.
// Open state is kept in ImGui window storage (per label), starting at default_open.
bool section(const char* icon, const char* label, bool default_open);
// Library category row: chevron + label, no background until hovered. force_open shows it open
// (search results) without changing the stored state.
bool tree_header(const char* label, bool default_open, bool force_open);
// Combo with a Lucide chevron instead of ImGui's arrow block. Same contract as ImGui::BeginCombo/EndCombo.
bool begin_combo(const char* id, const char* preview, ImGuiComboFlags flags = 0);
bool combo(const char* id, int* v, const char* const items[], int n);
// Sliders drawn as a value bar (Blender-style fill from the left plus a thin accent handle) instead of
// ImGui's grab block, so the number stays readable. Same contract as ImGui::SliderFloat/SliderInt.
bool slider_float(const char* label, float* v, float min, float max, const char* fmt = "%.3f");
bool slider_int(const char* label, int* v, int min, int max, const char* fmt = "%d");
// Menu item that toggles *v and shows a Lucide check in the check column when on.
bool menu_toggle(const char* label, const char* shortcut, bool* v);

}  // namespace studio::w
