// Testovi za C interfejs (prs_erosion.h) kroz pravi prs_erosion.dll.
//
// Glavni test: simulacija kroz DLL mora dati BIT-IDENTIČNE rezultate kao
// statička biblioteka, jer je DLL samo tanak omotač oko istog koda.

#include "TestFramework.h"

#include "prs_erosion.h"

#include "erosion/Bedrock.h"
#include "erosion/Diagnostics.h"
#include "erosion/Grid.h"
#include "erosion/Landform.h"
#include "erosion/Params.h"
#include "erosion/Scenarios.h"
#include "erosion/Simulation.h"
#include "erosion/TerrainGen.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

using namespace erosion;

namespace {

/// max |a[i] - f[i]| za polje iz DLL-a (sirovi pokazivač) i polje iz Grid-a.
float maxDiff(const float* a, const Field& f)
{
    float m = 0.0f;
    for (std::size_t i = 0; i < f.size(); ++i)
        m = std::max(m, std::abs(a[i] - f[i]));
    return m;
}

Grid fbmGrid(int n)
{
    Grid g(n, n, 2.0f);
    generateFbmTerrain(g, FbmSettings{}, 80.0f);
    return g;
}

} // namespace

TEST(capi_verzija_odgovara_headeru)
{
    CHECK(prs_erosion_api_version() == PRS_EROSION_API_VERSION);
}

TEST(capi_zadani_parametri_isti_kao_Params)
{
    PrsErosionParams c;
    std::memset(&c, 0xFF, sizeof c);
    prs_erosion_default_params(&c);
    const Params p;
    CHECK(c.dt == p.dt);
    CHECK(c.gravity == p.gravity);
    CHECK(c.pipeArea == p.pipeArea);
    CHECK(c.rainRate == p.rainRate);
    CHECK(c.evaporationRate == p.evaporationRate);
    CHECK(c.minDepthForVelocity == p.minDepthForVelocity);
    CHECK(c.erosionEnabled == 1);
    CHECK(c.sedimentCapacity == p.sedimentCapacity);
    CHECK(c.dissolvingRate == p.dissolvingRate);
    CHECK(c.depositionRate == p.depositionRate);
    CHECK(c.minTilt == p.minTilt);
    CHECK(c.maxErosionDepth == p.maxErosionDepth);
    CHECK(c.sedimentTransport == PRS_TRANSPORT_FLUX);
    CHECK(c.thermalEnabled == 0);
    CHECK(c.fluxDamping == 0.0f);
    CHECK(c.maxFroude == 0.0f);
    CHECK(c.talusAngleDeg == p.talusAngleDeg);
    CHECK(c.thermalRate == p.thermalRate);
}

TEST(capi_dll_bit_identican_statickoj_biblioteci)
{
    // Kiša + izvor vode + erozija, 300 koraka na fBm terenu.
    Grid g = fbmGrid(96);

    Params p;
    p.rainRate = 0.01f;
    Simulation ref(g, p);
    ref.addSource(WaterSource{30, 40, 4.0f, 2.0f});

    PrsErosionParams cp;
    prs_erosion_default_params(&cp);
    cp.rainRate = 0.01f;
    PrsErosion* sim = prs_erosion_create(g.width, g.height, g.cellSize, g.b.data(), &cp);
    CHECK(sim != nullptr);
    if (!sim)
        return;
    CHECK(prs_erosion_add_source(sim, 30, 40, 4.0f, 2.0f) == 1);

    ref.run(300);
    prs_erosion_step(sim, 300);

    const Grid& r = ref.grid();
    CHECK(maxDiff(prs_erosion_terrain(sim), r.b) == 0.0f);
    CHECK(maxDiff(prs_erosion_water(sim), r.d) == 0.0f);
    CHECK(maxDiff(prs_erosion_sediment(sim), r.s) == 0.0f);
    CHECK(maxDiff(prs_erosion_velocity_x(sim), r.u) == 0.0f);
    CHECK(maxDiff(prs_erosion_velocity_y(sim), r.v) == 0.0f);

    PrsErosionStats st;
    prs_erosion_get_stats(sim, &st);
    CHECK(st.steps == 300);
    CHECK(st.simTime == ref.time());
    CHECK(st.totalWater == totalWater(r));
    CHECK(st.totalMaterial == totalMaterial(r));
    CHECK(st.lastStepMs > 0.0);

    prs_erosion_destroy(sim);
}

