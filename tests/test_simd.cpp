// SIMD: provjera AVX2 podrške i da SIMD kerneli (erosion::simd i erosion::avx2),
// sami i spojeni s OpenMP nitima (omp::stepFusedSimd), daju BIT-IDENTIČAN
// rezultat kao erosion::seq.
//
// Širine su namjerno i one koje nisu djeljive s 8 (ostatak reda poslije
// zadnjeg punog vektora) i one od 1, 2, 3 ćelije (cijeli red je rub), te
// sve kombinacije parametara koje mijenjaju granu u kernelima: stijena,
// prigušenje talasa, ograničenje brzine, bez ograničenja dubinom.

#include "TestFramework.h"

#include "erosion/Bedrock.h"
#include "erosion/Cpu.h"
#include "erosion/Grid.h"
#include "erosion/Kernels.h"
#include "erosion/Parallel.h"
#include "erosion/Params.h"
#include "erosion/Simulation.h"
#include "erosion/TerrainGen.h"

#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

using namespace erosion;

TEST(simd_avx2_detekcija)
{
    // Dostupno samo ako je i prevedeno i podržano od procesora.
    CHECK(cpu::avx2Available() == (cpu::avx2Compiled() && cpu::hasAvx2()));
    CHECK(cpu::simdName() == (cpu::avx2Available() ? "avx2" : "sse2"));
    CHECK(cpu::simdKernelsUsable() == (!cpu::avx2Compiled() || cpu::hasAvx2()));
#ifdef PRS_HAS_AVX2
    CHECK(cpu::avx2Compiled());
#else
    CHECK(!cpu::avx2Compiled());
#endif
}

