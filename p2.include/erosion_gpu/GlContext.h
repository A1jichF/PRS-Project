#pragma once

// Skriveni OpenGL kontekst za programe bez prozora (benchmark, testovi).
//
// GpuSimulation radi u TRENUTNOM OpenGL kontekstu i sama ga ne pravi: u
// rendereru je to kontekst prozora (pa simulacija i crtanje dijele iste
// bafere), a gpu_bench i testovi naprave ovaj, skriveni.
//
// Samo Windows (WGL): pravi nevidljiv prozor, stari kontekst da dobije
// wglCreateContextAttribsARB, pa pravi core kontekst tražene verzije.

#include <memory>
#include <string>

namespace erosion::gpu {

class GlContext {
public:
    /// Napravi skriveni kontekst (zadano OpenGL 4.3 core) i postavi ga kao
    /// trenutni u ovoj niti. nullptr i opis u *error ako ne uspije.
    static std::unique_ptr<GlContext> createHidden(std::string* error, int major = 4, int minor = 3);

    ~GlContext();
    GlContext(const GlContext&)            = delete;
    GlContext& operator=(const GlContext&) = delete;

    /// Ponovo postavi kao trenutni u ovoj niti.
    bool makeCurrent();

private:
    GlContext() = default;

    void* m_window  = nullptr; // HWND
    void* m_dc      = nullptr; // HDC
    void* m_context = nullptr; // HGLRC
};

} // namespace erosion::gpu
