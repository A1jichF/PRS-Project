#pragma once

// GPU verzija simulacije (drugi dio projekta): isti model kao erosion::Simulation
// (virtual pipe model, Mei et al. 2007, s našim dodacima: stijena, prigušenje
// talasa, ograničenje brzine, konzervativni transport, termalna erozija), ali
// svaka ćelija je jedna nit OpenGL compute shadera.
//
// Radi u TRENUTNOM OpenGL kontekstu (barem 4.3 core): u rendereru je to
// kontekst prozora, pa teren ostaje na grafičkoj i crta se direktno iz istih
// bafera; gpu_bench i testovi naprave skriveni kontekst (GlContext.h).
//
// Jedan korak = 2 dispatch-a (+2 uz termalnu eroziju), vidi p2.src/GpuShaders.h:
//   1. kiša/izvori + fluks + udio sedimenta po jedinici fluksa
//   2. transport sedimenta + voda + brzina + erozija/depozicija + isparavanje
//   3. termalna erozija, prolaz 1 (koliko svaka ćelija šalje)
//   4. termalna erozija, prolaz 2 (nova visina)
// Između dispatch-eva je glMemoryBarrier; nema atomika ni redukcija, svaka
// nit piše samo svoju ćeliju (kao OpenMP verzija).
//
// Rezultat NIJE bit-identičan CPU verziji: GPU smije spojiti a*b+c u FMA i
// ima drugačiji sqrt/dijeljenje. Razlike su reda zaokruživanja float-a i
// provjeravaju se s tolerancijom (p2.tests/test_gpu.cpp).

#include "erosion/Kernels.h"
#include "erosion/Params.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace erosion {
struct Grid;
}

namespace erosion::gpu {

/// Podaci o grafičkoj kartici trenutnog konteksta.
struct GpuInfo {
    std::string vendor;
    std::string renderer;
    std::string version;
    long long   totalMemoryMB = -1; ///< Samo NVIDIA (GL_NVX_gpu_memory_info), inače -1
    long long   freeMemoryMB  = -1; ///< Samo NVIDIA, trenutno slobodno
    long long   maxBufferMB   = 0;  ///< GL_MAX_SHADER_STORAGE_BLOCK_SIZE (najveće polje)
};

/// Učita OpenGL funkcije u trenutnom kontekstu (ako već nisu) i vrati podatke
/// o kartici. Baca std::runtime_error ako kontekst nije barem 4.3.
GpuInfo queryGpuInfo();

/// Vrijeme po fazi na grafičkoj [ms], sabrano od zadnjeg resetTimings().
/// Mjeri se GPU tajmerima (glQueryCounter), samo uz setProfiling(true).
struct GpuTimings {
    double flux    = 0.0; ///< Prolaz 1: kiša + fluks + udio sedimenta
    double update  = 0.0; ///< Prolaz 2: transport + voda + erozija + isparavanje
    double thermal = 0.0; ///< Prolazi 3 i 4 (uz Params::thermalEnabled)
    long   steps   = 0;

    [[nodiscard]] double total() const { return flux + update + thermal; }
};

class GpuSimulation {
public:
    /// Najviše izvora vode (trajni + četkica) u jednom koraku.
    static constexpr int kMaxSources = 32;

    /// Mreža width × height s razmakom cellSize; teren b (width*height
    /// vrijednosti, red po red kao Grid). Voda i sediment su 0, bez stijene.
    /// Baca std::runtime_error ako nema konteksta 4.3, ako mreža ne stane u
    /// jedan bafer (GL_MAX_SHADER_STORAGE_BLOCK_SIZE) ili u memoriju kartice.
    GpuSimulation(int width, int height, float cellSize, const float* terrain, const Params& params = {});

    /// Kopija cijelog stanja CPU mreže (b, d, s, fluks, brzina, stijena).
    explicit GpuSimulation(const Grid& grid, const Params& params = {});

    ~GpuSimulation();
    GpuSimulation(const GpuSimulation&)            = delete;
    GpuSimulation& operator=(const GpuSimulation&) = delete;

    /// Jedan korak (svi prolazi). Samo šalje komande grafičkoj; ne čeka.
    void step();
    void run(int n);

    /// Čeka da grafička završi sve poslano (glFinish).
    void finish() const;

    // ── Izvori vode i kiša četkicom (kao erosion::Simulation) ───────────────
    void addSource(const WaterSource& source);
    void clearSources() { m_sources.clear(); }
    void setRainBrush(const WaterSource& brush)
    {
        m_brush    = brush;
        m_hasBrush = brush.rate > 0.0f && brush.radius > 0.0f;
    }
    void clearRainBrush() { m_hasBrush = false; }

