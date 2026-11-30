// SIMD verzija kernela, varijanta B: ručno pisani AVX2 intrinsics.
//
// Ista podjela kao erosion::simd (src/KernelsSimd.cpp): u svakom unutrašnjem
// redu x = 1..W-2 ide po 8 ćelija (__m256), a ostatak reda (manje od 8
// ćelija), rubni stupci i prvi/zadnji red idu skalarno kroz src/CellOps.h.
// Jedna nit.
//
// Bit-identično sa seq (tests/test_simd.cpp), jer:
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

#include <immintrin.h>

#include <algorithm>
#include <cstddef>
#include <utility>

namespace erosion::avx2 {

namespace {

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

/// Prolaz po redovima: `edge(i, hasL, hasR, hasT, hasB)` za skalarne ćelije
/// (rubovi i ostatak reda, s hasX = true u unutrašnjosti), `vec(i)` za 8
/// ćelija i..i+7 unutrašnjosti.
template <class Edge, class Vec>
inline void forEachRow(int W, int H, Edge&& edge, Vec&& vec)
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
        int x = 1;
        for (; x + kLanes <= W - 1; x += kLanes)
            vec(row + static_cast<std::size_t>(x));
        for (; x < W - 1; ++x)
            edge(row + static_cast<std::size_t>(x), true, true, true, true);
        edge(row + static_cast<std::size_t>(W - 1), true, false, true, true);
    }
}

/// d[i] = d[i] op k za cijeli niz (kiša: +, isparavanje: *).
template <class Op>
inline void forEachCell(float* d, std::size_t n, Op&& op)
{
    std::size_t i = 0;
    for (; i + kLanes <= n; i += kLanes)
        store(d + i, op(load(d + i)));
    for (; i < n; ++i)
        _mm_store_ss(d + i, _mm256_castps256_ps128(op(_mm256_castps128_ps256(_mm_load_ss(d + i)))));
}

} // namespace

