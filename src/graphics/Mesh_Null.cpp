// ---------------------------------------------------------------------------
// Mesh: stand-in for platforms without its backend (non-Windows).
//
// Mesh is a Direct3D 11 resource. ResourceManager - which is portable - creates
// one per load, so the class has to exist; but there is nothing to upload a
// mesh to, and the OpenGL renderer does not load meshes from files yet.
//
// Loading fails at runtime rather than at link time because loading can
// always fail - a missing or corrupt file - and ResourceManager::LoadMesh
// already reports that and returns nullptr. Nothing new is asked of callers.
// ---------------------------------------------------------------------------

#include "Mesh.h"
#include "Logger.h"

namespace Nexus {

Mesh::Mesh() = default;

Mesh::~Mesh() = default;

bool Mesh::LoadFromFile(const std::string& filename, ID3D11Device* device) {
    (void)device;
    Logger::Error("Cannot load mesh '" + filename +
                  "': mesh loading needs the Direct3D 11 backend");
    return false;
}

} // namespace Nexus
