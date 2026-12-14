#pragma once

#include "erosion/Grid.h"
#include "erosion/Kernels.h"
#include "erosion/Parallel.h"
#include "erosion/Params.h"

#include <string_view>
#include <vector>

namespace erosion {

/// Vrijeme po fazi, sabrano preko svih koraka od zadnjeg resetTimings() [ms].
///
/// Uz Backend::OmpFused faze su spojene: `flux` je fluks + udio sedimenta,
/// `water` je transport + voda + erozija + isparavanje zajedno, a erosion i
/// evaporate ostaju 0 (advect je i dalje SL transport), a termalna erozija je
/// u `water` (prolaz D je u istoj regiji). total() je tačan.
struct PhaseTimings {
    double addWater = 0.0;
    double flux     = 0.0;
    double water    = 0.0;
    double erosion  = 0.0;
    double advect   = 0.0;
    double evaporate = 0.0;
    double thermal  = 0.0; ///< termalna erozija (uz Params::thermalEnabled)
    long   steps    = 0;

    [[nodiscard]] double total() const
    {
        return addWater + flux + water + erosion + advect + evaporate + thermal;
    }
};

/// Koja implementacija kernela se koristi u step(). Rezultat je bit-identičan
/// (p1.tests/test_omp.cpp), razlikuje se samo brzina.
enum class Backend {
    Seq,          ///< erosion::seq, jedna nit (referentna verzija, zadano)
    Omp,          ///< erosion::omp pojedinačni kerneli, svaki svoja paralelna regija
    OmpFused,     ///< erosion::omp::stepFused: jedna regija, 3 prolaza, 2 barijere
    Simd,         ///< erosion::simd (`#pragma omp simd`), jedna nit
    Avx2,         ///< erosion::avx2 (ručni AVX2 intrinsics), jedna nit
    OmpFusedSimd, ///< OmpFused, red obrađuje erosion::simd
    OmpFusedAvx2, ///< OmpFused, red obrađuje erosion::avx2
    OmpPipeSimd,  ///< OmpFusedSimd, B i C protočno kroz cache (static blokovi)
    OmpPipeAvx2,  ///< OmpFusedAvx2, B i C protočno kroz cache (static blokovi)
};

/// "seq", "omp", "omp-fused", "simd", "avx2", "omp-fused-simd", "omp-fused-avx2",
/// "omp-pipe-simd", "omp-pipe-avx2"
[[nodiscard]] const char* backendName(Backend b);

/// Obrnuto od backendName; baca std::invalid_argument za nepoznat naziv.
[[nodiscard]] Backend parseBackend(std::string_view name);

/// Da li backend koristi OpenMP niti (Omp i svi OmpFused* / OmpPipe*).
[[nodiscard]] bool backendUsesThreads(Backend b);

/// Backend koji se stvarno izvršava na ovom računaru: SIMD backend bez
/// potrebne podrške u procesoru pada na najbližu verziju bez nje
/// (Avx2 -> Simd -> Seq, OmpFusedAvx2 -> OmpFusedSimd -> OmpFused,
/// OmpPipeAvx2 -> OmpPipeSimd -> OmpFused), a OpenMP
/// backend bez OpenMP-a na jednu nit (rezultat je isti, bit-identičan).
[[nodiscard]] Backend availableBackend(Backend b);

/// Vodi simulaciju: drži stanje mreže, parametre i izvore vode, i redom
/// poziva kernele za svaki korak.
///
/// Redoslijed faza u jednom koraku (Mei et al. 2007):
///   1. dodavanje vode              ✔ korak 2
///   2. fluks kroz virtualne cijevi ✔ korak 2
///   3. visina vode + brzina        ✔ korak 2
///   4. erozija i depozicija        ✔ korak 4
///   5. transport sedimenta         ✔ korak 5
///   6. isparavanje                 ✔ korak 6
///
/// Izuzetak: uz SedimentTransport::Flux (zadano) transport sedimenta ide
/// između 2 i 3, jer koristi fluks i vodu PRIJE ažuriranja (d1).
class Simulation {
public:
    explicit Simulation(Grid grid, Params params = {});

