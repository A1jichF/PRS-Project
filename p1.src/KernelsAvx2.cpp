// SIMD verzija kernela, varijanta B: ručno pisani AVX2 intrinsics.
//
// Ista podjela kao erosion::simd (p1.src/KernelsSimd.cpp): u svakom unutrašnjem
// redu x = 1..W-2 ide po 8 ćelija (__m256), a ostatak reda (manje od 8
// ćelija), rubni stupci i prvi/zadnji red idu skalarno kroz p1.src/CellOps.h.
// Kerneli su napisani po redovima (xxxRow); iste funkcije koristi i
// omp::stepFusedRows preko rowKernels() (p1.src/RowKernels.h).
//
// Bit-identično sa seq (p1.tests/test_simd.cpp), jer:
//  * _mm256_add/sub/mul/div/sqrt_ps su tačno zaokruženi po IEEE 754, isto
//    kao skalarne operacije; nema FMA (fajl se prevodi bez -mfma);
//  * redoslijed operacija je isti kao u seq, npr. ((a + b) + c) + d;
//  * std::max(a, b) == _mm256_max_ps(b, a) i std::min(a, b) == _mm256_min_ps(b, a):
//    MAXPS(x, y) vraća x ako je x > y, inače y (i kad su jednaki, npr. +0/-0,
//    ili je jedan NaN), a std::max(a, b) vraća b ako je a < b, inače a;
//  * poređenja su _CMP_*_OQ (uređena, bez izuzetka): kao <, > u C++-u daju
//    false ako je jedna strana NaN;
//  * izbor (?:) je _mm256_blendv_ps(ako_ne, ako_da, maska), a "uslov ? q : 0"
//    je _mm256_and_ps(maska, q) (daje tačno +0).
//
// Fajl se prevodi s -mavx2 (CMakeLists.txt, PRS_AVX2_SOURCES), pa ga smije
// pozvati samo kod koji je provjerio cpu::avx2Available().

#include "erosion/Grid.h"
#include "erosion/Kernels.h"
#include "erosion/Params.h"
#include "CellOps.h"
#include "RowKernels.h"

#include <immintrin.h>

#include <algorithm>
#include <cstddef>
#include <utility>

