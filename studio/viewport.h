// OpenGL 3.3 viewport renderer for Mimea Studio (offscreen MSAA framebuffer shown as an ImGui image).
#pragma once
#include <map>
#include <string>
#include <vector>

#include "ui.h"

namespace studio {

class GlViewport final : public ViewportRenderer {
public:
    GlViewport() = default;
    ~GlViewport() override;
    bool init(std::string& err);  // needs a current GL 3.3 context with glad loaded
    void set_model(const mimea::Model* m, const mimea::Species& sp, const std::string& datasets_dir) override;
    ImTextureID render(int w, int h, const ViewState& v, double time) override;
    std::string info() const override { return info_; }
    ImTextureID upload_image(const mimea::Image& img) override;

    enum class Map { Color, Normal, Grey };  // sRGB colour + alpha, tangent-space normal, one linear channel

private:
    struct DrawPart {
        unsigned vao = 0, vbo = 0, ebo = 0;
        int count = 0;
        float color[3] = {1, 1, 1};
        float emissive[3] = {0, 0, 0}, translucency = 0, height_m = 0;
        unsigned tex = 0, normal = 0, rough = 0, glow = 0, height = 0;
        bool two_sided = false, alpha_mask = false, solid = false;
    };
    void clear_model();
    void resize(int w, int h);
    void draw_bloom(int w, int h);
    unsigned texture(const std::string& path, Map kind);  // cached; 0 when the file is missing or unreadable

    static constexpr int kBloomLevels = 5;
    unsigned prog_ = 0, grid_prog_ = 0, bloom_prog_ = 0, post_prog_ = 0;
    unsigned hdr_fbo_ = 0, hdr_tex_ = 0, bloom_fbo_[kBloomLevels] = {}, bloom_tex_[kBloomLevels] = {};
    bool bloom_ready_ = false;
    unsigned grid_vao_ = 0;
    unsigned ms_fbo_ = 0, ms_color_ = 0, ms_depth_ = 0, fbo_ = 0, color_tex_ = 0;
    int w_ = 0, h_ = 0, samples_ = 4;
    std::vector<std::vector<DrawPart>> lods_;
    std::map<std::string, unsigned> tex_cache_;
    unsigned white_tex_ = 0;
    std::vector<unsigned> uploaded_;  // UI images (thumbnails)
    std::map<std::string, unsigned> generated_;  // in-memory model textures (impostor, generated leaves and bark)
    float height_ = 1;
    mimea::Model::Wind wind_;
    std::string info_;
};

}  // namespace studio
