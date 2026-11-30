// ---------------------------------------------------------------------------
// GraphicsDevice: OpenGL 3.3 core backend (non-Windows).
//
// Draws what the engine actually asks a renderer for - a cleared frame, a
// look-at camera, and lit boxes, spheres and capsules - with the same
// conventions as the Direct3D 11 backend, so a scene looks the same on both:
// unit primitives spanning +/-1, the camera at (0, 5, -15) looking at the
// origin, and the same single directional light.
//
// Matrices come from DirectXMath (row vectors, left-handed, depth in [0, 1]).
// They are uploaded to GLSL untransposed: GLSL reads the row-major memory as
// the transpose, and M^T * v is exactly DirectX's mul(v, M), so the shader
// multiplies matrix-by-vector without any conversion. Only the depth range
// needs adjusting, done in the vertex shader rather than with glClipControl,
// which macOS's GL 4.1 lacks.
//
// Not provided here: the Direct3D resource loaders, which return
// ID3D11Texture2D*, and the post-processing passes. Nothing in the engine's
// runtime path calls them, and leaving them undefined makes a future caller a
// link error rather than a renderer that silently draws nothing.
// ---------------------------------------------------------------------------

#include "GraphicsDevice.h"
#include "Logger.h"
#include "OpenGLFunctions.h"
#include "Platform.h"

#include <SDL.h>

#include <cmath>
#include <cstddef>   // offsetof
#include <cstdint>
#include <string>
#include <vector>

// PNG writing for SaveScreenshot. STATIC keeps the implementation private to
// this file, so it cannot clash with another translation unit that wants it.
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#if defined(__GNUC__)
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wunused-function"
    #pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include "stb_image_write.h"
#if defined(__GNUC__)
    #pragma GCC diagnostic pop
#endif

namespace Nexus {

namespace {

using namespace DirectX;

constexpr const char* kVertexShader = R"(#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;

uniform mat4 uWorld;
uniform mat4 uViewProjection;

out vec3 vNormal;

void main() {
    // See the file header: matrices arrive as DirectXMath row-major memory,
    // which GLSL reads as their transpose, so matrix * vector here is
    // DirectX's mul(vector, matrix).
    vec4 world = uWorld * vec4(aPosition, 1.0);
    vNormal = mat3(uWorld) * aNormal;
    gl_Position = uViewProjection * world;

    // DirectX projections put depth in [0, w]; OpenGL clips to [-w, w].
    gl_Position.z = gl_Position.z * 2.0 - gl_Position.w;
}
)";

constexpr const char* kFragmentShader = R"(#version 330 core
in vec3 vNormal;

uniform vec4 uColor;

out vec4 fragColor;

void main() {
    // Identical to the Direct3D 11 backend's pixel shader.
    vec3 lightDir = normalize(vec3(1.0, 1.0, -1.0));
    float lighting = clamp(dot(normalize(vNormal), lightDir), 0.0, 1.0) * 0.8 + 0.2;
    fragColor = vec4(uColor.rgb * lighting, uColor.a);
}
)";

struct GLVertex {
    float px, py, pz;
    float nx, ny, nz;
};

/// One indexed triangle mesh on the GPU.
struct GLMesh {
    GLuint vao = 0;
    GLuint vbo = 0;
    GLuint ibo = 0;
    GLsizei indexCount = 0;
};

GLMesh UploadMesh(const std::vector<GLVertex>& vertices, const std::vector<std::uint32_t>& indices) {
    GLMesh mesh;
    gl.GenVertexArrays(1, &mesh.vao);
    gl.GenBuffers(1, &mesh.vbo);
    gl.GenBuffers(1, &mesh.ibo);

    gl.BindVertexArray(mesh.vao);

    gl.BindBuffer(GL_ARRAY_BUFFER, mesh.vbo);
    gl.BufferData(GL_ARRAY_BUFFER,
                  static_cast<GLsizeiptr>(vertices.size() * sizeof(GLVertex)),
                  vertices.data(), GL_STATIC_DRAW);

    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.ibo);
    gl.BufferData(GL_ELEMENT_ARRAY_BUFFER,
                  static_cast<GLsizeiptr>(indices.size() * sizeof(std::uint32_t)),
                  indices.data(), GL_STATIC_DRAW);

    gl.EnableVertexAttribArray(0);
    gl.VertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GLVertex),
                           reinterpret_cast<const void*>(offsetof(GLVertex, px)));
    gl.EnableVertexAttribArray(1);
    gl.VertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(GLVertex),
                           reinterpret_cast<const void*>(offsetof(GLVertex, nx)));

    gl.BindVertexArray(0);

    mesh.indexCount = static_cast<GLsizei>(indices.size());
    return mesh;
}

