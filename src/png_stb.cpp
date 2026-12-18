// stb_image_write implementation (public domain, github.com/nothings/stb), isolated in its own unit so
// the rest of the core keeps -Wall -Wextra -Wpedantic. Only the in-memory writer is used.
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "stb_image_write.h"