TEST(capi_promjena_parametara_usred_simulacije)
{
    // Isto kao kad renderer mijenja slider: set_params između koraka.
    Grid g = fbmGrid(64);
    Params p;
    p.rainRate = 0.02f;
    Simulation ref(g, p);

    PrsErosionParams cp;
    prs_erosion_default_params(&cp);
    cp.rainRate = 0.02f;
    PrsErosion* sim = prs_erosion_create(g.width, g.height, g.cellSize, g.b.data(), &cp);
    CHECK(sim != nullptr);
    if (!sim)
        return;

    ref.run(100);
    prs_erosion_step(sim, 100);

    ref.params().sedimentTransport = SedimentTransport::SemiLagrangian;
    ref.params().depositionRate    = 0.3f;
    cp.sedimentTransport = PRS_TRANSPORT_SEMI_LAGRANGIAN;
    cp.depositionRate    = 0.3f;
    CHECK(prs_erosion_set_params(sim, &cp) == 1);

    PrsErosionParams back;
    prs_erosion_get_params(sim, &back);
    CHECK(back.sedimentTransport == PRS_TRANSPORT_SEMI_LAGRANGIAN);
    CHECK(back.depositionRate == 0.3f);

    ref.run(100);
    prs_erosion_step(sim, 100);
    CHECK(maxDiff(prs_erosion_terrain(sim), ref.grid().b) == 0.0f);
    CHECK(maxDiff(prs_erosion_sediment(sim), ref.grid().s) == 0.0f);

    prs_erosion_destroy(sim);
}

TEST(capi_reset_vraca_pocetno_stanje)
{
    Grid g = fbmGrid(48);
    PrsErosionParams cp;
    prs_erosion_default_params(&cp);
    cp.rainRate = 0.05f;
    PrsErosion* sim = prs_erosion_create(g.width, g.height, g.cellSize, g.b.data(), &cp);
    CHECK(sim != nullptr);
    if (!sim)
        return;
    CHECK(prs_erosion_add_source(sim, 10, 10, 2.0f, 1.0f) == 1);

    prs_erosion_step(sim, 50);
    const std::vector<float> after50(prs_erosion_terrain(sim),
                                     prs_erosion_terrain(sim) + g.cellCount());

    CHECK(prs_erosion_reset(sim, g.b.data()) == 1);
    PrsErosionStats st;
    prs_erosion_get_stats(sim, &st);
    CHECK(st.steps == 0);
    CHECK(st.totalWater == 0.0);
    CHECK(maxDiff(prs_erosion_terrain(sim), g.b) == 0.0f);

    // Parametri i izvor su zadržani, pa ponovljenih 50 koraka daje isto.
    prs_erosion_step(sim, 50);
    float m = 0.0f;
    for (std::size_t i = 0; i < after50.size(); ++i)
        m = std::max(m, std::abs(after50[i] - prs_erosion_terrain(sim)[i]));
    CHECK(m == 0.0f);

    prs_erosion_destroy(sim);
}