namespace {

enum class Impl { Seq, Simd, Avx2, FusedSimd, FusedAvx2, PipeSimd, PipeAvx2 };

bool isThreaded(Impl impl)
{
    return impl == Impl::FusedSimd || impl == Impl::FusedAvx2 || impl == Impl::PipeSimd ||
           impl == Impl::PipeAvx2;
}

const char* implName(Impl impl)
{
    switch (impl) {
    case Impl::Simd:      return "simd";
    case Impl::Avx2:      return "avx2";
    case Impl::FusedSimd: return "omp-fused-simd";
    case Impl::FusedAvx2: return "omp-fused-avx2";
    case Impl::PipeSimd:  return "omp-pipe-simd";
    case Impl::PipeAvx2:  return "omp-pipe-avx2";
    default:              return "seq";
    }
}

/// Broj niti trenutne provjere, samo za poruku o razlici.
int gThreads = 1;

/// Jedan korak istim redoslijedom kao Simulation::step.
void stepWith(Impl impl, Grid& g, const Params& p, const std::vector<WaterSource>& sources,
              Field& bScratch, Field& sScratch, Field& rateScratch)
{
    const bool flux = p.erosionEnabled && p.sedimentTransport == SedimentTransport::Flux;
    const bool sl   = p.erosionEnabled && p.sedimentTransport == SedimentTransport::SemiLagrangian;

    if (isThreaded(impl)) {
        omp::FusedTimes t;
        const bool avx      = impl == Impl::FusedAvx2 || impl == Impl::PipeAvx2;
        const bool pipe     = impl == Impl::PipeSimd || impl == Impl::PipeAvx2;
        const bool simdUsed = omp::stepFusedSimd(g, p, sources, bScratch, sScratch, rateScratch,
                                                 avx ? omp::RowSimd::Avx2 : omp::RowSimd::OmpSimd,
                                                 t, pipe);
        CHECK(simdUsed); // test zove samo dostupne varijante
    } else if (impl == Impl::Seq) {
        seq::addWater(g, p, sources);
        seq::computeFlux(g, p);
        if (flux) seq::transportSedimentFlux(g, p, sScratch, rateScratch);
        seq::updateWaterAndVelocity(g, p);
        if (p.erosionEnabled) seq::erodeDeposit(g, p, bScratch);
        if (sl) seq::advectSediment(g, p, sScratch);
        seq::evaporate(g, p);
        if (p.thermalEnabled) seq::thermalErosion(g, p, bScratch, rateScratch);
    } else if (impl == Impl::Simd) {
        simd::addWater(g, p, sources);
        simd::computeFlux(g, p);
        if (flux) simd::transportSedimentFlux(g, p, sScratch, rateScratch);
        simd::updateWaterAndVelocity(g, p);
        if (p.erosionEnabled) simd::erodeDeposit(g, p, bScratch);
        if (sl) simd::advectSediment(g, p, sScratch);
        simd::evaporate(g, p);
        if (p.thermalEnabled) simd::thermalErosion(g, p, bScratch, rateScratch);
    } else {
#ifdef PRS_HAS_AVX2
        avx2::addWater(g, p, sources);
        avx2::computeFlux(g, p);
        if (flux) avx2::transportSedimentFlux(g, p, sScratch, rateScratch);
        avx2::updateWaterAndVelocity(g, p);
        if (p.erosionEnabled) avx2::erodeDeposit(g, p, bScratch);
        if (sl) avx2::advectSediment(g, p, sScratch);
        avx2::evaporate(g, p);
        if (p.thermalEnabled) avx2::thermalErosion(g, p, bScratch, rateScratch);
#endif
    }
}

struct Case {
    int               width;
    int               height;
    SedimentTransport transport = SedimentTransport::Flux;
    bool              bedrock   = false;
    bool              tuned     = false; ///< prigušenje + Froude + termalna erozija (kao renderer)
    bool              erosion   = true;
    float             maxErosionDepth = 0.5f; ///< 0 = bez ograničenja dubinom
};

Grid makeGrid(const Case& c)
{
    Grid g(c.width, c.height, 2.0f);
    FbmSettings fbm;
    fbm.seed = 11;
    generateFbmTerrain(g, fbm, 80.0f);
    // Neravnomjeran početni sloj vode, mjestimično suho (d = 0), da se
    // pokriju i suhe ćelije (sum = 0, d̄ ispod praga).
    for (int y = 0; y < g.height; ++y)
        for (int x = 0; x < g.width; ++x) {
            const int k = (x * 7 + y * 13) % 17;
            g.d[g.idx(x, y)] = k < 3 ? 0.0f : 0.01f * static_cast<float>(k);
        }
    if (c.bedrock)
        setBedrockUniformSoil(g, 0.3f);
    return g;
}

Params makeParams(const Case& c)
{
    Params p;
    p.rainRate          = 0.02f;
    p.sedimentTransport = c.transport;
    p.rockErodibility   = c.bedrock ? 0.05f : 0.0f;
    p.erosionEnabled    = c.erosion;
    p.maxErosionDepth   = c.maxErosionDepth;
    if (c.tuned) {
        p.fluxDamping    = 1.0f;
        p.maxFroude      = 1.0f;
        p.thermalEnabled = true;
        p.talusAngleDeg  = 25.0f;
    }
    return p;
}

Grid run(Impl impl, const Case& c, int steps)
{
    Grid         g = makeGrid(c);
    const Params p = makeParams(c);
    std::vector<WaterSource> sources{{c.width / 2, c.height / 2, 3.0f, 1.5f}};

    Field bScratch(g.cellCount(), 0.0f);
    Field sScratch(g.cellCount(), 0.0f);
    Field rateScratch(g.cellCount(), 0.0f);
    for (int i = 0; i < steps; ++i)
        stepWith(impl, g, p, sources, bScratch, sScratch, rateScratch);
    return g;
}

bool sameBits(const char* field, const Field& a, const Field& b, const Case& c, Impl impl)
{
    if (a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0)
        return true;
    for (std::size_t i = 0; i < a.size() && i < b.size(); ++i) {
        if (std::memcmp(&a[i], &b[i], sizeof(float)) != 0) {
            std::fprintf(stderr, "  %s, %d niti, %dx%d: polje %s se razlikuje u ćeliji %zu (x=%zu, y=%zu): %.9g vs %.9g\n",
                         implName(impl), gThreads, c.width, c.height, field, i, i % static_cast<std::size_t>(c.width),
                         i / static_cast<std::size_t>(c.width), static_cast<double>(a[i]),
                         static_cast<double>(b[i]));
            break;
        }
    }
    return false;
}

void checkCase(const Case& c, int steps)
{
    const Grid ref = run(Impl::Seq, c, steps);

    // AVX2 build na procesoru bez AVX2: SIMD kerneli se ne smiju pozvati.
    std::vector<Impl> impls;
    if (cpu::simdKernelsUsable()) {
        impls.push_back(Impl::Simd);
        impls.push_back(Impl::FusedSimd);
        impls.push_back(Impl::PipeSimd);
    }
    if (cpu::avx2Available()) {
        impls.push_back(Impl::Avx2);
        impls.push_back(Impl::FusedAvx2);
        impls.push_back(Impl::PipeAvx2);
    }

    for (Impl impl : impls) {
        // Spojeni/protočni korak: različit broj niti (i više niti nego
        // redova, pa blokovi od 0, 1 ili 2 reda) i raspodjela ne smiju uticati
        // na rezultat.
        std::vector<int> threadCounts{1};
        if (isThreaded(impl))
            threadCounts = {1, 2, 3, 5, 7, 12};
        for (int threads : threadCounts) {
            gThreads = threads;
            parallel::setThreads(threads);
            parallel::setSchedule(threads == 3 ? parallel::parseSchedule("guided,2")
                                  : threads == 5 ? parallel::parseSchedule("dynamic,1")
                                                 : parallel::Schedule{});
            const Grid g = run(impl, c, steps);
            CHECK(sameBits("b", ref.b, g.b, c, impl));
            CHECK(sameBits("d", ref.d, g.d, c, impl));
            CHECK(sameBits("s", ref.s, g.s, c, impl));
            CHECK(sameBits("r", ref.r, g.r, c, impl));
            CHECK(sameBits("u", ref.u, g.u, c, impl));
            CHECK(sameBits("v", ref.v, g.v, c, impl));
            CHECK(sameBits("fL", ref.fL, g.fL, c, impl));
            CHECK(sameBits("fR", ref.fR, g.fR, c, impl));
            CHECK(sameBits("fT", ref.fT, g.fT, c, impl));
            CHECK(sameBits("fB", ref.fB, g.fB, c, impl));
        }
    }
    gThreads = 1;
    parallel::setThreads(0);
    parallel::setSchedule({});
}

} // namespace

