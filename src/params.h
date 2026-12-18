// Parameter registry: the single description of every preset parameter. The preset parser and
// serializer, the studio's property panels, the MCP schema and the docs are all derived from it.
#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "mimea.h"

namespace mimea {

enum class ParamType { Float, Int, Color, Text, Seed };

struct ParamInfo {
    const char* key;    // preset key
    const char* group;  // UI group, e.g. "Leaves"
    const char* label;  // UI label
    const char* help;   // one-line tooltip / docs
    ParamType type;
    float min, max;          // hard validation limits (inclusive); colours/text ignore them
    float ui_min, ui_max;    // slider range
    bool level = false;      // lives in [levelN] sections
    float Species::*f = nullptr;
    int Species::*i = nullptr;
    float (Species::*c)[3] = nullptr;
    std::string Species::*s = nullptr;
    float LevelParams::*lf = nullptr;
    int LevelParams::*li = nullptr;
};

const std::vector<ParamInfo>& param_registry();
const ParamInfo* find_param(std::string_view key, bool level);

// Typed access to the field a ParamInfo describes (level ignored for global params).
float* param_float(Species& sp, const ParamInfo& p, int level = 0);
int* param_int(Species& sp, const ParamInfo& p, int level = 0);
float* param_color(Species& sp, const ParamInfo& p);
std::string* param_text(Species& sp, const ParamInfo& p);

// Parse one value into a field, applying the registry limits. Returns false with err on failure.
bool set_param(Species& sp, const ParamInfo& p, int level, std::string_view value, std::string& err);

// Preset text for `sp`: name/seed/height/levels always, every other parameter only when it differs
// from the default. Numbers round-trip exactly. `header` lines are written as `# ...` comments.
std::string species_to_text(const Species& sp, const std::vector<std::string>& header = {});

}  // namespace mimea