void DestroyMesh(GLMesh& mesh) {
    if (mesh.ibo) gl.DeleteBuffers(1, &mesh.ibo);
    if (mesh.vbo) gl.DeleteBuffers(1, &mesh.vbo);
    if (mesh.vao) gl.DeleteVertexArrays(1, &mesh.vao);
    mesh = GLMesh{};
}

/// Unit cube spanning +/-1, four vertices per face so each face gets its own
/// normal - the same geometry as the Direct3D backend.
GLMesh CreateBox() {
    struct Face { float nx, ny, nz; float ux, uy, uz; float vx, vy, vz; };
    // Outward normal, and two in-plane axes whose cross product is the normal.
    const Face faces[6] = {
        { 0, 0,-1,   1, 0, 0,   0, 1, 0},
        { 0, 0, 1,  -1, 0, 0,   0, 1, 0},
        {-1, 0, 0,   0, 0,-1,   0, 1, 0},
        { 1, 0, 0,   0, 0, 1,   0, 1, 0},
        { 0, 1, 0,   1, 0, 0,   0, 0, 1},
        { 0,-1, 0,   1, 0, 0,   0, 0,-1},
    };

    std::vector<GLVertex> vertices;
    std::vector<std::uint32_t> indices;
    for (const Face& f : faces) {
        const std::uint32_t base = static_cast<std::uint32_t>(vertices.size());
        const float corners[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        for (const auto& c : corners) {
            vertices.push_back({
                f.nx + c[0] * f.ux + c[1] * f.vx,
                f.ny + c[0] * f.uy + c[1] * f.vy,
                f.nz + c[0] * f.uz + c[1] * f.vz,
                f.nx, f.ny, f.nz});
        }
        indices.insert(indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
    return UploadMesh(vertices, indices);
}

/// Unit UV sphere of radius 1.
GLMesh CreateSphere(int stacks, int slices) {
    std::vector<GLVertex> vertices;
    std::vector<std::uint32_t> indices;

    for (int stack = 0; stack <= stacks; ++stack) {
        const float phi = XM_PI * static_cast<float>(stack) / static_cast<float>(stacks);
        for (int slice = 0; slice <= slices; ++slice) {
            const float theta = XM_2PI * static_cast<float>(slice) / static_cast<float>(slices);
            const float x = std::sin(phi) * std::cos(theta);
            const float y = std::cos(phi);
            const float z = std::sin(phi) * std::sin(theta);
            vertices.push_back({x, y, z, x, y, z});   // radius 1: position is the normal
        }
    }

    const std::uint32_t ring = static_cast<std::uint32_t>(slices + 1);
    for (int stack = 0; stack < stacks; ++stack) {
        for (int slice = 0; slice < slices; ++slice) {
            const std::uint32_t a = static_cast<std::uint32_t>(stack) * ring + static_cast<std::uint32_t>(slice);
            const std::uint32_t b = a + ring;
            indices.insert(indices.end(), {a, b, a + 1, a + 1, b, b + 1});
        }
    }
    return UploadMesh(vertices, indices);
}

/// Open cylinder of radius 1 spanning y in [-1, 1]; capsules cap it with two
/// spheres, so it needs no end discs.
GLMesh CreateCylinder(int slices) {
    std::vector<GLVertex> vertices;
    std::vector<std::uint32_t> indices;

    for (int slice = 0; slice <= slices; ++slice) {
        const float theta = XM_2PI * static_cast<float>(slice) / static_cast<float>(slices);
        const float x = std::cos(theta);
        const float z = std::sin(theta);
        vertices.push_back({x, -1.0f, z, x, 0.0f, z});
        vertices.push_back({x,  1.0f, z, x, 0.0f, z});
    }

    for (int slice = 0; slice < slices; ++slice) {
        const std::uint32_t a = static_cast<std::uint32_t>(slice) * 2;
        indices.insert(indices.end(), {a, a + 1, a + 2, a + 2, a + 1, a + 3});
    }
    return UploadMesh(vertices, indices);
}

GLuint CompileShader(GLenum type, const char* source, const char* label) {
    const GLuint shader = gl.CreateShader(type);
    gl.ShaderSource(shader, 1, &source, nullptr);
    gl.CompileShader(shader);

    GLint ok = GL_FALSE;
    gl.GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        char log[1024] = {};
        gl.GetShaderInfoLog(shader, sizeof(log), nullptr, log);
        Logger::Error(std::string("Failed to compile ") + label + " shader: " + log);
        gl.DeleteShader(shader);
        return 0;
    }
    return shader;
}

GLuint LinkProgram(GLuint vertexShader, GLuint fragmentShader) {
    const GLuint program = gl.CreateProgram();
    gl.AttachShader(program, vertexShader);
    gl.AttachShader(program, fragmentShader);
    gl.LinkProgram(program);

    GLint ok = GL_FALSE;
    gl.GetProgramiv(program, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        char log[1024] = {};
        gl.GetProgramInfoLog(program, sizeof(log), nullptr, log);
        Logger::Error(std::string("Failed to link primitive shader program: ") + log);
        gl.DeleteProgram(program);
        return 0;
    }
    return program;
}

const char* GLString(GLenum name) {
    const GLubyte* value = gl.GetString(name);
    return value ? reinterpret_cast<const char*>(value) : "(unknown)";
}

} // namespace

struct GraphicsDevice::OpenGLState {
    SDL_Window* window = nullptr;
    SDL_GLContext context = nullptr;

    GLuint program = 0;
    GLint uWorld = -1;
    GLint uViewProjection = -1;
    GLint uColor = -1;

    GLMesh box;
    GLMesh sphere;
    GLMesh cylinder;

    /// Size of the framebuffer in pixels. Differs from the window size on
    /// high-DPI displays, and is re-read every frame so a resize just works.
    int drawableWidth = 0;
    int drawableHeight = 0;

    // Kept so the projection can be rebuilt when the aspect ratio changes.
    XMFLOAT3 eye = {0.0f, 5.0f, -15.0f};
    XMFLOAT3 target = {0.0f, 0.0f, 0.0f};
    XMFLOAT3 up = {0.0f, 1.0f, 0.0f};

    XMFLOAT4X4 viewProjection = {};

    XMFLOAT4 clearColor = {0.10f, 0.12f, 0.16f, 1.0f};
};

GraphicsDevice::GraphicsDevice()
    : gl_(std::make_unique<OpenGLState>()) {
}

GraphicsDevice::~GraphicsDevice() {
    Shutdown();
}

bool GraphicsDevice::Initialize(HWND windowHandle, int width, int height, bool fullscreen) {
    width_ = width;
    height_ = height;
    fullscreen_ = fullscreen;

    gl_->window = Platform::GetSDLWindow(windowHandle);
    if (gl_->window == nullptr) {
        Logger::Error("OpenGL renderer needs an SDL window; none was provided");
        return false;
    }

    gl_->context = SDL_GL_CreateContext(gl_->window);
    if (gl_->context == nullptr) {
        Logger::Error("Failed to create an OpenGL 3.3 core context: " + std::string(SDL_GetError()));
        return false;
    }
    SDL_GL_MakeCurrent(gl_->window, gl_->context);

    if (!LoadOpenGLFunctions()) {
        Logger::Error("OpenGL driver is missing required entry points");
        Shutdown();
        return false;
    }

    Logger::Info(std::string("OpenGL renderer: ") + GLString(GL_RENDERER) +
                 " | " + GLString(GL_VERSION) + " | " + GLString(GL_VENDOR));

    // The engine paces its own frames (FrameClock), so a blocking swap would
    // only fight it. Failure is fine: some drivers force vsync either way.
    SDL_GL_SetSwapInterval(0);

    if (fullscreen_) {
        SDL_SetWindowFullscreen(gl_->window, SDL_WINDOW_FULLSCREEN_DESKTOP);
    }

    const GLuint vs = CompileShader(GL_VERTEX_SHADER, kVertexShader, "vertex");
    const GLuint fs = CompileShader(GL_FRAGMENT_SHADER, kFragmentShader, "fragment");
    if (vs == 0 || fs == 0) {
        if (vs) gl.DeleteShader(vs);
        if (fs) gl.DeleteShader(fs);
        Shutdown();
        return false;
    }

    gl_->program = LinkProgram(vs, fs);
    gl.DeleteShader(vs);
    gl.DeleteShader(fs);
    if (gl_->program == 0) {
        Shutdown();
        return false;
    }

    gl_->uWorld = gl.GetUniformLocation(gl_->program, "uWorld");
    gl_->uViewProjection = gl.GetUniformLocation(gl_->program, "uViewProjection");
    gl_->uColor = gl.GetUniformLocation(gl_->program, "uColor");

    InitializePrimitiveRendering();

    Logger::Info("Graphics Device initialized successfully (OpenGL)");
    return true;
}

void GraphicsDevice::Shutdown() {
    if (!gl_ || gl_->context == nullptr) {
        return;
    }

    // GL objects belong to the context; it has to be current to free them.
    SDL_GL_MakeCurrent(gl_->window, gl_->context);

    DestroyMesh(gl_->box);
    DestroyMesh(gl_->sphere);
    DestroyMesh(gl_->cylinder);

    if (gl_->program && gl.DeleteProgram) {
        gl.DeleteProgram(gl_->program);
    }
    gl_->program = 0;

    SDL_GL_DeleteContext(gl_->context);
    gl_->context = nullptr;
    gl_->window = nullptr;
}

void* GraphicsDevice::GetNativeContext() const {
    return gl_ ? gl_->context : nullptr;
}

void GraphicsDevice::InitializePrimitiveRendering() {
    // Same camera as the Direct3D backend.
    SetupBasicCamera(XMFLOAT3(0.0f, 5.0f, -15.0f), XMFLOAT3(0.0f, 0.0f, 0.0f), XMFLOAT3(0.0f, 1.0f, 0.0f));

    gl_->box = CreateBox();
    gl_->sphere = CreateSphere(24, 32);
    gl_->cylinder = CreateCylinder(32);
}

void GraphicsDevice::SetupBasicCamera(const XMFLOAT3& position, const XMFLOAT3& target, const XMFLOAT3& up) {
    gl_->eye = position;
    gl_->target = target;
    gl_->up = up;

    const XMMATRIX view = XMMatrixLookAtLH(XMLoadFloat3(&position), XMLoadFloat3(&target), XMLoadFloat3(&up));

    const int w = gl_->drawableWidth > 0 ? gl_->drawableWidth : width_;
    const int h = gl_->drawableHeight > 0 ? gl_->drawableHeight : height_;
    const float aspect = (w > 0 && h > 0) ? static_cast<float>(w) / static_cast<float>(h) : 16.0f / 9.0f;
    const XMMATRIX projection = XMMatrixPerspectiveFovLH(XM_PIDIV4, aspect, 0.1f, 1000.0f);

    XMStoreFloat4x4(&viewMatrix_, view);
    XMStoreFloat4x4(&projectionMatrix_, projection);
    XMStoreFloat4x4(&gl_->viewProjection, XMMatrixMultiply(view, projection));
}

void GraphicsDevice::BeginFrame() {
    if (gl_->context == nullptr) return;

    // Follow window resizes (and the high-DPI drawable size) every frame. It
    // is one cheap query, and there is no resize callback to forget to wire.
    int w = 0;
    int h = 0;
    SDL_GL_GetDrawableSize(gl_->window, &w, &h);
    if (w != gl_->drawableWidth || h != gl_->drawableHeight) {
        gl_->drawableWidth = w;
        gl_->drawableHeight = h;
        gl.Viewport(0, 0, w, h);
        SetupBasicCamera(gl_->eye, gl_->target, gl_->up);
    }

    // The Direct3D backend never clears between frames; this one does.
    Clear(gl_->clearColor);

    gl.Enable(GL_DEPTH_TEST);
    gl.DepthFunc(GL_LESS);
    gl.DepthMask(GL_TRUE);
    gl.Disable(GL_BLEND);
}

void GraphicsDevice::EndFrame() {
}

void GraphicsDevice::Present() {
    if (gl_->context == nullptr) return;
    SDL_GL_SwapWindow(gl_->window);
}

void GraphicsDevice::Clear(const XMFLOAT4& color) {
    if (gl_->context == nullptr) return;
    gl.ClearColor(color.x, color.y, color.z, color.w);
    gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
}

void GraphicsDevice::SetViewport(int x, int y, int width, int height) {
    if (gl_->context == nullptr) return;
    // The engine's coordinates are Direct3D's, with the origin top-left;
    // OpenGL's is bottom-left.
    gl.Viewport(x, gl_->drawableHeight - y - height, width, height);
}

bool GraphicsDevice::IsDeviceLost() {
    // OpenGL has no device-lost state the application must recover from on
    // the platforms this backend targets.
    return false;
}

bool GraphicsDevice::ResetDevice() {
    return gl_->context != nullptr;
}

namespace {

void DrawMesh(const GLMesh& mesh, GLint uWorld, GLint uColor,
              const XMMATRIX& world, const XMFLOAT4& color) {
    XMFLOAT4X4 worldMatrix;
    XMStoreFloat4x4(&worldMatrix, world);

    gl.UniformMatrix4fv(uWorld, 1, GL_FALSE, &worldMatrix._11);
    gl.Uniform4fv(uColor, 1, &color.x);

    gl.BindVertexArray(mesh.vao);
    gl.DrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
}

} // namespace

void GraphicsDevice::RenderBox(const XMFLOAT3& position, const XMFLOAT3& size, const XMFLOAT4& color) {
    if (gl_->program == 0) return;

    gl.UseProgram(gl_->program);
    gl.UniformMatrix4fv(gl_->uViewProjection, 1, GL_FALSE, &gl_->viewProjection._11);

    // `size` scales the +/-1 unit cube, so it is a half-extent - as in the
    // Direct3D backend.
    const XMMATRIX world = XMMatrixScaling(size.x, size.y, size.z) *
                           XMMatrixTranslation(position.x, position.y, position.z);
    DrawMesh(gl_->box, gl_->uWorld, gl_->uColor, world, color);
}

void GraphicsDevice::RenderSphere(const XMFLOAT3& position, float radius, const XMFLOAT4& color) {
    if (gl_->program == 0) return;

    gl.UseProgram(gl_->program);
    gl.UniformMatrix4fv(gl_->uViewProjection, 1, GL_FALSE, &gl_->viewProjection._11);

    const XMMATRIX world = XMMatrixScaling(radius, radius, radius) *
                           XMMatrixTranslation(position.x, position.y, position.z);
    DrawMesh(gl_->sphere, gl_->uWorld, gl_->uColor, world, color);
}

void GraphicsDevice::RenderCapsule(const XMFLOAT3& position, float radius, float height, const XMFLOAT4& color) {
    if (gl_->program == 0) return;

    // `height` is the length of the cylindrical section - the distance between
    // the centres of the two end spheres - which is how physics engines
    // usually describe a capsule. The Direct3D backend draws a sphere here.
    const float halfLength = height > 0.0f ? height * 0.5f : 0.0f;

    gl.UseProgram(gl_->program);
    gl.UniformMatrix4fv(gl_->uViewProjection, 1, GL_FALSE, &gl_->viewProjection._11);

    if (halfLength > 0.0f) {
        const XMMATRIX body = XMMatrixScaling(radius, halfLength, radius) *
                              XMMatrixTranslation(position.x, position.y, position.z);
        DrawMesh(gl_->cylinder, gl_->uWorld, gl_->uColor, body, color);
    }

    for (const float end : {-halfLength, halfLength}) {
        const XMMATRIX cap = XMMatrixScaling(radius, radius, radius) *
                             XMMatrixTranslation(position.x, position.y + end, position.z);
        DrawMesh(gl_->sphere, gl_->uWorld, gl_->uColor, cap, color);
    }
}

void GraphicsDevice::SetBloomEnabled(bool enabled) {
    bloomEnabled_ = enabled;
}

void GraphicsDevice::SetHeatHazeEnabled(bool enabled) {
    heatHazeEnabled_ = enabled;
}

void GraphicsDevice::SetShadowsEnabled(bool enabled) {
    shadowsEnabled_ = enabled;
}

void GraphicsDevice::SetShadowMapSize(int size) {
    shadowMapSize_ = size;
}

bool GraphicsDevice::SaveScreenshot(const std::string& path) {
    if (gl_->context == nullptr || gl_->drawableWidth <= 0 || gl_->drawableHeight <= 0) {
        Logger::Error("SaveScreenshot: no frame has been drawn yet");
        return false;
    }

    const int w = gl_->drawableWidth;
    const int h = gl_->drawableHeight;
    std::vector<unsigned char> pixels(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);

    // Read the frame being drawn, before Present() swaps it away.
    gl.ReadBuffer(GL_BACK);
    gl.PixelStorei(GL_PACK_ALIGNMENT, 1);
    gl.ReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

    // OpenGL's first row is the bottom of the image; PNG's is the top. The
    // flag is file-local state here (STB_IMAGE_WRITE_STATIC).
    stbi_flip_vertically_on_write(1);
    if (!stbi_write_png(path.c_str(), w, h, 4, pixels.data(), w * 4)) {
        Logger::Error("SaveScreenshot: could not write " + path);
        return false;
    }

    Logger::Info("Saved screenshot " + path + " (" + std::to_string(w) + "x" + std::to_string(h) + ")");
    return true;
}

} // namespace Nexus
