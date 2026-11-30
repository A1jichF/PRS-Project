// SIMD verzija kernela, varijanta A: `#pragma omp simd` (kompajler vektorizuje).
//
// Ista matematika kao seq (src/CellOps.h), jedna nit. Svaki red mreže ima:
//   x = 0        skalarno (nema lijevog susjeda)
//   x = 1..W-2   `#pragma omp simd`: svi susjedi postoje, nema grananja
//   x = W-1      skalarno (nema desnog susjeda)
// Prvi i zadnji red (nema gornjeg/donjeg susjeda) i mreže uže od 3 ćelije
// idu skalarno cijeli.
//
// `#pragma omp simd` kompajleru kaže da iteracije ne zavise jedna od druge
// (nema preklapanja pokazivača, ćelija piše samo svoje vrijednosti), pa ne
// mora to dokazivati. Bez -ffast-math kompajler ne smije mijenjati redoslijed
// sabiranja, pa je rezultat bit-identičan sa seq (tests/test_simd.cpp).
//
// Uz PRS_ENABLE_AVX2 ovaj fajl se prevodi s -mavx2 (8 float-ova po
// instrukciji), pa ga smije pozvati samo kod koji je provjerio
// cpu::simdKernelsUsable(). Bez AVX2 je ovo SSE2 verzija (4 float-a).
//
// Semi-Lagrangian advekcija i termalna erozija nisu vektorizovane
// (nepravilno čitanje / 8 susjeda), pa se ovdje pozivaju seq verzije.

#include "erosion/Grid.h"
#include "erosion/Kernels.h"
#include "erosion/Params.h"
#include "CellOps.h"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace erosion::simd {

namespace {

/// Prolaz kroz mrežu po redovima: rubne ćelije pozivaju `edge(i, hasL, hasR,
/// hasT, hasB)`, unutrašnjost reda ide kroz `interiorRow(row, x0, x1)` koja
/// sadrži `#pragma omp simd` petlju po x u [x0, x1).
template <class Edge, class InteriorRow>
inline void forEachRow(int W, int H, Edge&& edge, InteriorRow&& interiorRow)
{
    for (int y = 0; y < H; ++y) {
        const std::size_t row  = static_cast<std::size_t>(y) * static_cast<std::size_t>(W);
        const bool        hasT = y > 0;
        const bool        hasB = y < H - 1;
        if (!hasT || !hasB || W < 3) {
            for (int x = 0; x < W; ++x)
                edge(row + static_cast<std::size_t>(x), x > 0, x < W - 1, hasT, hasB);
            continue;
        }
        edge(row, false, true, true, true);
        interiorRow(row, 1, W - 1);
        edge(row + static_cast<std::size_t>(W - 1), true, false, true, true);
    }
}

} // namespace

void addWater(Grid& g, const Params& p, std::span<const WaterSource> sources)
{
    if (p.rainRate != 0.0f) {
        const float       add = p.dt * p.rainRate;
        float*            d   = g.d.data();
        const std::size_t n   = g.cellCount();
#pragma omp simd
        for (std::size_t i = 0; i < n; ++i)
            d[i] += add;
    }

    // Izvori su mali krugovi (nekoliko desetina ćelija): ostaju skalarni.
    for (const WaterSource& src : sources) {
        const float add = p.dt * src.rate;
        const float r2  = src.radius * src.radius;
        const int   r   = static_cast<int>(src.radius) + 1;
        const int   x0  = std::max(0, src.x - r);
        const int   x1  = std::min(g.width - 1, src.x + r);
        const int   y0  = std::max(0, src.y - r);
        const int   y1  = std::min(g.height - 1, src.y + r);
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const float dx = static_cast<float>(x - src.x);
                const float dy = static_cast<float>(y - src.y);
                if (dx * dx + dy * dy <= r2)
                    g.d[g.idx(x, y)] += add;
            }
        }
    }
}

void computeFlux(Grid& g, const Params& p)
{
    cell::FluxConsts c;
    c.W        = g.width;
    c.H        = g.height;
    c.k        = p.dt * p.pipeArea * p.gravity / g.cellSize;
    c.keep     = std::max(0.0f, 1.0f - p.fluxDamping * p.dt);
    c.cellArea = g.cellSize * g.cellSize;
    c.dt       = p.dt;

    const float* b  = g.b.data();
    const float* d  = g.d.data();
    float*       fL = g.fL.data();
    float*       fR = g.fR.data();
    float*       fT = g.fT.data();
    float*       fB = g.fB.data();

    forEachRow(
        c.W, c.H,
        [&](std::size_t i, bool l, bool r, bool t, bool bb) {
            cell::flux(c, b, d, fL, fR, fT, fB, i, l, r, t, bb);
        },
        [&](std::size_t row, int x0, int x1) {
#pragma omp simd
            for (int x = x0; x < x1; ++x)
                cell::flux(c, b, d, fL, fR, fT, fB, row + static_cast<std::size_t>(x), true, true,
                           true, true);
        });
}

void updateWaterAndVelocity(Grid& g, const Params& p)
{
    cell::WaterConsts c;
    c.W           = g.width;
    c.H           = g.height;
    c.l           = g.cellSize;
    c.invCellArea = 1.0f / (g.cellSize * g.cellSize);
    c.dt          = p.dt;
    c.minDepth    = p.minDepthForVelocity;
    c.froude      = p.maxFroude;
    c.gravity     = p.gravity;

    const float* fL = g.fL.data();
    const float* fR = g.fR.data();
    const float* fT = g.fT.data();
    const float* fB = g.fB.data();
    float*       d  = g.d.data();
    float*       u  = g.u.data();
    float*       v  = g.v.data();

    forEachRow(
        c.W, c.H,
        [&](std::size_t i, bool l, bool r, bool t, bool bb) {
            cell::water(c, fL, fR, fT, fB, d, u, v, i, l, r, t, bb);
        },
        [&](std::size_t row, int x0, int x1) {
#pragma omp simd
            for (int x = x0; x < x1; ++x)
                cell::water(c, fL, fR, fT, fB, d, u, v, row + static_cast<std::size_t>(x), true,
                            true, true, true);
        });
}

