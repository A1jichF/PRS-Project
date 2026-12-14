// OpenMP, korak 1: kerneli iz erosion::omp moraju dati BIT-IDENTIČAN rezultat
// kao erosion::seq, za svaki broj niti i svaku veličinu mreže.
//
// To vrijedi jer nijedna faza nema redukciju niti zavisnost od redoslijeda
// obrade ćelija (vidi p1.src/KernelsOmp.cpp), pa se ovdje ne koristi tolerancija.
// Posebno su uključene mreže s manje redova nego niti (neke niti ne dobiju
// posao), jedna kolona/jedan red (rubni slučajevi indeksa susjeda) i neparne
// dimenzije (nejednaki blokovi redova).

#include "TestFramework.h"

#include "erosion/Bedrock.h"
#include "erosion/Grid.h"
#include "erosion/Kernels.h"
#include "erosion/Parallel.h"
#include "erosion/Params.h"
#include "erosion/Simulation.h"
#include "erosion/TerrainGen.h"

#include <cstdio>
#include <cstring>
#include <vector>

using namespace erosion;

namespace {

enum class Impl { Seq, Omp, Fused };

/// Jedan korak simulacije istim redoslijedom kao Simulation::step, s izabranom
/// implementacijom kernela. (Simulation dobija izbor backenda tek u koraku 2.)
void stepWith(Impl impl, Grid& g, const Params& p, const std::vector<WaterSource>& sources,
              Field& bScratch, Field& sScratch, Field& rateScratch)
{
    const bool flux = p.erosionEnabled && p.sedimentTransport == SedimentTransport::Flux;
    const bool sl   = p.erosionEnabled && p.sedimentTransport == SedimentTransport::SemiLagrangian;

    if (impl == Impl::Fused) {
        omp::FusedTimes t;
        omp::stepFused(g, p, sources, bScratch, sScratch, rateScratch, t);
    } else if (impl == Impl::Seq) {
        seq::addWater(g, p, sources);
        seq::computeFlux(g, p);
        if (flux) seq::transportSedimentFlux(g, p, sScratch, rateScratch);
        seq::updateWaterAndVelocity(g, p);
        if (p.erosionEnabled) seq::erodeDeposit(g, p, bScratch);
        if (sl) seq::advectSediment(g, p, sScratch);
        seq::evaporate(g, p);
        if (p.thermalEnabled) seq::thermalErosion(g, p, bScratch, rateScratch);
    } else {
        omp::addWater(g, p, sources);
        omp::computeFlux(g, p);
        if (flux) omp::transportSedimentFlux(g, p, sScratch, rateScratch);
        omp::updateWaterAndVelocity(g, p);
        if (p.erosionEnabled) omp::erodeDeposit(g, p, bScratch);
        if (sl) omp::advectSediment(g, p, sScratch);
        omp::evaporate(g, p);
        if (p.thermalEnabled) omp::thermalErosion(g, p, bScratch, rateScratch);
    }
}

struct Case {
    int               width;
    int               height;
    SedimentTransport transport;
    bool              bedrock;
    bool              erosion = true;  ///< false: samo voda
    bool              water   = true;  ///< false: bez kiše, izvora i isparavanja
    bool              thermal = false; ///< termalna erozija (odronjavanje)
};

Grid makeGrid(const Case& c)
{
    Grid g(c.width, c.height, 2.0f);
    FbmSettings fbm;
    fbm.seed = 7;
    generateFbmTerrain(g, fbm, 80.0f);
    // Neravnomjeran početni sloj vode, da fluks postoji od prvog koraka.
    for (int y = 0; y < g.height; ++y)
        for (int x = 0; x < g.width; ++x)
            g.d[g.idx(x, y)] = 0.2f + 0.01f * static_cast<float>((x * 7 + y * 13) % 17);
    if (c.bedrock)
        setBedrockUniformSoil(g, 0.3f); // tanko tlo: erozija brzo dođe do stijene
    return g;
}

Params makeParams(const Case& c)
{
    Params p;
    p.rainRate          = 0.02f;
    p.sedimentTransport = c.transport;
    p.rockErodibility   = c.bedrock ? 0.05f : 0.0f;
    p.erosionEnabled    = c.erosion;
    p.thermalEnabled    = c.thermal;
    p.fluxDamping       = c.thermal ? 1.0f : 0.0f; // i prigušenje i ograničenje brzine
    p.maxFroude         = c.thermal ? 1.0f : 0.0f; // moraju biti bit-identični
    p.talusAngleDeg     = 25.0f; // nisko, da odronjavanje sigurno radi na fBm terenu
    if (!c.water) {
        p.rainRate        = 0.0f;
        p.evaporationRate = 0.0f;
    }
    return p;
}

Grid run(Impl impl, const Case& c, int steps)
{
    Grid         g = makeGrid(c);
    const Params p = makeParams(c);
    std::vector<WaterSource> sources;
    if (c.water) {
        sources.push_back({c.width / 2, c.height / 2, 3.0f, 1.5f});
        sources.push_back({c.width / 2 + 1, c.height / 2, 2.0f, 1.0f}); // preklapa se s prvim
    }

    Field bScratch(g.cellCount(), 0.0f);
    Field sScratch(g.cellCount(), 0.0f);
    Field rateScratch(g.cellCount(), 0.0f);
    for (int i = 0; i < steps; ++i)
        stepWith(impl, g, p, sources, bScratch, sScratch, rateScratch);
    return g;
}

/// true ako su polja identična bit po bit; inače ispiše prvu razliku.
bool sameBits(const char* name, const Field& a, const Field& b, int threads, const Case& c,
              const char* what = "omp")
{
    if (a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0)
        return true;
    for (std::size_t i = 0; i < a.size() && i < b.size(); ++i) {
        if (std::memcmp(&a[i], &b[i], sizeof(float)) != 0) {
            std::fprintf(stderr, "  %s, %dx%d, %d niti: polje %s se razlikuje u ćeliji %zu (%.9g vs %.9g)\n",
                         what, c.width, c.height, threads, name, i, static_cast<double>(a[i]),
                         static_cast<double>(b[i]));
            break;
        }
    }
    return false;
}

void checkCase(const Case& c, int steps)
{
    const Grid ref = run(Impl::Seq, c, steps);
    for (Impl impl : {Impl::Omp, Impl::Fused}) {
        const char* name = impl == Impl::Omp ? "omp" : "omp-fused";
        for (int threads : {1, 2, 3, 4, 7, 12}) {
            // Raspodjela ne smije uticati na rezultat; dynamic/guided samo za
            // dva broja niti, da test ne traje predugo.
            std::vector<parallel::Schedule> schedules{parallel::Schedule{}};
            if (threads == 3 || threads == 7) {
                schedules.push_back(parallel::parseSchedule("dynamic,1"));
                schedules.push_back(parallel::parseSchedule("guided,2"));
            }
            for (const parallel::Schedule& sched : schedules) {
                parallel::setThreads(threads);
                parallel::setSchedule(sched);
                const Grid g = run(impl, c, steps);
                CHECK(sameBits("b", ref.b, g.b, threads, c, name));
                CHECK(sameBits("d", ref.d, g.d, threads, c, name));
                CHECK(sameBits("s", ref.s, g.s, threads, c, name));
                CHECK(sameBits("r", ref.r, g.r, threads, c, name));
                CHECK(sameBits("u", ref.u, g.u, threads, c, name));
                CHECK(sameBits("v", ref.v, g.v, threads, c, name));
                CHECK(sameBits("fL", ref.fL, g.fL, threads, c, name));
                CHECK(sameBits("fR", ref.fR, g.fR, threads, c, name));
                CHECK(sameBits("fT", ref.fT, g.fT, threads, c, name));
                CHECK(sameBits("fB", ref.fB, g.fB, threads, c, name));
            }
        }
    }
    parallel::setThreads(0);
    parallel::setSchedule({});
}

} // namespace