    // ── Stijena (kao erosion/Bedrock.h) ─────────────────────────────────────
    /// Stijena svuda na dubini soilDepth ispod terena (računa se na grafičkoj).
    void setBedrockUniformSoil(float soilDepth);
    /// Visine stijene, width*height vrijednosti.
    void setBedrockHeights(const float* heights);
    /// Bez stijene (r = kNoBedrock).
    void clearBedrock();

    [[nodiscard]] Params&       params() { return m_params; }
    [[nodiscard]] const Params& params() const { return m_params; }
    [[nodiscard]] int           width() const { return m_width; }
    [[nodiscard]] int           height() const { return m_height; }
    [[nodiscard]] float         cellSize() const { return m_cellSize; }
    [[nodiscard]] long          stepCount() const { return m_stepCount; }
    [[nodiscard]] double        time() const { return m_time; }

    // ── Čitanje stanja (čeka grafičku) ──────────────────────────────────────
    /// Cijelo stanje u CPU mrežu (mijenja joj dimenzije ako treba).
    void download(Grid& grid) const;
    void downloadTerrain(float* out) const;
    void downloadWater(float* out) const;
    void downloadSediment(float* out) const;
    void downloadBedrock(float* out) const;

    // ── Mjerenje ────────────────────────────────────────────────────────────
    /// Uključi GPU tajmere po fazi. Malo usporava (sinhronizacija upita), pa
    /// je za ukupno vrijeme bolje mjeriti bez njih.
    void setProfiling(bool on) { m_profiling = on; }
    /// Sabrano vrijeme po fazi; čeka rezultate upita koji još nisu gotovi.
    [[nodiscard]] const GpuTimings& timings();
    void resetTimings();

    /// Zauzeće memorije kartice [B]: bytesPerCell() * broj ćelija.
    [[nodiscard]] std::size_t gpuBytes() const;
    /// 13 float polja po ćeliji (vidi m_buffers).
    [[nodiscard]] static std::size_t bytesPerCell();

    // ── Za renderer: imena GL bafera (SSBO, float po ćeliji, red po red) ────
    [[nodiscard]] unsigned terrainBuffer() const;
    [[nodiscard]] unsigned waterBuffer() const;
    [[nodiscard]] unsigned sedimentBuffer() const;
    [[nodiscard]] unsigned bedrockBuffer() const;

private:
    void init(int width, int height, float cellSize);
    void buildPrograms();
    void upload(unsigned buffer, const float* data);
    void fill(unsigned buffer, float value);
    void download(unsigned buffer, float* out) const;
    void bindStepBuffers() const;
    void dispatch() const;
    void setSourceUniforms(unsigned program, int locSources, int locCount, int locRain);
    void resolveQueries();

    int    m_width    = 0;
    int    m_height   = 0;
    float  m_cellSize = 1.0f;
    Params m_params;

    // Bafer po polju. Teren i sediment imaju po dva (ping-pong): prolaz 2 čita
    // susjede iz jednog i piše u drugi. Voda se piše na mjestu, jer prolaz 2
    // čita samo svoju ćeliju (susjedi su potrebni samo u prolazu 1).
    enum Buf { B0, B1, D, S0, S1, FL, FR, FT, FB, U, V, R, RATE, kBufCount };
    unsigned m_buffers[kBufCount] = {};
    /// Koji bafer je trenutno stanje: bit 0 teren (B0/B1), bit 1 sediment (S0/S1).
    /// Prolaz 2 mijenja oba, termalna erozija samo teren.
    int      m_cur = 0;

    unsigned m_progFlux = 0, m_progUpdate = 0, m_progThermalA = 0, m_progThermalB = 0, m_progBedrock = 0;
    struct Locations;
    Locations* m_loc = nullptr;

    std::vector<WaterSource> m_sources;
    WaterSource              m_brush;
    bool                     m_hasBrush = false;
    std::vector<float>       m_sourceData; ///< vec4 po izvoru za uniform niz

    long   m_stepCount = 0;
    double m_time      = 0.0;

    bool                  m_profiling = false;
    GpuTimings            m_timings;
    std::vector<unsigned> m_queryPool;    ///< Slobodni upiti
    std::vector<unsigned> m_queryPending; ///< 4 po koraku: početak, poslije 1, 2, 4
};

} // namespace erosion::gpu