TEST(capi_greske_ne_ruse_program)
{
    CHECK(prs_erosion_create(1, 10, 1.0f, nullptr, nullptr) == nullptr);
    CHECK(std::strlen(prs_erosion_last_error()) > 0);
    CHECK(prs_erosion_create(10, 10, 0.0f, nullptr, nullptr) == nullptr);

    PrsErosionParams bad;
    prs_erosion_default_params(&bad);
    bad.dt = 0.0f;
    CHECK(prs_erosion_create(10, 10, 1.0f, nullptr, &bad) == nullptr);
    bad.dt                = 0.02f;
    bad.sedimentTransport = 7;
    CHECK(prs_erosion_create(10, 10, 1.0f, nullptr, &bad) == nullptr);

    // Neispravni parametri se odbiju i stari ostaju.
    PrsErosion* sim = prs_erosion_create(10, 10, 1.0f, nullptr, nullptr);
    CHECK(sim != nullptr);
    CHECK(std::strlen(prs_erosion_last_error()) == 0);
    bad.dt = -1.0f;
    CHECK(prs_erosion_set_params(sim, &bad) == 0);
    PrsErosionParams cur;
    prs_erosion_get_params(sim, &cur);
    CHECK(cur.dt == Params{}.dt);
    CHECK(cur.sedimentTransport == PRS_TRANSPORT_FLUX);

    // NULL handle: ništa se ne desi.
    prs_erosion_step(nullptr, 10);
    prs_erosion_destroy(nullptr);
    CHECK(prs_erosion_terrain(nullptr) == nullptr);
    CHECK(prs_erosion_width(nullptr) == 0);
    CHECK(prs_erosion_reset(nullptr, nullptr) == 0);

    CHECK(prs_erosion_width(sim) == 10);
    CHECK(prs_erosion_height(sim) == 10);
    CHECK(prs_erosion_cell_size(sim) == 1.0f);
    prs_erosion_destroy(sim);
}

// ── API verzija 2: stijena i scenarij "rijeka" ───────────────────────────────

TEST(capi_stijena_isti_sloj_tla_bit_identican_statickoj_biblioteci)
{
    // Tanko tlo, jaka kiša i meka stijena: erozija dolazi do stijene i spušta je.
    const Grid g = fbmGrid(96);

    Params p;
    p.rainRate        = 0.05f;
    p.rockErodibility = 0.1f;
    Grid refGrid = g;
    setBedrockUniformSoil(refGrid, 0.05f);
    const Field r0 = refGrid.r;
    Simulation  refSim(std::move(refGrid), p);

    PrsErosionParams cp;
    prs_erosion_default_params(&cp);
    CHECK(cp.rockErodibility == Params{}.rockErodibility);
    cp.rainRate        = 0.05f;
    cp.rockErodibility = 0.1f;
    PrsErosion* sim = prs_erosion_create(g.width, g.height, g.cellSize, g.b.data(), &cp);
    CHECK(sim != nullptr);
    if (!sim)
        return;
    CHECK(prs_erosion_set_uniform_soil(sim, 0.05f) == 1);
    CHECK(maxDiff(prs_erosion_bedrock(sim), refSim.grid().r) == 0.0f);

    refSim.run(800);
    prs_erosion_step(sim, 800);
    const Grid& r = refSim.grid();
    CHECK(maxDiff(prs_erosion_terrain(sim), r.b) == 0.0f);
    CHECK(maxDiff(prs_erosion_bedrock(sim), r.r) == 0.0f);
    CHECK(maxDiff(prs_erosion_sediment(sim), r.s) == 0.0f);
    CHECK(maxAbsDiff(r.r, r0) > 0.0f); // stijena se zaista spustila, test nije prazan

    PrsErosionStats st;
    prs_erosion_get_stats(sim, &st);
    const BedrockStats expected = bedrockStats(r, 0.01f);
    CHECK(st.rockCells == static_cast<long long>(r.cellCount()));
    CHECK(st.bareRockCells == static_cast<long long>(expected.bareCells));
    CHECK(st.soilVolume == expected.soilVolume);

    prs_erosion_destroy(sim);
}

