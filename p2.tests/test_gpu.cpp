// GPU verzija (erosion::gpu::GpuSimulation) prema referentnoj CPU verziji
// (erosion::Simulation, Backend::Seq).
//
// Za razliku od OpenMP/SIMD verzija, GPU rezultat NIJE bit-identičan: shader
// kompajler smije spojiti a*b+c u jednu FMA instrukciju, a sqrt i dijeljenje
// mogu biti zaokruženi drugačije. Zato se polja porede s tolerancijom,
// relativno prema veličini polja. Izmjerene razlike se ispisuju; tolerancije
// su ~8-30x iznad onih na Intel UHD. Provjereno da testovi padaju na
// namjerno ubačenim greškama u shaderu: pogrešan susjed u dolaznom fluksu,
// pogrešan znak u brzini, transport s udjelom pogrešne ćelije, te ugao
// talusa za 1 % drugačiji u samo jednom prolazu termalne erozije (najmanja
// od njih daje relativnu razliku terena 4e-4, 4x iznad tolerancije).
//
// Bez OpenGL 4.3 drajvera testovi se preskaču (ispisuju SKIP).

#include "TestFramework.h"

#include "erosion/Bedrock.h"
#include "erosion/Diagnostics.h"
#include "erosion/Grid.h"
#include "erosion/Landform.h"
#include "erosion/Params.h"
#include "erosion/Scenarios.h"
#include "erosion/Simulation.h"
#include "erosion_gpu/GlContext.h"
#include "erosion_gpu/GpuSimulation.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <memory>
#include <random>
#include <string>

using namespace erosion;
using erosion::gpu::GpuSimulation;

namespace {

/// Skriveni kontekst za sve testove (jedan po procesu). false = nema GPU-a.
bool gpuReady()
{
    static std::unique_ptr<gpu::GlContext> ctx;
    static bool tried = false, ok = false;
    if (!tried) {
        tried = true;
        std::string error;
        ctx = gpu::GlContext::createHidden(&error);
        if (ctx) {
            try {
                const gpu::GpuInfo info = gpu::queryGpuInfo();
                std::printf("  GPU: %s (%s)\n", info.renderer.c_str(), info.version.c_str());
                ok = true;
            } catch (const std::exception& e) {
                error = e.what();
            }
        }
        if (!ok)
            std::printf("  SKIP: nema OpenGL 4.3 (%s), GPU testovi se preskaču\n", error.c_str());
    }
    return ok;
}

/// max|a - b| / max(max|a|, minScale): relativna razlika prema veličini polja.
double relDiff(const Field& a, const Field& b, double minScale = 1e-6)
{
    double scale = minScale;
    for (float x : a)
        scale = std::max(scale, static_cast<double>(std::abs(x)));
    return static_cast<double>(maxAbsDiff(a, b)) / scale;
}

Grid landformGrid(int W, int H, float heightScale = 80.0f, uint32_t seed = 7)
{
    Grid g(W, H, 2.0f);
    LandformSettings s;
    s.seed = seed;
    generateLandform(g.b.data(), W, H, s, heightScale);
    return g;
}

/// Pokreni isto početno stanje n koraka na CPU (seq) i GPU, vrati oba stanja.
struct Pair {
    Grid cpu;
    Grid gpu;
};

Pair runBoth(const Grid& start, const Params& p, int steps, const std::vector<WaterSource>& sources = {},
             const WaterSource* brush = nullptr)
{
    Simulation cpu(start, p);
    GpuSimulation gpuSim(start, p);
    for (const WaterSource& s : sources) {
        cpu.addSource(s);
        gpuSim.addSource(s);
    }
    if (brush) {
        cpu.setRainBrush(*brush);
        gpuSim.setRainBrush(*brush);
    }
    cpu.run(steps);
    gpuSim.run(steps);
    Pair out;
    out.cpu = cpu.grid();
    gpuSim.download(out.gpu);
    return out;
}

void report(const char* what, double value, double tol)
{
    std::printf("    %-34s %.3e (tolerancija %.0e)\n", what, value, tol);
}

} // namespace

