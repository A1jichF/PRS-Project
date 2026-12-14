#pragma once

// Matematika jedne ćelije za SIMD verzije kernela (erosion::simd, kasnije i
// AVX2 rubovi). Ista formula i isti redoslijed operacija kao u
// p1.src/KernelsSeq.cpp, ali napisano tako da se može vektorizovati:
//
//  * Nema uslovnog dijeljenja ni korijena. Dijeli se uvijek, a rezultat se
//    odbaci izborom (?:) kad ne treba (npr. sum = 0 daje 0/0, pa se uzme 1).
//    Uz uobičajeni -ftrapping-math GCC ne smije sam unaprijed izračunati
//    dijeljenje iz jedne grane, pa bez ovoga petlja ostaje skalarna
//    ("unsupported control flow", p1.bench/results/vec_seq.txt).
//  * Erozija/depozicija i grana sa stijenom računaju obje strane i biraju
//    rezultat (u SIMD-u: maska + blend). b i s se upisuju uvijek; stijena r
//    samo gdje se mijenja (maskirani upis, da se r ne vraća u RAM bez potrebe).
//  * Rubovi mreže: hasL/hasR/hasT/hasB govore koji susjedi postoje. U
//    unutrašnjosti se funkcija poziva s konstantama true, pa se nakon
//    ugrađivanja (always_inline) provjere izgube. Na rubu su to obične grane.
//
// Rezultat je bit-identičan sa seq (p1.tests/test_simd.cpp): mijenja se samo
// kada se nešto računa, ne i kako. x * 1.0f == x i izbor između dvije
// izračunate vrijednosti ne mijenjaju nijedan bit.
//
// Funkcije su `static` (interna veza): ovaj header uključuju fajlovi
// prevedeni s -mavx2, pa kopija funkcije s AVX2 instrukcijama ne smije
// završiti u kodu koji se izvršava i na procesoru bez AVX2.

#include "PipeFlux.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#if defined(__GNUC__) || defined(__clang__)
#define PRS_CELL [[gnu::always_inline]] static inline
#else
#define PRS_CELL static inline
#endif

