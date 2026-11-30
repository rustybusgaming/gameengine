#pragma once

// ---------------------------------------------------------------------------
// OpenGL entry points for the non-Windows renderer.
//
// Every function is resolved at runtime through SDL_GL_GetProcAddress, GL 1.x
// ones included, so nothing links libGL directly and no generated loader is
// needed. (CMake looks for GLAD, but the repository has never actually
// vendored it - thirdparty/glad holds only a README.)
//
// The pointers live in a struct and are called as gl.Clear(...) rather than
// glClear(...), so they cannot collide with the prototypes SDL_opengl.h
// declares, and a call through an unloaded pointer is obvious at the call
// site rather than hidden behind a macro.
//
// Internal to src/graphics: this is not a public engine header.
// ---------------------------------------------------------------------------

#if defined(__APPLE__)
    #define GL_SILENCE_DEPRECATION   // OpenGL is deprecated on macOS, not gone.
#endif
#include <SDL_opengl.h>

namespace Nexus {

// X(return type, name without the gl prefix, parameter list)
#define NEXUS_GL_FUNCTIONS(X)                                                              \
    X(void,          Viewport,                 (GLint, GLint, GLsizei, GLsizei))           \
    X(void,          ClearColor,               (GLfloat, GLfloat, GLfloat, GLfloat))       \
    X(void,          Clear,                    (GLbitfield))                               \
    X(void,          Enable,                   (GLenum))                                   \
    X(void,          Disable,                  (GLenum))                                   \
    X(GLboolean,     IsEnabled,                (GLenum))                                   \
    X(void,          DepthFunc,                (GLenum))                                   \
    X(void,          DepthMask,                (GLboolean))                                \
    X(void,          BlendFunc,                (GLenum, GLenum))                           \
    X(void,          GetIntegerv,              (GLenum, GLint*))                           \
    X(const GLubyte*, GetString,               (GLenum))                                   \
    X(GLenum,        GetError,                 ())                                         \
    X(void,          ReadBuffer,               (GLenum))                                   \
    X(void,          ReadPixels,               (GLint, GLint, GLsizei, GLsizei, GLenum,    \
                                                GLenum, void*))                            \
    X(void,          PixelStorei,              (GLenum, GLint))                            \
    X(void,          DrawElements,             (GLenum, GLsizei, GLenum, const void*))     \
    X(void,          DrawArrays,               (GLenum, GLint, GLsizei))                   \
    X(GLuint,        CreateShader,             (GLenum))                                   \
    X(void,          ShaderSource,             (GLuint, GLsizei, const GLchar* const*,     \
                                                const GLint*))                             \
    X(void,          CompileShader,            (GLuint))                                   \
    X(void,          GetShaderiv,              (GLuint, GLenum, GLint*))                   \
    X(void,          GetShaderInfoLog,         (GLuint, GLsizei, GLsizei*, GLchar*))       \
    X(void,          DeleteShader,             (GLuint))                                   \
    X(GLuint,        CreateProgram,            ())                                         \
    X(void,          AttachShader,             (GLuint, GLuint))                           \
    X(void,          LinkProgram,              (GLuint))                                   \
    X(void,          GetProgramiv,             (GLuint, GLenum, GLint*))                   \
    X(void,          GetProgramInfoLog,        (GLuint, GLsizei, GLsizei*, GLchar*))       \
    X(void,          DeleteProgram,            (GLuint))                                   \
    X(void,          UseProgram,               (GLuint))                                   \
    X(GLint,         GetUniformLocation,       (GLuint, const GLchar*))                    \
    X(void,          Uniform2f,                (GLint, GLfloat, GLfloat))                  \
    X(void,          Uniform4fv,               (GLint, GLsizei, const GLfloat*))           \
    X(void,          UniformMatrix4fv,         (GLint, GLsizei, GLboolean, const GLfloat*))\
    X(void,          GenBuffers,               (GLsizei, GLuint*))                         \
    X(void,          BindBuffer,               (GLenum, GLuint))                           \
    X(void,          BufferData,               (GLenum, GLsizeiptr, const void*, GLenum))  \
    X(void,          DeleteBuffers,            (GLsizei, const GLuint*))                   \
    X(void,          GenVertexArrays,          (GLsizei, GLuint*))                         \
    X(void,          BindVertexArray,          (GLuint))                                   \
    X(void,          DeleteVertexArrays,       (GLsizei, const GLuint*))                   \
    X(void,          EnableVertexAttribArray,  (GLuint))                                   \
    X(void,          VertexAttribPointer,      (GLuint, GLint, GLenum, GLboolean, GLsizei, \
                                                const void*))

struct OpenGLFunctions {
#define NEXUS_GL_DECLARE_POINTER(ret, name, params) ret (APIENTRY* name) params = nullptr;
    NEXUS_GL_FUNCTIONS(NEXUS_GL_DECLARE_POINTER)
#undef NEXUS_GL_DECLARE_POINTER
};

/// The process-wide function table. Valid once LoadOpenGLFunctions() has
/// returned true.
extern OpenGLFunctions gl;

/// Resolves every entry point against the current context. Must be called
/// with a context current. Returns false - and logs which entry point - if
/// any is missing, so the renderer refuses to start rather than crashing on
/// the first call through a null pointer.
bool LoadOpenGLFunctions();

} // namespace Nexus
