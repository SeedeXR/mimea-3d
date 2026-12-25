// Parameter registry table + typed access, value parsing and preset serialization.
#include "params.h"

#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace mimea {
namespace {

constexpr float kAny = 1e9f;  // "unbounded" hard limit; post-checks in parse_species add > 0 rules

ParamInfo F(const char* k, const char* g, const char* l, const char* h, float Species::*f, float mn, float mx, float umn, float umx) {
    ParamInfo p{k, g, l, h, ParamType::Float, mn, mx, umn, umx};
    p.f = f;
    return p;
}
ParamInfo I(const char* k, const char* g, const char* l, const char* h, int Species::*i, int mn, int mx, int umx) {
    ParamInfo p{k, g, l, h, ParamType::Int, float(mn), float(mx), float(mn), float(umx)};
    p.i = i;
    return p;
}
ParamInfo C(const char* k, const char* g, const char* l, const char* h, float (Species::*c)[3]) {
    ParamInfo p{k, g, l, h, ParamType::Color, -kAny, kAny, 0, 1};
    p.c = c;
    return p;
}
ParamInfo T(const char* k, const char* g, const char* l, const char* h, std::string Species::*s) {
    ParamInfo p{k, g, l, h, ParamType::Text, 0, 0, 0, 0};
    p.s = s;
    return p;
}
ParamInfo LF(const char* k, const char* l, const char* h, float LevelParams::*f, float mn, float mx, float umn, float umx) {
    ParamInfo p{k, "Branching", l, h, ParamType::Float, mn, mx, umn, umx, true};
    p.lf = f;
    return p;
}
ParamInfo LI(const char* k, const char* l, const char* h, int LevelParams::*i, int mn, int mx, int umx) {
    ParamInfo p{k, "Branching", l, h, ParamType::Int, float(mn), float(mx), float(mn), float(umx), true};
    p.li = i;
    return p;
}

std::vector<ParamInfo> build() {
    using S = Species;
    using L = LevelParams;
    std::vector<ParamInfo> v = {
        T("name", "Plant", "Name", "File and node name: letters, digits, _ and -", &S::name),
        ParamInfo{"seed", "Plant", "Seed", "Random seed: same preset + seed = same plant", ParamType::Seed, 0, 2147483647.0f, 0, 99999},
        F("height", "Plant", "Height", "Plant height, metres", &S::height, -kAny, kAny, 0.05f, 100),
        F("height_var", "Plant", "Height variation", "+- height variation, metres", &S::height_var, -kAny, kAny, 0, 20),
        F("base_radius", "Plant", "Trunk radius", "Trunk radius at the ground, metres", &S::base_radius, -kAny, kAny, 0.001f, 5),
        F("flare", "Plant", "Root flare", "Extra radius in the bottom 10% of the trunk", &S::flare, -kAny, kAny, 0, 2),
        I("trunks", "Plant", "Trunks", "Stems from the ground; 0 = rosette only (needs rosette leaves)", &S::trunks, 0, 64, 16),
        F("trunk_spread", "Plant", "Trunk spread", "Degrees from vertical for multi-stem plants; >= 60 creeps", &S::trunk_spread, -kAny, kAny, 0, 180),
        I("levels", "Plant", "Branch levels", "Stem orders: trunk + up to 3 branch orders", &S::levels, 1, kMaxLevels, kMaxLevels),
        I("crown_shape", "Crown", "Crown shape", "0 conical, 1 spherical, 2 cylindrical, 3 tapered, 4 flame, 5 umbrella", &S::crown_shape, 0, 5, 5),
        F("crown_flatten", "Crown", "Flatten top", "Squash the crown above the crown base into a flat layer", &S::crown_flatten, 0, 0.95f, 0, 0.95f),
        F("crown_base", "Crown", "Crown base", "Height fraction where flattening starts", &S::crown_base, 0, 1, 0, 1),
        F("trunk_bulge", "Crown", "Trunk bulge", "Swollen trunk (baobab, bottle palm), fraction of radius", &S::trunk_bulge, 0, kAny, 0, 3),
        F("trunk_bulge_pos", "Crown", "Bulge height", "Height fraction where the bulge peaks", &S::trunk_bulge_pos, -kAny, kAny, 0, 1),
        I("planar", "Crown", "Wall climber", "Confine growth to the wall plane z = 0", &S::planar, 0, 1, 1),
        F("elevation", "Crown", "Elevation", "Lift the plant, metres (epiphytes, hanging moss)", &S::elevation, -kAny, kAny, 0, 10),
        I("medium", "Crown", "Under water", "What moves it: 0 air (wind), 1 water (waves, currents)", &S::medium, 0, 1, 1),
        F("scatter_density", "Crown", "Scatter density", "Plants per m2 for meadows (mimea scatter); 0 = from height", &S::scatter_density, 0, 10000, 0, 100),
        F("habitat_depth_min", "Crown", "Depth min", "Shallowest water it grows in, m (-1 = not known)", &S::habitat_depth_min, -1, 11000, -1, 100),
        F("habitat_depth_max", "Crown", "Depth max", "Deepest water it grows in, m (-1 = not known)", &S::habitat_depth_max, -1, 11000, -1, 100),
        I("prop_roots", "Crown", "Prop roots", "Stilt roots arching to the ground (mangrove)", &S::prop_roots, 0, 64, 32),
        F("prop_root_height", "Crown", "Root height", "Highest root origin, fraction of trunk", &S::prop_root_height, -kAny, kAny, 0, 1),
        I("ribs", "Crown", "Ribs", "Ribbed stems (cacti)", &S::ribs, 0, 64, 32),
        F("rib_depth", "Crown", "Rib depth", "Rib amplitude, fraction of radius", &S::rib_depth, 0, 0.9f, 0, 0.9f),
        C("force", "Forces", "Force direction", "World direction branches bend toward", &S::force),
        F("force_strength", "Forces", "Force strength", "Degrees per trunk-thick stem; thinner stems bend more", &S::force_strength, 0, kAny, 0, 180),
        I("leaves_per_stem", "Leaves", "Leaves per stem", "Leaves on each last-level stem", &S::leaves_per_stem, 0, 1000, 120),
        F("leaf_start", "Leaves", "Leaf start", "Leaves spread over [start, 1] of a stem", &S::leaf_start, -kAny, kAny, 0, 1),
        I("leaf_arrangement", "Leaves", "Arrangement", "0 spiral, 1 two opposite rows (ferns, fronds), 2 chain of segments (Halimeda)", &S::leaf_arrangement, 0, 2, 1),
        F("leaf_size", "Leaves", "Leaf size", "Leaf or spray-card length, metres", &S::leaf_size, 0, kAny, 0, 2),
        F("leaf_size_var", "Leaves", "Size variation", "+- leaf size, metres", &S::leaf_size_var, -kAny, kAny, 0, 0.5f),
        F("leaf_aspect", "Leaves", "Aspect", "Width / length (1 for square atlas cells)", &S::leaf_aspect, -kAny, kAny, 0.01f, 2),
        F("leaf_down_angle", "Leaves", "Leaf angle", "Degrees between leaf and stem", &S::leaf_down_angle, -kAny, kAny, 0, 180),
        I("leaf_atlas_cols", "Leaves", "Atlas columns", "Leaf texture grid columns", &S::leaf_atlas_cols, 1, 16, 16),
        I("leaf_atlas_rows", "Leaves", "Atlas rows", "Leaf texture grid rows", &S::leaf_atlas_rows, 1, 16, 16),
        F("leaf_bend", "Leaves", "Droop", "Bend along the leaf toward the ground, degrees", &S::leaf_bend, -kAny, kAny, -90, 180),
        I("leaf_segments", "Leaves", "Segments", "Strip segments per leaf (curved leaves)", &S::leaf_segments, 1, 16, 16),
        I("leaf_shape", "Leaves", "Outline", "0 card (atlas), 1 ellipse, 2 blade", &S::leaf_shape, 0, 2, 2),
        F("leaf_thickness", "Leaves", "Thickness", "Solid succulent leaves, metres", &S::leaf_thickness, 0, kAny, 0, 0.2f),
        I("leaf_gen", "Leaf texture", "Generate", "1: draw the leaf texture (outline, veins, holes, variegation)", &S::leaf_gen, 0, 1, 1),
        I("leaf_outline", "Leaf texture", "Outline", "0 elliptic, 1 cordate, 2 sagittate, 3 lanceolate, 4 obovate, 5 split, 6 oblique, 7 needles, 8 palmate-lobed, 9 notched round, 10 peltate round, 11 strip (shaped meshes), 12 leafy spray (small opposite leaves on a twig)", &S::leaf_outline, 0, 12, 12),
        I("leaf_venation", "Leaf texture", "Venation", "0 pinnate (dicots), 1 parallel (monocots); round/lobed outlines are radial", &S::leaf_venation, 0, 1, 1),
        I("leaf_lobes", "Leaf texture", "Lobes", "Palmate-lobed outline: lobe count", &S::leaf_lobes, 3, 9, 9),
        I("leaf_teeth", "Leaf texture", "Margin teeth", "Teeth per side (0 = entire margin)", &S::leaf_teeth, 0, 60, 40),
        F("leaf_tooth_size", "Leaf texture", "Tooth size", "Tooth depth, fraction of the half-width", &S::leaf_tooth_size, 0, 0.4f, 0, 0.4f),
        F("needle_length", "Leaf texture", "Needle length", "Needle spray: needle length, fraction of the card length", &S::needle_length, 0.01f, 1, 0.01f, 0.5f),
        F("needle_angle", "Leaf texture", "Needle angle", "Needle spray: angle between needle and twig, degrees", &S::needle_angle, 5, 90, 5, 90),
        I("leaf_veins", "Leaf texture", "Vein pairs", "Secondary vein pairs", &S::leaf_veins, 0, 30, 20),
        F("leaf_vein_width", "Leaf texture", "Vein width", "Relative vein width", &S::leaf_vein_width, 0, 4, 0, 3),
        C("leaf_vein_color", "Leaf texture", "Vein colour", "Colour of midrib and veins", &S::leaf_vein_color),
        F("leaf_holes", "Leaf texture", "Holes", "Fenestrations and margin splits (Monstera)", &S::leaf_holes, 0, 1, 0, 1),
        F("leaf_variegation", "Leaf texture", "Variegation", "Share of the second colour", &S::leaf_variegation, 0, 1, 0, 1),
        I("leaf_var_type", "Leaf texture", "Pattern", "0 marbled, 1 cross bands, 2 margin band, 3 feathered (Calathea), 4 spots (Begonia)", &S::leaf_var_type, 0, 4, 4),
        C("leaf_var_color", "Leaf texture", "Variegation colour", "Second colour", &S::leaf_var_color),
        F("leaf_back", "Leaf texture", "Underside colour", "0 off .. 1: the leaf underside takes the back colour (doubles leaf triangles)", &S::leaf_back, 0, 1, 0, 1),
        C("leaf_back_color", "Leaf texture", "Back colour", "Underside (abaxial) colour", &S::leaf_back_color),
        F("leaf_color_var", "Materials", "Leaf colour variation", "Per-leaf lightness/hue variation (vertex colours)", &S::leaf_color_var, 0, 1, 0, 1),
        F("collar", "Plant", "Branch collar", "Swelling where a branch joins its parent, fraction of its radius", &S::collar, 0, 2, 0, 1),
        I("roots", "Plant", "Surface roots", "Roots radiating along the ground from the trunk base", &S::roots, 0, 32, 16),
        F("root_reach", "Plant", "Root reach", "Surface-root reach, fraction of tree height", &S::root_reach, 0, 2, 0, 0.8f),
        F("root_thickness", "Plant", "Root thickness", "Surface-root start radius, fraction of the trunk radius", &S::root_thickness, 0, 1, 0, 0.8f),
        F("ao", "Materials", "Ambient occlusion", "Baked darkening of crown interiors and bases (vertex colours)", &S::ao, 0, 1, 0, 1),
        I("deciduous", "Leaves", "Deciduous", "1: colours and sheds leaves with the season", &S::deciduous, 0, 1, 1),
        F("season", "Leaves", "Season", "0 summer .. 1 late autumn (dry season for African trees); deciduous plants only", &S::season, 0, 1, 0, 1),
        C("autumn_color", "Leaves", "Autumn colour", "Peak leaf colour in autumn / the dry season", &S::autumn_color),
        I("bark_gen", "Materials", "Generate bark", "1: draw the bark texture (pattern below)", &S::bark_gen, 0, 1, 1),
        I("bark_pattern", "Materials", "Bark pattern", "0 furrowed, 1 smooth, 2 birch, 3 ringed palm, 4 plated pine, 5 peeling camo", &S::bark_pattern, 0, 5, 5),
        C("bark_color2", "Materials", "Bark colour 2", "Crevices, lenticels, scars or second patch colour", &S::bark_color2),
        F("bark_scale", "Materials", "Bark scale", "Feature density per texture repeat", &S::bark_scale, 0.5f, 16, 1, 8),
        F("leaf_translucency", "Materials", "Leaf translucency", "Light through leaves and petals (glTF diffuse transmission)", &S::leaf_translucency, 0, 1, 0, 1),
        F("fruit_translucency", "Materials", "Fruit translucency", "Light scattering inside fruit (berries, grapes)", &S::fruit_translucency, 0, 1, 0, 1),
        F("leaf_glow", "Glow", "Leaf glow", "Emission strength of the leaves (above 1 blooms)", &S::leaf_glow, 0, 100, 0, 10),
        F("flower_glow", "Glow", "Flower glow", "Emission strength of the petals and flower centres", &S::flower_glow, 0, 100, 0, 10),
        F("fruit_glow", "Glow", "Fruit glow", "Emission strength of the fruit", &S::fruit_glow, 0, 100, 0, 10),
        C("glow_color", "Glow", "Glow colour", "Colour of the emitted light (linear RGB)", &S::glow_color),
        I("leaf_atlas_rotate", "Leaves", "Atlas rotation", "Quarter turns of each atlas cell (sideways leaf sets)", &S::leaf_atlas_rotate, 0, 3, 3),
        I("impostor_size", "Materials", "Impostor size", "Billboard texture resolution, px", &S::impostor_size, 32, 4096, 2048),
        F("leaf_gloss", "Leaf texture", "Gloss", "0 matte .. 1 glossy", &S::leaf_gloss, 0, 1, 0, 1),
        F("leaf_cup", "Leaves", "Cup", "Blade halves fold about the midrib, degrees: + V-shaped, - drooping", &S::leaf_cup, -80, 80, -60, 60),
        F("leaf_wave", "Leaves", "Wavy margin", "Margin ruffle amplitude, fraction of half-width", &S::leaf_wave, 0, 1, 0, 0.5f),
        I("leaf_waves", "Leaves", "Ruffles", "Ruffles per margin along the blade", &S::leaf_waves, 1, 24, 12),
        I("leaf_cross", "Leaves", "Crossed cards", "Second card at 90 degrees: full from every view", &S::leaf_cross, 0, 1, 1),
        F("leaf_normal_round", "Leaves", "Rounded normals", "Soft canopy shading: normals lean outward", &S::leaf_normal_round, 0, 1, 0, 1),
        I("basal_leaves", "Rosette", "Rosette leaves", "Leaves from the ground (grasses, agave, lilies)", &S::basal_leaves, 0, 500, 200),
        F("basal_angle", "Rosette", "Rosette angle", "Outer leaf angle from vertical, degrees", &S::basal_angle, -kAny, kAny, 0, 120),
        F("basal_leaf_size", "Rosette", "Rosette leaf size", "Metres (0 = leaf size)", &S::basal_leaf_size, -kAny, kAny, 0, 3),
        F("basal_spread", "Rosette", "Scatter radius", "Scatter rosette leaves over a disc (litter), metres", &S::basal_spread, -kAny, kAny, 0, 5),
        I("flower_petals", "Flowers", "Petals", "Petals per flower head (0 = no flowers)", &S::flower_petals, 0, 64, 32),
        F("flower_size", "Flowers", "Petal length", "Metres", &S::flower_size, -kAny, kAny, 0, 0.5f),
        F("flower_cup", "Flowers", "Cup angle", "90 open (daisy), ~30 cup (tulip)", &S::flower_cup, -kAny, kAny, 0, 180),
        F("flower_disc", "Flowers", "Centre disc", "Disc diameter, fraction of petal length (daisy, sunflower)", &S::flower_disc, 0, 4, 0, 2),
        C("flower_disc_color", "Flowers", "Disc colour", "Colour of the flower centre", &S::flower_disc_color),
        F("flower_chance", "Flowers", "Tip chance", "Fraction of stem tips with a flower", &S::flower_chance, 0, 1, 0, 1),
        I("flowers_per_stem", "Flowers", "Along stems", "Extra flowers along each last-level stem", &S::flowers_per_stem, 0, 100, 40),
        C("flower_color", "Flowers", "Colour", "Flower colour (linear RGB)", &S::flower_color),
        T("flower_texture", "Flowers", "Texture", "Optional flower texture (relative to datasets/)", &S::flower_texture),
        I("fruits_per_stem", "Fruit", "Fruits per stem", "Fruits on each stem of the fruit level", &S::fruits_per_stem, 0, 200, 40),
        I("fruit_level", "Fruit", "Fruit level", "Stem level carrying fruit (-1 = last)", &S::fruit_level, -1, kMaxLevels - 1, kMaxLevels - 1),
        F("fruit_start", "Fruit", "Fruit start", "Fruits spread over [start, 1] of the stem", &S::fruit_start, -kAny, kAny, 0, 1),
        F("fruit_size", "Fruit", "Fruit radius", "Metres (radius, not diameter)", &S::fruit_size, -kAny, kAny, 0.0003f, 0.5f),
        F("fruit_elong", "Fruit", "Elongation", "Length / width (coconut 1.2, sausage 4)", &S::fruit_elong, -kAny, kAny, 0.1f, 8),
        F("fruit_hang", "Fruit", "Stalk", "Hanging stalk length, metres", &S::fruit_hang, 0, kAny, 0, 3),
        I("fruit_axis", "Fruit", "On axis", "1 = sits on the stem axis (cattail head)", &S::fruit_axis, 0, 1, 1),
        C("fruit_color", "Fruit", "Colour", "Fruit colour (linear RGB)", &S::fruit_color),
        C("bark_color", "Materials", "Bark colour", "Untextured bark colour (linear RGB)", &S::bark_color),
        C("leaf_color", "Materials", "Leaf colour", "Untextured leaf colour; also shades the impostor", &S::leaf_color),
        C("leaf_tint", "Materials", "Leaf tint", "Multiplies the leaf texture", &S::leaf_tint),
        C("bark_tint", "Materials", "Bark tint", "Multiplies the bark texture", &S::bark_tint),
        T("bark_texture", "Materials", "Bark texture", "Colour map (relative to datasets/)", &S::bark_texture),
        T("bark_normal", "Materials", "Bark normal", "OpenGL normal map", &S::bark_normal),
        T("bark_roughness", "Materials", "Bark roughness", "Roughness map", &S::bark_roughness),
        T("bark_local", "Materials", "Local bark photo", "Local-only colour map, used when present (never redistributed)", &S::bark_local),
        T("bark_local_normal", "Materials", "Local bark normal", "Normal map for the local bark photo", &S::bark_local_normal),
        T("bark_height", "Materials", "Bark height map", "Greyscale relief for the bark photo (used when bark relief > 0)", &S::bark_height),
        F("bark_displace", "Materials", "Bark relief", "Depth of the bark height map, metres: displacement / parallax in renderers (0 = off)", &S::bark_displace, 0, 0.5f, 0, 0.08f),
        F("bark_noise", "Materials", "Trunk lumps", "Noise displacement of thick stems, fraction of the radius (geometry, all LODs)", &S::bark_noise, 0, 0.6f, 0, 0.4f),
        F("bark_noise_size", "Materials", "Lump size", "Size of the lumps, metres", &S::bark_noise_size, 0.01f, 100, 0.05f, 3),
        F("bark_tile", "Materials", "Bark tile", "Metres per bark texture repeat", &S::bark_tile, 0, kAny, 0, 5),
        T("leaf_texture", "Materials", "Leaf texture", "Leaf atlas or spray card", &S::leaf_texture),
        LF("length", "Length", "Trunk: fraction of height; branch: of parent length", &L::length, -kAny, kAny, 0, 2),
        LF("length_var", "Length variation", "+- length", &L::length_var, -kAny, kAny, 0, 0.5f),
        LF("radius_ratio", "Radius ratio", "Child radius / parent radius at the attach point", &L::radius_ratio, -kAny, kAny, 0, 1.5f),
        LI("branches", "Branches", "Child stems spawned along this stem", &L::branches, 0, 500, 100),
        LF("start", "Start", "Children spread over [start, 1] of the stem", &L::start, -kAny, kAny, 0, 1),
        LF("down_angle", "Angle", "Degrees between child and parent", &L::down_angle, -kAny, kAny, 0, 180),
        LF("down_angle_var", "Angle variation", "+- degrees", &L::down_angle_var, -kAny, kAny, 0, 90),
        LF("rotate", "Rotation", "Azimuth step between children (137.5 = golden angle)", &L::rotate, -kAny, kAny, 0, 360),
        LF("rotate_var", "Rotation variation", "+- degrees", &L::rotate_var, -kAny, kAny, 0, 90),
        LF("curve", "Curve", "Total bend along the stem, degrees", &L::curve, -kAny, kAny, -360, 360),
        LF("curve_var", "Curve variation", "+- degrees", &L::curve_var, -kAny, kAny, 0, 180),
        LF("gravity", "Gravity", "Bend toward the ground, degrees (negative = up)", &L::gravity, -kAny, kAny, -360, 360),
        LF("taper", "Taper", "1 = cone to tip, 0 = cylinder", &L::taper, -kAny, kAny, 0, 1),
        LI("segments", "Segments", "Axial segments", &L::segments, 1, 64, 32),
        LF("wobble", "Wobble", "Random kink per segment, degrees", &L::wobble, -kAny, kAny, 0, 90),
        LF("break_chance", "Break chance", "Chance a stem is snapped off (old trees, storms, browsing)", &L::break_chance, 0, 1, 0, 0.5f),
        LI("whorl", "Whorl", "Children per node: > 1 makes whorls (conifer tiers)", &L::whorl, 1, 12, 8),
        LF("break_below", "Break below", "Only stems attached below this fraction of the parent snap (forest self-pruning); 0 = anywhere", &L::break_below, 0, 1, 0, 1),
        LF("break_at", "Break at", "Where along the stem it snaps, fraction (+-0.2 random)", &L::break_at, 0.05f, 0.95f, 0.05f, 0.95f),
    };
    return v;
}

bool to_float(std::string_view v, float& out) {
    std::string s(v);
    char* end = nullptr;
    out = std::strtof(s.c_str(), &end);
    return end && *end == '\0' && !s.empty() && std::isfinite(out);
}
bool to_int(std::string_view v, long long& out) {  // exact integers only (no float round-trip)
    std::string s(v);
    char* end = nullptr;
    errno = 0;
    out = std::strtoll(s.c_str(), &end, 10);
    return !s.empty() && end && *end == '\0' && errno != ERANGE;
}
std::string fmt(float v) {  // shortest form that parses back to exactly the same float
    char b[32];
    std::snprintf(b, sizeof b, "%.6g", double(v));
    if (std::strtof(b, nullptr) != v) std::snprintf(b, sizeof b, "%.9g", double(v));
    return b;
}

}  // namespace