void erodeDeposit(Grid& g, const Params& p, Field& bNext)
{
    cell::ErodeConsts c;
    c.W           = g.width;
    c.H           = g.height;
    c.ks          = std::min(1.0f, p.dissolvingRate * p.dt);
    c.kd          = std::min(1.0f, p.depositionRate * p.dt);
    c.minTilt     = p.minTilt;
    c.capacity    = p.sedimentCapacity;
    c.invMaxDepth = p.maxErosionDepth > 0.0f ? 1.0f / p.maxErosionDepth : 0.0f;
    c.rockK       = std::clamp(p.rockErodibility, 0.0f, 1.0f);
    c.invOneL     = 1.0f / (1.0f * g.cellSize);
    c.invTwoL     = 1.0f / (2.0f * g.cellSize);

    const int         W = c.W;
    const int         H = c.H;
    const std::size_t w = static_cast<std::size_t>(W);
    const float*      b = g.b.data();
    const float*      d = g.d.data();
    const float*      u = g.u.data();
    const float*      v = g.v.data();
    float*            s = g.s.data();
    float*            r = g.r.data();
    float*            bn = bNext.data();

    // Rub: jednostrana razlika (kao seq), centralna u unutrašnjosti.
    auto invSpacing = [&](int lo, int hi) {
        return hi - lo == 2 ? c.invTwoL : (hi > lo ? c.invOneL : 0.0f);
    };
    auto edge = [&](int x, int y) {
        const int   xl   = x > 0 ? x - 1 : x;
        const int   xr   = x < W - 1 ? x + 1 : x;
        const int   yu   = y > 0 ? y - 1 : y;
        const int   yd   = y < H - 1 ? y + 1 : y;
        const float gx   = (b[g.idx(xr, y)] - b[g.idx(xl, y)]) * invSpacing(xl, xr);
        const float gy   = (b[g.idx(x, yd)] - b[g.idx(x, yu)]) * invSpacing(yu, yd);
        cell::erode(c, b, d, u, v, s, r, bn, g.idx(x, y), gx, gy);
    };

    for (int y = 0; y < H; ++y) {
        if (y == 0 || y == H - 1 || W < 3) {
            for (int x = 0; x < W; ++x)
                edge(x, y);
            continue;
        }
        const std::size_t row  = static_cast<std::size_t>(y) * w;
        const float       inv2 = c.invTwoL;
        edge(0, y);
#pragma omp simd
        for (int x = 1; x < W - 1; ++x) {
            const std::size_t i  = row + static_cast<std::size_t>(x);
            const float       gx = (b[i + 1] - b[i - 1]) * inv2;
            const float       gy = (b[i + w] - b[i - w]) * inv2;
            cell::erode(c, b, d, u, v, s, r, bn, i, gx, gy);
        }
        edge(W - 1, y);
    }

    std::swap(g.b, bNext);
}

void advectSediment(Grid& g, const Params& p, Field& sNext)
{
    seq::advectSediment(g, p, sNext);
}

void transportSedimentFlux(Grid& g, const Params& p, Field& sNext, Field& rateField)
{
    cell::TransportConsts c;
    c.W        = g.width;
    c.H        = g.height;
    c.cellArea = g.cellSize * g.cellSize;
    c.dt       = p.dt;

    const float*      d    = g.d.data(); // d1: voda prije ažuriranja
    const float*      s    = g.s.data();
    const float*      fL   = g.fL.data();
    const float*      fR   = g.fR.data();
    const float*      fT   = g.fT.data();
    const float*      fB   = g.fB.data();
    float*            rate = rateField.data();
    float*            sn   = sNext.data();
    const std::size_t n    = g.cellCount();

    // Prolaz 1: bez susjeda, cijela mreža u jednoj petlji.
#pragma omp simd
    for (std::size_t i = 0; i < n; ++i)
        cell::transportRate(c, d, fL, fR, fT, fB, rate, i);

    // Prolaz 2: gather od 4 susjeda.
    forEachRow(
        c.W, c.H,
        [&](std::size_t i, bool l, bool r, bool t, bool bb) {
            cell::transportGather(c, s, fL, fR, fT, fB, rate, sn, i, l, r, t, bb);
        },
        [&](std::size_t row, int x0, int x1) {
#pragma omp simd
            for (int x = x0; x < x1; ++x)
                cell::transportGather(c, s, fL, fR, fT, fB, rate, sn,
                                      row + static_cast<std::size_t>(x), true, true, true, true);
        });

    std::swap(g.s, sNext);
}

void evaporate(Grid& g, const Params& p)
{
    if (p.evaporationRate == 0.0f)
        return;
    const float       factor = std::max(0.0f, 1.0f - p.evaporationRate * p.dt);
    float*            d      = g.d.data();
    const std::size_t n      = g.cellCount();
#pragma omp simd
    for (std::size_t i = 0; i < n; ++i)
        d[i] *= factor;
}

void thermalErosion(Grid& g, const Params& p, Field& bNext, Field& factor)
{
    seq::thermalErosion(g, p, bNext, factor);
}

} // namespace erosion::simd