TEST(simd_bit_identican_osnovno)
{
    checkCase({96, 96}, 100);
}

TEST(simd_bit_identican_sa_stijenom)
{
    checkCase({96, 64, SedimentTransport::Flux, true}, 100);
}

TEST(simd_bit_identican_podesen_kao_renderer)
{
    // Prigušenje talasa, Froude ograničenje, termalna erozija, stijena.
    checkCase({80, 72, SedimentTransport::Flux, true, true}, 80);
}

TEST(simd_bit_identican_bez_ogranicenja_dubinom)
{
    checkCase({64, 48, SedimentTransport::Flux, false, false, true, 0.0f}, 60);
}

TEST(simd_bit_identican_semi_lagrangian_i_bez_erozije)
{
    checkCase({64, 48, SedimentTransport::SemiLagrangian}, 60);
    checkCase({64, 48, SedimentTransport::Flux, false, false, false}, 60);
}

TEST(simd_bit_identican_sirine_koje_nisu_visekratnik_8)
{
    // Ostatak reda: 1..7 ćelija iza zadnjeg punog vektora (unutrašnjost je W-2).
    for (int w : {9, 10, 11, 13, 17, 18, 31, 37, 45})
        checkCase({w, 23, SedimentTransport::Flux, true, true}, 40);
}

TEST(simd_bit_identican_uske_mreze)
{
    // Cijeli red je rub (W < 3) ili nema unutrašnjih redova (H < 3).
    checkCase({1, 40}, 40);
    checkCase({2, 40}, 40);
    checkCase({3, 40}, 40);
    checkCase({40, 1}, 40);
    checkCase({40, 2}, 40);
    checkCase({40, 3, SedimentTransport::Flux, true, true}, 40);
}

