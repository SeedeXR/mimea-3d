// Dear ImGui user config for Mimea Studio: assertions stay on in release builds. An ImGui misuse is a bug
// and must be loud (logged, then abort) rather than silent UI corruption.
#pragma once
void mimea_imgui_assert(const char* expr, const char* file, int line);
#define IM_ASSERT(_EXPR) ((_EXPR) ? (void)0 : mimea_imgui_assert(#_EXPR, __FILE__, __LINE__))