TEST(gpu_upload_download_is_exact)
{
    if (!gpuReady())
        return;
    // Neparne dimenzije (nisu višekratnik grupe 32 x 8).
    Grid g(37, 19, 1.5f);
    std::mt19937 rng(3);
    std::uniform_real_distribution<float> dist(-5.0f, 5.0f);
    for (Field* f : {&g.b, &g.d, &g.s, &g.fL, &g.fR, &g.fT, &g.fB, &g.u, &g.v, &g.r})
        for (float& x : *f)
            x = dist(rng);
    g.r[5] = kNoBedrock;

    GpuSimulation sim(g);
    Grid back;
    sim.download(back);
    CHECK(back.width == 37 && back.height == 19 && back.cellSize == 1.5f);
    for (auto [a, b] : {std::pair{&g.b, &back.b}, {&g.d, &back.d}, {&g.s, &back.s}, {&g.fL, &back.fL},
                        {&g.fR, &back.fR}, {&g.fT, &back.fT}, {&g.fB, &back.fB}, {&g.u, &back.u},
                        {&g.v, &back.v}, {&g.r, &back.r}})
        CHECK(*a == *b);
}

TEST(gpu_bedrock_setters_match_cpu)
{
    if (!gpuReady())
        return;
    Grid g = landformGrid(45, 33);
    GpuSimulation sim(g);
    Field r(g.cellCount());

    setBedrockUniformSoil(g, 1.25f);
    sim.setBedrockUniformSoil(1.25f);
    sim.downloadBedrock(r.data());
    CHECK(r == g.r); // samo oduzimanje: tačno i na GPU

    std::vector<float> heights(g.cellCount());
    for (std::size_t i = 0; i < heights.size(); ++i)
        heights[i] = 40.0f + static_cast<float>(i % 17);
    heights[3] = std::numeric_limits<float>::infinity();
    heights[4] = std::numeric_limits<float>::quiet_NaN();
    setBedrockHeights(g, heights.data());
    sim.setBedrockHeights(heights.data());
    sim.downloadBedrock(r.data());
    CHECK(r == g.r);

    clearBedrock(g);
    sim.clearBedrock();
    sim.downloadBedrock(r.data());
    CHECK(r == g.r);
}

TEST(gpu_water_only_matches_seq_and_conserves_volume)
{
    if (!gpuReady())
        return;
    // Rušenje brane: samo voda (bez erozije, kiše i isparavanja), zatvoreni rubovi.
    Grid g(67, 45, 1.0f);
    setupDamBreak(g, 1.0f, 3.0f, 8);
    Params p;
    p.erosionEnabled  = false;
    p.evaporationRate = 0.0f;
    const double v0 = totalWater(g);

    const Pair r = runBoth(g, p, 400);
    const double dd = relDiff(r.cpu.d, r.gpu.d);
    const double du = relDiff(r.cpu.u, r.gpu.u, 1e-3);
    const double dv = relDiff(r.cpu.v, r.gpu.v, 1e-3);
    const double dVol = std::abs(totalWater(r.gpu) - v0) / v0;
    report("voda d, relativno", dd, 1e-4);
    report("brzina u, relativno", du, 1e-3);
    report("brzina v, relativno", dv, 1e-3);
    report("zapremina vode, relativna promjena", dVol, 1e-5);
    CHECK(dd < 1e-4);
    CHECK(du < 1e-3);
    CHECK(dv < 1e-3);
    CHECK(dVol < 1e-5);
    CHECK(r.gpu.b == g.b); // bez erozije teren ostaje tačno isti
    CHECK(allFinite(r.gpu.d) && allFinite(r.gpu.u) && allFinite(r.gpu.v));
}

TEST(gpu_full_step_matches_seq)
{
    if (!gpuReady())
        return;
    // Sve uključeno, kao u rendereru: kiša, izvori, četkica, isparavanje,
    // prigušenje, ograničenje brzine, stijena (s erodibilnošću), termalna erozija.
    Grid g = landformGrid(97, 131);
    setBedrockUniformSoil(g, 1.0f);
    Params p;
    p.rainRate        = 0.02f;
    p.fluxDamping     = 1.0f;
    p.maxFroude       = 1.0f;
    p.rockErodibility = 0.05f;
    p.thermalEnabled  = true;
    const std::vector<WaterSource> sources = {{20, 30, 3.0f, 0.5f}, {80, 100, 5.5f, 0.2f}};
    const WaterSource brush{50, 60, 7.0f, 0.5f};

    const Pair r = runBoth(g, p, 300, sources, &brush);
    const double db = relDiff(r.cpu.b, r.gpu.b);
    const double dd = relDiff(r.cpu.d, r.gpu.d);
    const double ds = relDiff(r.cpu.s, r.gpu.s);
    const double dr = relDiff(r.cpu.r, r.gpu.r);
    // Promjena terena je mala prema visini, pa se porede i same promjene b - b0.
    Field dbCpu(g.cellCount()), dbGpu(g.cellCount());
    for (std::size_t i = 0; i < g.cellCount(); ++i) {
        dbCpu[i] = r.cpu.b[i] - g.b[i];
        dbGpu[i] = r.gpu.b[i] - g.b[i];
    }
    const double dChange = relDiff(dbCpu, dbGpu);
    report("teren b, relativno", db, 1e-4);
    report("promjena terena b - b0, relativno", dChange, 2e-3);
    report("voda d, relativno", dd, 2e-3);
    report("sediment s, relativno", ds, 1e-2);
    report("stijena r, relativno", dr, 1e-5);
    CHECK(db < 1e-4);
    CHECK(dChange < 2e-3);
    CHECK(dd < 2e-3);
    CHECK(ds < 1e-2);
    CHECK(dr < 1e-5);
    for (const Field* f : {&r.gpu.b, &r.gpu.d, &r.gpu.s, &r.gpu.u, &r.gpu.v})
        CHECK(allFinite(*f));
    // Stijena nikad iznad terena.
    bool rockBelow = true;
    for (std::size_t i = 0; i < g.cellCount(); ++i)
        rockBelow = rockBelow && r.gpu.r[i] <= r.gpu.b[i];
    CHECK(rockBelow);
}

