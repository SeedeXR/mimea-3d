// Preset parser: `key = value` lines, `# comments`, `[levelN]` sections (N = 0..3).
// A `[project]` section (Mimea Studio's .mimea project files) holds app settings: its keys are skipped here.
// Keys, types and limits come from the parameter registry (params.cpp).
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "log.h"
#include "mimea.h"
#include "params.h"

namespace mimea {
namespace {
std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}
}  // namespace

bool valid_name(std::string_view n) {
    if (n.empty() || n.size() > 64) return false;
    for (char c : n)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-')) return false;
    return true;
}

bool parse_species(std::string_view text, Species& out, std::string& err) {
    Species S;
    int section = -1;  // -1 = globals, -2 = [project] (skipped)
    int line_no = 0;
    while (!text.empty()) {
        size_t nl = text.find('\n');
        std::string_view line = text.substr(0, nl);
        text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
        ++line_no;
        if (size_t hash = line.find('#'); hash != std::string_view::npos) line = line.substr(0, hash);
        line = trim(line);
        if (line.empty()) continue;
        auto fail = [&](const std::string& what) {
            err = "line " + std::to_string(line_no) + ": " + what;
            return false;
        };
        if (line.front() == '[') {
            if (line.size() == 8 && line.substr(0, 6) == "[level" && line.back() == ']' &&
                line[6] >= '0' && line[6] < char('0' + kMaxLevels)) {
                section = line[6] - '0';
                continue;
            }
            if (line == "[project]") {
                section = -2;
                continue;
            }
            return fail("bad section '" + std::string(line) + "', expected [level0]..[level3] or [project]");
        }
        size_t eq = line.find('=');
        if (eq == std::string_view::npos) return fail("expected key = value");
        std::string_view k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
        if (section == -2) continue;  // project settings belong to the app, not the plant
        const ParamInfo* p = find_param(k, section >= 0);
        if (!p) return fail("unknown key '" + std::string(k) + "'" + (section >= 0 ? " in [level" + std::to_string(section) + "]" : ""));
        std::string why;
        if (!set_param(S, *p, section < 0 ? 0 : section, v, why)) return fail(why);
    }
    // Cross-field rules the per-key limits cannot express.
    if (S.height <= 0 || S.base_radius <= 0) return err = "height and base_radius must be > 0", false;
    if (S.fruit_size <= 0 || S.fruit_elong <= 0) return err = "fruit_size and fruit_elong must be > 0", false;
    if (S.trunks == 0 && S.basal_leaves == 0) return err = "trunks = 0 needs basal_leaves > 0", false;
    out = std::move(S);
    return true;
}

bool load_species(const std::string& path, Species& out, std::string& err) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return err = "cannot open " + path, false;
    std::stringstream ss;
    std::error_code ec;
    if (std::filesystem::is_directory(path, ec)) return err = path + " is a folder, not a preset (use `mimea batch` for folders)", false;
    ss << f.rdbuf();
    if (ss.str().find_first_not_of(" \t\r\n") == std::string::npos) return err = path + " is empty", false;
    if (!parse_species(ss.str(), out, err)) {
        err = path + ": " + err;
        MIMEA_LOG_WARN("%s", err.c_str());
        return false;
    }
    MIMEA_LOG_DEBUG("loaded preset %s (%s, %d levels)", path.c_str(), out.name.c_str(), out.levels);
    return true;
}

}  // namespace mimea
