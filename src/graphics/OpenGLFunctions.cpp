#include "OpenGLFunctions.h"
#include "Logger.h"

#include <SDL.h>

namespace Nexus {

OpenGLFunctions gl;

bool LoadOpenGLFunctions() {
    bool complete = true;

#define NEXUS_GL_LOAD_POINTER(ret, name, params)                                          \
    gl.name = reinterpret_cast<ret (APIENTRY*) params>(SDL_GL_GetProcAddress("gl" #name)); \
    if (gl.name == nullptr) {                                                             \
        Logger::Error("OpenGL entry point gl" #name " is unavailable");                   \
        complete = false;                                                                 \
    }
    NEXUS_GL_FUNCTIONS(NEXUS_GL_LOAD_POINTER)
#undef NEXUS_GL_LOAD_POINTER

    return complete;
}

} // namespace Nexus
