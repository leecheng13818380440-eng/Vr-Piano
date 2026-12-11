#pragma once

#include "XrPassthroughGl.h"
#include <android/asset_manager.h>
#include <string_view>

class UiFont {
public:
    bool load(AAssetManager* assets);
    void destroy();
    void render(std::string_view text, const OVR::Matrix4f& transform, const color_t* rgba,
                bool centered, GLuint matrices);

private:
    // Matches the little-endian glyph records in the generated asset.
    struct Glyph {
        uint32_t code;
        uint16_t x, y, width, height;
        int16_t left, top;
        float advance;
    };
    static_assert(sizeof(Glyph) == 20);

    const Glyph* find(uint32_t code) const;
    Program shader{};
    GLint modelUniform = -1, matricesBinding = 0;
    GLuint texture = 0, vao = 0, vbo = 0;
    float width = 0, height = 0, em = 0;
    std::vector<Glyph> glyphs;
    struct Vertex { float x, y, u, v; };
    std::vector<Vertex> vertices;
};
