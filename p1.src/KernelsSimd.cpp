// SIMD verzija kernela, varijanta A: `#pragma omp simd` (kompajler vektorizuje).
//
// Ista matematika kao seq (p1.src/CellOps.h). Svaki red mreže ima:
//   x = 0        skalarno (nema lijevog susjeda)
//   x = 1..W-2   `#pragma omp simd`: svi susjedi postoje, nema grananja
//   x = W-1      skalarno (nema desnog susjeda)
// Prvi i zadnji red (nema gornjeg/donjeg susjeda) i mreže uže od 3 ćelije
// idu skalarno cijeli.
//
// Kerneli su napisani po redovima (xxxRow), a ovdašnji kerneli s potpisom
// kao seq samo prolaze kroz redove. Iste funkcije za red koristi i
// omp::stepFusedRows preko rowKernels() (p1.src/RowKernels.h).
//
// `#pragma omp simd` kompajleru kaže da iteracije ne zavise jedna od druge
// (nema preklapanja pokazivača, ćelija piše samo svoje vrijednosti), pa ne
// mora to dokazivati. Bez -ffast-math kompajler ne smije mijenjati redoslijed
// sabiranja, pa je rezultat bit-identičan sa seq (p1.tests/test_simd.cpp).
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
#include "RowKernels.h"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace erosion::simd {