TEST(capi_stijena_mapa_tlo_po_celiji_i_uklanjanje)
{
    const float terrain[] = {1.0f, 2.0f, 3.0f, 4.0f};
    PrsErosion* sim = prs_erosion_create(2, 2, 1.0f, terrain, nullptr);
    CHECK(sim != nullptr);
    if (!sim)
        return;

    // Bez stijene: posebna vrijednost u svakoj ćeliji, statistika prazna.
    for (int i = 0; i < 4; ++i)
        CHECK(prs_erosion_bedrock(sim)[i] == PRS_EROSION_NO_BEDROCK);
    CHECK(PRS_EROSION_NO_BEDROCK == kNoBedrock);
    PrsErosionStats st;
    prs_erosion_get_stats(sim, &st);
    CHECK(st.rockCells == 0);

    // Mapa visina: stijena iznad terena se spušta na teren.
    const float heights[] = {0.5f, 9.0f, 3.0f, 1.0f};
    CHECK(prs_erosion_set_bedrock(sim, heights) == 1);
    CHECK(prs_erosion_bedrock(sim)[0] == 0.5f);
    CHECK(prs_erosion_bedrock(sim)[1] == 2.0f);
    CHECK(prs_erosion_bedrock(sim)[2] == 3.0f);
    CHECK(prs_erosion_bedrock(sim)[3] == 1.0f);
    prs_erosion_get_stats(sim, &st);
    CHECK(st.rockCells == 4);
    CHECK(st.bareRockCells == 2);
    CHECK(st.soilVolume == 0.5 + 3.0);

    // Debljina tla po ćeliji.
    const float depth[] = {0.0f, 0.5f, 1.0f, 2.0f};
    CHECK(prs_erosion_set_soil_depth(sim, depth) == 1);
    CHECK(prs_erosion_bedrock(sim)[0] == 1.0f);
    CHECK(prs_erosion_bedrock(sim)[1] == 1.5f);
    CHECK(prs_erosion_bedrock(sim)[3] == 2.0f);
    CHECK(prs_erosion_set_soil_depth(sim, nullptr) == 0);

    // NULL mapa uklanja stijenu; reset je takođe uklanja.
    CHECK(prs_erosion_set_bedrock(sim, nullptr) == 1);
    CHECK(prs_erosion_bedrock(sim)[0] == PRS_EROSION_NO_BEDROCK);
    CHECK(prs_erosion_set_uniform_soil(sim, 0.25f) == 1);
    CHECK(prs_erosion_bedrock(sim)[2] == 2.75f);
    CHECK(prs_erosion_reset(sim, terrain) == 1);
    CHECK(prs_erosion_bedrock(sim)[2] == PRS_EROSION_NO_BEDROCK);

    CHECK(prs_erosion_set_bedrock(nullptr, heights) == 0);
    CHECK(prs_erosion_set_uniform_soil(nullptr, 1.0f) == 0);
    CHECK(prs_erosion_bedrock(nullptr) == nullptr);
    prs_erosion_destroy(sim);
}

TEST(capi_rijeka_bit_identicna_statickoj_biblioteci)
{
    // Referenca: scenarij direktno iz biblioteke.
    RiverSettings river;
    river.soilDepth  = 1.0f;
    river.sourceRate = 0.5f;
    river.baseHeight = 8.0f;
    Grid g(96, 96, 2.0f);
    const WaterSource source = setupRiverValley(g, river);
    const Field       b0     = g.b;
    Simulation        ref(std::move(g));
    ref.addSource(source);

    PrsRiverSettings cr;
    prs_erosion_default_river_settings(&cr);
    CHECK(cr.soilDepth == RiverSettings{}.soilDepth);
    CHECK(cr.sourceRate == RiverSettings{}.sourceRate);
    CHECK(cr.baseHeight == RiverSettings{}.baseHeight);
    cr.soilDepth  = 1.0f;
    cr.sourceRate = 0.5f;
    cr.baseHeight = 8.0f;

    // Početni teren i raniji izvor se odbacuju.
    Grid        other = fbmGrid(96);
    PrsErosion* sim   = prs_erosion_create(96, 96, 2.0f, other.b.data(), nullptr);
    CHECK(sim != nullptr);
    if (!sim)
        return;
    CHECK(prs_erosion_add_source(sim, 10, 10, 5.0f, 9.0f) == 1);
    prs_erosion_step(sim, 20);
    CHECK(prs_erosion_setup_river(sim, &cr) == 1);

    PrsErosionStats st;
    prs_erosion_get_stats(sim, &st);
    CHECK(st.steps == 0);
    CHECK(st.totalWater == 0.0);
    CHECK(st.bareRockCells > 0);
    CHECK(maxDiff(prs_erosion_terrain(sim), b0) == 0.0f);

    ref.run(1500);
    prs_erosion_step(sim, 1500);
    CHECK(maxDiff(prs_erosion_terrain(sim), ref.grid().b) == 0.0f);
    CHECK(maxDiff(prs_erosion_water(sim), ref.grid().d) == 0.0f);
    CHECK(maxDiff(prs_erosion_bedrock(sim), ref.grid().r) == 0.0f);
    prs_erosion_get_stats(sim, &st);
    CHECK(st.totalWater > 0.0);

    // Neispravne postavke se odbiju, stanje ostaje.
    cr.soilDepth = -1.0f;
    CHECK(prs_erosion_setup_river(sim, &cr) == 0);
    CHECK(std::strlen(prs_erosion_last_error()) > 0);
    prs_erosion_get_stats(sim, &st);
    CHECK(st.steps == 1500);
    CHECK(prs_erosion_setup_river(nullptr, nullptr) == 0);

    // NULL = zadane postavke.
    CHECK(prs_erosion_setup_river(sim, nullptr) == 1);
    prs_erosion_destroy(sim);
}