TEST(omp_bit_identican_flux_transport)
{
    checkCase({96, 96, SedimentTransport::Flux, false}, 100);
}

TEST(omp_bit_identican_semi_lagrangian)
{
    checkCase({96, 96, SedimentTransport::SemiLagrangian, false}, 100);
}

TEST(omp_bit_identican_sa_stijenom)
{
    checkCase({96, 96, SedimentTransport::Flux, true}, 100);
}

TEST(omp_bit_identican_neparne_dimenzije)
{
    checkCase({37, 53, SedimentTransport::Flux, true}, 60);
    checkCase({53, 37, SedimentTransport::SemiLagrangian, false}, 60);
}

TEST(omp_bit_identican_manje_redova_nego_niti)
{
    // 3 reda, a do 12 niti: većina niti ne dobije nijedan red.
    checkCase({40, 3, SedimentTransport::Flux, true}, 40);
}

TEST(omp_bit_identican_bez_erozije_i_bez_vode)
{
    // Grane spojenog koraka: samo voda (bez sedimenta), i bez kiše/izvora/isparavanja.
    checkCase({48, 40, SedimentTransport::Flux, false, false, true}, 60);
    checkCase({48, 40, SedimentTransport::Flux, true, true, false}, 60);
    checkCase({48, 40, SedimentTransport::SemiLagrangian, false, true, false}, 60);
}