namespace {

using rows::StepCtx;

/// Red y: rubne ćelije kroz `edge(i, hasL, hasR, hasT, hasB)`, unutrašnjost
/// kroz `interior(row, x0, x1)` (sadrži `#pragma omp simd` petlju po x).
template <class Edge, class Interior>
inline void walkRow(int W, int H, int y, Edge&& edge, Interior&& interior)
{
    const std::size_t row  = static_cast<std::size_t>(y) * static_cast<std::size_t>(W);
    const bool        hasT = y > 0;
    const bool        hasB = y < H - 1;
    if (!hasT || !hasB || W < 3) {
        for (int x = 0; x < W; ++x)
            edge(row + static_cast<std::size_t>(x), x > 0, x < W - 1, hasT, hasB);
        return;
    }
    edge(row, false, true, true, true);
    interior(row, 1, W - 1);
    edge(row + static_cast<std::size_t>(W - 1), true, false, true, true);
}

void fluxRow(const StepCtx& c, int y)
{
    walkRow(
        c.W, c.H, y,
        [&](std::size_t i, bool l, bool r, bool t, bool b) {
            cell::flux(c.flux, c.b, c.d, c.fL, c.fR, c.fT, c.fB, i, l, r, t, b);
        },
        [&](std::size_t row, int x0, int x1) {
#pragma omp simd
            for (int x = x0; x < x1; ++x)
                cell::flux(c.flux, c.b, c.d, c.fL, c.fR, c.fT, c.fB,
                           row + static_cast<std::size_t>(x), true, true, true, true);
        });
}

/// Transport, prolaz 1 (samo vlastita ćelija).
void rateRow(const StepCtx& c, int y)
{
    const std::size_t row = static_cast<std::size_t>(y) * static_cast<std::size_t>(c.W);
#pragma omp simd
    for (int x = 0; x < c.W; ++x)
        cell::transportRate(c.transport, c.d, c.fL, c.fR, c.fT, c.fB, c.rate,
                            row + static_cast<std::size_t>(x));
}

/// Transport, prolaz 2: novi sediment u sn.
void gatherRow(const StepCtx& c, int y)
{
    walkRow(
        c.W, c.H, y,
        [&](std::size_t i, bool l, bool r, bool t, bool b) {
            cell::transportGather(c.transport, c.s, c.fL, c.fR, c.fT, c.fB, c.rate, c.sn, i, l, r,
                                  t, b);
        },
        [&](std::size_t row, int x0, int x1) {
#pragma omp simd
            for (int x = x0; x < x1; ++x)
                cell::transportGather(c.transport, c.s, c.fL, c.fR, c.fT, c.fB, c.rate, c.sn,
                                      row + static_cast<std::size_t>(x), true, true, true, true);
        });
}

void waterRow(const StepCtx& c, int y)
{
    walkRow(
        c.W, c.H, y,
        [&](std::size_t i, bool l, bool r, bool t, bool b) {
            cell::water(c.water, c.fL, c.fR, c.fT, c.fB, c.d, c.u, c.v, i, l, r, t, b);
        },
        [&](std::size_t row, int x0, int x1) {
#pragma omp simd
            for (int x = x0; x < x1; ++x)
                cell::water(c.water, c.fL, c.fR, c.fT, c.fB, c.d, c.u, c.v,
                            row + static_cast<std::size_t>(x), true, true, true, true);
        });
}

/// Erozija/depozicija reda y; sediment se čita i piše u `s` (g.s ili, u
/// spojenom koraku s transportom, sn). Novi teren u c.bn.
void erodeRow(const StepCtx& c, int y, float* s)
{
    const cell::ErodeConsts& e = c.erode;
    const int                W = c.W;
    const int                H = c.H;
    const std::size_t        w = static_cast<std::size_t>(W);
    const float*             b = c.b;

    // Rub: jednostrana razlika (kao seq), centralna u unutrašnjosti.
    auto invSpacing = [&](int lo, int hi) {
        return hi - lo == 2 ? e.invTwoL : (hi > lo ? e.invOneL : 0.0f);
    };
    auto edge = [&](int x) {
        const int   xl = x > 0 ? x - 1 : x;
        const int   xr = x < W - 1 ? x + 1 : x;
        const int   yu = y > 0 ? y - 1 : y;
        const int   yd = y < H - 1 ? y + 1 : y;
        const float gx = (b[static_cast<std::size_t>(y) * w + xr] - b[static_cast<std::size_t>(y) * w + xl]) *
                         invSpacing(xl, xr);
        const float gy = (b[static_cast<std::size_t>(yd) * w + x] - b[static_cast<std::size_t>(yu) * w + x]) *
                         invSpacing(yu, yd);
        cell::erode(e, b, c.d, c.u, c.v, s, c.r, c.bn, static_cast<std::size_t>(y) * w + x, gx, gy);
    };

    if (y == 0 || y == H - 1 || W < 3) {
        for (int x = 0; x < W; ++x)
            edge(x);
        return;
    }
    const std::size_t row  = static_cast<std::size_t>(y) * w;
    const float       inv2 = e.invTwoL;
    edge(0);
#pragma omp simd
    for (int x = 1; x < W - 1; ++x) {
        const std::size_t i  = row + static_cast<std::size_t>(x);
        const float       gx = (b[i + 1] - b[i - 1]) * inv2;
        const float       gy = (b[i + w] - b[i - w]) * inv2;
        cell::erode(e, b, c.d, c.u, c.v, s, c.r, c.bn, i, gx, gy);
    }
    edge(W - 1);
}

void evaporateRow(const StepCtx& c, int y)
{
    float*      d      = c.d + static_cast<std::size_t>(y) * static_cast<std::size_t>(c.W);
    const float factor = c.evapFactor;
#pragma omp simd
    for (int x = 0; x < c.W; ++x)
        d[x] *= factor;
}

// ── Redovi za omp::stepFusedRows ────────────────────────────────────────────

void fluxRateRow(const StepCtx& c, int y)
{
    fluxRow(c, y);
    if (c.fluxTransport)
        rateRow(c, y);
}

void combinedRow(const StepCtx& c, int y)
{
    if (c.fluxTransport)
        gatherRow(c, y);
    waterRow(c, y);
    if (c.erosion)
        erodeRow(c, y, c.fluxTransport ? c.sn : c.s);
    if (c.evaporate)
        evaporateRow(c, y);
}

constexpr rows::RowKernels kRows{&fluxRateRow, &combinedRow};

StepCtx ctxFor(Grid& g, const Params& p, Field* bNext = nullptr, Field* sNext = nullptr,
               Field* rate = nullptr)
{
    return rows::makeStepCtx(g, p, bNext ? bNext->data() : nullptr, sNext ? sNext->data() : nullptr,
                             rate ? rate->data() : nullptr);
}

} // namespace

const rows::RowKernels& rowKernels()
{
    return kRows;
}

// ── Kerneli s potpisom kao seq ──────────────────────────────────────────────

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
    const StepCtx c = ctxFor(g, p);
    for (int y = 0; y < c.H; ++y)
        fluxRow(c, y);
}

void updateWaterAndVelocity(Grid& g, const Params& p)
{
    const StepCtx c = ctxFor(g, p);
    for (int y = 0; y < c.H; ++y)
        waterRow(c, y);
}

void erodeDeposit(Grid& g, const Params& p, Field& bNext)
{
    const StepCtx c = ctxFor(g, p, &bNext);
    for (int y = 0; y < c.H; ++y)
        erodeRow(c, y, c.s);
    std::swap(g.b, bNext);
}

void advectSediment(Grid& g, const Params& p, Field& sNext)
{
    seq::advectSediment(g, p, sNext);
}

void transportSedimentFlux(Grid& g, const Params& p, Field& sNext, Field& rate)
{
    const StepCtx c = ctxFor(g, p, nullptr, &sNext, &rate);
    for (int y = 0; y < c.H; ++y)
        rateRow(c, y);
    for (int y = 0; y < c.H; ++y)
        gatherRow(c, y);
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