TEST(capi_niti_bit_identicno_sekvencijalnoj)
{
    // Ista simulacija kao gore, ali DLL radi s OpenMP-om (4 niti i zadano).
    Grid g = fbmGrid(96);

    Params p;
    p.rainRate = 0.01f;
    Simulation ref(g, p);
    ref.addSource(WaterSource{30, 40, 4.0f, 2.0f});
    ref.run(200);
    const Grid& r = ref.grid();

    // 1 = AVX2 s jednom niti, 4 i 0 = niti + AVX2 (spojeni korak).
    for (int threads : {1, 4, 0}) {
        PrsErosionParams cp;
        prs_erosion_default_params(&cp);
        cp.rainRate = 0.01f;
        PrsErosion* sim = prs_erosion_create(g.width, g.height, g.cellSize, g.b.data(), &cp);
        CHECK(sim != nullptr);
        if (!sim)
            return;
        CHECK(prs_erosion_get_threads(sim) == 1); // zadano: sekvencijalno
        CHECK(prs_erosion_set_threads(sim, threads) == 1);
        CHECK(prs_erosion_add_source(sim, 30, 40, 4.0f, 2.0f) == 1);
        prs_erosion_step(sim, 200);

        CHECK(maxDiff(prs_erosion_terrain(sim), r.b) == 0.0f);
        CHECK(maxDiff(prs_erosion_water(sim), r.d) == 0.0f);
        CHECK(maxDiff(prs_erosion_sediment(sim), r.s) == 0.0f);
        CHECK(maxDiff(prs_erosion_velocity_x(sim), r.u) == 0.0f);
        CHECK(maxDiff(prs_erosion_velocity_y(sim), r.v) == 0.0f);
        prs_erosion_destroy(sim);
    }
}

TEST(capi_niti_velika_mreza_protocno_bit_identicno)
{
    // Od 1024² DLL s nitima bira protočni korak (omp-pipe-avx2); par koraka
    // je dovoljno da prođu svi prolazi i granice blokova redova.
    Grid g = fbmGrid(1024);
    Params p;
    p.rainRate = 0.01f;
    Simulation ref(g, p);
    ref.addSource(WaterSource{300, 400, 6.0f, 2.0f});
    ref.run(4);
    const Grid& r = ref.grid();

    PrsErosionParams cp;
    prs_erosion_default_params(&cp);
    cp.rainRate = 0.01f;
    PrsErosion* sim = prs_erosion_create(g.width, g.height, g.cellSize, g.b.data(), &cp);
    CHECK(sim != nullptr);
    if (!sim)
        return;
    CHECK(prs_erosion_set_threads(sim, 5) == 1);
    CHECK(prs_erosion_add_source(sim, 300, 400, 6.0f, 2.0f) == 1);
    prs_erosion_step(sim, 4);
    CHECK(maxDiff(prs_erosion_terrain(sim), r.b) == 0.0f);
    CHECK(maxDiff(prs_erosion_water(sim), r.d) == 0.0f);
    CHECK(maxDiff(prs_erosion_sediment(sim), r.s) == 0.0f);
    CHECK(maxDiff(prs_erosion_velocity_x(sim), r.u) == 0.0f);
    prs_erosion_destroy(sim);
}

