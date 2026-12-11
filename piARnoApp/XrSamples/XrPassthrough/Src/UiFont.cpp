#include "UiFont.h"
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <memory>

namespace {
constexpr uint32_t atlasTag = 0x315A4650; // PFZ1
constexpr char vertexShader[] = R"glsl(
#extension GL_OVR_multiview2 : require
layout(num_views=2) in;
in vec2 vertexPosition;
in vec2 vertexUv;
uniform mat4 ModelMatrix;
layout(std140) uniform sceneMatrices {
    mat4 view[2];
    mat4 projection[2];
} scene;
out highp vec2 uv;
void main() {
    gl_Position = scene.projection[gl_ViewID_OVR] * scene.view[gl_ViewID_OVR]
        * ModelMatrix * vec4(vertexPosition, 0.0, 1.0);
    uv = vertexUv;
})glsl";

constexpr char fragmentShader[] = R"glsl(
precision mediump float;
in highp vec2 uv;
uniform sampler2D Texture0;
uniform vec4 fragmentColor;
out vec4 outColor;
void main() {
    float ink = texture(Texture0, uv).r;
    if (ink < 0.015) discard;
    outColor = vec4(fragmentColor.rgb, fragmentColor.a * ink);
})glsl";

uint32_t readCodepoint(std::string_view& text) {
    const uint8_t lead = static_cast<uint8_t>(text.front());
    text.remove_prefix(1);
    if (lead < 0x80) return lead;
    const int rest = lead >= 0xc2 && lead <= 0xdf ? 1 :
        (lead >= 0xe0 && lead <= 0xef ? 2 : (lead >= 0xf0 && lead <= 0xf4 ? 3 : 0));
    if (!rest || text.size() < static_cast<size_t>(rest)) return '?';
    uint32_t code = lead & (0x7f >> (rest + 1));
    for (int i = 0; i < rest; ++i) {
        const uint8_t part = static_cast<uint8_t>(text.front());
        if ((part & 0xc0) != 0x80) return '?';
        text.remove_prefix(1);
        code = (code << 6) | (part & 0x3f);
    }
    return code;
}
}

bool UiFont::load(AAssetManager* assets) {
    if (!assets) return false;
    std::unique_ptr<AAsset, decltype(&AAsset_close)> asset{
        AAssetManager_open(assets, "ui-font.atlas", AASSET_MODE_BUFFER), &AAsset_close};
    if (!asset) return false;
    struct Header { uint32_t tag, width, height, em, glyphs; };
    Header header{};
    const auto length = static_cast<size_t>(AAsset_getLength(asset.get()));
    const auto* bytes = static_cast<const uint8_t*>(AAsset_getBuffer(asset.get()));
    if (!bytes || length < sizeof(header)) return false;
    std::memcpy(&header, bytes, sizeof(header));
    if (header.tag != atlasTag || !header.width || !header.height || !header.em ||
        header.width > 2048 || header.height > 2048 || !header.glyphs || header.glyphs > 4096)
        return false;
    const auto pixels = sizeof(header) + sizeof(Glyph) * header.glyphs;
    if (length != pixels + header.width * header.height) return false;

    glyphs.resize(header.glyphs);
    std::memcpy(glyphs.data(), bytes + sizeof(header), sizeof(Glyph) * header.glyphs);
    if (!shader.create(vertexShader, fragmentShader)) {
        destroy();
        return false;
    }
    modelUniform = glGetUniformLocation(shader.program, "ModelMatrix");
    const GLuint block = glGetUniformBlockIndex(shader.program, "sceneMatrices");
    if (modelUniform < 0 || block == GL_INVALID_INDEX || shader.colorLocation < 0) {
        destroy();
        return false;
    }
    glGetActiveUniformBlockiv(shader.program, block, GL_UNIFORM_BLOCK_BINDING, &matricesBinding);

    width = static_cast<float>(header.width);
    height = static_cast<float>(header.height);
    em = static_cast<float>(header.em);
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, header.width, header.height, 0,
                 GL_RED, GL_UNSIGNED_BYTE, bytes + pixels);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    const auto position = static_cast<GLuint>(glGetAttribLocation(shader.program, "vertexPosition"));
    const auto uv = static_cast<GLuint>(glGetAttribLocation(shader.program, "vertexUv"));
    glEnableVertexAttribArray(position);
    glVertexAttribPointer(position, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
    glEnableVertexAttribArray(uv);
    glVertexAttribPointer(uv, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<const void*>(offsetof(Vertex, u)));
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    return true;
}

void UiFont::destroy() {
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vbo);
    glDeleteTextures(1, &texture);
    vao = vbo = texture = 0;
    shader.destroy();
}

const UiFont::Glyph* UiFont::find(uint32_t code) const {
    const auto it = std::lower_bound(glyphs.begin(), glyphs.end(), code,
        [](const Glyph& glyph, uint32_t value) { return glyph.code < value; });
    return it != glyphs.end() && it->code == code ? &*it : nullptr;
}

void UiFont::render(std::string_view text, const OVR::Matrix4f& transform, const color_t* rgba,
                    bool centered, GLuint matrices) {
    if (!texture || text.empty() || !rgba[3]) return;
    vertices.clear();
    const auto* fallback = find('?');
    float advance = 0;
    while (!text.empty()) {
        const auto* glyph = find(readCodepoint(text));
        if (!glyph) glyph = fallback;
        if (!glyph) continue;
        if (glyph->width && glyph->height) {
            const float left = (advance + glyph->left) / em;
            const float right = left + glyph->width / em;
            const float top = -glyph->top / em;
            const float bottom = top - glyph->height / em;
            const float u0 = glyph->x / width, u1 = (glyph->x + glyph->width) / width;
            const float v0 = glyph->y / height, v1 = (glyph->y + glyph->height) / height;
            vertices.insert(vertices.end(), {{left, top, u0, v0}, {left, bottom, u0, v1},
                {right, top, u1, v0}, {right, top, u1, v0}, {left, bottom, u0, v1},
                {right, bottom, u1, v1}});
        }
        advance += glyph->advance;
    }
    if (vertices.empty()) return;

    const auto model = (transform * OVR::Matrix4f::Translation(
        centered ? -advance / (2 * em) : 0, centered ? -.33f : 0, 0)).Transposed();
    glUseProgram(shader.program);
    glUniformMatrix4fv(modelUniform, 1, GL_FALSE, &model.M[0][0]);
    glUniform4f(shader.colorLocation, rgba[0] / 255.f, rgba[1] / 255.f, rgba[2] / 255.f, rgba[3] / 255.f);
    glBindBufferBase(GL_UNIFORM_BUFFER, matricesBinding, matrices);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STREAM_DRAW);
    glDepthMask(GL_FALSE);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));
    glDepthMask(GL_TRUE);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
}