TEST(omp_bit_identican_termalna_erozija)
{
    // Sve kombinacije bafera u spojenom koraku: erozija + termalna, samo
    // termalna (bez erozije), sa stijenom, SL transport, neparne dimenzije.
    checkCase({64, 48, SedimentTransport::Flux, true, true, true, true}, 60);
    checkCase({48, 40, SedimentTransport::Flux, false, false, true, true}, 40);
    checkCase({37, 29, SedimentTransport::SemiLagrangian, false, true, true, true}, 40);
}

TEST(omp_bit_identican_jedan_red_i_kolona)
{
    checkCase({64, 1, SedimentTransport::Flux, false}, 40);
    checkCase({1, 64, SedimentTransport::SemiLagrangian, false}, 40);
}

namespace {

Simulation referenceSim(SedimentTransport transport)
{
    Grid g(96, 96, 2.0f);
    generateFbmTerrain(g, FbmSettings{}, 80.0f);
    setBedrockUniformSoil(g, 0.5f);
    Params p;
    p.rainRate          = 0.01f;
    p.sedimentTransport = transport;
    p.rockErodibility   = 0.05f;
    Simulation sim(std::move(g), p);
    sim.addSource(WaterSource{30, 40, 4.0f, 2.0f});
    return sim;
}

} // namespace

TEST(omp_simulation_backend_bit_identican)
{
    for (SedimentTransport t : {SedimentTransport::Flux, SedimentTransport::SemiLagrangian}) {
        Simulation ref = referenceSim(t);
        CHECK(ref.backend() == Backend::Seq); // zadano
        CHECK(ref.effectiveThreads() == 1);
        ref.run(150);

        for (int threads : {0, 1, 5}) {
          for (Backend backend : {Backend::Omp, Backend::OmpFused}) {
            Simulation sim = referenceSim(t);
            sim.setBackend(backend);
            if (backend == Backend::OmpFused)
                sim.setSchedule(parallel::parseSchedule("dynamic,4"));
            sim.setThreads(threads);
            sim.run(150);
            const Case c{96, 96, t, true};
            CHECK(sameBits("b", ref.grid().b, sim.grid().b, threads, c));
            CHECK(sameBits("d", ref.grid().d, sim.grid().d, threads, c));
            CHECK(sameBits("s", ref.grid().s, sim.grid().s, threads, c));
            CHECK(sameBits("r", ref.grid().r, sim.grid().r, threads, c));
#ifdef PRS_HAS_OPENMP
            CHECK(sim.effectiveThreads() == (threads > 0 ? threads : parallel::defaultThreads()));
#else
            CHECK(sim.effectiveThreads() == 1);
#endif
          }
        }
    }
    parallel::setThreads(0);
}