    /// Jedan vremenski korak (sve implementirane faze).
    void step();

    /// n koraka zaredom.
    void run(int n);

    void addSource(const WaterSource& source) { m_sources.push_back(source); }
    void clearSources() { m_sources.clear(); }
    [[nodiscard]] const std::vector<WaterSource>& sources() const { return m_sources; }

    /// Kiša četkicom: jedan izvor uz trajne izvore, koji program pomjera ili
    /// gasi u svakom frejmu (npr. kiša ispod miša u rendereru). Radi kao
    /// izvor (isti kerneli); rate <= 0 ili radius <= 0 je gasi.
    void setRainBrush(const WaterSource& brush)
    {
        m_brush    = brush;
        m_hasBrush = brush.rate > 0.0f && brush.radius > 0.0f;
    }
    void clearRainBrush() { m_hasBrush = false; }
    [[nodiscard]] bool hasRainBrush() const { return m_hasBrush; }
    [[nodiscard]] const WaterSource& rainBrush() const { return m_brush; }

    [[nodiscard]] Grid&                     grid() { return m_grid; }
    [[nodiscard]] const Grid&               grid() const { return m_grid; }
    [[nodiscard]] Params&                   params() { return m_params; }
    [[nodiscard]] const Params&             params() const { return m_params; }
    [[nodiscard]] const PhaseTimings&       timings() const { return m_timings; }
    [[nodiscard]] long                      stepCount() const { return m_stepCount; }
    [[nodiscard]] double                    time() const { return m_time; }

    void resetTimings() { m_timings = {}; }

    void                  setBackend(Backend backend) { m_backend = backend; }
    [[nodiscard]] Backend backend() const { return m_backend; }

    /// availableBackend(backend()): ono što step() stvarno izvršava.
    [[nodiscard]] Backend effectiveBackend() const { return availableBackend(m_backend); }

    /// Broj niti za OpenMP backende; postavlja se na početku svakog koraka
    /// (omp_set_num_threads važi za nit koja poziva step). 0 = zadano
    /// (OMP_NUM_THREADS ili svi logički procesori). Za Seq/Simd/Avx2 nema uticaja.
    void              setThreads(int n) { m_threads = n > 0 ? n : 0; }
    [[nodiscard]] int threads() const { return m_threads; }

    /// Koliko niti step() stvarno koristi: 1 za backende bez niti (Seq, Simd,
    /// Avx2), inače m_threads ili zadano.
    [[nodiscard]] int effectiveThreads() const;

    /// Raspodjela redova po nitima za OpenMP backende (zadano static).
    void                                 setSchedule(const parallel::Schedule& s) { m_schedule = s; }
    [[nodiscard]] const parallel::Schedule& schedule() const { return m_schedule; }

private:
    void allocateScratch();

    Grid                     m_grid;
    Params                   m_params;
    Field                    m_bScratch; ///< Drugi bafer terena za erodeDeposit
    Field                    m_sScratch;    ///< Drugi bafer sedimenta (transport)
    Field                    m_rateScratch; ///< Udio po jedinici fluksa (transportSedimentFlux)
    std::vector<WaterSource> m_sources;
    WaterSource              m_brush;
    bool                     m_hasBrush = false;
    std::vector<WaterSource> m_stepSources; ///< m_sources + četkica, za step()
    PhaseTimings             m_timings;
    long                     m_stepCount = 0;
    double                   m_time      = 0.0; ///< Simulirano vrijeme [s]
    Backend                  m_backend   = Backend::Seq;
    int                      m_threads   = 0; ///< 0 = zadani broj niti
    parallel::Schedule       m_schedule;
};

} // namespace erosion
