#pragma once

// OpenGL funkcije za GPU verziju simulacije, bez vanjskih biblioteka (glad,
// GLEW): pokazivači se učitavaju u TRENUTNOM kontekstu preko
// wglGetProcAddress (funkcije iz OpenGL 1.0/1.1 preko opengl32.dll, jer ih
// wglGetProcAddress ne vraća). Typedef-ovi i konstante su iz Khronos-ovog
// GL/glcorearb.h (dolazi s MSYS2 / Windows SDK).
//
// Pokazivači su u namespace-u erosion::gpu::gl (npr. gl::DispatchCompute),
// pa se ne sudaraju s funkcijama koje opengl32.dll izvozi niti s loaderom
// programa koji koristi biblioteku (renderer ima svoj glad).

#include <GL/glcorearb.h>

#include <string>

namespace erosion::gpu::gl {

// X(tip, ime bez "gl" prefiksa)
#define PRS_GL_FUNCTIONS(X)                                                       \
    X(PFNGLGETSTRINGPROC, GetString)                                              \
    X(PFNGLGETINTEGERVPROC, GetIntegerv)                                          \
    X(PFNGLGETINTEGERI_VPROC, GetIntegeri_v)                                      \
    X(PFNGLGETINTEGER64VPROC, GetInteger64v)                                      \
    X(PFNGLGETERRORPROC, GetError)                                                \
    X(PFNGLFINISHPROC, Finish)                                                    \
    X(PFNGLFLUSHPROC, Flush)                                                      \
    X(PFNGLCREATESHADERPROC, CreateShader)                                        \
    X(PFNGLSHADERSOURCEPROC, ShaderSource)                                        \
    X(PFNGLCOMPILESHADERPROC, CompileShader)                                      \
    X(PFNGLGETSHADERIVPROC, GetShaderiv)                                          \
    X(PFNGLGETSHADERINFOLOGPROC, GetShaderInfoLog)                                \
    X(PFNGLDELETESHADERPROC, DeleteShader)                                        \
    X(PFNGLCREATEPROGRAMPROC, CreateProgram)                                      \
    X(PFNGLATTACHSHADERPROC, AttachShader)                                        \
    X(PFNGLLINKPROGRAMPROC, LinkProgram)                                          \
    X(PFNGLGETPROGRAMIVPROC, GetProgramiv)                                        \
    X(PFNGLGETPROGRAMINFOLOGPROC, GetProgramInfoLog)                              \
    X(PFNGLDELETEPROGRAMPROC, DeleteProgram)                                      \
    X(PFNGLUSEPROGRAMPROC, UseProgram)                                            \
    X(PFNGLGETUNIFORMLOCATIONPROC, GetUniformLocation)                            \
    X(PFNGLUNIFORM1IPROC, Uniform1i)                                              \
    X(PFNGLUNIFORM1FPROC, Uniform1f)                                              \
    X(PFNGLUNIFORM2IPROC, Uniform2i)                                              \
    X(PFNGLUNIFORM4FVPROC, Uniform4fv)                                            \
    X(PFNGLGENBUFFERSPROC, GenBuffers)                                            \
    X(PFNGLDELETEBUFFERSPROC, DeleteBuffers)                                      \
    X(PFNGLBINDBUFFERPROC, BindBuffer)                                            \
    X(PFNGLBUFFERDATAPROC, BufferData)                                            \
    X(PFNGLBUFFERSUBDATAPROC, BufferSubData)                                      \
    X(PFNGLGETBUFFERSUBDATAPROC, GetBufferSubData)                                \
    X(PFNGLCLEARBUFFERDATAPROC, ClearBufferData)                                  \
    X(PFNGLBINDBUFFERBASEPROC, BindBufferBase)                                    \
    X(PFNGLDISPATCHCOMPUTEPROC, DispatchCompute)                                  \
    X(PFNGLMEMORYBARRIERPROC, MemoryBarrier)                                      \
    X(PFNGLGENQUERIESPROC, GenQueries)                                            \
    X(PFNGLDELETEQUERIESPROC, DeleteQueries)                                      \
    X(PFNGLBEGINQUERYPROC, BeginQuery)                                            \
    X(PFNGLENDQUERYPROC, EndQuery)                                                \
    X(PFNGLQUERYCOUNTERPROC, QueryCounter)                                        \
    X(PFNGLGETQUERYOBJECTUI64VPROC, GetQueryObjectui64v)

#define PRS_GL_DECLARE(type, name) extern type name;
PRS_GL_FUNCTIONS(PRS_GL_DECLARE)
#undef PRS_GL_DECLARE

/// Učitava sve funkcije iz PRS_GL_FUNCTIONS u trenutnom kontekstu i provjerava
/// da je kontekst barem OpenGL 4.3 (compute shaderi, SSBO). Pozvati nakon
/// što je kontekst postavljen kao trenutni; ponovni poziv je jeftin.
/// Vraća false i opis greške ako nešto nedostaje.
bool load(std::string* error);

} // namespace erosion::gpu::gl
