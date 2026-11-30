// ---------------------------------------------------------------------------
// Texture: stand-in for platforms without its backend (non-Windows).
//
// Texture is a Direct3D 11 resource. ResourceManager - which is portable - creates
// one per load, so the class has to exist; but there is nothing to upload a
// texture to, and the OpenGL renderer does not load textures from files yet.
//
// Loading fails at runtime rather than at link time because loading can
// always fail - a missing or corrupt file - and ResourceManager::LoadTexture
// already reports that and returns nullptr. Nothing new is asked of callers.
// ---------------------------------------------------------------------------

#include "Texture.h"
#include "Logger.h"

namespace Nexus {

Texture::Texture() = default;

Texture::~Texture() = default;

bool Texture::LoadFromFile(const std::string& filename, ID3D11Device* device) {
    (void)device;
    Logger::Error("Cannot load texture '" + filename +
                  "': texture loading needs the Direct3D 11 backend");
    return false;
}

} // namespace Nexus