void addWater(Grid& g, const Params& p, std::span<const WaterSource> sources)
{
    if (p.rainRate != 0.0f) {
        const __m256 add = set1(p.dt * p.rainRate);
        forEachCell(g.d.data(), g.cellCount(), [&](__m256 d) { return _mm256_add_ps(d, add); });
    }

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
    cell::FluxConsts c;
    c.W        = g.width;
    c.H        = g.height;
    c.k        = p.dt * p.pipeArea * p.gravity / g.cellSize;
    c.keep     = std::max(0.0f, 1.0f - p.fluxDamping * p.dt);
    c.cellArea = g.cellSize * g.cellSize;
    c.dt       = p.dt;

    const float*      b  = g.b.data();
    const float*      d  = g.d.data();
    float*            fL = g.fL.data();
    float*            fR = g.fR.data();
    float*            fT = g.fT.data();
    float*            fB = g.fB.data();
    const std::size_t w  = static_cast<std::size_t>(c.W);

    const __m256 zero     = _mm256_setzero_ps();
    const __m256 one      = set1(1.0f);
    const __m256 k        = set1(c.k);
    const __m256 keep     = set1(c.keep);
    const __m256 cellArea = set1(c.cellArea);
    const __m256 dt       = set1(c.dt);

    // pipe::newFlux: max(0, (a < 0 ? f*keep : f) + a)
    auto newFlux = [&](__m256 old, __m256 accel) {
        const __m256 kept = select(lt(accel, zero), _mm256_mul_ps(old, keep), old);
        return stdMax(zero, _mm256_add_ps(kept, accel));
    };

    forEachRow(
        c.W, c.H,
        [&](std::size_t i, bool l, bool r, bool t, bool bb) {
            cell::flux(c, b, d, fL, fR, fT, fB, i, l, r, t, bb);
        },
        [&](std::size_t i) {
            const __m256 di = load(d + i);
            const __m256 h  = _mm256_add_ps(load(b + i), di);
            auto accel = [&](std::size_t j) {
                return _mm256_mul_ps(k, _mm256_sub_ps(h, _mm256_add_ps(load(b + j), load(d + j))));
            };
            const __m256 l_ = newFlux(load(fL + i), accel(i - 1));
            const __m256 r_ = newFlux(load(fR + i), accel(i + 1));
            const __m256 t_ = newFlux(load(fT + i), accel(i - w));
            const __m256 b_ = newFlux(load(fB + i), accel(i + w));

            const __m256 sum  = _mm256_add_ps(_mm256_add_ps(_mm256_add_ps(l_, r_), t_), b_);
            const __m256 kRaw = stdMin(one, _mm256_div_ps(_mm256_mul_ps(di, cellArea),
                                                          _mm256_mul_ps(sum, dt)));
            const __m256 K    = select(gt(sum, zero), kRaw, one);
            store(fL + i, _mm256_mul_ps(l_, K));
            store(fR + i, _mm256_mul_ps(r_, K));
            store(fT + i, _mm256_mul_ps(t_, K));
            store(fB + i, _mm256_mul_ps(b_, K));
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

    const float*      fL = g.fL.data();
    const float*      fR = g.fR.data();
    const float*      fT = g.fT.data();
    const float*      fB = g.fB.data();
    float*            d  = g.d.data();
    float*            u  = g.u.data();
    float*            v  = g.v.data();
    const std::size_t w  = static_cast<std::size_t>(c.W);

    const __m256 zero        = _mm256_setzero_ps();
    const __m256 half        = set1(0.5f);
    const __m256 one         = set1(1.0f);
    const __m256 l           = set1(c.l);
    const __m256 invCellArea = set1(c.invCellArea);
    const __m256 dt          = set1(c.dt);
    const __m256 minDepth    = set1(c.minDepth);
    const __m256 froude      = set1(c.froude);
    const __m256 gravity     = set1(c.gravity);
    const bool   limitSpeed  = c.froude > 0.0f;

    forEachRow(
        c.W, c.H,
        [&](std::size_t i, bool hl, bool hr, bool ht, bool hb) {
            cell::water(c, fL, fR, fT, fB, d, u, v, i, hl, hr, ht, hb);
        },
        [&](std::size_t i) {
            const __m256 inL = load(fR + i - 1);
            const __m256 inR = load(fL + i + 1);
            const __m256 inT = load(fB + i - w);
            const __m256 inB = load(fT + i + w);
            const __m256 oL  = load(fL + i);
            const __m256 oR  = load(fR + i);
            const __m256 oT  = load(fT + i);
            const __m256 oB  = load(fB + i);

            const __m256 inflow  = _mm256_add_ps(_mm256_add_ps(_mm256_add_ps(inL, inR), inT), inB);
            const __m256 outflow = _mm256_add_ps(_mm256_add_ps(_mm256_add_ps(oL, oR), oT), oB);

            const __m256 d1 = load(d + i);
            const __m256 d2 = stdMax(zero, _mm256_add_ps(d1, _mm256_mul_ps(_mm256_mul_ps(dt, _mm256_sub_ps(inflow, outflow)),
                                                                           invCellArea)));
            store(d + i, d2);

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
            store(u + i, ui);
            store(v + i, vi);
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

    const int         W  = c.W;
    const int         H  = c.H;
    const std::size_t w  = static_cast<std::size_t>(W);
    const float*      b  = g.b.data();
    const float*      d  = g.d.data();
    const float*      u  = g.u.data();
    const float*      v  = g.v.data();
    float*            s  = g.s.data();
    float*            r  = g.r.data();
    float*            bn = bNext.data();

    auto invSpacing = [&](int lo, int hi) {
        return hi - lo == 2 ? c.invTwoL : (hi > lo ? c.invOneL : 0.0f);
    };
    auto scalarCell = [&](int x, int y) {
        const int   xl = x > 0 ? x - 1 : x;
        const int   xr = x < W - 1 ? x + 1 : x;
        const int   yu = y > 0 ? y - 1 : y;
        const int   yd = y < H - 1 ? y + 1 : y;
        const float gx = (b[g.idx(xr, y)] - b[g.idx(xl, y)]) * invSpacing(xl, xr);
        const float gy = (b[g.idx(x, yd)] - b[g.idx(x, yu)]) * invSpacing(yu, yd);
        cell::erode(c, b, d, u, v, s, r, bn, g.idx(x, y), gx, gy);
    };

    const __m256 one         = set1(1.0f);
    const __m256 inv2        = set1(c.invTwoL);
    const __m256 minTilt     = set1(c.minTilt);
    const __m256 capacity    = set1(c.capacity);
    const __m256 invMaxDepth = set1(c.invMaxDepth);
    const __m256 ks          = set1(c.ks);
    const __m256 kd          = set1(c.kd);
    const __m256 rockK       = set1(c.rockK);
    const bool   depthLimit  = c.invMaxDepth > 0.0f;

    auto vec = [&](std::size_t i) {
        const __m256 bi = load(b + i);
        const __m256 gx = _mm256_mul_ps(_mm256_sub_ps(load(b + i + 1), load(b + i - 1)), inv2);
        const __m256 gy = _mm256_mul_ps(_mm256_sub_ps(load(b + i + w), load(b + i - w)), inv2);

        const __m256 grad2 = _mm256_add_ps(_mm256_mul_ps(gx, gx), _mm256_mul_ps(gy, gy));
        const __m256 sinA  = stdMax(minTilt, _mm256_sqrt_ps(_mm256_div_ps(grad2, _mm256_add_ps(one, grad2))));
        const __m256 ui    = load(u + i);
        const __m256 vi    = load(v + i);
        const __m256 speed = _mm256_sqrt_ps(_mm256_add_ps(_mm256_mul_ps(ui, ui), _mm256_mul_ps(vi, vi)));
        const __m256 lmax  = depthLimit ? stdMin(one, _mm256_mul_ps(load(d + i), invMaxDepth)) : one;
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
        const __m256 rErode   = select(soilOk, ri, rockNew);

        // Depozicija.
        const __m256 amount = _mm256_mul_ps(kd, _mm256_sub_ps(si, C));

        const __m256 erodes = gt(C, si);
        store(bn + i, select(erodes, bErode, _mm256_add_ps(bi, amount)));
        store(s + i, select(erodes, sErode, _mm256_sub_ps(si, amount)));
        store(r + i, select(erodes, rErode, ri));
    };

    for (int y = 0; y < H; ++y) {
        if (y == 0 || y == H - 1 || W < 3) {
            for (int x = 0; x < W; ++x)
                scalarCell(x, y);
            continue;
        }
        const std::size_t row = static_cast<std::size_t>(y) * w;
        scalarCell(0, y);
        int x = 1;
        for (; x + kLanes <= W - 1; x += kLanes)
            vec(row + static_cast<std::size_t>(x));
        for (; x < W - 1; ++x)
            scalarCell(x, y); // unutrašnjost: ista centralna razlika kao vec
        scalarCell(W - 1, y);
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
    const std::size_t w    = static_cast<std::size_t>(c.W);

    const __m256 zero     = _mm256_setzero_ps();
    const __m256 one      = set1(1.0f);
    const __m256 dt       = set1(c.dt);
    const __m256 cellArea = set1(c.cellArea);
    const __m256 minOut   = set1(cell::kMinOutVolume);

    auto outSum = [&](std::size_t i) {
        return _mm256_add_ps(_mm256_add_ps(_mm256_add_ps(load(fL + i), load(fR + i)), load(fT + i)),
                             load(fB + i));
    };

    // Prolaz 1: r = outVol > prag ? dt / max(d*l², outVol) : 0
    std::size_t i = 0;
    for (; i + kLanes <= n; i += kLanes) {
        const __m256 outVol = _mm256_mul_ps(outSum(i), dt);
        const __m256 q = _mm256_div_ps(dt, stdMax(_mm256_mul_ps(load(d + i), cellArea), outVol));
        store(rate + i, _mm256_and_ps(gt(outVol, minOut), q));
    }
    for (; i < n; ++i)
        cell::transportRate(c, d, fL, fR, fT, fB, rate, i);

    // Prolaz 2: gather od 4 susjeda, redom L, R, T, B kao u seq.
    forEachRow(
        c.W, c.H,
        [&](std::size_t j, bool l, bool r, bool t, bool bb) {
            cell::transportGather(c, s, fL, fR, fT, fB, rate, sn, j, l, r, t, bb);
        },
        [&](std::size_t j) {
            auto from = [&](std::size_t k, const float* f) {
                return _mm256_mul_ps(_mm256_mul_ps(load(s + k), load(f + k)), load(rate + k));
            };
            __m256 value = _mm256_mul_ps(load(s + j),
                                         stdMax(zero, _mm256_sub_ps(one, _mm256_mul_ps(outSum(j), load(rate + j)))));
            value = _mm256_add_ps(value, from(j - 1, fR));
            value = _mm256_add_ps(value, from(j + 1, fL));
            value = _mm256_add_ps(value, from(j - w, fB));
            value = _mm256_add_ps(value, from(j + w, fT));
            store(sn + j, value);
        });

    std::swap(g.s, sNext);
}

void evaporate(Grid& g, const Params& p)
{
    if (p.evaporationRate == 0.0f)
        return;
    const __m256 factor = set1(std::max(0.0f, 1.0f - p.evaporationRate * p.dt));
    forEachCell(g.d.data(), g.cellCount(), [&](__m256 d) { return _mm256_mul_ps(d, factor); });
}

void thermalErosion(Grid& g, const Params& p, Field& bNext, Field& factor)
{
    seq::thermalErosion(g, p, bNext, factor);
}

} // namespace erosion::avx2
