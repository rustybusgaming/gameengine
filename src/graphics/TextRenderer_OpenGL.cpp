// ---------------------------------------------------------------------------
// TextRenderer: OpenGL backend (non-Windows).
//
// Glyphs come from stb_easy_font, which turns a string into untextured quads
// - no font file, no atlas, nothing to load from disk - which suits a debug
// overlay. It draws through whatever OpenGL context is current, which is the
// renderer's, so the Direct3D device arguments to Initialize() are ignored.
// ---------------------------------------------------------------------------

#include "TextRenderer.h"
#include "Logger.h"
#include "OpenGLFunctions.h"

#include <vector>

#if defined(__GNUC__)
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wunused-function"   // stb_easy_font_width & co.
#endif
#include "stb_easy_font.h"
#if defined(__GNUC__)
    #pragma GCC diagnostic pop
#endif

namespace Nexus {

namespace {

constexpr const char* kTextVertexShader = R"(#version 330 core
layout(location = 0) in vec2 aPosition;   // pixels, origin top-left
uniform vec2 uScreenSize;
void main() {
    vec2 ndc = vec2(aPosition.x / uScreenSize.x * 2.0 - 1.0,
                    1.0 - aPosition.y / uScreenSize.y * 2.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
}
)";

constexpr const char* kTextFragmentShader = R"(#version 330 core
uniform vec4 uColor;
out vec4 fragColor;
void main() {
    fragColor = uColor;
}
)";

/// stb_easy_font's glyphs are about 7 pixels tall: legible on a terminal-sized
/// window, too small at 1280x720. scale 1.0 maps to this.
constexpr float kBaseScale = 2.0f;

/// stb_easy_font emits one 16-byte vertex per quad corner; this matches it.
struct EasyFontVertex {
    float x, y, z;
    unsigned char color[4];
};

GLuint Compile(GLenum type, const char* source) {
    const GLuint shader = gl.CreateShader(type);
    gl.ShaderSource(shader, 1, &source, nullptr);
    gl.CompileShader(shader);
    GLint ok = GL_FALSE;
    gl.GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        char log[512] = {};
        gl.GetShaderInfoLog(shader, sizeof(log), nullptr, log);
        Logger::Error(std::string("TextRenderer: shader compile failed: ") + log);
        gl.DeleteShader(shader);
        return 0;
    }
    return shader;
}

} // namespace

struct TextRenderer::OpenGLState {
    GLuint program = 0;
    GLuint vao = 0;
    GLuint vbo = 0;
    GLint uScreenSize = -1;
    GLint uColor = -1;

    // Reused between calls so steady-state text drawing does not allocate.
    std::vector<char> text;
    std::vector<EasyFontVertex> quads;
    std::vector<float> triangles;
};

TextRenderer::TextRenderer()
    : gl_(std::make_unique<OpenGLState>()) {
}

TextRenderer::~TextRenderer() {
    Shutdown();
}

bool TextRenderer::Initialize(ID3D11Device* device, ID3D11DeviceContext* context) {
    (void)device;
    (void)context;

    if (initialized_) return true;

    if (gl.CreateShader == nullptr) {
        // The renderer loads the GL entry points; with no renderer there is
        // nothing current to draw into.
        Logger::Error("TextRenderer: OpenGL is not initialised");
        return false;
    }

    const GLuint vs = Compile(GL_VERTEX_SHADER, kTextVertexShader);
    const GLuint fs = Compile(GL_FRAGMENT_SHADER, kTextFragmentShader);
    if (vs == 0 || fs == 0) {
        if (vs) gl.DeleteShader(vs);
        if (fs) gl.DeleteShader(fs);
        return false;
    }

    gl_->program = gl.CreateProgram();
    gl.AttachShader(gl_->program, vs);
    gl.AttachShader(gl_->program, fs);
    gl.LinkProgram(gl_->program);
    gl.DeleteShader(vs);
    gl.DeleteShader(fs);

    GLint linked = GL_FALSE;
    gl.GetProgramiv(gl_->program, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        Logger::Error("TextRenderer: shader link failed");
        gl.DeleteProgram(gl_->program);
        gl_->program = 0;
        return false;
    }

    gl_->uScreenSize = gl.GetUniformLocation(gl_->program, "uScreenSize");
    gl_->uColor = gl.GetUniformLocation(gl_->program, "uColor");

    gl.GenVertexArrays(1, &gl_->vao);
    gl.GenBuffers(1, &gl_->vbo);
    gl.BindVertexArray(gl_->vao);
    gl.BindBuffer(GL_ARRAY_BUFFER, gl_->vbo);
    gl.EnableVertexAttribArray(0);
    gl.VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    gl.BindVertexArray(0);

    initialized_ = true;
    return true;
}

