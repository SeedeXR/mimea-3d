#include "widgets.h"

#include <cfloat>

#include "icons.h"
#include "imgui_internal.h"  // MarkItemEdited, RenderNavCursor, FindRenderedTextEnd
#include "theme.h"

namespace studio::w {
namespace {

ImU32 col(ImU32 c) { return ImGui::GetColorU32(c); }  // applies style alpha (disabled state)

// Draws a Lucide glyph centred in the square [a, a + box].
void glyph(ImDrawList* dl, const char* icon, ImVec2 a, float box, float size, ImU32 c) {
    ImFont* f = ImGui::GetFont();
    const ImVec2 gs = f->CalcTextSizeA(size, FLT_MAX, 0.0f, icon);
    dl->AddText(f, size, ImVec2(IM_ROUND(a.x + (box - gs.x) * 0.5f), IM_ROUND(a.y + (box - gs.y) * 0.5f)), col(c), icon);
}

// Shared header row: chevron, optional icon, label. Returns {pressed, hovered}.
bool header_row(const char* id, const char* icon, const char* label, bool open, bool filled, float h) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    const bool pressed = ImGui::InvisibleButton(id, ImVec2(w, h));
    const bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 b(p.x + w, p.y + h);
    if (filled || hov) dl->AddRectFilled(p, b, col(act ? tok::kFrameActive : hov ? tok::kFrameHover : tok::kSection), tok::kRadius);
    const float fs = ImGui::GetFontSize(), gx = p.x + 4.0f;
    glyph(dl, open ? ICON_CHEVRON_DOWN : ICON_CHEVRON_RIGHT, ImVec2(gx, p.y + (h - fs) * 0.5f), fs, fs * 0.9f, hov ? tok::kText : tok::kTextDim);
    float x = gx + fs + 6.0f;
    if (icon) {
        glyph(dl, icon, ImVec2(x, p.y + (h - fs) * 0.5f), fs, fs, tok::kAccent);
        x += fs + 8.0f;
    }
    dl->AddText(ImVec2(x, p.y + (h - fs) * 0.5f), col(tok::kText), label, ImGui::FindRenderedTextEnd(label));
    ImGui::RenderNavCursor(ImRect(p, b), ImGui::GetItemID());
    return pressed;
}

}  // namespace

bool checkbox(const char* label, bool* v) {
    const ImGuiStyle& st = ImGui::GetStyle();
    const float h = ImGui::GetFrameHeight();
    const float box = IM_ROUND(ImGui::GetFontSize() * 1.07f);
    const ImVec2 ts = ImGui::CalcTextSize(label, nullptr, true);
    const float w = box + (ts.x > 0.0f ? st.ItemInnerSpacing.x + 2.0f + ts.x : 0.0f);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton(label, ImVec2(w, h));
    if (pressed) {
        *v = !*v;
        ImGui::MarkItemEdited(ImGui::GetItemID());
    }
    const bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 a(p.x, IM_ROUND(p.y + (h - box) * 0.5f)), b(a.x + box, a.y + box);
    if (*v) {
        dl->AddRectFilled(a, b, col(act ? tok::kAccentDim : hov ? tok::kAccentHover : tok::kAccent), tok::kRadius);
        glyph(dl, ICON_CHECK, a, box, box * 0.78f, tok::kOnAccent);
    } else {
        dl->AddRectFilled(a, b, col(act ? tok::kFrameActive : hov ? tok::kFrameHover : tok::kFrame), tok::kRadius);
        dl->AddRect(a, b, col(hov ? tok::kBorderHover : tok::kBorderStrong), tok::kRadius, 0, 1.0f);
    }
    if (ts.x > 0.0f)
        dl->AddText(ImVec2(b.x + st.ItemInnerSpacing.x + 2.0f, p.y + (h - ts.y) * 0.5f), col(ImGui::GetColorU32(ImGuiCol_Text)), label,
                    ImGui::FindRenderedTextEnd(label));
    ImGui::RenderNavCursor(ImRect(p, ImVec2(p.x + w, p.y + h)), ImGui::GetItemID());
    return pressed;
}

bool section(const char* icon, const char* label, bool default_open) {
    ImGui::PushID(label);
    ImGuiStorage* s = ImGui::GetStateStorage();
    const ImGuiID key = ImGui::GetID("##open");
    bool open = s->GetBool(key, default_open);
    if (header_row("##section", icon, label, open, true, ImGui::GetFrameHeight() + 4.0f)) s->SetBool(key, open = !open);
    ImGui::PopID();
    if (open) ImGui::Dummy(ImVec2(0, 2));
    return open;
}

