// Termalna erozija (odronjavanje): seq::thermalErosion i Params::thermalEnabled.

#include "TestFramework.h"

#include "erosion/Bedrock.h"
#include "erosion/Diagnostics.h"
#include "erosion/Grid.h"
#include "erosion/Kernels.h"
#include "erosion/Params.h"
#include "erosion/Simulation.h"
#include "erosion/TerrainGen.h"

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace erosion;

namespace {

Params thermalParams(float talusDeg = 33.0f)
{
    Params p;
    p.thermalEnabled = true;
    p.talusAngleDeg  = talusDeg;
    p.thermalRate    = 50.0f; // Kt*dt = 1: najbrže dozvoljeno, da testovi ne traju dugo
    return p;
}

void run(Grid& g, const Params& p, int steps)
{
    Field bNext(g.cellCount(), 0.0f), factor(g.cellCount(), 0.0f);
    for (int i = 0; i < steps; ++i)
        seq::thermalErosion(g, p, bNext, factor);
}

/// Najveći višak nagiba prema bilo kojem od 8 susjeda (0 = sve ispod talusa).
float maxExcess(const Grid& g, float talusDeg)
{
    const float tanT = std::tan(talusDeg * 3.14159265f / 180.0f);
    float m = 0.0f;
    for (int y = 0; y < g.height; ++y)
        for (int x = 0; x < g.width; ++x)
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    if ((dx == 0 && dy == 0) || !g.inBounds(x + dx, y + dy))
                        continue;
                    const float dist = g.cellSize * ((dx && dy) ? 1.41421356f : 1.0f);
                    m = std::max(m, g.b[g.idx(x, y)] - g.b[g.idx(x + dx, y + dy)] - dist * tanT);
                }
    return m;
}

} // namespace

TEST(thermal_ravan_teren_se_ne_mijenja)
{
    Grid g(16, 12, 2.0f);
    fillConstant(g.b, 5.0f);
    const Field before = g.b;
    run(g, thermalParams(), 20);
    CHECK(std::memcmp(before.data(), g.b.data(), before.size() * sizeof(float)) == 0);
}

TEST(thermal_padina_blaza_od_talusa_se_ne_mijenja)
{
    // Nagib 0,5 (26,6°) < tan(33°) = 0,65, i dijagonalno je blaže.
    Grid g(16, 16, 2.0f);
    for (int y = 0; y < g.height; ++y)
        for (int x = 0; x < g.width; ++x)
            g.b[g.idx(x, y)] = 1.0f * static_cast<float>(x); // pad 1 na 2 jedinice
    const Field before = g.b;
    run(g, thermalParams(), 20);
    CHECK(std::memcmp(before.data(), g.b.data(), before.size() * sizeof(float)) == 0);
}

TEST(thermal_stub_se_obrusi_do_talusa_i_cuva_masu)
{
    Grid g(21, 21, 2.0f);
    g.b[g.idx(10, 10)] = 20.0f; // stub visine 20 na ravnom
    const double mass0 = fieldSum(g.b);
    CHECK(maxExcess(g, 33.0f) > 10.0f);

    run(g, thermalParams(), 400);

    CHECK_NEAR(fieldSum(g.b), mass0, 1e-4 * mass0);
    CHECK(g.b[g.idx(10, 10)] < 20.0f);
    CHECK(maxExcess(g, 33.0f) < 0.01f);       // svuda (skoro) na uglu talusa ili blaže
    CHECK(fieldRange(g.b).min >= 0.0f);       // nema prebacivanja ispod okoline
    // Simetrično (8 susjeda): isti pad u sva 4 smjera i po dijagonalama.
    CHECK_NEAR(g.b[g.idx(12, 10)], g.b[g.idx(10, 12)], 1e-5f);
    CHECK_NEAR(g.b[g.idx(12, 12)], g.b[g.idx(8, 8)], 1e-5f);
}

TEST(thermal_stijena_se_ne_pomjera)
{
    // Stub od gole stijene (r = b) ostaje; sa 0,5 tla na vrhu klizi samo tlo.
    Grid g(11, 11, 2.0f);
    g.b[g.idx(5, 5)] = 10.0f;
    setBedrockUniformSoil(g, 0.0f); // svuda gola stijena
    const Field before = g.b;
    run(g, thermalParams(), 50);
    CHECK(std::memcmp(before.data(), g.b.data(), before.size() * sizeof(float)) == 0);

    Grid h(11, 11, 2.0f);
    h.b[h.idx(5, 5)] = 10.0f;
    setBedrockUniformSoil(h, 0.5f);
    const double mass0 = fieldSum(h.b);
    run(h, thermalParams(), 200);
    CHECK_NEAR(fieldSum(h.b), mass0, 1e-4 * mass0);
    CHECK_NEAR(h.b[h.idx(5, 5)], 9.5f, 1e-4f); // vrh: odneseno tačno 0,5 tla
    CHECK(std::abs(h.r[h.idx(5, 5)] - 9.5f) < 1e-6f);
    bool aboveRock = true;
    for (std::size_t i = 0; i < h.cellCount(); ++i)
        aboveRock = aboveRock && h.b[i] >= h.r[i];
    CHECK(aboveRock);
}

TEST(thermal_iskljuceno_ne_mijenja_simulaciju)
{
    // Params::thermalEnabled = false (zadano): isti rezultat kao prije uvođenja.
    Grid g(48, 48, 2.0f);
    generateFbmTerrain(g, FbmSettings{}, 80.0f);
    Params p;
    p.rainRate = 0.02f;
    Simulation a(g, p);
    p.talusAngleDeg = 5.0f; // nema uticaja dok je isključeno
    Simulation b(g, p);
    a.run(50);
    b.run(50);
    CHECK(std::memcmp(a.grid().b.data(), b.grid().b.data(), g.cellCount() * sizeof(float)) == 0);
}

TEST(thermal_u_simulaciji_cuva_materijal)
{
    // Kiša + erozija + termalna, flux transport: materijal (b + s) se čuva.
    Grid g(64, 64, 2.0f);
    generateFbmTerrain(g, FbmSettings{}, 80.0f);
    setBedrockUniformSoil(g, 1.0f);
    Params p;
    p.rainRate       = 0.02f;
    p.thermalEnabled = true;
    Simulation sim(g, p);
    const double m0 = totalMaterial(sim.grid());
    sim.run(300);
    CHECK_NEAR(totalMaterial(sim.grid()), m0, 1e-5 * m0);
    CHECK(sim.timings().thermal > 0.0);
}