namespace erosion::cell {

// ── Faza 2: fluks ───────────────────────────────────────────────────────────

struct FluxConsts {
    int   W = 0, H = 0;
    float k        = 0.0f; ///< dt * A * g / l
    float keep     = 1.0f; ///< prigušenje talasa (1 = bez)
    float cellArea = 0.0f; ///< l²
    float dt       = 0.0f;
};

PRS_CELL void flux(const FluxConsts& c, const float* b, const float* d, float* fL, float* fR,
                   float* fT, float* fB, std::size_t i, bool hasL, bool hasR, bool hasT, bool hasB)
{
    const float       h = b[i] + d[i];
    const std::size_t w = static_cast<std::size_t>(c.W);

    float l_ = hasL ? pipe::newFlux(fL[i], c.k * (h - (b[i - 1] + d[i - 1])), c.keep) : 0.0f;
    float r_ = hasR ? pipe::newFlux(fR[i], c.k * (h - (b[i + 1] + d[i + 1])), c.keep) : 0.0f;
    float t_ = hasT ? pipe::newFlux(fT[i], c.k * (h - (b[i - w] + d[i - w])), c.keep) : 0.0f;
    float b_ = hasB ? pipe::newFlux(fB[i], c.k * (h - (b[i + w] + d[i + w])), c.keep) : 0.0f;

    // seq: if (sum > 0) { K = min(1, d*l² / (sum*dt)); f *= K; }
    // Ovdje se K računa uvijek; uz sum = 0 su sva četiri fluksa 0 i K = 1.
    const float sum  = l_ + r_ + t_ + b_;
    const float kRaw = std::min(1.0f, d[i] * c.cellArea / (sum * c.dt));
    const float K    = sum > 0.0f ? kRaw : 1.0f;
    fL[i] = l_ * K;
    fR[i] = r_ * K;
    fT[i] = t_ * K;
    fB[i] = b_ * K;
}

// ── Faza 3: voda i brzina ───────────────────────────────────────────────────

struct WaterConsts {
    int   W = 0, H = 0;
    float l           = 0.0f;
    float invCellArea = 0.0f;
    float dt          = 0.0f;
    float minDepth    = 0.0f;
    float froude      = 0.0f; ///< 0 = bez ograničenja brzine
    float gravity     = 0.0f;
};

PRS_CELL void water(const WaterConsts& c, const float* fL, const float* fR, const float* fT,
                    const float* fB, float* d, float* u, float* v, std::size_t i, bool hasL,
                    bool hasR, bool hasT, bool hasB)
{
    const std::size_t w = static_cast<std::size_t>(c.W);

    const float inL = hasL ? fR[i - 1] : 0.0f;
    const float inR = hasR ? fL[i + 1] : 0.0f;
    const float inT = hasT ? fB[i - w] : 0.0f;
    const float inB = hasB ? fT[i + w] : 0.0f;

    const float inflow  = inL + inR + inT + inB;
    const float outflow = fL[i] + fR[i] + fT[i] + fB[i];

    const float d1 = d[i];
    const float d2 = std::max(0.0f, d1 + c.dt * (inflow - outflow) * c.invCellArea);
    d[i] = d2;

    const float dWX  = 0.5f * (inL - fL[i] + fR[i] - inR);
    const float dWY  = 0.5f * (inT - fT[i] + fB[i] - inB);
    const float dBar = 0.5f * (d1 + d2);

    const float q   = 1.0f / (c.l * std::max(dBar, c.minDepth));
    const float inv = dBar > c.minDepth ? q : 0.0f;
    float ui = dWX * inv;
    float vi = dWY * inv;

    // pipe::limitVelocity bez grananja: skala se računa uvijek (uz brzinu 0
    // je vmax / 0 = inf ili NaN, ali se tada ne koristi).
    const float vmax   = c.froude * std::sqrt(c.gravity * dBar);
    const float speed2 = ui * ui + vi * vi;
    const float scale  = vmax / std::sqrt(speed2);
    const bool  limit  = c.froude > 0.0f && speed2 > vmax * vmax;
    u[i] = limit ? ui * scale : ui;
    v[i] = limit ? vi * scale : vi;
}

// ── Faza 4: erozija i depozicija ────────────────────────────────────────────

struct ErodeConsts {
    int   W = 0, H = 0;
    float ks          = 0.0f;
    float kd          = 0.0f;
    float minTilt     = 0.0f;
    float capacity    = 0.0f;
    float invMaxDepth = 0.0f; ///< 0 = bez ograničenja dubinom
    float rockK       = 0.0f;
    float invOneL     = 0.0f; ///< 1 / l   (jednostrana razlika na rubu)
    float invTwoL     = 0.0f; ///< 1 / 2l  (centralna razlika)
};

/// gx, gy: nagib terena (računa ga pozivalac, jer se na rubu računa drugačije).
PRS_CELL void erode(const ErodeConsts& c, const float* b, const float* d, const float* u,
                    const float* v, float* s, float* r, float* bn, std::size_t i, float gx, float gy)
{
    const float grad2 = gx * gx + gy * gy;
    const float sinA  = std::max(c.minTilt, std::sqrt(grad2 / (1.0f + grad2)));
    const float speed = std::sqrt(u[i] * u[i] + v[i] * v[i]);
    const float lmax  = c.invMaxDepth > 0.0f ? std::min(1.0f, d[i] * c.invMaxDepth) : 1.0f;
    const float C     = c.capacity * sinA * speed * lmax;

    const float si = s[i];
    const float bi = b[i];
    const float ri = r[i];

    // Erozija (C > s): prvo tlo iznad stijene, ostatak iz stijene.
    const float wanted   = c.ks * (C - si);
    const float rock     = std::min(ri, bi);
    const float soil     = bi - rock;
    const float fromRock = (wanted - soil) * c.rockK;
    const float rockNew  = rock - fromRock;
    const bool  soilOk   = wanted < soil;
    const float bErode   = soilOk ? bi - wanted : rockNew;
    const float sErode   = soilOk ? si + wanted : si + (soil + fromRock);
    const float rErode   = soilOk ? ri : rockNew;

    // Depozicija (C <= s).
    const float amount = c.kd * (si - C);

    const bool erodes = C > si;
    bn[i] = erodes ? bErode : bi + amount;
    s[i]  = erodes ? sErode : si - amount;
    // Stijena se mijenja rijetko (samo kad je tlo odneseno do kraja), pa se
    // upisuje samo tada: u SIMD-u maskirani upis (vmaskmovps), koji bez
    // ijedne promjene ne dira memoriju, pa ni RAM (jedan tok podataka manje).
    if (erodes && !soilOk)
        r[i] = rErode;
}

// ── Faza 5: konzervativni transport sedimenta ───────────────────────────────

struct TransportConsts {
    int   W = 0, H = 0;
    float cellArea = 0.0f;
    float dt       = 0.0f;
};

/// Isti prag kao u seq (vidi transportSedimentFlux tamo).
constexpr float kMinOutVolume = 1e-20f;

/// Prolaz 1: udio po jedinici fluksa.
PRS_CELL void transportRate(const TransportConsts& c, const float* d, const float* fL,
                            const float* fR, const float* fT, const float* fB, float* rate,
                            std::size_t i)
{
    const float out    = fL[i] + fR[i] + fT[i] + fB[i];
    const float outVol = out * c.dt;
    const float q      = c.dt / std::max(d[i] * c.cellArea, outVol);
    rate[i] = outVol > kMinOutVolume ? q : 0.0f;
}

/// Prolaz 2: ono što ostane + ono što susjedi pošalju. Ovdje su provjere
/// susjeda obični if-ovi (a ne izbor s + 0): -0 + 0 = +0 bi promijenio bit.
PRS_CELL void transportGather(const TransportConsts& c, const float* s, const float* fL,
                              const float* fR, const float* fT, const float* fB,
                              const float* rate, float* sn, std::size_t i, bool hasL, bool hasR,
                              bool hasT, bool hasB)
{
    const std::size_t w   = static_cast<std::size_t>(c.W);
    const float       out = fL[i] + fR[i] + fT[i] + fB[i];

    float value = s[i] * std::max(0.0f, 1.0f - out * rate[i]);
    if (hasL) value += s[i - 1] * fR[i - 1] * rate[i - 1];
    if (hasR) value += s[i + 1] * fL[i + 1] * rate[i + 1];
    if (hasT) value += s[i - w] * fB[i - w] * rate[i - w];
    if (hasB) value += s[i + w] * fT[i + w] * rate[i + w];
    sn[i] = value;
}

} // namespace erosion::cell

#undef PRS_CELL
