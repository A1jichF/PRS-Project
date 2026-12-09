#include "erosion/Simulation.h"

#include "erosion/Cpu.h"
#include "erosion/Parallel.h"

#include <chrono>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>

namespace erosion {

namespace {

using Clock = std::chrono::steady_clock;

double msSince(Clock::time_point t0, Clock::time_point t1)
{
    return std::chrono::duration<double, std::milli>(t1 - t0).count();
}

/// Jedna implementacija svih kernela. Tabela (umjesto if-a oko svakog
/// poziva) da redoslijed faza u step() postoji samo jednom. Poziv preko
/// pokazivača košta nekoliko ns po fazi, prema ~0,1–10 ms rada kernela.
struct KernelSet {
    decltype(&seq::addWater)               addWater;
    decltype(&seq::computeFlux)            computeFlux;
    decltype(&seq::transportSedimentFlux)  transportSedimentFlux;
    decltype(&seq::updateWaterAndVelocity) updateWaterAndVelocity;
    decltype(&seq::erodeDeposit)           erodeDeposit;
    decltype(&seq::advectSediment)         advectSediment;
    decltype(&seq::evaporate)              evaporate;
    decltype(&seq::thermalErosion)         thermalErosion;
};

constexpr KernelSet kSeqKernels{
    &seq::addWater, &seq::computeFlux, &seq::transportSedimentFlux, &seq::updateWaterAndVelocity,
    &seq::erodeDeposit, &seq::advectSediment, &seq::evaporate, &seq::thermalErosion,
};

constexpr KernelSet kOmpKernels{
    &omp::addWater, &omp::computeFlux, &omp::transportSedimentFlux, &omp::updateWaterAndVelocity,
    &omp::erodeDeposit, &omp::advectSediment, &omp::evaporate, &omp::thermalErosion,
};

constexpr KernelSet kSimdKernels{
    &simd::addWater, &simd::computeFlux, &simd::transportSedimentFlux, &simd::updateWaterAndVelocity,
    &simd::erodeDeposit, &simd::advectSediment, &simd::evaporate, &simd::thermalErosion,
};

#ifdef PRS_HAS_AVX2
constexpr KernelSet kAvx2Kernels{
    &avx2::addWater, &avx2::computeFlux, &avx2::transportSedimentFlux, &avx2::updateWaterAndVelocity,
    &avx2::erodeDeposit, &avx2::advectSediment, &avx2::evaporate, &avx2::thermalErosion,
};
#endif

/// Kerneli za backend bez spojenog koraka (Seq, Omp, Simd, Avx2).
const KernelSet& kernelsFor(Backend b)
{
    switch (b) {
    case Backend::Omp:  return kOmpKernels;
    case Backend::Simd: return kSimdKernels;
#ifdef PRS_HAS_AVX2
    case Backend::Avx2: return kAvx2Kernels;
#endif
    default:            return kSeqKernels;
    }
}

struct BackendInfo {
    Backend     backend;
    const char* name;
};

constexpr BackendInfo kBackends[] = {
    {Backend::Seq, "seq"},
    {Backend::Omp, "omp"},
    {Backend::OmpFused, "omp-fused"},
    {Backend::Simd, "simd"},
    {Backend::Avx2, "avx2"},
    {Backend::OmpFusedSimd, "omp-fused-simd"},
    {Backend::OmpFusedAvx2, "omp-fused-avx2"},
    {Backend::OmpPipeSimd, "omp-pipe-simd"},
    {Backend::OmpPipeAvx2, "omp-pipe-avx2"},
};

} // namespace

const char* backendName(Backend b)
{
    for (const BackendInfo& info : kBackends)
        if (info.backend == b)
            return info.name;
    return "?";
}

Backend parseBackend(std::string_view name)
{
    for (const BackendInfo& info : kBackends)
        if (name == info.name)
            return info.backend;
    throw std::invalid_argument("nepoznat backend: " + std::string(name) +
                                " (seq, omp, omp-fused, simd, avx2, omp-fused-simd, omp-fused-avx2,"
                                " omp-pipe-simd, omp-pipe-avx2)");
}

bool backendUsesThreads(Backend b)
{
    return b == Backend::Omp || b == Backend::OmpFused || b == Backend::OmpFusedSimd ||
           b == Backend::OmpFusedAvx2 || b == Backend::OmpPipeSimd || b == Backend::OmpPipeAvx2;
}

Backend availableBackend(Backend b)
{
    // SIMD: AVX2 -> omp simd (prevedeno s -mavx2 ili SSE2) -> skalarno.
    if (b == Backend::Avx2 && !cpu::avx2Available())
        b = Backend::Simd;
    if (b == Backend::OmpFusedAvx2 && !cpu::avx2Available())
        b = Backend::OmpFusedSimd;
    if (b == Backend::Simd && !cpu::simdKernelsUsable())
        b = Backend::Seq;
    if (b == Backend::OmpFusedSimd && !cpu::simdKernelsUsable())
        b = Backend::OmpFused;
    if (b == Backend::OmpPipeAvx2 && !cpu::avx2Available())
        b = Backend::OmpPipeSimd;
    if (b == Backend::OmpPipeSimd && !cpu::simdKernelsUsable())
        b = Backend::OmpFused; // protočno postoji samo sa SIMD redovima
    // OpenMP: bez njega omp kerneli rade s jednom niti (isti rezultat).
    return b;
}

int Simulation::effectiveThreads() const
{
    if (!backendUsesThreads(m_backend) || !parallel::openmpEnabled())
        return 1;
    return m_threads > 0 ? m_threads : parallel::defaultThreads();
}

Simulation::Simulation(Grid grid, Params params)
    : m_grid(std::move(grid))
    , m_params(params)
{
    allocateScratch();
}

void Simulation::allocateScratch()
{
    // Pomoćni baferi u slotovima 10–12, različitim od polja mreže (0–9),
    // da se ne poklope s nizovima uz koje se koriste (vidi AlignedAllocator).
    StaggerScope stagger(10);
    for (Field* f : {&m_bScratch, &m_sScratch, &m_rateScratch}) {
        Field().swap(*f);
        f->assign(m_grid.cellCount(), 0.0f);
    }
}

void Simulation::step()
{
    // Izvori za ovaj korak: trajni + četkica (ako je uključena).
    std::span<const WaterSource> sources = m_sources;
    if (m_hasBrush) {
        m_stepSources.assign(m_sources.begin(), m_sources.end());
        m_stepSources.push_back(m_brush);
        sources = m_stepSources;
    }

    // Ako je neko promijenio dimenzije mreže preko grid(), uskladi bafere.
    if (m_bScratch.size() != m_grid.cellCount())
        allocateScratch();

    const bool erosion = m_params.erosionEnabled;
    const bool fluxTransport =
        erosion && m_params.sedimentTransport == SedimentTransport::Flux;
    const bool slTransport =
        erosion && m_params.sedimentTransport == SedimentTransport::SemiLagrangian;

    // Svaki korak, jer broj niti i raspodjela su postavke niti koja zove
    // step(), a i druga simulacija u istoj niti ih je mogla promijeniti.
    const Backend backend = effectiveBackend();
    if (backendUsesThreads(backend)) {
        parallel::setThreads(m_threads); // 0 vraća na zadano
        parallel::setSchedule(m_schedule);
    }

    const bool pipe = backend == Backend::OmpPipeSimd || backend == Backend::OmpPipeAvx2;
    if (pipe || backend == Backend::OmpFused || backend == Backend::OmpFusedSimd ||
        backend == Backend::OmpFusedAvx2) {
        omp::FusedTimes ft;
        const bool avx = backend == Backend::OmpFusedAvx2 || backend == Backend::OmpPipeAvx2;
        if (backend == Backend::OmpFused)
            omp::stepFused(m_grid, m_params, sources, m_bScratch, m_sScratch, m_rateScratch, ft);
        else
            (void)omp::stepFusedSimd(m_grid, m_params, sources, m_bScratch, m_sScratch,
                                     m_rateScratch, avx ? omp::RowSimd::Avx2 : omp::RowSimd::OmpSimd,
                                     ft, pipe);
        // Faze su spojene, pa se ne mogu mjeriti odvojeno (vidi PhaseTimings).
        m_timings.addWater += ft.addWater;
        m_timings.flux     += ft.flux;
        m_timings.water    += ft.combined;
        m_timings.advect   += ft.advect;
        ++m_timings.steps;
        ++m_stepCount;
        m_time += m_params.dt;
        return;
    }

    const KernelSet& k = kernelsFor(backend);

    const auto t0 = Clock::now();
    k.addWater(m_grid, m_params, sources);
    const auto t1 = Clock::now();
    k.computeFlux(m_grid, m_params);
    const auto t2 = Clock::now();
    // Konzervativni transport treba d1 (vodu prije toka), pa ide prije ažuriranja vode.
    if (fluxTransport)
        k.transportSedimentFlux(m_grid, m_params, m_sScratch, m_rateScratch);
    const auto t3 = Clock::now();
    k.updateWaterAndVelocity(m_grid, m_params);
    const auto t4 = Clock::now();
    if (erosion)
        k.erodeDeposit(m_grid, m_params, m_bScratch);
    const auto t5 = Clock::now();
    // Mei et al.: advekcija ide na kraju, s brzinom iz ovog koraka.
    if (slTransport)
        k.advectSediment(m_grid, m_params, m_sScratch);
    const auto t6 = Clock::now();
    k.evaporate(m_grid, m_params);
    const auto t7 = Clock::now();
    // Termalna erozija: dira samo teren, pa redoslijed prema SL transportu i
    // isparavanju (sediment, voda) ne utiče na rezultat. Bafer udjela
    // (m_rateScratch) je ovdje slobodan: transport je već gotov.
    if (m_params.thermalEnabled)
        k.thermalErosion(m_grid, m_params, m_bScratch, m_rateScratch);
    const auto t8 = Clock::now();
    m_timings.thermal += msSince(t7, t8);

    m_timings.evaporate += msSince(t6, t7);
    m_timings.addWater += msSince(t0, t1);
    m_timings.flux     += msSince(t1, t2);
    m_timings.advect   += msSince(t2, t3) + msSince(t5, t6);
    m_timings.water    += msSince(t3, t4);
    m_timings.erosion  += msSince(t4, t5);
    ++m_timings.steps;

    ++m_stepCount;
    m_time += m_params.dt;
}

void Simulation::run(int n)
{
    for (int i = 0; i < n; ++i)
        step();
}

} // namespace erosion