bool tree_header(const char* label, bool default_open, bool force_open) {
    ImGui::PushID(label);
    ImGuiStorage* s = ImGui::GetStateStorage();
    const ImGuiID key = ImGui::GetID("##open");
    bool open = s->GetBool(key, default_open);
    if (header_row("##tree", nullptr, label, open || force_open, false, ImGui::GetFrameHeight()) && !force_open) s->SetBool(key, open = !open);
    ImGui::PopID();
    return open || force_open;
}

bool begin_combo(const char* id, const char* preview, ImGuiComboFlags flags) {
    ImDrawList* dl = ImGui::GetWindowDrawList();  // captured before BeginCombo switches to the popup window
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::CalcItemWidth(), h = ImGui::GetFrameHeight();
    const bool open = ImGui::BeginCombo(id, preview, flags | ImGuiComboFlags_NoArrowButton);
    // Chevron cell on the right; its frame-coloured backing hides long preview text under it.
    const ImVec2 a(p.x + w - h, p.y);
    dl->AddRectFilled(a, ImVec2(p.x + w, p.y + h), col(tok::kFrame), tok::kRadius, ImDrawFlags_RoundCornersRight);
    const float fs = ImGui::GetFontSize();
    glyph(dl, ICON_CHEVRON_DOWN, ImVec2(a.x + (h - fs) * 0.5f, p.y + (h - fs) * 0.5f), fs, fs * 0.9f, open ? tok::kAccent : tok::kTextDim);
    return open;
}

bool combo(const char* id, int* v, const char* const items[], int n) {
    bool changed = false;
    if (begin_combo(id, (*v >= 0 && *v < n) ? items[*v] : "")) {
        for (int i = 0; i < n; ++i) {
            const bool sel = i == *v;
            if (ImGui::Selectable(items[i], sel) && !sel) *v = i, changed = true;
            if (sel) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    if (changed) ImGui::MarkItemEdited(ImGui::GetItemID());
    return changed;
}

namespace {
// Draws the frame, the fill up to fraction t and the handle underneath ImGui's text (draw-list channel 0).
template <class F>
bool value_bar(F&& widget, float t) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::CalcItemWidth(), h = ImGui::GetFrameHeight();
    dl->ChannelsSplit(2);
    dl->ChannelsSetCurrent(1);
    const ImVec4 clear(0, 0, 0, 0);
    for (ImGuiCol c : {ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive, ImGuiCol_SliderGrab, ImGuiCol_SliderGrabActive})
        ImGui::PushStyleColor(c, clear);
    float t_after = t;
    const bool changed = widget(t_after);
    ImGui::PopStyleColor(5);
    const bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
    dl->ChannelsSetCurrent(0);
    const ImVec2 b(p.x + w, p.y + h);
    dl->AddRectFilled(p, b, col(act ? tok::kFrameActive : hov ? tok::kFrameHover : tok::kFrame), tok::kRadius);
    const float x = p.x + w * ImClamp(t_after, 0.0f, 1.0f);
    if (x > p.x + 1.0f) dl->AddRectFilled(p, ImVec2(x, b.y), col(act || hov ? tok::kFillHover : tok::kFill), tok::kRadius, ImDrawFlags_RoundCornersLeft);
    dl->AddRectFilled(ImVec2(ImMax(p.x, x - 1.0f), p.y + 3.0f), ImVec2(ImMin(b.x, x + 1.0f), b.y - 3.0f), col(tok::kAccent));
    dl->ChannelsMerge();
    return changed;
}
float frac(float v, float lo, float hi) { return hi > lo ? (v - lo) / (hi - lo) : 0.0f; }
}  // namespace

bool slider_float(const char* label, float* v, float min, float max, const char* fmt) {
    return value_bar([&](float& t) {
        const bool ch = ImGui::SliderFloat(label, v, min, max, fmt);
        t = frac(*v, min, max);
        return ch;
    }, frac(*v, min, max));
}

bool slider_int(const char* label, int* v, int min, int max, const char* fmt) {
    return value_bar([&](float& t) {
        const bool ch = ImGui::SliderInt(label, v, min, max, fmt);
        t = frac(float(*v), float(min), float(max));
        return ch;
    }, frac(float(*v), float(min), float(max)));
}

bool menu_toggle(const char* label, const char* shortcut, bool* v) {
    const bool pressed = ImGui::MenuItem(label, shortcut, false);
    if (pressed) *v = !*v;
    if (*v) {  // ImGui always reserves a check column of FontSize * 1.2 at the right edge of menu items
        const float fs = ImGui::GetFontSize(), cw = IM_TRUNC(fs * 1.2f);
        const ImVec2 r = ImGui::GetItemRectMax(), m = ImGui::GetItemRectMin();
        glyph(ImGui::GetWindowDrawList(), ICON_CHECK, ImVec2(r.x - cw, m.y + (r.y - m.y - fs) * 0.5f), fs, fs * 0.9f, tok::kAccent);
    }
    return pressed;
}

}  // namespace studio::w