const std::vector<ParamInfo>& param_registry() {
    static const std::vector<ParamInfo> r = build();
    return r;
}

const ParamInfo* find_param(std::string_view key, bool level) {
    for (const ParamInfo& p : param_registry())
        if (p.level == level && key == p.key) return &p;
    return nullptr;
}

float* param_float(Species& sp, const ParamInfo& p, int level) {
    return p.lf ? &(sp.level[level].*p.lf) : p.f ? &(sp.*p.f) : nullptr;
}
int* param_int(Species& sp, const ParamInfo& p, int level) {
    return p.li ? &(sp.level[level].*p.li) : p.i ? &(sp.*p.i) : nullptr;
}
float* param_color(Species& sp, const ParamInfo& p) { return p.c ? (sp.*p.c) : nullptr; }
std::string* param_text(Species& sp, const ParamInfo& p) { return p.s ? &(sp.*p.s) : nullptr; }

bool set_param(Species& sp, const ParamInfo& p, int level, std::string_view v, std::string& err) {
    auto range = [&] { return err = std::string(p.key) + " must be in " + fmt(p.min) + ".." + fmt(p.max), false; };
    switch (p.type) {
        case ParamType::Float: {
            float f;
            if (!to_float(v, f)) return err = std::string(p.key) + ": not a finite number", false;
            if (f < p.min || f > p.max) return range();
            *param_float(sp, p, level) = f;
            return true;
        }
        case ParamType::Int: {
            long long n;
            if (!to_int(v, n)) return err = std::string(p.key) + ": not an integer", false;
            if (float(n) < p.min || float(n) > p.max) return range();
            *param_int(sp, p, level) = int(n);
            return true;
        }
        case ParamType::Seed: {
            long long n;
            if (!to_int(v, n) || n < 0 || n > 2147483647LL) return err = "seed must be an integer 0..2147483647", false;
            sp.seed = uint64_t(n);
            return true;
        }
        case ParamType::Color: {
            float rgb[3];
            std::istringstream in{std::string(v)};
            if (!(in >> rgb[0] >> rgb[1] >> rgb[2]) || !(in >> std::ws).eof() || !std::isfinite(rgb[0] + rgb[1] + rgb[2]))
                return err = std::string(p.key) + ": expected three numbers \"r g b\"", false;
            float* c = param_color(sp, p);
            c[0] = rgb[0], c[1] = rgb[1], c[2] = rgb[2];
            return true;
        }
        case ParamType::Text:
            if (p.s == &Species::name && !valid_name(v)) return err = "name must match [A-Za-z0-9_-]{1,64}", false;
            *param_text(sp, p) = std::string(v);
            return true;
    }
    return false;
}

