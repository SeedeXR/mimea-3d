// stb_image_write implementation (public domain, github.com/nothings/stb), isolated in its own unit so
// the rest of the core keeps -Wall -Wextra -Wpedantic. Only the in-memory writer is used.
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "stb_image_write.h"

// stb_image (PNG/JPEG decoding) with internal linkage: the studio and tests compile their own copy.
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb_image.h"

#include <string>

#include "mimea.h"

namespace mimea {
bool read_image(const std::string& path, Image& out) {
    int w = 0, h = 0, n = 0;
    unsigned char* px = stbi_load(path.c_str(), &w, &h, &n, 4);
    if (!px) return false;
    out.width = w, out.height = h;
    out.rgba.assign(px, px + size_t(w) * size_t(h) * 4);
    stbi_image_free(px);
    return true;
}
}  // namespace mimea