TEST(capi_niti_postavka_i_reset)
{
    CHECK(prs_erosion_max_threads() >= 1);
    CHECK(prs_erosion_set_threads(nullptr, 4) == 0);
    CHECK(prs_erosion_get_threads(nullptr) == 0);

    PrsErosion* sim = prs_erosion_create(16, 16, 1.0f, nullptr, nullptr);
    CHECK(sim != nullptr);
    if (!sim)
        return;
#ifdef PRS_HAS_OPENMP
    CHECK(prs_erosion_set_threads(sim, 3) == 1);
    CHECK(prs_erosion_get_threads(sim) == 3);
    // Postavka preživi reset i scenarij rijeke (oba prave novu simulaciju).
    CHECK(prs_erosion_reset(sim, nullptr) == 1);
    CHECK(prs_erosion_get_threads(sim) == 3);
    CHECK(prs_erosion_setup_river(sim, nullptr) == 1);
    CHECK(prs_erosion_get_threads(sim) == 3);
    CHECK(prs_erosion_set_threads(sim, 0) == 1);
    CHECK(prs_erosion_get_threads(sim) == prs_erosion_max_threads());
#endif
    CHECK(prs_erosion_set_threads(sim, 1) == 1);
    CHECK(prs_erosion_get_threads(sim) == 1);
    prs_erosion_destroy(sim);
}

TEST(capi_generator_terena_bit_identican_statickoj_biblioteci)
{
    PrsTerrainSettings c;
    std::memset(&c, 0xFF, sizeof c);
    prs_erosion_default_terrain_settings(&c);
    const LandformSettings d;
    CHECK(c.seed == d.seed);
    CHECK(c.mountains == d.mountains && c.plains == d.plains && c.valleys == d.valleys);
    CHECK(c.karst == d.karst && c.roughness == d.roughness);
    CHECK(c.featureSize == d.featureSize && c.warp == d.warp);
    CHECK(c.heightScale == 80.0f);

    c.seed = 99;
    c.karst = 0.7f;
    c.mountains = 0.9f;
    LandformSettings s = d;
    s.seed = 99;
    s.karst = 0.7f;
    s.mountains = 0.9f;
    const int w = 77, h = 50;
    std::vector<float> ref(static_cast<std::size_t>(w) * h);
    generateLandform(ref.data(), w, h, s, 80.0f, LandformExec{false, 1});
    for (int threads : {1, 3, 0}) {
        std::vector<float> out(ref.size(), -1.0f);
        CHECK(prs_erosion_generate_terrain(&c, w, h, threads, out.data()) == 1);
        CHECK(std::memcmp(out.data(), ref.data(), ref.size() * sizeof(float)) == 0);
    }

    // NULL postavke = zadane.
    std::vector<float> a(ref.size()), b(ref.size());
    prs_erosion_default_terrain_settings(&c);
    CHECK(prs_erosion_generate_terrain(nullptr, w, h, 1, a.data()) == 1);
    CHECK(prs_erosion_generate_terrain(&c, w, h, 1, b.data()) == 1);
    CHECK(a == b);
}

TEST(capi_generator_terena_greske)
{
    float x = 0.0f;
    CHECK(prs_erosion_generate_terrain(nullptr, 4, 4, 1, nullptr) == 0);
    CHECK(std::strlen(prs_erosion_last_error()) > 0);
    CHECK(prs_erosion_generate_terrain(nullptr, 0, 4, 1, &x) == 0);
    PrsTerrainSettings c;
    prs_erosion_default_terrain_settings(&c);
    c.heightScale = 0.0f;
    CHECK(prs_erosion_generate_terrain(&c, 1, 1, 1, &x) == 0);
    c.heightScale = 80.0f;
    CHECK(prs_erosion_generate_terrain(&c, 1, 1, 1, &x) == 1);
    CHECK(std::strlen(prs_erosion_last_error()) == 0);
}