TEST(gpu_material_conserved)
{
    if (!gpuReady())
        return;
    // Bez kiše i isparavanja, zatvoreni rubovi: teren + sediment se čuva
    // (erozija samo premješta materijal, transport i termalna erozija ga čuvaju).
    Grid g = landformGrid(128, 96);
    fillToLevel(g, 30.0f);
    Params p;
    p.evaporationRate = 0.0f;
    p.thermalEnabled  = true;
    p.fluxDamping     = 1.0f;
    p.maxFroude       = 1.0f;
    const double m0 = totalMaterial(g);
    const double w0 = totalWater(g);

    GpuSimulation sim(g, p);
    sim.run(500);
    Grid out;
    sim.download(out);
    const double dm = std::abs(totalMaterial(out) - m0) / m0;
    const double dw = std::abs(totalWater(out) - w0) / w0;
    report("materijal b + s, relativna promjena", dm, 1e-6);
    report("voda, relativna promjena", dw, 1e-5);
    CHECK(dm < 1e-6);
    CHECK(dw < 1e-5);
}

TEST(gpu_thin_grids_and_single_cell)
{
    if (!gpuReady())
        return;
    // Jedan red, jedna kolona, jedna ćelija: rubni slučajevi indeksa susjeda.
    for (auto [W, H] : {std::pair{1, 1}, {1, 40}, {53, 1}, {2, 2}}) {
        Grid g = landformGrid(W, H, 20.0f);
        Params p;
        p.rainRate       = 0.05f;
        p.thermalEnabled = true;
        const Pair r = runBoth(g, p, 100);
        const double dd = relDiff(r.cpu.d, r.gpu.d);
        const double db = relDiff(r.cpu.b, r.gpu.b);
        std::printf("    %dx%d: d %.2e, b %.2e\n", W, H, dd, db);
        CHECK(dd < 1e-4);
        CHECK(db < 1e-5);
        CHECK(allFinite(r.gpu.d) && allFinite(r.gpu.b));
    }
}

TEST(gpu_sources_and_brush_add_expected_water)
{
    if (!gpuReady())
        return;
    // Ravan teren bez isparavanja: posle jednog koraka ukupna voda je tačno
    // dt * (rate * broj ćelija u krugu) po izvoru (voda samo teče, ne nestaje).
    Grid g(64, 48, 1.0f);
    Params p;
    p.evaporationRate = 0.0f;
    p.erosionEnabled  = false;
    GpuSimulation sim(g, p);
    const WaterSource src{10, 10, 3.0f, 2.0f};
    const WaterSource brush{40, 30, 5.0f, 1.0f};
    sim.addSource(src);
    sim.setRainBrush(brush);
    sim.step();
    Grid out;
    sim.download(out);

    auto cellsIn = [](const WaterSource& s) {
        int n = 0;
        for (int dy = -8; dy <= 8; ++dy)
            for (int dx = -8; dx <= 8; ++dx)
                n += static_cast<float>(dx * dx + dy * dy) <= s.radius * s.radius;
        return n;
    };
    const double expected = p.dt * (src.rate * cellsIn(src) + brush.rate * cellsIn(brush));
    CHECK_NEAR(totalWater(out), expected, expected * 1e-6);

    // Bez četkice drugi korak dodaje samo izvor.
    sim.clearRainBrush();
    sim.step();
    sim.download(out);
    CHECK_NEAR(totalWater(out), expected + p.dt * src.rate * cellsIn(src), expected * 1e-6);
}
