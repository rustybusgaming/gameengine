#pragma once

#include "Platform.h"
#include <memory>
#include <string>

namespace Nexus {

class Mesh;
class Texture;
class Shader;
class Camera;
class Light;

/**
 * The engine's renderer.
 *
 * Two implementations share this declaration:
 * - Windows: Direct3D 11 (src/graphics/GraphicsDevice.cpp).
 * - Elsewhere: OpenGL 3.3 core through an SDL2 window
 *   (src/graphics/GraphicsDevice_OpenGL.cpp). It implements the frame,
 *   camera and primitive-drawing calls the engine makes; the Direct3D
 *   resource loaders (which return ID3D11Texture2D*) and the post-processing
 *   passes are not provided there, so calling one is a link error rather than
 *   a silent no-op.
 *
 * Off Windows GetDevice() and GetContext() return nullptr: there is no
 * Direct3D device, and subsystems that take one accept null.
 */
class GraphicsDevice {
public:
    GraphicsDevice();
    ~GraphicsDevice();

    // Initialization
    bool Initialize(HWND windowHandle, int width, int height, bool fullscreen = false);
    void Shutdown();

    // Device management
    ID3D11Device* GetDevice() const { return device_; }
    ID3D11DeviceContext* GetContext() const { return context_; }
    IDXGISwapChain* GetSwapChain() const { return swapChain_; }

    // Rendering
    void BeginFrame();
    void EndFrame();
    void Present();
    void Clear(const DirectX::XMFLOAT4& color);
    void SetViewport(int x, int y, int width, int height);
    bool IsDeviceLost();
    bool ResetDevice();

    // Texture loading functions
    ID3D11Texture2D* LoadTexture(const std::string& filename);
    ID3D11Texture2D* LoadUnrealTexture(const std::string& filename);
    ID3D11Texture2D* LoadDDSTexture(const std::string& filename);
    ID3D11Texture2D* LoadTGATexture(const std::string& filename);
    ID3D11Texture2D* LoadBMPTexture(const std::string& filename);

    // Asset loading functions
    bool LoadUnrealAsset(const std::string& filename);
    bool LoadFBX(const std::string& filename);
    bool LoadOBJ(const std::string& filename);

    // Primitive rendering
    void InitializePrimitiveRendering();
    void SetupBasicCamera(const DirectX::XMFLOAT3& position, const DirectX::XMFLOAT3& target, const DirectX::XMFLOAT3& up);
    void RenderBox(const DirectX::XMFLOAT3& position, const DirectX::XMFLOAT3& size, const DirectX::XMFLOAT4& color);
    void RenderSphere(const DirectX::XMFLOAT3& position, float radius, const DirectX::XMFLOAT4& color);
    void RenderCapsule(const DirectX::XMFLOAT3& position, float radius, float height, const DirectX::XMFLOAT4& color);

    // Post-processing effects
    void SetBloomEnabled(bool enabled);
    void SetHeatHazeEnabled(bool enabled);
    void SetShadowsEnabled(bool enabled);
    void InitializePostProcessing();
    void RenderBloomPass();
    void RenderHeatHazePass();

    // Shadow mapping
    void SetShadowMapSize(int size);
    void BeginShadowPass(const Light& light);
    void EndShadowPass();

    // High-level rendering
    void RenderMesh(const Mesh& mesh, const Shader& shader);

    /// Writes the frame currently being drawn to a PNG. Call after the last
    /// draw of a frame and before Present(). Returns false where the backend
    /// cannot read its back buffer.
    bool SaveScreenshot(const std::string& path);

#if !defined(_WIN32)
    /// The SDL_GLContext the renderer draws with, for the UI layer's OpenGL
    /// backend. nullptr before Initialize().
    void* GetNativeContext() const;
#endif

private:
    // DirectX 11 objects
    ID3D11Device* device_ = nullptr;
    ID3D11DeviceContext* context_ = nullptr;
    IDXGISwapChain* swapChain_ = nullptr;
    ID3D11RenderTargetView* renderTargetView_ = nullptr;
    ID3D11DepthStencilView* depthStencilView_ = nullptr;

    // Window and display properties
    int width_ = 0;
    int height_ = 0;
    bool fullscreen_ = false;

    // Feature flags
    bool bloomEnabled_ = false;
    bool heatHazeEnabled_ = false;
    bool shadowsEnabled_ = false;
    float bloomThreshold_ = 0.0f;
    float bloomIntensity_ = 0.0f;
    int shadowMapSize_ = 0;

    // Render target resources
    ID3D11Texture2D* bloomTexture_ = nullptr;
    ID3D11RenderTargetView* bloomRenderTarget_ = nullptr;
    ID3D11Texture2D* heatHazeTexture_ = nullptr;
    ID3D11RenderTargetView* heatHazeRenderTarget_ = nullptr;
    ID3D11Texture2D* shadowMap_ = nullptr;
    ID3D11DepthStencilView* shadowMapDepth_ = nullptr;

    // Primitive rendering resources
    ID3D11Buffer* boxVertexBuffer_ = nullptr;
    ID3D11Buffer* boxIndexBuffer_ = nullptr;
    ID3D11Buffer* sphereVertexBuffer_ = nullptr;
    ID3D11Buffer* sphereIndexBuffer_ = nullptr;
    ID3D11Buffer* constantBuffer_ = nullptr;
    ID3D11VertexShader* basicVertexShader_ = nullptr;
    ID3D11PixelShader* basicPixelShader_ = nullptr;
    ID3D11InputLayout* basicInputLayout_ = nullptr;
    int sphereIndexCount_ = 0;

    // Camera matrices
    DirectX::XMFLOAT4X4 viewMatrix_;
    DirectX::XMFLOAT4X4 projectionMatrix_;

#if !defined(_WIN32)
    // OpenGL backend state. Held behind a pointer so this header needs no GL
    // or SDL types; defined in GraphicsDevice_OpenGL.cpp.
    struct OpenGLState;
    std::unique_ptr<OpenGLState> gl_;
#endif

    // Helper functions
    void CreateBoxGeometry();
    void CreateSphereGeometry();
    void CreateBasicShaders();
    void CreateConstantBuffer();

    // Structs for rendering
    struct ConstantBufferData {
        DirectX::XMFLOAT4X4 world;
        DirectX::XMFLOAT4X4 view;
        DirectX::XMFLOAT4X4 projection;
        DirectX::XMFLOAT4 color;
    };

    struct Vertex {
        DirectX::XMFLOAT3 position;
        DirectX::XMFLOAT3 normal;
    };
};

} // namespace Nexus
