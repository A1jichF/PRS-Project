#include "GlFunctions.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdio>

namespace erosion::gpu::gl {

#define PRS_GL_DEFINE(type, name) type name = nullptr;
PRS_GL_FUNCTIONS(PRS_GL_DEFINE)
#undef PRS_GL_DEFINE

namespace {

PROC procAddress(const char* name)
{
    // wglGetProcAddress za funkcije iz OpenGL 1.0/1.1 vraća NULL (ili 1, 2, 3, -1
    // kod nekih drajvera); te su izvezene iz opengl32.dll.
    PROC p = wglGetProcAddress(name);
    const auto v = reinterpret_cast<intptr_t>(p);
    if (p == nullptr || v == 1 || v == 2 || v == 3 || v == -1) {
        static HMODULE opengl32 = LoadLibraryA("opengl32.dll");
        p = opengl32 ? GetProcAddress(opengl32, name) : nullptr;
    }
    return p;
}

} // namespace

bool load(std::string* error)
{
    if (wglGetCurrentContext() == nullptr) {
        if (error)
            *error = "nema trenutnog OpenGL konteksta";
        return false;
    }

    std::string missing;
    // Preko void(*)(): PROC i tip funkcije se razlikuju (-Wcast-function-type).
#define PRS_GL_LOAD(type, name)                                                   \
    name = reinterpret_cast<type>(reinterpret_cast<void (*)()>(procAddress("gl" #name))); \
    if (name == nullptr)                                                          \
        missing += missing.empty() ? "gl" #name : ", gl" #name;
    PRS_GL_FUNCTIONS(PRS_GL_LOAD)
#undef PRS_GL_LOAD

    if (!missing.empty()) {
        if (error)
            *error = "OpenGL funkcije nisu dostupne: " + missing;
        return false;
    }

    GLint major = 0, minor = 0;
    GetIntegerv(GL_MAJOR_VERSION, &major);
    GetIntegerv(GL_MINOR_VERSION, &minor);
    if (major < 4 || (major == 4 && minor < 3)) {
        if (error) {
            char buf[96];
            std::snprintf(buf, sizeof buf, "potreban je OpenGL 4.3 (compute shaderi), kontekst je %d.%d",
                          major, minor);
            *error = buf;
        }
        return false;
    }
    return true;
}

} // namespace erosion::gpu::gl
