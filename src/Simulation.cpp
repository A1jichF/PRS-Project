#include "erosion/Simulation.h"

#include "erosion/Parallel.h"

#include <chrono>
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

} // namespace

int Simulation::effectiveThreads() const
{
    if (m_backend == Backend::Seq || !parallel::openmpEnabled())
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
    if (m_backend != Backend::Seq) {
        parallel::setThreads(m_threads); // 0 vraća na zadano
        parallel::setSchedule(m_schedule);
    }

    if (m_backend == Backend::OmpFused) {
        omp::FusedTimes ft;
        omp::stepFused(m_grid, m_params, m_sources, m_bScratch, m_sScratch, m_rateScratch, ft);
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

    const KernelSet& k = m_backend == Backend::Omp ? kOmpKernels : kSeqKernels;

    const auto t0 = Clock::now();
    k.addWater(m_grid, m_params, m_sources);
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
