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

private:
    struct DrawPart {
        unsigned vao = 0, vbo = 0, ebo = 0;
        int count = 0;
        float color[3] = {1, 1, 1};
        unsigned tex = 0;
        bool two_sided = false, alpha_mask = false;
    };
    void clear_model();
    void resize(int w, int h);
    unsigned texture(const std::string& path);  // cached; 0 when the file is missing or unreadable

    unsigned prog_ = 0, grid_prog_ = 0;
    unsigned grid_vao_ = 0;
    unsigned ms_fbo_ = 0, ms_color_ = 0, ms_depth_ = 0, fbo_ = 0, color_tex_ = 0;
    int w_ = 0, h_ = 0, samples_ = 4;
    std::vector<std::vector<DrawPart>> lods_;
    std::map<std::string, unsigned> tex_cache_;
    unsigned impostor_tex_ = 0, white_tex_ = 0;
    std::vector<unsigned> uploaded_;  // UI images (thumbnails)
    std::map<std::string, unsigned> generated_;  // in-memory model textures (generated leaf atlas)
    float height_ = 1;
    mimea::Model::Wind wind_;
    std::string info_;
};

}  // namespace studio