TEST(simd_nazivi_backenda)
{
    for (Backend b : {Backend::Seq, Backend::Omp, Backend::OmpFused, Backend::Simd, Backend::Avx2,
                      Backend::OmpFusedSimd, Backend::OmpFusedAvx2, Backend::OmpPipeSimd,
                      Backend::OmpPipeAvx2})
        CHECK(parseBackend(backendName(b)) == b);
    bool threw = false;
    try {
        (void)parseBackend("avx512");
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(threw);

    CHECK(!backendUsesThreads(Backend::Simd));
    CHECK(!backendUsesThreads(Backend::Avx2));
    CHECK(backendUsesThreads(Backend::OmpFusedAvx2));

    // Pad na dostupnu varijantu.
    if (cpu::avx2Available()) {
        CHECK(availableBackend(Backend::Avx2) == Backend::Avx2);
        CHECK(availableBackend(Backend::OmpFusedAvx2) == Backend::OmpFusedAvx2);
        CHECK(availableBackend(Backend::OmpPipeAvx2) == Backend::OmpPipeAvx2);
    } else {
        CHECK(availableBackend(Backend::Avx2) != Backend::Avx2);
        CHECK(availableBackend(Backend::OmpFusedAvx2) != Backend::OmpFusedAvx2);
    }
    CHECK(availableBackend(Backend::Seq) == Backend::Seq);
    CHECK(availableBackend(Backend::OmpFused) == Backend::OmpFused);
}

namespace {

Simulation simForBackend(SedimentTransport transport, bool thermal)
{
    Grid g(77, 61, 2.0f); // neparne dimenzije, nisu višekratnik 8
    generateFbmTerrain(g, FbmSettings{}, 80.0f);
    setBedrockUniformSoil(g, 0.5f);
    Params p;
    p.rainRate          = 0.01f;
    p.sedimentTransport = transport;
    p.rockErodibility   = 0.05f;
    p.thermalEnabled    = thermal;
    p.fluxDamping       = thermal ? 1.0f : 0.0f;
    p.maxFroude         = thermal ? 1.0f : 0.0f;
    Simulation sim(std::move(g), p);
    sim.addSource(WaterSource{30, 40, 4.0f, 2.0f});
    return sim;
}

} // namespace

TEST(simd_simulation_backendi_bit_identicni)
{
    // Kroz Simulation::step (kao CLI i DLL): svi SIMD backendi, sa i bez
    // termalne erozije, flux i SL transport.
    for (SedimentTransport t : {SedimentTransport::Flux, SedimentTransport::SemiLagrangian}) {
        for (bool thermal : {false, true}) {
            Simulation ref = simForBackend(t, thermal);
            ref.run(120);
            for (Backend b : {Backend::Simd, Backend::Avx2, Backend::OmpFusedSimd,
                              Backend::OmpFusedAvx2, Backend::OmpPipeSimd, Backend::OmpPipeAvx2}) {
                Simulation sim = simForBackend(t, thermal);
                sim.setBackend(b);
                sim.setThreads(4);
                sim.run(120);
                const Case c{77, 61, t};
                gThreads = sim.effectiveThreads();
                const Impl impl = b == Backend::Simd           ? Impl::Simd
                                : b == Backend::Avx2           ? Impl::Avx2
                                : b == Backend::OmpFusedSimd   ? Impl::FusedSimd
                                : b == Backend::OmpFusedAvx2   ? Impl::FusedAvx2
                                : b == Backend::OmpPipeSimd    ? Impl::PipeSimd
                                                               : Impl::PipeAvx2;
                CHECK(sameBits("b", ref.grid().b, sim.grid().b, c, impl));
                CHECK(sameBits("d", ref.grid().d, sim.grid().d, c, impl));
                CHECK(sameBits("s", ref.grid().s, sim.grid().s, c, impl));
                CHECK(sameBits("r", ref.grid().r, sim.grid().r, c, impl));
                CHECK(sameBits("u", ref.grid().u, sim.grid().u, c, impl));
                CHECK(sameBits("v", ref.grid().v, sim.grid().v, c, impl));
            }
        }
    }
    gThreads = 1;
    parallel::setThreads(0);
}
