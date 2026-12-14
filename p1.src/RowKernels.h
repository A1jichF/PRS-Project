#pragma once

// SIMD kerneli po redovima mreže, za spajanje s OpenMP-om.
//
// omp::stepFusedRows (p1.src/KernelsOmp.cpp) ima isti raspored kao omp::stepFused
// (jedna paralelna regija, prolazi A/B/C/D, 2 barijere), ali red mreže u
// prolazima B i C obrađuje SIMD funkcija iz tabele RowKernels:
//   erosion::simd::rowKernels()   `#pragma omp simd`     (p1.src/KernelsSimd.cpp)
//   erosion::avx2::rowKernels()   AVX2 intrinsics        (p1.src/KernelsAvx2.cpp)
// Te funkcije su u fajlovima prevedenim s -mavx2; driver (niti, izvori vode,
// termalna erozija) ostaje u običnom SSE2 fajlu. Poziv preko pokazivača je
// jednom po redu (256–2048 ćelija), pa ne košta ništa mjerljivo.
//
// Interni header: sve je `static` ili obična struktura bez koda (vidi
// p1.src/CellOps.h zašto ništa ne smije imati vanjsku vezu u AVX2 fajlu).

#include "erosion/Grid.h"
#include "erosion/Params.h"
#include "CellOps.h"

#include <algorithm>

namespace erosion::rows {

/// Sve što red treba za jedan korak: pokazivači na polja i konstante.
struct StepCtx {
    int W = 0, H = 0;

    float* b    = nullptr;
    float* d    = nullptr;
    float* s    = nullptr;
    float* r    = nullptr; ///< stijena
    float* u    = nullptr;
    float* v    = nullptr;
    float* fL   = nullptr;
    float* fR   = nullptr;
    float* fT   = nullptr;
    float* fB   = nullptr;
    float* bn   = nullptr; ///< novi teren (erozija)
    float* sn   = nullptr; ///< novi sediment (transport)
    float* rate = nullptr; ///< udio po jedinici fluksa (transport)

    bool  fluxTransport = false; ///< konzervativni transport (zadano)
    bool  erosion       = false;
    bool  evaporate     = false;
    float evapFactor    = 1.0f;

    cell::FluxConsts      flux;
    cell::WaterConsts     water;
    cell::ErodeConsts     erode;
    cell::TransportConsts transport;
};

/// Konstante istim izrazima kao seq kerneli (pa su bit-identične). `static`:
/// svaki fajl dobija svoju kopiju, prevedenu svojim zastavicama.
[[maybe_unused]] static StepCtx makeStepCtx(Grid& g, const Params& p, float* bNext, float* sNext,
                                            float* rate)
{
    StepCtx c;
    c.W    = g.width;
    c.H    = g.height;
    c.b    = g.b.data();
    c.d    = g.d.data();
    c.s    = g.s.data();
    c.r    = g.r.data();
    c.u    = g.u.data();
    c.v    = g.v.data();
    c.fL   = g.fL.data();
    c.fR   = g.fR.data();
    c.fT   = g.fT.data();
    c.fB   = g.fB.data();
    c.bn   = bNext;
    c.sn   = sNext;
    c.rate = rate;

    c.erosion       = p.erosionEnabled;
    c.fluxTransport = p.erosionEnabled && p.sedimentTransport == SedimentTransport::Flux;
    c.evaporate     = p.evaporationRate != 0.0f;
    c.evapFactor    = std::max(0.0f, 1.0f - p.evaporationRate * p.dt);

    const float l = g.cellSize;

    c.flux.W        = c.W;
    c.flux.H        = c.H;
    c.flux.k        = p.dt * p.pipeArea * p.gravity / l;
    c.flux.keep     = std::max(0.0f, 1.0f - p.fluxDamping * p.dt);
    c.flux.cellArea = l * l;
    c.flux.dt       = p.dt;

    c.water.W           = c.W;
    c.water.H           = c.H;
    c.water.l           = l;
    c.water.invCellArea = 1.0f / (l * l);
    c.water.dt          = p.dt;
    c.water.minDepth    = p.minDepthForVelocity;
    c.water.froude      = p.maxFroude;
    c.water.gravity     = p.gravity;

    c.erode.W           = c.W;
    c.erode.H           = c.H;
    c.erode.ks          = std::min(1.0f, p.dissolvingRate * p.dt);
    c.erode.kd          = std::min(1.0f, p.depositionRate * p.dt);
    c.erode.minTilt     = p.minTilt;
    c.erode.capacity    = p.sedimentCapacity;
    c.erode.invMaxDepth = p.maxErosionDepth > 0.0f ? 1.0f / p.maxErosionDepth : 0.0f;
    c.erode.rockK       = std::clamp(p.rockErodibility, 0.0f, 1.0f);
    c.erode.invOneL     = 1.0f / (1.0f * l);
    c.erode.invTwoL     = 1.0f / (2.0f * l);

    c.transport.W        = c.W;
    c.transport.H        = c.H;
    c.transport.cellArea = l * l;
    c.transport.dt       = p.dt;
    return c;
}

/// Funkcije za jedan red y (cijeli red, rubovi uključeni).
struct RowKernels {
    /// Prolaz B: fluks reda; uz fluxTransport i udio sedimenta `rate`
    /// (zavisi samo od vlastitog fluksa i d1 iste ćelije).
    void (*fluxRate)(const StepCtx& c, int y);

    /// Prolaz C: transport sedimenta (prolaz 2, u sn) + nova voda i brzina +
    /// erozija (u bn; sediment u sn ili, bez transporta, u s) + isparavanje.
    /// Čita samo ono što u prolazu C niko ne piše (fluks, rate, stari s i b
    /// susjeda), pa se redovi mogu raditi bilo kojim redoslijedom.
    void (*combined)(const StepCtx& c, int y);
};

} // namespace erosion::rows

namespace erosion::simd {
/// Redovi s `#pragma omp simd`. Poziva se samo ako cpu::simdKernelsUsable().
const rows::RowKernels& rowKernels();
}

#ifdef PRS_HAS_AVX2
namespace erosion::avx2 {
/// Redovi s AVX2 intrinsics. Poziva se samo ako cpu::avx2Available().
const rows::RowKernels& rowKernels();
}
#endif
