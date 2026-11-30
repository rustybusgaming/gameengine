#pragma once

#include <d3d11.h>
#include <DirectXMath.h>
#include <memory>
#include <string>
#include <vector>

namespace Nexus {

/**
 * Screen-space text overlay.
 *
 * Windows: src/graphics/TextRenderer.cpp (Direct3D 11; draws nothing yet).
 * Elsewhere: src/graphics/TextRenderer_OpenGL.cpp, which draws through the
 * renderer's current OpenGL context and ignores the device arguments.
 *
 * Coordinates are pixels from the top-left of the framebuffer. scale 1.0 is
 * the default readable size, not a literal pixel size.
 */
class TextRenderer {
public:
    TextRenderer();
    ~TextRenderer();
    
    bool Initialize(ID3D11Device* device, ID3D11DeviceContext* context);
    void Shutdown();
    
    void RenderText(const std::string& text, float x, float y, float scale = 1.0f, const DirectX::XMFLOAT4& color = DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f));
    
private:
    bool CreateBitmapFont();
    
    bool initialized_ = false;

#if defined(_WIN32)
    ID3D11Device* device_ = nullptr;
    ID3D11DeviceContext* context_ = nullptr;
    ID3D11ShaderResourceView* fontTexture_ = nullptr;
#else
    // Each backend carries only its own state: the OpenGL file defines every
    // member function, and clang flags private fields it never touches.
    struct OpenGLState;
    std::unique_ptr<OpenGLState> gl_;
#endif
};

}