namespace {

/// Ravan teren bez kiše, isparavanja i erozije: voda se samo dodaje i teče.
PrsErosion* flatWaterOnly(int n)
{
    PrsErosionParams p;
    prs_erosion_default_params(&p);
    p.rainRate        = 0.0f;
    p.evaporationRate = 0.0f;
    p.erosionEnabled  = 0;
    return prs_erosion_create(n, n, 1.0f, nullptr, &p);
}

double totalWater(const PrsErosion* sim)
{
    const float* d = prs_erosion_water(sim);
    const int    n = prs_erosion_width(sim) * prs_erosion_height(sim);
    double       s = 0.0;
    for (int i = 0; i < n; ++i)
        s += d[i];
    return s;
}

} // namespace

TEST(capi_kisa_cetkicom_dodaje_vodu_samo_u_krugu)
{
    PrsErosion* sim = flatWaterOnly(32);
    CHECK(sim != nullptr);
    if (!sim)
        return;
    PrsErosionParams p;
    prs_erosion_get_params(sim, &p);

    // Krug poluprečnika 3 oko (10, 12): 29 ćelija.
    CHECK(prs_erosion_set_rain_brush(sim, 10.2f, 11.8f, 3.0f, 2.0f) == 1);
    prs_erosion_step(sim, 1);
    const double expected = 29.0 * p.dt * 2.0;
    CHECK(std::abs(totalWater(sim) - expected) < 1e-5 * expected);
    const float* d = prs_erosion_water(sim);
    CHECK(d[0] == 0.0f);              // daleko od kruga nema vode
    CHECK(d[31 * 32 + 31] == 0.0f);
    CHECK(d[12 * 32 + 10] > 0.0f);

    // Ugašena četkica: više se ne dodaje (bez isparavanja ukupno ostaje isto).
    CHECK(prs_erosion_set_rain_brush(sim, 10.0f, 12.0f, 3.0f, 0.0f) == 1);
    prs_erosion_step(sim, 5);
    CHECK(std::abs(totalWater(sim) - expected) < 1e-5 * expected);

    // Greške.
    CHECK(prs_erosion_set_rain_brush(nullptr, 1.0f, 1.0f, 1.0f, 1.0f) == 0);
    CHECK(prs_erosion_set_rain_brush(sim, NAN, 1.0f, 1.0f, 1.0f) == 0);
    CHECK(prs_erosion_set_rain_brush(sim, 1.0f, 1.0f, INFINITY, 1.0f) == 0);
    prs_erosion_destroy(sim);
}

TEST(capi_kisa_cetkicom_isto_kao_izvor_ne_brise_izvore_reset_je_gasi)
{
    for (const int threads : {1, 4}) {
        PrsErosion* a = flatWaterOnly(48); // izvor + četkica
        PrsErosion* b = flatWaterOnly(48); // dva izvora
        PrsErosion* c = flatWaterOnly(48); // samo izvor
        CHECK(a && b && c);
        if (!a || !b || !c)
            return;
        for (PrsErosion* s : {a, b, c})
            prs_erosion_set_threads(s, threads);

        prs_erosion_add_source(a, 10, 12, 3.0f, 2.0f);
        prs_erosion_set_rain_brush(a, 30.0f, 25.0f, 5.0f, 1.0f);
        prs_erosion_add_source(b, 10, 12, 3.0f, 2.0f);
        prs_erosion_add_source(b, 30, 25, 5.0f, 1.0f);
        prs_erosion_step(a, 20);
        prs_erosion_step(b, 20);
        const int n = 48 * 48;
        CHECK(std::memcmp(prs_erosion_water(a), prs_erosion_water(b), n * sizeof(float)) == 0);

        // reset gasi četkicu, izvor ostaje.
        CHECK(prs_erosion_reset(a, nullptr) == 1);
        prs_erosion_add_source(c, 10, 12, 3.0f, 2.0f);
        prs_erosion_step(a, 20);
        prs_erosion_step(c, 20);
        CHECK(std::memcmp(prs_erosion_water(a), prs_erosion_water(c), n * sizeof(float)) == 0);
        for (PrsErosion* s : {a, b, c})
            prs_erosion_destroy(s);
    }
}
