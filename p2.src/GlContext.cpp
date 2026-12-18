#include "erosion_gpu/GlContext.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <GL/glcorearb.h> // GL tipovi za wglext.h
#include <GL/wglext.h>

namespace erosion::gpu {

namespace {

constexpr const char* kWindowClass = "PRS_GpuHiddenWindow";

bool registerWindowClass()
{
    static bool registered = false;
    if (registered)
        return true;
    WNDCLASSA wc{};
    wc.style         = CS_OWNDC;
    wc.lpfnWndProc   = DefWindowProcA;
    wc.hInstance     = GetModuleHandleA(nullptr);
    wc.lpszClassName = kWindowClass;
    registered = RegisterClassA(&wc) != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    return registered;
}

bool setPixelFormat(HDC dc)
{
    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize      = sizeof pfd;
    pfd.nVersion   = 1;
    pfd.dwFlags    = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.iLayerType = PFD_MAIN_PLANE;
    const int format = ChoosePixelFormat(dc, &pfd);
    return format != 0 && SetPixelFormat(dc, format, &pfd);
}

} // namespace

std::unique_ptr<GlContext> GlContext::createHidden(std::string* error, int major, int minor)
{
    auto fail = [&](const char* msg) {
        if (error)
            *error = msg;
        return nullptr;
    };

    if (!registerWindowClass())
        return fail("RegisterClass nije uspio");

    std::unique_ptr<GlContext> ctx(new GlContext());
    HWND window = CreateWindowA(kWindowClass, "PRS GPU", WS_OVERLAPPEDWINDOW, 0, 0, 16, 16,
                                nullptr, nullptr, GetModuleHandleA(nullptr), nullptr);
    if (!window)
        return fail("CreateWindow nije uspio");
    ctx->m_window = window;
    HDC dc = GetDC(window);
    ctx->m_dc = dc;
    if (!setPixelFormat(dc))
        return fail("SetPixelFormat nije uspio");

    // Privremeni (stari) kontekst, samo da se dobije wglCreateContextAttribsARB.
    HGLRC legacy = wglCreateContext(dc);
    if (!legacy || !wglMakeCurrent(dc, legacy)) {
        if (legacy)
            wglDeleteContext(legacy);
        return fail("wglCreateContext nije uspio (nema OpenGL drajvera?)");
    }
    // Preko void(*)(): PROC i tip funkcije se razlikuju (-Wcast-function-type).
    auto createAttribs = reinterpret_cast<PFNWGLCREATECONTEXTATTRIBSARBPROC>(
        reinterpret_cast<void (*)()>(wglGetProcAddress("wglCreateContextAttribsARB")));
    if (!createAttribs) {
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(legacy);
        return fail("drajver nema wglCreateContextAttribsARB");
    }

    const int attribs[] = {
        WGL_CONTEXT_MAJOR_VERSION_ARB, major,
        WGL_CONTEXT_MINOR_VERSION_ARB, minor,
        WGL_CONTEXT_PROFILE_MASK_ARB,  WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
        0,
    };
    HGLRC context = createAttribs(dc, nullptr, attribs);
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(legacy);
    if (!context)
        return fail("drajver ne podržava traženu verziju OpenGL-a (potreban 4.3 core)");
    ctx->m_context = context;
    if (!wglMakeCurrent(dc, context))
        return fail("wglMakeCurrent nije uspio");
    return ctx;
}

GlContext::~GlContext()
{
    if (m_context) {
        if (wglGetCurrentContext() == static_cast<HGLRC>(m_context))
            wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(static_cast<HGLRC>(m_context));
    }
    if (m_dc)
        ReleaseDC(static_cast<HWND>(m_window), static_cast<HDC>(m_dc));
    if (m_window)
        DestroyWindow(static_cast<HWND>(m_window));
}

bool GlContext::makeCurrent()
{
    return wglMakeCurrent(static_cast<HDC>(m_dc), static_cast<HGLRC>(m_context)) != 0;
}

} // namespace erosion::gpu