std::string species_to_text(const Species& sp_in, const std::vector<std::string>& header) {
    Species sp = sp_in;  // param_* take non-const (they are field pointers, nothing is mutated here)
    Species def;
    std::ostringstream o;
    for (const std::string& h : header) o << "# " << h << "\n";
    const char* always[] = {"name", "seed", "height", "levels"};
    for (const ParamInfo& p : param_registry()) {
        if (p.level) continue;
        bool force = false;
        for (const char* a : always) force |= std::string_view(a) == p.key;
        std::string val, dval;
        switch (p.type) {
            case ParamType::Float: val = fmt(*param_float(sp, p)), dval = fmt(*param_float(def, p)); break;
            case ParamType::Int: val = std::to_string(*param_int(sp, p)), dval = std::to_string(*param_int(def, p)); break;
            case ParamType::Seed: val = std::to_string(sp.seed), dval = std::to_string(def.seed); break;
            case ParamType::Color: {
                const float* c = param_color(sp, p);
                const float* d = param_color(def, p);
                val = fmt(c[0]) + " " + fmt(c[1]) + " " + fmt(c[2]);
                dval = fmt(d[0]) + " " + fmt(d[1]) + " " + fmt(d[2]);
                break;
            }
            case ParamType::Text: val = *param_text(sp, p), dval = *param_text(def, p); break;
        }
        if (force || val != dval) o << p.key << " = " << val << "\n";
    }
    for (int l = 0; l < kMaxLevels; ++l) {
        std::ostringstream lv;
        for (const ParamInfo& p : param_registry()) {
            if (!p.level) continue;
            const std::string val = p.type == ParamType::Int ? std::to_string(*param_int(sp, p, l)) : fmt(*param_float(sp, p, l));
            const std::string dval = p.type == ParamType::Int ? std::to_string(*param_int(def, p, l)) : fmt(*param_float(def, p, l));
            if (val != dval) lv << p.key << " = " << val << "\n";
        }
        if (!lv.str().empty()) o << "\n[level" << l << "]\n" << lv.str();
    }
    return o.str();
}

}  // namespace mimea