void TextRenderer::Shutdown() {
    if (!initialized_) return;

    if (gl.DeleteBuffers && gl_->vbo) gl.DeleteBuffers(1, &gl_->vbo);
    if (gl.DeleteVertexArrays && gl_->vao) gl.DeleteVertexArrays(1, &gl_->vao);
    if (gl.DeleteProgram && gl_->program) gl.DeleteProgram(gl_->program);
    gl_->vbo = gl_->vao = gl_->program = 0;

    initialized_ = false;
}

void TextRenderer::RenderText(const std::string& text, float x, float y, float scale,
                              const DirectX::XMFLOAT4& color) {
    if (!initialized_ || text.empty()) return;

    GLint viewport[4] = {0, 0, 0, 0};
    gl.GetIntegerv(GL_VIEWPORT, viewport);
    if (viewport[2] <= 0 || viewport[3] <= 0) return;

    const float pixelScale = kBaseScale * (scale > 0.0f ? scale : 1.0f);

    // stb_easy_font takes a mutable, NUL-terminated buffer.
    gl_->text.assign(text.begin(), text.end());
    gl_->text.push_back('\0');

    // stb's guidance is ~270 bytes of vertex data per character.
    gl_->quads.resize(text.size() * 270 / sizeof(EasyFontVertex) + 4);
    const int quadCount = stb_easy_font_print(
        0.0f, 0.0f, gl_->text.data(), nullptr, gl_->quads.data(),
        static_cast<int>(gl_->quads.size() * sizeof(EasyFontVertex)));
    if (quadCount <= 0) return;

    // Quads to triangles, scaled and placed. stb lays glyphs out from the
    // origin in its own unit; scaling around the origin and then offsetting
    // keeps the requested (x, y) as the top-left of the text.
    //
    // The buffer holds the text twice: first nudged down-right as a drop
    // shadow, then in place. One upload, two draws.
    const float shadowOffset = pixelScale * 0.5f;
    const size_t floatsPerCopy = static_cast<size_t>(quadCount) * 12;
    gl_->triangles.clear();
    gl_->triangles.reserve(floatsPerCopy * 2);
    for (const float offset : {shadowOffset, 0.0f}) {
        for (int q = 0; q < quadCount; ++q) {
            const EasyFontVertex* v = &gl_->quads[static_cast<size_t>(q) * 4];
            for (const int corner : {0, 1, 2, 0, 2, 3}) {
                gl_->triangles.push_back(x + offset + v[corner].x * pixelScale);
                gl_->triangles.push_back(y + offset + v[corner].y * pixelScale);
            }
        }
    }

    // Overlay state: no depth, alpha blending. Depth testing is restored to
    // what it was so a caller drawing 3D afterwards is unaffected.
    const GLboolean depthWasEnabled = gl.IsEnabled(GL_DEPTH_TEST);
    const GLboolean blendWasEnabled = gl.IsEnabled(GL_BLEND);
    gl.Disable(GL_DEPTH_TEST);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    gl.UseProgram(gl_->program);
    gl.Uniform2f(gl_->uScreenSize, static_cast<float>(viewport[2]), static_cast<float>(viewport[3]));

    gl.BindVertexArray(gl_->vao);
    gl.BindBuffer(GL_ARRAY_BUFFER, gl_->vbo);
    gl.BufferData(GL_ARRAY_BUFFER,
                  static_cast<GLsizeiptr>(gl_->triangles.size() * sizeof(float)),
                  gl_->triangles.data(), GL_STREAM_DRAW);

    const GLsizei verticesPerCopy = static_cast<GLsizei>(floatsPerCopy / 2);

    // The shadow keeps the overlay readable over any part of the scene.
    const float shadow[4] = {0.0f, 0.0f, 0.0f, 0.6f * color.w};
    gl.Uniform4fv(gl_->uColor, 1, shadow);
    gl.DrawArrays(GL_TRIANGLES, 0, verticesPerCopy);

    gl.Uniform4fv(gl_->uColor, 1, &color.x);
    gl.DrawArrays(GL_TRIANGLES, verticesPerCopy, verticesPerCopy);

    gl.BindVertexArray(0);

    if (depthWasEnabled) gl.Enable(GL_DEPTH_TEST);
    if (!blendWasEnabled) gl.Disable(GL_BLEND);
}

bool TextRenderer::CreateBitmapFont() {
    // stb_easy_font needs no font texture.
    return true;
}

} // namespace Nexus
