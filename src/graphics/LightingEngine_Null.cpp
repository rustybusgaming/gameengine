// ---------------------------------------------------------------------------
// LightingEngine: stand-in for platforms without its backend (non-Windows).
//
// LightingEngine is a Direct3D 11 deferred-lighting pipeline. The OpenGL
// renderer lights its primitives with the same single directional light the
// Direct3D primitive shader uses, so the scene is lit without it. Note that
// Engine never calls into LightingEngine past Initialize() on any platform.
//
// Only the lifecycle is defined; anything more off Windows is a link error.
// ---------------------------------------------------------------------------

#include "LightingEngine.h"
#include "Logger.h"

namespace Nexus {

LightingEngine::LightingEngine() = default;

LightingEngine::~LightingEngine() {
    Shutdown();
}

bool LightingEngine::Initialize(ID3D11Device* device, ID3D11DeviceContext* context,
                                int screenWidth, int screenHeight) {
    (void)device;
    (void)context;
    (void)screenWidth;
    (void)screenHeight;

    Logger::Info("Deferred lighting is Direct3D 11 only; the OpenGL renderer uses its built-in light");
    return false;
}

void LightingEngine::Shutdown() {
}

void LightingEngine::Update(float deltaTime) {
    (void)deltaTime;
}

} // namespace Nexus
