// Public API of the Mimea core library.
// Pipeline: Species (text preset) -> generate() -> Skeleton -> build_lod() -> Mesh -> exporters.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "vecmath.h"

namespace mimea {

constexpr int kMaxLevels = 4;  // trunk + 3 branch orders

// Parameters of one stem order (0 = trunk). See presets/README.md for meaning and units.
struct LevelParams {
    float length = 1.0f;       // trunk: fraction of tree height; branch: fraction of parent length
    float length_var = 0.0f;   // +- absolute variation of `length`
    float radius_ratio = 0.5f; // child base radius / parent radius at the attach point
    int branches = 0;          // child stems (next level) spawned along this stem
    float start = 0.2f;        // children are spread over [start, 1] of this stem
    float down_angle = 45.0f;  // degrees between child and this stem
    float down_angle_var = 10.0f;
    float rotate = 137.5f;     // azimuth step between consecutive children (phyllotaxis)
    float rotate_var = 10.0f;
    float curve = 0.0f;        // total bend along the stem, degrees
    float curve_var = 0.0f;
    float gravity = 0.0f;      // bend toward -Y over the stem, degrees (negative = upward)
    float taper = 1.0f;        // 1 = cone to tip, 0 = cylinder
    int segments = 8;          // axial segments of the stem polyline
    float wobble = 0.0f;       // random deviation per segment, degrees (gnarled, natural branches)
    float break_chance = 0.0f; // probability a stem of this order is snapped off: a blunt stub, nothing beyond
    float break_at = 0.6f;     // where along the stem it snaps (fraction, +-0.2 random)
    float break_below = 0.0f;  // > 0: only stems attached below this fraction of their parent snap (self-pruning)
    int whorl = 1;             // children per node: > 1 = whorls (conifer tiers, Araucaria, umbrella pine)
};

struct Species {
    std::string name = "tree";
    uint64_t seed = 1;
    float height = 10.0f;      // metres
    float height_var = 1.0f;
    float base_radius = 0.2f;  // trunk radius at ground, metres
    float flare = 0.3f;        // extra trunk radius near the ground (fraction)
    int trunks = 1;            // >1 gives shrubs / multi-stem plants; 0 = rosette only (needs basal_leaves)
    float trunk_spread = 15.0f;// degrees from vertical for multi-trunk plants
    int crown_shape = 0;       // 0 conical, 1 spherical, 2 cylindrical, 3 tapered-cylindrical, 4 flame, 5 umbrella
    float trunk_bulge = 0.0f;  // extra trunk radius (baobab, Borassus), fraction
    float trunk_bulge_pos = 0.3f; // height fraction where the bulge peaks
    float crown_flatten = 0;   // 0..1: squash everything above crown_base into a flat layer (umbrella acacia, miombo)
    float crown_base = 0.5f;   // height fraction where the flattened crown starts
    int levels = 3;            // stem orders used, 1..kMaxLevels
    LevelParams level[kMaxLevels];
    int leaves_per_stem = 12;  // leaves on each stem of the last level
    float leaf_start = 0.3f;
    int leaf_arrangement = 0;  // 0 random spiral, 1 pinnate (two opposite rows: ferns, fronds), 2 chain (segments
                               // end to end along every stem, each in its own plane: Halimeda, cactus pads)
    float leaf_size = 0.12f;   // leaf length, metres
    float leaf_size_var = 0.03f;
    float leaf_aspect = 0.6f;  // width / length
    float leaf_down_angle = 50.0f;
    int leaf_atlas_cols = 1;   // leaf texture is a grid of leaves; each leaf picks one cell,
    int leaf_atlas_rows = 1;   // petiole at the bottom of the cell (UV origin bottom-left)
    float leaf_bend = 0.0f;    // droop along the leaf toward the ground, degrees (curved strip)
    int leaf_segments = 1;     // strip segments along each leaf (1 = flat card)
    int leaf_shape = 0;        // outline: 0 card (for atlas textures), 1 ellipse/lanceolate, 2 blade (grass)
    float leaf_thickness = 0;  // > 0: solid lens-shaped leaves (succulents), metres at the widest point
    float leaf_cup = 0;        // blade halves fold about the midrib, degrees: + V (grasses), - drooping A (banana)
    // Generated leaf texture (houseplants, hero foliage): replaces leaf_texture when leaf_gen = 1.
    int leaf_gen = 0;
    int leaf_outline = 0;      // 0 elliptic, 1 cordate (heart), 2 sagittate (arrow), 3 lanceolate, 4 obovate (fiddle), 5 split (Monstera), 6 oblique (Begonia), 7 needle spray, 8 palmate-lobed, 9 notched round (water lily), 10 peltate round (lotus),
                               // 11 strip (whole cell; for leaf_shape 1/2 meshes, which give the outline),
                               // 12 leafy spray (twig with small opposite leaves; needle_length/angle set leaf length/angle)
    float needle_length = 0.25f;   // outline 7: needle length, fraction of the card length (spruce ~0.05-0.1, pine ~0.2-0.35)
    int leaf_venation = 0;     // 0 pinnate (net-veined dicots), 1 parallel (monocots: grasses, palms, agave); polar outlines are radial
    int leaf_lobes = 5;        // outline 8: palmate lobes (fig 3-5, maple 5)
    int leaf_teeth = 0;        // margin teeth per side along the blade (0 = entire margin)
    float leaf_tooth_size = 0.1f;  // tooth depth, fraction of the half-width
    float needle_angle = 55.0f;    // outline 7: angle between needle and twig, degrees
    int leaf_veins = 7;        // secondary vein pairs
    float leaf_vein_width = 1.0f;  // relative vein width (Alocasia: bold)
    float leaf_vein_color[3] = {0.55f, 0.68f, 0.38f};
    float leaf_holes = 0;      // fenestrations and margin splits, 0..1 (Monstera)
    float leaf_variegation = 0;  // 0..1 amount of the second colour
    int leaf_var_type = 0;     // 0 marbled (pothos), 1 cross bands (snake plant), 2 margin band, 3 feathered (Calathea), 4 spots (Begonia)
    float leaf_var_color[3] = {0.92f, 0.86f, 0.45f};
    float leaf_gloss = 0;      // 0 matte .. 1 glossy (roughness map)
    float leaf_translucency = 0.3f;  // light passing through leaves and petals (engines that support it)
    float fruit_translucency = 0;    // light scattering inside fruit flesh (berries, grapes), 0..1
    // Emission: glow_color x strength (1 = as bright as a white surface; above 1 blooms in HDR renderers).
    float leaf_glow = 0, flower_glow = 0, fruit_glow = 0;
    float glow_color[3] = {0.25f, 0.95f, 0.75f};
    int leaf_atlas_rotate = 0; // quarter turns of each atlas cell (sideways leaf sets, grass strips)
    // Seasons: deciduous plants colour and shed their leaves (autumn, or the dry season for African trees).
    int deciduous = 0;         // 1: season affects this plant
    float season = 0;          // 0 summer / growing season .. 1 late autumn / late dry season
    float autumn_color[3] = {0.80f, 0.55f, 0.12f};  // peak colour (birch yellow, maple red, oak brown)
    int impostor_size = 512;   // billboard (impostor) texture resolution, px
    // Two-tone leaves: the underside (abaxial) gets its own colour, e.g. purple under Alocasia or red under
    // Begonia maculata. Leaves then become two single-sided layers (front + back), doubling leaf triangles.
    float leaf_back = 0;       // 0 off .. 1 full back colour
    // Vertex colours (engines multiply them with the material): no two leaves the same shade, and darker crown
    // interiors and bases. On by default at moderate strength; both 0 = no vertex colours written.
    float leaf_color_var = 0.35f;  // per-leaf lightness/hue variation, 0..1
    float collar = 0.25f;      // branch collar: swelling where a branch joins its parent (fraction of radius)
    int roots = 0;             // surface roots radiating from the trunk base along the ground (mature trees)
    float root_reach = 0.25f;  // their reach, fraction of tree height
    float root_thickness = 0.35f;  // their start radius, fraction of the trunk radius
    float ao = 0.5f;               // baked ambient occlusion strength, 0..1
    float leaf_back_color[3] = {0.45f, 0.18f, 0.30f};
    float leaf_wave = 0;       // margin ruffle amplitude, fraction of the half-width (maize, banana, kale)
    int leaf_waves = 4;        // ruffles per margin along the blade
    int basal_leaves = 0;      // rosette leaves from the ground (grasses, perennials, agave, water lily)
    float basal_angle = 30.0f; // outer rosette leaf angle from vertical, degrees (inner leaves are steeper)
    float basal_leaf_size = 0; // rosette leaf length, metres (0 = leaf_size)
    int flower_petals = 0;     // > 0: a flower head at the tip of each last-level stem
    float flower_size = 0.03f; // petal length, metres
    float flower_cup = 80.0f;  // petal angle from the stem axis: 90 open (daisy), ~30 cup (tulip)
    float flower_disc = 0;     // centre disc diameter, fraction of the petal length (daisy ~0.5, sunflower ~1.2); 0 = none
    float flower_disc_color[3] = {0.80f, 0.58f, 0.08f};
    float flower_chance = 1.0f;// fraction of stem tips that carry a flower
    int flowers_per_stem = 0;  // > 0: also scatter this many flowers along each last-level stem (flowering crowns)
    int ribs = 0;              // > 0: ribbed stems (cacti, euphorbia)
    float rib_depth = 0.1f;    // rib amplitude as a fraction of the radius
    int planar = 0;            // 1: growth confined to the XY plane (wall climbers, espaliers)
    int fruits_per_stem = 0;   // fruits on each stem of fruit_level
    int fruit_level = -1;      // stem level carrying fruit (-1 = last level)
    float fruit_start = 0.8f;  // fruits spread over [fruit_start, 1] of the stem
    float fruit_size = 0.05f;  // fruit radius, metres
    float fruit_elong = 1.0f;  // length / width (coconut 1.2, sausage fruit 3.5)
    float fruit_hang = 0.0f;   // stalk length, metres (> 0: fruit hangs below the stem)
    std::string bark_normal;   // optional OpenGL-convention normal map for bark (relative path)
    int leaf_cross = 0;        // 1: a second card at 90 degrees (fuller crowns from every view)
    float leaf_normal_round = 0; // 0..1: blend leaf normals toward the crown's outward direction (soft canopy shading)
    float force[3] = {0, 1, 0};  // growth force direction (world); bends thin branches most (phototropism, wind-swept)
    float force_strength = 0;  // degrees per stem for a stem as thick as the trunk; thinner stems bend more
    float bark_tile = 1.0f;    // metres per bark texture repeat (0 = one wrap per stem, legacy)
    std::string bark_roughness; // optional roughness map for bark (relative path)
    // Relief. bark_displace: depth of the bark height map in metres (0 = off, no height map written). Renderers use it
    // for displacement or parallax; the mesh stays light. bark_noise: real geometry, lumps and flutes from 3D noise
    // on thick stems (fraction of the radius), the same at every LOD.
    float bark_displace = 0;
    std::string bark_height;    // height map for photo bark (relative path); generated bark makes its own
    float bark_noise = 0;
    float bark_noise_size = 0.5f;  // size of the lumps, metres
    // Local-only bark photo (e.g. a licensed PlantFactory library linked under datasets/proprietary, never redistributed):
    // used when the file exists on this machine, otherwise bark_texture, otherwise generated bark (bark_gen).
    std::string bark_local, bark_local_normal;
    int fruit_axis = 0;        // 0 hangs / points down, 1 sits on the stem axis (cattail head, cob)
    int prop_roots = 0;        // stilt roots from the lower trunk to the ground (mangrove, pandanus)
    float prop_root_height = 0.3f; // highest root origin as a fraction of trunk length
    float elevation = 0.0f;    // lift the whole plant, metres (epiphytes, hanging Spanish moss)
    int medium = 0;            // what moves it: 0 air (wind), 1 water (waves and currents: seagrass, seaweed)
    float scatter_density = 0; // plants per m2 for `mimea scatter` (meadows); 0 = from height (~half a height apart)
    float habitat_depth_min = -1, habitat_depth_max = -1;  // water depth range, m (sea plants; -1 = not known)
    float basal_spread = 0.0f; // scatter radius of basal leaves, metres (leaf litter)
    float bark_color[3] = {0.30f, 0.22f, 0.16f};
    float leaf_color[3] = {0.22f, 0.40f, 0.12f};
    float flower_color[3] = {0.92f, 0.85f, 0.35f};
    float leaf_tint[3] = {1, 1, 1};  // multiplies the leaf texture (grey-green gums from a green atlas)
    float bark_tint[3] = {1, 1, 1};  // multiplies the bark texture
    // Generated bark (replaces bark_texture/normal/roughness): seamless, repeats every bark_tile metres.
    int bark_gen = 0;
    int bark_pattern = 0;      // 0 furrowed, 1 smooth, 2 birch, 3 ringed (palm), 4 plated (pine), 5 peeling camo
    float bark_color2[3] = {0.12f, 0.09f, 0.07f};  // crevices / lenticels / scars / second patch colour
    float bark_scale = 2.0f;   // feature density per tile
    float fruit_color[3] = {0.45f, 0.35f, 0.15f};
    std::string bark_texture;  // optional, relative path written into exported materials
    std::string leaf_texture;
    std::string flower_texture;
};

// Plant names become file and node names: [A-Za-z0-9_-], 1..64 chars.
bool valid_name(std::string_view name);
// Every texture path field of a species (relative to datasets/); rebase them all in one place.
inline std::vector<std::string*> texture_paths(Species& s) {
    return {&s.bark_texture, &s.leaf_texture, &s.flower_texture, &s.bark_normal, &s.bark_roughness, &s.bark_height, &s.bark_local, &s.bark_local_normal};
}

// Parses the `key = value` preset format. Unknown keys are errors (typos must not pass silently).
bool parse_species(std::string_view text, Species& out, std::string& err);
bool load_species(const std::string& path, Species& out, std::string& err);

struct Stem {
    int level = 0;
    std::vector<Vec3> points;
    std::vector<float> radius;
    int parent = -1;      // stem this one grows from (-1: trunk, root, from the ground); parents come first
    float parent_t = 0;   // attach point along the parent's points, 0..1
};
struct Leaf {
    Vec3 pos, dir, normal;  // attach point, unit long axis, unit face normal
    float length = 0;
    int kind = 0;  // 0 leaf, 1 flower petal
    int stem = -1;      // stem it sits on (-1: basal rosette, from the ground)
    float stem_t = 0;   // along that stem's points, 0..1
};
struct Fruit {
    Vec3 pos, axis;  // centre, unit long axis
    float radius = 0, elong = 1;
    int kind = 0;    // 0 fruit, 1 flower centre disc (daisy, sunflower)
    int stem = -1;
    float stem_t = 0;
};
struct Skeleton {
    std::vector<Stem> stems;
    std::vector<Leaf> leaves;
    std::vector<Fruit> fruits;
    Vec3 bmin, bmax;  // bounds of stems and leaves
};

Skeleton generate(const Species& sp);

struct Part {  // one material's triangles
    int material = 0;
    std::vector<Vec3> pos, nrm;
    std::vector<float> uv;  // 2 per vertex
    // Wind (docs: integrations/WIND.md). The trunk's bend comes from height in the shader; these add the rest.
    std::vector<float> uv2; // TEXCOORD_1: x = branch bend weight 0 (trunk) .. 1 (farthest tip, distance along the
                            // branches), y = phase 0..1 shared by a whole limb (leaves and twigs move with it)
    std::vector<float> uv3; // TEXCOORD_2: x = flutter weight 0 (wood, leaf stalk) .. 1 (leaf tip), y = leaf phase 0..1
    std::vector<float> col; // optional linear RGB multiplier per vertex (3 per vertex): per-leaf colour variation and
                            // baked ambient occlusion; exported as COLOR_0 / displayColor / FBX vertex colours
    std::vector<uint32_t> idx;
    size_t vertex_count() const { return pos.size(); }
    size_t triangle_count() const { return idx.size() / 3; }
};
using Mesh = std::vector<Part>;  // parts with no triangles are omitted

struct LodSettings {
    int radial_max = 12;      // ring segments on the thickest stem
    int radial_min = 3;
    int axial_stride = 1;     // keep every n-th stem point (ends always kept)
    float min_radius = 0.0f;  // drop stems thinner than this fraction of the trunk base radius
    float leaf_keep = 1.0f;   // fraction of leaves kept (scaled up to keep coverage)
    bool billboard = false;   // crossed quads only
    float screen_size = 1.0f; // suggested switch threshold (fraction of screen height)
    int leaf_segment_div = 1; // divide Species::leaf_segments by this (curved leaves get flatter)
};
std::vector<LodSettings> default_lods(int count);  // count clamped to 1..4

enum MaterialId { kBark = 0, kLeaf = 1, kImpostor = 2, kFlower = 3, kFruit = 4, kLeafBack = 5, kFlowerDisc = 6, kMaterialCount = 7 };
struct Material {
    std::string name;
    float color[3];
    bool double_sided;
    bool alpha_mask;
    std::string texture;
    std::string normal_texture;  // tangent-space, OpenGL (+Y) convention
    std::string roughness_texture;  // greyscale roughness
    float translucency = 0;         // > 0: light passes through (leaves, petals); glTF KHR_materials_diffuse_transmission
    bool solid = false;             // translucency means scattering inside a thick body (succulent, fruit), not a thin leaf
    float emissive[3] = {0, 0, 0};  // linear, may exceed 1 (HDR); multiplied by emissive_texture when set
    std::string emissive_texture = {};   // sRGB
    std::string height_texture = {};     // greyscale relief: 0.5 = the mesh surface, black to white = height_m
    float height_m = 0;
};

struct Image {
    int width = 0, height = 0;
    std::vector<uint8_t> rgba;
};

struct Model {
    std::string name;
    std::vector<Material> materials;  // indexed by MaterialId
    std::vector<Mesh> lods;
    std::vector<LodSettings> lod_settings;
    Image impostor;  // baked view for the billboard LOD; written as <name>_impostor.png
    // Other generated images, written next to the model under these file names (materials reference them).
    std::vector<std::pair<std::string, Image>> images;
    // Per-plant wind response, written into every export (glTF extras, USD customData, FBX properties and
    // <name>.mimea.json) for the engine wind shaders. Formulas and sources: integrations/WIND.md.
    struct Wind {
        int medium = 0;          // 0 air, 1 water
        float height = 1;        // m, ground to top
        float sway_hz = 0.5f;    // natural sway frequency of the whole plant (trunk / stem)
        float lean_speed = 20;   // flow speed (m/s) at which the plant leans half of its maximum
        float max_lean = 0.35f;  // radians: largest mean lean of the top before breaking/flattening
        float leaf_size = 0.1f;  // m, sets the flutter amplitude
        float flutter_hz = 4;    // leaf flutter frequency at moderate wind
        float stem_bend = 1;     // 1: the plant bends on its stems; 0: no real stem (grass tuft, seagrass shoot),
                                 // only the blades bend, each from its own base
    } wind;
};

// Procedural leaf atlas (leaf_atlas_cols x leaf_atlas_rows variants, `cell` px each) from the leaf_gen
// parameters: colour with the outline in alpha, tangent-space normal map, and a 4x4 metallic-roughness map
// when leaf_gloss > 0. Base of the leaf at the bottom of each cell (v = 0), tip at the top. Cached.
struct LeafTextures {
    Image color, normal, roughness;
};
LeafTextures make_leaf_textures(const Species& sp, int cell);
struct BarkTextures {
    Image color, normal, roughness, height;
};
// Seamless procedural bark (bark_gen parameters). Cached.
BarkTextures make_bark_textures(const Species& sp, int size);

Mesh build_lod(const Skeleton& sk, const Species& sp, const LodSettings& lod);
// texture_base: folder the species' texture paths are relative to, for features that read textures (autumn
// recolouring of photo leaf textures). Empty = textures are never read.
Model build_model(const Species& sp, int lod_count, const std::string& texture_base = "");
// PNG/JPEG file -> RGBA8 (top row first). False when unreadable.
bool read_image(const std::string& path, Image& out);

// Unlit side views of `mesh` for the billboard LOD: base colour (sRGB, with leaf shade and AO) and alpha, from the
// model's own textures where they can be read (Model::images, then texture_base), else flat colours.
// Framed exactly like the billboard quads: x in [cx-w, cx+w], y in [ymin, ymax], from build_lod's billboard bounds.
// Three views (one per crossed billboard, azimuth 0/60/120 degrees) in a 3:1 atlas of `size`-px cells.
// normal_map receives tangent-space normals in the frame of billboard_normal(); glow (optional) emission / max strength.
Image bake_impostor(const Mesh& mesh, const Skeleton& sk, const Species& sp, const Model& m, const std::string& texture_base, int size,
                    Image* normal_map = nullptr, Image* glow = nullptr);
// Vertex normal of a billboard side facing `n`: half toward the viewer, half up, so the baked normals of leaves
// that face the viewer and of leaves that face the sky both fit in its tangent space.
inline Vec3 billboard_normal(Vec3 n) { return normalize(n + Vec3{0, 1, 0}); }
// Orthographic flat-shaded view of `mesh` ("eyes" for agents and CI). view_dir points from the plant to
// the camera: front {0,0,1}, side {1,0,0}, top {0,1,0} (up = -Z), iso {1,0.8,1}. Framed to the mesh with
// a 5% margin on an opaque `bg` background. No texture sampling; leaf cards use the impostor cut-outs.
// Pass `impostor` (Model::impostor) to texture the billboard LOD.
Image render_view(const Mesh& mesh, const Species& sp, Vec3 view_dir, int width, int height, const float bg[3],
                  const Image* impostor = nullptr);
bool write_png(const Image& img, const std::string& path, std::string& err);

// Exporters. `path` is the output file; OBJ writes one file per LOD next to it.
bool write_obj(const Model& m, const std::string& path, std::string& err);
// <name>.mimea.json next to the model: height, LOD screen sizes and the wind response (Model::Wind) for engine
// import scripts that cannot read glTF extras or FBX properties (Unreal Python).
bool write_metadata(const Model& m, const std::string& path, std::string& err);
std::string wind_json(const Model::Wind& w);

// World flow for the wind/water shaders (src/flow.cpp, integrations/WIND.md).
float beaufort_speed(float beaufort);           // 0..12 (fractional ok) -> mean wind m/s at 10 m
const char* beaufort_text(int beaufort);        // what plants do at that force (NWS land criteria)
struct SeaState { const char* name; float wave_height, period, depth, current; };  // m, s, m, m/s
const SeaState* sea_states(int& count);         // East African coast scenarios
// Linear (Airy) waves: near-bed orbital velocity amplitude (m/s) and wavelength (m) for a wave height, period, depth.
void wave_at_bed(float wave_height, float period, float depth, float& orbital, float& wavelength);

// Scatter (src/scatter.cpp): blue-noise placements over a side x side square centred on the origin.
struct Placement { float x = 0, z = 0, yaw = 0, scale = 1; int variant = 0; };
float default_density(const Species& sp, float height);  // plants per m2
std::vector<Placement> scatter_points(float side, float density, int variants, uint64_t seed, size_t max_count);  // {"medium":"air",...}: shared by glTF extras and the sidecar
bool write_glb(const Model& m, const std::string& path, std::string& err);
bool write_usda(const Model& m, const std::string& path, std::string& err);
// FBX via the Autodesk FBX SDK (build option MIMEA_WITH_FBXSDK). LODs become an FbxLODGroup,
// which Maya, Unreal and Unity import natively. Returns false with a message if built without the SDK.
bool write_fbx(const Model& m, const std::string& path, bool binary, std::string& err);
bool fbx_available();
// Notice required by the FBX SDK licence (section 1.1.5) for software that links the SDK; "" when not linked.
const char* fbx_notice();

}  // namespace mimea