namespace erosion::avx2 {

namespace {

using rows::StepCtx;

constexpr int kLanes = 8;

inline __m256 load(const float* p) { return _mm256_loadu_ps(p); }
inline void   store(float* p, __m256 v) { _mm256_storeu_ps(p, v); }
inline __m256 set1(float x) { return _mm256_set1_ps(x); }

/// std::max(a, b)
inline __m256 stdMax(__m256 a, __m256 b) { return _mm256_max_ps(b, a); }
/// std::min(a, b)
inline __m256 stdMin(__m256 a, __m256 b) { return _mm256_min_ps(b, a); }
/// cond ? yes : no
inline __m256 select(__m256 cond, __m256 yes, __m256 no) { return _mm256_blendv_ps(no, yes, cond); }
inline __m256 lt(__m256 a, __m256 b) { return _mm256_cmp_ps(a, b, _CMP_LT_OQ); }
inline __m256 gt(__m256 a, __m256 b) { return _mm256_cmp_ps(a, b, _CMP_GT_OQ); }

/// Red y: `edge(i, hasL, hasR, hasT, hasB)` za skalarne ćelije (rubovi i
/// ostatak reda, s hasX = true u unutrašnjosti), `vec(i)` za 8 ćelija i..i+7.
template <class Edge, class Vec>
inline void walkRow(int W, int H, int y, Edge&& edge, Vec&& vec)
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
    int x = 1;
    for (; x + kLanes <= W - 1; x += kLanes)
        vec(row + static_cast<std::size_t>(x));
    for (; x < W - 1; ++x)
        edge(row + static_cast<std::size_t>(x), true, true, true, true);
    edge(row + static_cast<std::size_t>(W - 1), true, false, true, true);
}

/// Bez susjeda: `vec(i)` za 8 ćelija, `one(i)` za ostatak, za ćelije [i0, i1).
template <class Vec, class One>
inline void walkRange(std::size_t i0, std::size_t i1, Vec&& vec, One&& one)
{
    std::size_t i = i0;
    for (; i + kLanes <= i1; i += kLanes)
        vec(i);
    for (; i < i1; ++i)
        one(i);
}

// ── Faza 2: fluks ───────────────────────────────────────────────────────────

void fluxRow(const StepCtx& c, int y)
{
    const cell::FluxConsts& fc = c.flux;
    const std::size_t       w  = static_cast<std::size_t>(c.W);

    const __m256 zero     = _mm256_setzero_ps();
    const __m256 one      = set1(1.0f);
    const __m256 k        = set1(fc.k);
    const __m256 keep     = set1(fc.keep);
    const __m256 cellArea = set1(fc.cellArea);
    const __m256 dt       = set1(fc.dt);

    // pipe::newFlux: max(0, (a < 0 ? f*keep : f) + a)
    auto newFlux = [&](__m256 old, __m256 accel) {
        const __m256 kept = select(lt(accel, zero), _mm256_mul_ps(old, keep), old);
        return stdMax(zero, _mm256_add_ps(kept, accel));
    };

    walkRow(
        c.W, c.H, y,
        [&](std::size_t i, bool l, bool r, bool t, bool b) {
            cell::flux(fc, c.b, c.d, c.fL, c.fR, c.fT, c.fB, i, l, r, t, b);
        },
        [&](std::size_t i) {
            const __m256 di = load(c.d + i);
            const __m256 h  = _mm256_add_ps(load(c.b + i), di);
            auto accel = [&](std::size_t j) {
                return _mm256_mul_ps(k, _mm256_sub_ps(h, _mm256_add_ps(load(c.b + j), load(c.d + j))));
            };
            const __m256 l_ = newFlux(load(c.fL + i), accel(i - 1));
            const __m256 r_ = newFlux(load(c.fR + i), accel(i + 1));
            const __m256 t_ = newFlux(load(c.fT + i), accel(i - w));
            const __m256 b_ = newFlux(load(c.fB + i), accel(i + w));

            const __m256 sum  = _mm256_add_ps(_mm256_add_ps(_mm256_add_ps(l_, r_), t_), b_);
            const __m256 kRaw = stdMin(one, _mm256_div_ps(_mm256_mul_ps(di, cellArea),
                                                          _mm256_mul_ps(sum, dt)));
            const __m256 K    = select(gt(sum, zero), kRaw, one);
            store(c.fL + i, _mm256_mul_ps(l_, K));
            store(c.fR + i, _mm256_mul_ps(r_, K));
            store(c.fT + i, _mm256_mul_ps(t_, K));
            store(c.fB + i, _mm256_mul_ps(b_, K));
        });
}

// ── Faza 5: konzervativni transport ─────────────────────────────────────────

inline __m256 outSum(const StepCtx& c, std::size_t i)
{
    return _mm256_add_ps(_mm256_add_ps(_mm256_add_ps(load(c.fL + i), load(c.fR + i)), load(c.fT + i)),
                         load(c.fB + i));
}

/// Prolaz 1: r = outVol > prag ? dt / max(d*l², outVol) : 0 (samo vlastita ćelija).
void rateRow(const StepCtx& c, int y)
{
    const __m256      dt       = set1(c.transport.dt);
    const __m256      cellArea = set1(c.transport.cellArea);
    const __m256      minOut   = set1(cell::kMinOutVolume);
    const std::size_t row      = static_cast<std::size_t>(y) * static_cast<std::size_t>(c.W);

    walkRange(
        row, row + static_cast<std::size_t>(c.W),
        [&](std::size_t i) {
            const __m256 outVol = _mm256_mul_ps(outSum(c, i), dt);
            const __m256 q = _mm256_div_ps(dt, stdMax(_mm256_mul_ps(load(c.d + i), cellArea), outVol));
            store(c.rate + i, _mm256_and_ps(gt(outVol, minOut), q));
        },
        [&](std::size_t i) {
            cell::transportRate(c.transport, c.d, c.fL, c.fR, c.fT, c.fB, c.rate, i);
        });
}

/// Prolaz 2: gather od 4 susjeda, redom L, R, T, B kao u seq; novi s u sn.
void gatherRow(const StepCtx& c, int y)
{
    const std::size_t w    = static_cast<std::size_t>(c.W);
    const __m256      zero = _mm256_setzero_ps();
    const __m256      one  = set1(1.0f);

    walkRow(
        c.W, c.H, y,
        [&](std::size_t j, bool l, bool r, bool t, bool b) {
            cell::transportGather(c.transport, c.s, c.fL, c.fR, c.fT, c.fB, c.rate, c.sn, j, l, r,
                                  t, b);
        },
        [&](std::size_t j) {
            auto from = [&](std::size_t k, const float* f) {
                return _mm256_mul_ps(_mm256_mul_ps(load(c.s + k), load(f + k)), load(c.rate + k));
            };
            __m256 value = _mm256_mul_ps(load(c.s + j),
                                         stdMax(zero, _mm256_sub_ps(one, _mm256_mul_ps(outSum(c, j), load(c.rate + j)))));
            value = _mm256_add_ps(value, from(j - 1, c.fR));
            value = _mm256_add_ps(value, from(j + 1, c.fL));
            value = _mm256_add_ps(value, from(j - w, c.fB));
            value = _mm256_add_ps(value, from(j + w, c.fT));
            store(c.sn + j, value);
        });
}

// ── Faza 3: voda i brzina ───────────────────────────────────────────────────

void waterRow(const StepCtx& c, int y)
{
    const cell::WaterConsts& wc = c.water;
    const std::size_t        w  = static_cast<std::size_t>(c.W);

    const __m256 zero        = _mm256_setzero_ps();
    const __m256 half        = set1(0.5f);
    const __m256 one         = set1(1.0f);
    const __m256 l           = set1(wc.l);
    const __m256 invCellArea = set1(wc.invCellArea);
    const __m256 dt          = set1(wc.dt);
    const __m256 minDepth    = set1(wc.minDepth);
    const __m256 froude      = set1(wc.froude);
    const __m256 gravity     = set1(wc.gravity);
    const bool   limitSpeed  = wc.froude > 0.0f;

    walkRow(
        c.W, c.H, y,
        [&](std::size_t i, bool hl, bool hr, bool ht, bool hb) {
            cell::water(wc, c.fL, c.fR, c.fT, c.fB, c.d, c.u, c.v, i, hl, hr, ht, hb);
        },
        [&](std::size_t i) {
            const __m256 inL = load(c.fR + i - 1);
            const __m256 inR = load(c.fL + i + 1);
            const __m256 inT = load(c.fB + i - w);
            const __m256 inB = load(c.fT + i + w);
            const __m256 oL  = load(c.fL + i);
            const __m256 oR  = load(c.fR + i);
            const __m256 oT  = load(c.fT + i);
            const __m256 oB  = load(c.fB + i);

            const __m256 inflow  = _mm256_add_ps(_mm256_add_ps(_mm256_add_ps(inL, inR), inT), inB);
            const __m256 outflow = _mm256_add_ps(_mm256_add_ps(_mm256_add_ps(oL, oR), oT), oB);

            const __m256 d1 = load(c.d + i);
            const __m256 d2 = stdMax(zero, _mm256_add_ps(d1, _mm256_mul_ps(_mm256_mul_ps(dt, _mm256_sub_ps(inflow, outflow)),
                                                                           invCellArea)));
            store(c.d + i, d2);

            // 0.5 * (inL - fL + fR - inR), s lijeva na desno
            const __m256 dWX  = _mm256_mul_ps(half, _mm256_sub_ps(_mm256_add_ps(_mm256_sub_ps(inL, oL), oR), inR));
            const __m256 dWY  = _mm256_mul_ps(half, _mm256_sub_ps(_mm256_add_ps(_mm256_sub_ps(inT, oT), oB), inB));
            const __m256 dBar = _mm256_mul_ps(half, _mm256_add_ps(d1, d2));

            const __m256 q   = _mm256_div_ps(one, _mm256_mul_ps(l, stdMax(dBar, minDepth)));
            const __m256 inv = _mm256_and_ps(gt(dBar, minDepth), q);
            __m256       ui  = _mm256_mul_ps(dWX, inv);
            __m256       vi  = _mm256_mul_ps(dWY, inv);

            if (limitSpeed) {
                const __m256 vmax   = _mm256_mul_ps(froude, _mm256_sqrt_ps(_mm256_mul_ps(gravity, dBar)));
                const __m256 speed2 = _mm256_add_ps(_mm256_mul_ps(ui, ui), _mm256_mul_ps(vi, vi));
                const __m256 scale  = _mm256_div_ps(vmax, _mm256_sqrt_ps(speed2));
                const __m256 limit  = gt(speed2, _mm256_mul_ps(vmax, vmax));
                ui = select(limit, _mm256_mul_ps(ui, scale), ui);
                vi = select(limit, _mm256_mul_ps(vi, scale), vi);
            }
            store(c.u + i, ui);
            store(c.v + i, vi);
        });
}

// ── Faza 4: erozija i depozicija ────────────────────────────────────────────

/// Sediment se čita i piše u `s` (g.s ili, u spojenom koraku s transportom, sn).
void erodeRow(const StepCtx& c, int y, float* s)
{
    const cell::ErodeConsts& e = c.erode;
    const int                W = c.W;
    const int                H = c.H;
    const std::size_t        w = static_cast<std::size_t>(W);
    const float*             b = c.b;

    auto invSpacing = [&](int lo, int hi) {
        return hi - lo == 2 ? e.invTwoL : (hi > lo ? e.invOneL : 0.0f);
    };
    auto scalarCell = [&](int x) {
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
            scalarCell(x);
        return;
    }

    const __m256 one         = set1(1.0f);
    const __m256 inv2        = set1(e.invTwoL);
    const __m256 minTilt     = set1(e.minTilt);
    const __m256 capacity    = set1(e.capacity);
    const __m256 invMaxDepth = set1(e.invMaxDepth);
    const __m256 ks          = set1(e.ks);
    const __m256 kd          = set1(e.kd);
    const __m256 rockK       = set1(e.rockK);
    const bool   depthLimit  = e.invMaxDepth > 0.0f;
    float*       r           = c.r;
    float*       bn          = c.bn;

    auto vec = [&](std::size_t i) {
        const __m256 bi = load(b + i);
        const __m256 gx = _mm256_mul_ps(_mm256_sub_ps(load(b + i + 1), load(b + i - 1)), inv2);
        const __m256 gy = _mm256_mul_ps(_mm256_sub_ps(load(b + i + w), load(b + i - w)), inv2);

        const __m256 grad2 = _mm256_add_ps(_mm256_mul_ps(gx, gx), _mm256_mul_ps(gy, gy));
        const __m256 sinA  = stdMax(minTilt, _mm256_sqrt_ps(_mm256_div_ps(grad2, _mm256_add_ps(one, grad2))));
        const __m256 ui    = load(c.u + i);
        const __m256 vi    = load(c.v + i);
        const __m256 speed = _mm256_sqrt_ps(_mm256_add_ps(_mm256_mul_ps(ui, ui), _mm256_mul_ps(vi, vi)));
        const __m256 lmax  = depthLimit ? stdMin(one, _mm256_mul_ps(load(c.d + i), invMaxDepth)) : one;
        const __m256 C     = _mm256_mul_ps(_mm256_mul_ps(_mm256_mul_ps(capacity, sinA), speed), lmax);

        const __m256 si = load(s + i);
        const __m256 ri = load(r + i);

        // Erozija: obje grane (ima dovoljno tla / tlo odneseno do stijene).
        const __m256 wanted   = _mm256_mul_ps(ks, _mm256_sub_ps(C, si));
        const __m256 rock     = stdMin(ri, bi);
        const __m256 soil     = _mm256_sub_ps(bi, rock);
        const __m256 fromRock = _mm256_mul_ps(_mm256_sub_ps(wanted, soil), rockK);
        const __m256 rockNew  = _mm256_sub_ps(rock, fromRock);
        const __m256 soilOk   = lt(wanted, soil);
        const __m256 bErode   = select(soilOk, _mm256_sub_ps(bi, wanted), rockNew);
        const __m256 sErode   = select(soilOk, _mm256_add_ps(si, wanted),
                                       _mm256_add_ps(si, _mm256_add_ps(soil, fromRock)));

        // Depozicija.
        const __m256 amount = _mm256_mul_ps(kd, _mm256_sub_ps(si, C));

        const __m256 erodes = gt(C, si);
        store(bn + i, select(erodes, bErode, _mm256_add_ps(bi, amount)));
        store(s + i, select(erodes, sErode, _mm256_sub_ps(si, amount)));
        // Stijena samo gdje se mijenja (erozija do stijene): maskirani upis
        // bez ijedne postavljene trake ne dira memoriju, pa ni RAM.
        const __m256 rockHit = _mm256_andnot_ps(soilOk, erodes); // erodes && !soilOk
        if (_mm256_movemask_ps(rockHit) != 0)
            _mm256_maskstore_ps(r + i, _mm256_castps_si256(rockHit), rockNew);
    };

    const std::size_t row = static_cast<std::size_t>(y) * w;
    scalarCell(0);
    int x = 1;
    for (; x + kLanes <= W - 1; x += kLanes)
        vec(row + static_cast<std::size_t>(x));
    for (; x < W - 1; ++x)
        scalarCell(x); // unutrašnjost: ista centralna razlika kao vec
    scalarCell(W - 1);
}

// ── Faza 1 i 6: kiša i isparavanje (bez susjeda) ────────────────────────────

void scaleRange(float* d, std::size_t i0, std::size_t i1, float factor)
{
    const __m256 f = set1(factor);
    walkRange(
        i0, i1, [&](std::size_t i) { store(d + i, _mm256_mul_ps(load(d + i), f)); },
        [&](std::size_t i) { d[i] *= factor; });
}

void addRange(float* d, std::size_t i0, std::size_t i1, float add)
{
    const __m256 a = set1(add);
    walkRange(
        i0, i1, [&](std::size_t i) { store(d + i, _mm256_add_ps(load(d + i), a)); },
        [&](std::size_t i) { d[i] += add; });
}

void evaporateRow(const StepCtx& c, int y)
{
    const std::size_t row = static_cast<std::size_t>(y) * static_cast<std::size_t>(c.W);
    scaleRange(c.d, row, row + static_cast<std::size_t>(c.W), c.evapFactor);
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
    if (p.rainRate != 0.0f)
        addRange(g.d.data(), 0, g.cellCount(), p.dt * p.rainRate);

    // Izvori su mali krugovi: skalarno, kao u seq.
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
    scaleRange(g.d.data(), 0, g.cellCount(), std::max(0.0f, 1.0f - p.evaporationRate * p.dt));
}

void thermalErosion(Grid& g, const Params& p, Field& bNext, Field& factor)
{
    seq::thermalErosion(g, p, bNext, factor);
}

} // namespace erosion::avx2
