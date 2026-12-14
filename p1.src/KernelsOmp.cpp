#include "erosion/Grid.h"
#include "erosion/Kernels.h"
#include "erosion/Params.h"
#include "erosion/Cpu.h"
#include "PipeFlux.h"
#include "RowKernels.h"
#include "ThermalCell.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

#ifdef PRS_HAS_OPENMP
#include <omp.h>
#endif

// OpenMP verzija kernela (namespace erosion::omp).
//
// Matematika po ćeliji je PREPISANA iz KernelsSeq.cpp bez ijedne izmjene;
// razlika su samo OpenMP direktive. Zašto je paralelizacija ispravna:
// svaka faza piše samo polja vlastite ćelije, a od susjeda čita samo polja
// koja se u toj fazi ne mijenjaju (ili su u drugom baferu, double buffering).
// Zato nema data race-a, a rezultat ne zavisi od broja niti ni od podjele
// posla: mora biti BIT-IDENTIČAN sekvencijalnom (p1.tests/test_omp.cpp).
// Ako se mijenja formula u seq verziji, mora se isto promijeniti i ovdje.
//
// Podjela: po redovima mreže (petlja po y). schedule(runtime): raspodjelu
// bira Simulation (parallel::setSchedule, zadano static = svaka nit dobije
// jedan uzastopni blok redova), pa se static/dynamic/guided porede bez
// novog prevođenja. Unutrašnja petlja po x ostaje ista, da je kasnije može
// vektorizovati SIMD. Granica između niti je granica reda, pa niti dijele
// samo keš linije na krajevima svojih blokova (zanemarivo false sharing).
//
// Dvije varijante koraka:
//   - pojedinačni kerneli (omp::computeFlux, ...): svaki je svoja paralelna
//     regija, kao seq; oko 7 tačaka sinhronizacije po koraku;
//   - stepFused: jedna regija, faze spojene u 3 prolaza kroz mrežu
//     (vidi komentar iznad stepFused).
//
// Bez OpenMP-a (PRS_ENABLE_OPENMP=OFF) direktive se ignorišu i ovo je
// obična sekvencijalna verzija.
namespace erosion::omp {

void addWater(Grid& g, const Params& p, std::span<const WaterSource> sources)
{
    if (p.rainRate != 0.0f) {
        const float add = p.dt * p.rainRate;
        float*      d   = g.d.data();
        const int   W   = g.width;
        const int   H   = g.height;
        // Po redovima kao i ostale petlje, da chunk u schedule (dynamic,4)
        // svuda znači isto: 4 reda, a ne 4 ćelije.
#pragma omp parallel for schedule(runtime)
        for (int y = 0; y < H; ++y) {
            float* row = d + g.idx(0, y);
            for (int x = 0; x < W; ++x)
                row[x] += add;
        }
    }

    // Izvori ostaju sekvencijalni: krugovi dva izvora se mogu preklapati
    // (dva upisa u istu ćeliju), a posla je zanemarivo malo (nekoliko
    // stotina ćelija po izvoru) prema cijeni pokretanja paralelne regije.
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
    const int    W        = g.width;
    const int    H        = g.height;
    const float  l        = g.cellSize;
    const float  cellArea = l * l;
    const float  k        = p.dt * p.pipeArea * p.gravity / l;
    // Prigušenje talasa (Params::fluxDamping, p1.src/PipeFlux.h): stari fluks se
    // smanji samo kad voda ide protiv nagiba. Uz 0 je keep tačno 1.0f.
    const float  keep     = std::max(0.0f, 1.0f - p.fluxDamping * p.dt);
    const float  dt       = p.dt;
    const float* b        = g.b.data();
    const float* d        = g.d.data();
    float*       fL       = g.fL.data();
    float*       fR       = g.fR.data();
    float*       fT       = g.fT.data();
    float*       fB       = g.fB.data();

    // Čita b, d susjeda (ovdje se ne mijenjaju) i svoj stari fluks; piše svoj fluks.
#pragma omp parallel for schedule(runtime)
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const std::size_t i = g.idx(x, y);
            const float       h = b[i] + d[i];

            float l_ = 0.0f, r_ = 0.0f, t_ = 0.0f, b_ = 0.0f;
            if (x > 0)     l_ = pipe::newFlux(fL[i], k * (h - (b[i - 1] + d[i - 1])), keep);
            if (x < W - 1) r_ = pipe::newFlux(fR[i], k * (h - (b[i + 1] + d[i + 1])), keep);
            if (y > 0)     t_ = pipe::newFlux(fT[i], k * (h - (b[i - W] + d[i - W])), keep);
            if (y < H - 1) b_ = pipe::newFlux(fB[i], k * (h - (b[i + W] + d[i + W])), keep);

            const float sum = l_ + r_ + t_ + b_;
            if (sum > 0.0f) {
                const float K = std::min(1.0f, d[i] * cellArea / (sum * dt));
                l_ *= K;
                r_ *= K;
                t_ *= K;
                b_ *= K;
            }

            fL[i] = l_;
            fR[i] = r_;
            fT[i] = t_;
            fB[i] = b_;
        }
    }
}

void updateWaterAndVelocity(Grid& g, const Params& p)
{
    const int    W           = g.width;
    const int    H           = g.height;
    const float  l           = g.cellSize;
    const float  invCellArea = 1.0f / (l * l);
    const float  dt          = p.dt;
    const float  minDepth    = p.minDepthForVelocity;
    const float  froude      = p.maxFroude; // 0 = bez ograničenja brzine
    const float  gravity     = p.gravity;
    const float* fL          = g.fL.data();
    const float* fR          = g.fR.data();
    const float* fT          = g.fT.data();
    const float* fB          = g.fB.data();
    float*       d           = g.d.data();
    float*       u           = g.u.data();
    float*       v           = g.v.data();

    // Čita fluks susjeda (ovdje se ne mijenja); piše svoje d, u, v.
#pragma omp parallel for schedule(runtime)
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const std::size_t i = g.idx(x, y);

            const float inL = x > 0     ? fR[i - 1] : 0.0f;
            const float inR = x < W - 1 ? fL[i + 1] : 0.0f;
            const float inT = y > 0     ? fB[i - W] : 0.0f;
            const float inB = y < H - 1 ? fT[i + W] : 0.0f;

            const float inflow  = inL + inR + inT + inB;
            const float outflow = fL[i] + fR[i] + fT[i] + fB[i];

            const float d1 = d[i];
            const float d2 = std::max(0.0f, d1 + dt * (inflow - outflow) * invCellArea);
            d[i] = d2;

            const float dWX  = 0.5f * (inL - fL[i] + fR[i] - inR);
            const float dWY  = 0.5f * (inT - fT[i] + fB[i] - inB);
            const float dBar = 0.5f * (d1 + d2);

            const float inv = dBar > minDepth ? 1.0f / (l * std::max(dBar, minDepth)) : 0.0f;
            float ui = dWX * inv;
            float vi = dWY * inv;
            pipe::limitVelocity(ui, vi, dBar, froude, gravity);
            u[i] = ui;
            v[i] = vi;
        }
    }
}

void erodeDeposit(Grid& g, const Params& p, Field& bNext)
{
    const int    W  = g.width;
    const int    H  = g.height;
    const float  l  = g.cellSize;
    const float  ks = std::min(1.0f, p.dissolvingRate * p.dt);
    const float  kd = std::min(1.0f, p.depositionRate * p.dt);
    const float  minTilt  = p.minTilt;
    const float  capacity = p.sedimentCapacity;
    const float  invMaxDepth = p.maxErosionDepth > 0.0f ? 1.0f / p.maxErosionDepth : 0.0f;
    const float  rockK = std::clamp(p.rockErodibility, 0.0f, 1.0f);
    float*       r  = g.r.data();
    const float* b  = g.b.data();
    const float* d  = g.d.data();
    const float* u  = g.u.data();
    const float* v  = g.v.data();
    float*       s  = g.s.data();
    float*       bn = bNext.data();

    const float invOneL = 1.0f / (1.0f * l);
    const float invTwoL = 1.0f / (2.0f * l);
    auto invSpacing = [&](int lo, int hi) {
        return hi - lo == 2 ? invTwoL : (hi > lo ? invOneL : 0.0f);
    };

    // Čita STARI teren susjeda (b); novi ide u bNext. s i r: samo vlastita ćelija.
#pragma omp parallel for schedule(runtime)
    for (int y = 0; y < H; ++y) {
        const int   yu   = y > 0 ? y - 1 : y;
        const int   yd   = y < H - 1 ? y + 1 : y;
        const float invY = invSpacing(yu, yd);

        for (int x = 0; x < W; ++x) {
            const int   xl   = x > 0 ? x - 1 : x;
            const int   xr   = x < W - 1 ? x + 1 : x;
            const float invX = invSpacing(xl, xr);

            const std::size_t i  = g.idx(x, y);
            const float       gx = (b[g.idx(xr, y)] - b[g.idx(xl, y)]) * invX;
            const float       gy = (b[g.idx(x, yd)] - b[g.idx(x, yu)]) * invY;

            const float grad2 = gx * gx + gy * gy;
            const float sinA  = std::max(minTilt, std::sqrt(grad2 / (1.0f + grad2)));
            const float speed = std::sqrt(u[i] * u[i] + v[i] * v[i]);
            const float lmax  = invMaxDepth > 0.0f ? std::min(1.0f, d[i] * invMaxDepth) : 1.0f;
            const float C     = capacity * sinA * speed * lmax;

            if (C > s[i]) {
                const float wanted = ks * (C - s[i]);
                const float rock   = std::min(r[i], b[i]);
                const float soil   = b[i] - rock;
                if (wanted < soil) {
                    bn[i] = b[i] - wanted;
                    s[i] += wanted;
                } else {
                    const float fromRock = (wanted - soil) * rockK;
                    const float rockNew  = rock - fromRock;
                    r[i]  = rockNew;
                    bn[i] = rockNew;
                    s[i] += soil + fromRock;
                }
            } else {
                const float amount = kd * (s[i] - C);
                bn[i] = b[i] + amount;
                s[i] -= amount;
            }
        }
    }

    std::swap(g.b, bNext);
}

void advectSediment(Grid& g, const Params& p, Field& sNext)
{
    const int    W     = g.width;
    const int    H     = g.height;
    const float  scale = p.dt / g.cellSize;
    const float  maxX  = static_cast<float>(W - 1);
    const float  maxY  = static_cast<float>(H - 1);
    const float* s     = g.s.data();
    const float* u     = g.u.data();
    const float* v     = g.v.data();
    float*       sn    = sNext.data();

    // Čita STARI s bilo gdje (gather po brzini); piše samo svoj sNext.
#pragma omp parallel for schedule(runtime)
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const std::size_t i = g.idx(x, y);

            const float fx = std::clamp(static_cast<float>(x) - u[i] * scale, 0.0f, maxX);
            const float fy = std::clamp(static_cast<float>(y) - v[i] * scale, 0.0f, maxY);

            const int   x0 = static_cast<int>(fx);
            const int   y0 = static_cast<int>(fy);
            const int   x1 = std::min(x0 + 1, W - 1);
            const int   y1 = std::min(y0 + 1, H - 1);
            const float tx = fx - static_cast<float>(x0);
            const float ty = fy - static_cast<float>(y0);

            const float s00 = s[g.idx(x0, y0)];
            const float s10 = s[g.idx(x1, y0)];
            const float s01 = s[g.idx(x0, y1)];
            const float s11 = s[g.idx(x1, y1)];

            const float top    = s00 + (s10 - s00) * tx;
            const float bottom = s01 + (s11 - s01) * tx;
            sn[i] = top + (bottom - top) * ty;
        }
    }

    std::swap(g.s, sNext);
}

void transportSedimentFlux(Grid& g, const Params& p, Field& sNext, Field& rate)
{
    const int    W        = g.width;
    const int    H        = g.height;
    const float  cellArea = g.cellSize * g.cellSize;
    const float  dt       = p.dt;
    const float* d        = g.d.data();
    const float* s        = g.s.data();
    const float* fL       = g.fL.data();
    const float* fR       = g.fR.data();
    const float* fT       = g.fT.data();
    const float* fB       = g.fB.data();
    float*       r        = rate.data();
    float*       sn       = sNext.data();

    constexpr float kMinOutVolume = 1e-20f;

    // Jedna paralelna regija, dvije petlje. Prolaz 2 čita r susjeda, pa svi
    // r moraju biti gotovi prije njega: to daje implicitna barijera na kraju
    // prvog `omp for` (zato tu NE smije stajati nowait).
#pragma omp parallel
    {
#pragma omp for schedule(runtime)
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const std::size_t i      = g.idx(x, y);
                const float       out    = fL[i] + fR[i] + fT[i] + fB[i];
                const float       outVol = out * dt;
                r[i] = outVol > kMinOutVolume ? dt / std::max(d[i] * cellArea, outVol) : 0.0f;
            }
        }
        // <- implicitna barijera

#pragma omp for schedule(runtime)
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const std::size_t i   = g.idx(x, y);
                const float       out = fL[i] + fR[i] + fT[i] + fB[i];

                float value = s[i] * std::max(0.0f, 1.0f - out * r[i]);
                if (x > 0)     value += s[i - 1] * fR[i - 1] * r[i - 1];
                if (x < W - 1) value += s[i + 1] * fL[i + 1] * r[i + 1];
                if (y > 0)     value += s[i - W] * fB[i - W] * r[i - W];
                if (y < H - 1) value += s[i + W] * fT[i + W] * r[i + W];
                sn[i] = value;
            }
        }
    }

    std::swap(g.s, sNext);
}

void evaporate(Grid& g, const Params& p)
{
    if (p.evaporationRate == 0.0f)
        return;
    const float       factor = std::max(0.0f, 1.0f - p.evaporationRate * p.dt);
    float*            d      = g.d.data();
    const int         W      = g.width;
    const int         H      = g.height;
#pragma omp parallel for schedule(runtime)
    for (int y = 0; y < H; ++y) {
        float* row = d + g.idx(0, y);
        for (int x = 0; x < W; ++x)
            row[x] *= factor;
    }
}

void thermalErosion(Grid& g, const Params& p, Field& bNext, Field& factorField)
{
    const thermal::Consts c = thermal::makeConsts(g.width, g.height, g.cellSize, p.talusAngleDeg,
                                                  p.thermalRate, p.dt);
    const int    W      = g.width;
    const int    H      = g.height;
    const float* b      = g.b.data();
    const float* rock   = g.r.data();
    float*       factor = factorField.data();
    float*       bn     = bNext.data();

    // Prolaz 2 čita factor SUSJEDA: implicitna barijera između petlji.
#pragma omp parallel
    {
#pragma omp for schedule(runtime)
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                factor[g.idx(x, y)] = thermal::factorAt(b, rock, x, y, c);

#pragma omp for schedule(runtime)
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                bn[g.idx(x, y)] = thermal::newHeightAt(b, rock, factor, x, y, c);
    }

    std::swap(g.b, bNext);
}

// ── Spojeni korak ───────────────────────────────────────────────────────────
//
// Zašto: mjerenje (p1.bench/results/omp.csv, micro_limits.txt) je pokazalo dvije
// stvari koje pojedinačni kerneli ne mogu zaobići:
//   1. Svaka tačka sinhronizacije (fork/join ili barijera) košta 8–48 µs
//      (libgomp na MinGW-u čeka preko OS semafora), a korak ih ima ~7.
//   2. RAM (~16 GB/s) zasiti već jedna nit, pa na velikim mrežama vrijeme
//      određuje broj prolazaka kroz memoriju, a ne broj niti.
//
// Zato jedna paralelna regija i samo 3 prolaza kroz mrežu, s 2 barijere
// (uz termalnu eroziju još 2 prolaza, D1 i D2, i 2 barijere):
//   A. voda: kiša + izvori, red po red      (fluks treba d SUSJEDA poslije kiše)
//      -- barijera --
//   B. fluks + udio sedimenta r po ćeliji   (r zavisi samo od vlastitog fluksa i d1)
//      -- barijera --                      (C čita fluks i r SUSJEDA)
//   C. transport sedimenta (prolaz 2) + nova voda i brzina + erozija +
//      isparavanje, sve za istu ćeliju zaredom. Ispravno jer u C niko ne
//      piše ono što susjedi čitaju: susjedi čitaju fluks, r, stari s (novi
//      ide u sNext) i stari teren b (novi ide u bNext).
//   (SL transport, ako je izabran, ostaje poseban prolaz poslije C: čita
//    sediment susjeda POSLIJE erozije.)
//
// Redoslijed float operacija po ćeliji je isti kao u seq (i izvori se dodaju
// poslije kiše, istim redom), pa je rezultat bit-identičan.

namespace {

/// Izvor vode presječen s mrežom, izračunat jednom prije paralelne regije.
struct SourceSpan {
    int   cx, cy, x0, x1, y0, y1;
    float r2, add;
};

/// Spojeni korak. rowFns == nullptr: prolazi B i C skalarno (kod ispod).
/// Inače red u B i C obrađuje SIMD funkcija iz rowFns (p1.src/RowKernels.h);
/// prolazi A i D (izvori, termalna erozija) i raspodjela po nitima su isti.
///
/// pipelined (samo uz rowFns): B i C se ne rade kao dva prolaza kroz cijelu
/// mrežu, nego svaka nit u svom bloku redova [y0, y1) radi B(y) pa odmah
/// C(y-1). C čita fluks, rate, b i d redova y-2..y, koje je B upravo napisao
/// ili pročitao, pa ih nalazi u cacheu (L2), a ne u RAM-u. Na velikim mrežama
/// je RAM usko grlo (p1.bench/results/simd_summary.csv), pa je ovo jedini način
/// da se dobije još. Ispravnost na granici blokova:
///   1. svaka nit prvo izračuna B za svoj prvi i zadnji red, pa barijera:
///      tada su B redova y0-1 i y1 (susjedni blokovi) gotovi prije nego što
///      ijedan C krene, a B(y0) i B(y1-1) su pročitali d susjednih redova
///      prije nego što ga susjedov C prepiše;
///   2. unutar bloka B(y) čita d redova y-1..y+1, a C je do tada napisao d
///      samo za redove <= y-2.
/// Raspodjela je uvijek statička (jednaki uzastopni blokovi); --schedule
/// nema uticaja. Rezultat je i dalje bit-identičan (iste operacije po ćeliji).
void fusedImpl(Grid& g, const Params& p, std::span<const WaterSource> sources, Field& bNext,
               Field& sNext, Field& rateField, FusedTimes& times, const rows::RowKernels* rowFns,
               bool pipelined)
{
    using Clock = std::chrono::steady_clock;
    auto msSince = [](Clock::time_point a, Clock::time_point b) {
        return std::chrono::duration<double, std::milli>(b - a).count();
    };

    const int   W        = g.width;
    const int   H        = g.height;
    const float l        = g.cellSize;
    const float cellArea = l * l;
    const float dt       = p.dt;

    const bool erosion   = p.erosionEnabled;
    const bool fluxTrans = erosion && p.sedimentTransport == SedimentTransport::Flux;
    const bool slTrans   = erosion && p.sedimentTransport == SedimentTransport::SemiLagrangian;

    // A: kiša i izvori
    const bool  rain    = p.rainRate != 0.0f;
    const float rainAdd = p.dt * p.rainRate;
    std::vector<SourceSpan> spans;
    spans.reserve(sources.size());
    for (const WaterSource& src : sources) {
        const int r = static_cast<int>(src.radius) + 1;
        spans.push_back({src.x, src.y, std::max(0, src.x - r), std::min(W - 1, src.x + r),
                         std::max(0, src.y - r), std::min(H - 1, src.y + r),
                         src.radius * src.radius, p.dt * src.rate});
    }
    const bool addWater = rain || !spans.empty();

    // B: fluks
    const float k = p.dt * p.pipeArea * p.gravity / l;
    const float keep = std::max(0.0f, 1.0f - p.fluxDamping * p.dt); // prigušenje, p1.src/PipeFlux.h
    constexpr float kMinOutVolume = 1e-20f; // isto kao transportSedimentFlux

    // C: voda + erozija + isparavanje
    const float invCellArea = 1.0f / (l * l);
    const float minDepth    = p.minDepthForVelocity;
    const float froude      = p.maxFroude;
    const float gravity     = p.gravity;
    const float ks          = std::min(1.0f, p.dissolvingRate * p.dt);
    const float kd          = std::min(1.0f, p.depositionRate * p.dt);
    const float minTilt     = p.minTilt;
    const float capacity    = p.sedimentCapacity;
    const float invMaxDepth = p.maxErosionDepth > 0.0f ? 1.0f / p.maxErosionDepth : 0.0f;
    const float rockK       = std::clamp(p.rockErodibility, 0.0f, 1.0f);
    const bool  evaporate   = p.evaporationRate != 0.0f;

    // D: termalna erozija (odronjavanje), poslije erozije. Čita teren
    // SUSJEDA poslije C, pa ide iza barijere; factor koristi bafer rate
    // (u C je pročitan do kraja). Teren poslije C je u bNext (uz eroziju)
    // ili u b; D piše u drugi od ta dva bafera.
    const bool thermalOn = p.thermalEnabled;
    const thermal::Consts tc =
        thermal::makeConsts(W, H, l, p.talusAngleDeg, p.thermalRate, p.dt);
    const float evapFactor  = std::max(0.0f, 1.0f - p.evaporationRate * p.dt);
    const float invOneL     = 1.0f / (1.0f * l);
    const float invTwoL     = 1.0f / (2.0f * l);
    auto invSpacing = [&](int lo, int hi) {
        return hi - lo == 2 ? invTwoL : (hi > lo ? invOneL : 0.0f);
    };

    float*       b    = g.b.data();
    float*       d    = g.d.data();
    float*       s    = g.s.data();
    float*       rock = g.r.data();
    float*       u    = g.u.data();
    float*       v    = g.v.data();
    float*       fL   = g.fL.data();
    float*       fR   = g.fR.data();
    float*       fT   = g.fT.data();
    float*       fB   = g.fB.data();
    float*       bn   = bNext.data();
    float*       sn   = sNext.data();
    float*       rate = rateField.data();

    // Za SIMD redove: isti pokazivači i konstante, u jednoj strukturi.
    const rows::StepCtx ctx =
        rowFns ? rows::makeStepCtx(g, p, bn, sn, rate) : rows::StepCtx{};

    const auto t0 = Clock::now();
    Clock::time_point tA = t0, tB = t0;

#pragma omp parallel
    {
        // ── A: kiša + izvori ────────────────────────────────────────────────
        if (addWater) {
#pragma omp for schedule(runtime)
            for (int y = 0; y < H; ++y) {
                float* row = d + g.idx(0, y);
                if (rain)
                    for (int x = 0; x < W; ++x)
                        row[x] += rainAdd;
                // Izvori istim redom kao seq::addWater (poslije kiše).
                for (const SourceSpan& sp : spans) {
                    if (y < sp.y0 || y > sp.y1)
                        continue;
                    const float dy = static_cast<float>(y - sp.cy);
                    for (int x = sp.x0; x <= sp.x1; ++x) {
                        const float dx = static_cast<float>(x - sp.cx);
                        if (dx * dx + dy * dy <= sp.r2)
                            row[x] += sp.add;
                    }
                }
            }
            // <- implicitna barijera
        }
#ifdef PRS_HAS_OPENMP
        if (omp_get_thread_num() == 0)
#endif
            tA = Clock::now();

        if (pipelined && rowFns) {
            // ── B + C protočno, kroz cache (vidi opis funkcije) ─────────────
#ifdef PRS_HAS_OPENMP
            const int nt  = omp_get_num_threads();
            const int tid = omp_get_thread_num();
#else
            const int nt  = 1;
            const int tid = 0;
#endif
            const int y0 = static_cast<int>(static_cast<long long>(H) * tid / nt);
            const int y1 = static_cast<int>(static_cast<long long>(H) * (tid + 1) / nt);
            if (y0 < y1) {
                rowFns->fluxRate(ctx, y0);
                if (y1 - 1 > y0)
                    rowFns->fluxRate(ctx, y1 - 1);
            }
#pragma omp barrier
#ifdef PRS_HAS_OPENMP
            if (tid == 0)
#endif
                tB = Clock::now();
            for (int y = y0 + 1; y < y1; ++y) {
                if (y < y1 - 1)
                    rowFns->fluxRate(ctx, y); // y1-1 je već gotov (korak 1)
                rowFns->combined(ctx, y - 1);
            }
            if (y0 < y1)
                rowFns->combined(ctx, y1 - 1);
#pragma omp barrier
        } else {
            // ── B: fluks + udio sedimenta ───────────────────────────────────────
#pragma omp for schedule(runtime)
            for (int y = 0; y < H; ++y) {
                if (rowFns) {
                    rowFns->fluxRate(ctx, y);
                    continue;
                }
                for (int x = 0; x < W; ++x) {
                    const std::size_t i = g.idx(x, y);
                    const float       h = b[i] + d[i];

                    float l_ = 0.0f, r_ = 0.0f, t_ = 0.0f, b_ = 0.0f;
                    if (x > 0)     l_ = pipe::newFlux(fL[i], k * (h - (b[i - 1] + d[i - 1])), keep);
                    if (x < W - 1) r_ = pipe::newFlux(fR[i], k * (h - (b[i + 1] + d[i + 1])), keep);
                    if (y > 0)     t_ = pipe::newFlux(fT[i], k * (h - (b[i - W] + d[i - W])), keep);
                    if (y < H - 1) b_ = pipe::newFlux(fB[i], k * (h - (b[i + W] + d[i + W])), keep);

                    const float sum = l_ + r_ + t_ + b_;
                    if (sum > 0.0f) {
                        const float K = std::min(1.0f, d[i] * cellArea / (sum * dt));
                        l_ *= K;
                        r_ *= K;
                        t_ *= K;
                        b_ *= K;
                    }

                    fL[i] = l_;
                    fR[i] = r_;
                    fT[i] = t_;
                    fB[i] = b_;

                    if (fluxTrans) {
                        // = transportSedimentFlux, prolaz 1 (d[i] je još d1)
                        const float out    = l_ + r_ + t_ + b_;
                        const float outVol = out * dt;
                        rate[i] = outVol > kMinOutVolume ? dt / std::max(d[i] * cellArea, outVol) : 0.0f;
                    }
                }
            }
            // <- implicitna barijera
#ifdef PRS_HAS_OPENMP
            if (omp_get_thread_num() == 0)
#endif
                tB = Clock::now();

            // ── C: transport + voda + erozija + isparavanje ─────────────────────
#pragma omp for schedule(runtime)
            for (int y = 0; y < H; ++y) {
                if (rowFns) {
                    rowFns->combined(ctx, y);
                    continue;
                }
                const int   yu   = y > 0 ? y - 1 : y;
                const int   yd   = y < H - 1 ? y + 1 : y;
                const float invY = invSpacing(yu, yd);

                for (int x = 0; x < W; ++x) {
                    const std::size_t i = g.idx(x, y);

                    // Transport sedimenta, prolaz 2 (čita STARI s susjeda).
                    float sCur = s[i];
                    if (fluxTrans) {
                        const float out = fL[i] + fR[i] + fT[i] + fB[i];
                        float value = s[i] * std::max(0.0f, 1.0f - out * rate[i]);
                        if (x > 0)     value += s[i - 1] * fR[i - 1] * rate[i - 1];
                        if (x < W - 1) value += s[i + 1] * fL[i + 1] * rate[i + 1];
                        if (y > 0)     value += s[i - W] * fB[i - W] * rate[i - W];
                        if (y < H - 1) value += s[i + W] * fT[i + W] * rate[i + W];
                        sCur = value;
                    }

                    // Nova voda i brzina (= updateWaterAndVelocity).
                    const float inL = x > 0     ? fR[i - 1] : 0.0f;
                    const float inR = x < W - 1 ? fL[i + 1] : 0.0f;
                    const float inT = y > 0     ? fB[i - W] : 0.0f;
                    const float inB = y < H - 1 ? fT[i + W] : 0.0f;

                    const float inflow  = inL + inR + inT + inB;
                    const float outflow = fL[i] + fR[i] + fT[i] + fB[i];

                    const float d1 = d[i];
                    const float d2 = std::max(0.0f, d1 + dt * (inflow - outflow) * invCellArea);

                    const float dWX  = 0.5f * (inL - fL[i] + fR[i] - inR);
                    const float dWY  = 0.5f * (inT - fT[i] + fB[i] - inB);
                    const float dBar = 0.5f * (d1 + d2);

                    const float inv = dBar > minDepth ? 1.0f / (l * std::max(dBar, minDepth)) : 0.0f;
                    float       ui  = dWX * inv;
                    float       vi  = dWY * inv;
                    pipe::limitVelocity(ui, vi, dBar, froude, gravity);
                    u[i] = ui;
                    v[i] = vi;

                    // Erozija i depozicija (= erodeDeposit, čita STARI b susjeda).
                    if (erosion) {
                        const int   xl   = x > 0 ? x - 1 : x;
                        const int   xr   = x < W - 1 ? x + 1 : x;
                        const float invX = invSpacing(xl, xr);

                        const float gx = (b[g.idx(xr, y)] - b[g.idx(xl, y)]) * invX;
                        const float gy = (b[g.idx(x, yd)] - b[g.idx(x, yu)]) * invY;

                        const float grad2 = gx * gx + gy * gy;
                        const float sinA  = std::max(minTilt, std::sqrt(grad2 / (1.0f + grad2)));
                        const float speed = std::sqrt(ui * ui + vi * vi);
                        const float lmax  = invMaxDepth > 0.0f ? std::min(1.0f, d2 * invMaxDepth) : 1.0f;
                        const float C     = capacity * sinA * speed * lmax;

                        if (C > sCur) {
                            const float wanted = ks * (C - sCur);
                            const float rk     = std::min(rock[i], b[i]);
                            const float soil   = b[i] - rk;
                            if (wanted < soil) {
                                bn[i] = b[i] - wanted;
                                sCur += wanted;
                            } else {
                                const float fromRock = (wanted - soil) * rockK;
                                const float rockNew  = rk - fromRock;
                                rock[i] = rockNew;
                                bn[i]   = rockNew;
                                sCur += soil + fromRock;
                            }
                        } else {
                            const float amount = kd * (sCur - C);
                            bn[i] = b[i] + amount;
                            sCur -= amount;
                        }
                    }

                    // Isparavanje (= evaporate).
                    d[i] = evaporate ? d2 * evapFactor : d2;

                    if (fluxTrans)
                        sn[i] = sCur;      // susjedi još čitaju stari s
                    else if (erosion)
                        s[i] = sCur;       // bez transporta: samo vlastita ćelija
                }
            }
            // <- implicitna barijera
        }

        // ── D: termalna erozija ─────────────────────────────────────────────
        if (thermalOn) {
            const float* cur = erosion ? bn : b; // teren poslije C
            float*       dst = erosion ? b : bn; // stari b više niko ne čita
#pragma omp for schedule(runtime)
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x)
                    rate[g.idx(x, y)] = thermal::factorAt(cur, rock, x, y, tc);
            // <- implicitna barijera (D2 čita factor susjeda)
#pragma omp for schedule(runtime)
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x)
                    dst[g.idx(x, y)] = thermal::newHeightAt(cur, rock, rate, x, y, tc);
        }
        // <- implicitna barijera + kraj regije
    }
    // Konačni teren je u bNext ako ga je napisao tačno jedan od C (erozija)
    // i D (termalna erozija); ako oba, D ga je vratio u b.
    if (erosion != thermalOn)
        std::swap(g.b, bNext);
    if (fluxTrans)
        std::swap(g.s, sNext);
    const auto tC = Clock::now();

    if (slTrans)
        advectSediment(g, p, sNext); // treba s SUSJEDA poslije erozije
    const auto tD = slTrans ? Clock::now() : tC;

    times.addWater += msSince(t0, tA);
    times.flux     += msSince(tA, tB);
    times.combined += msSince(tB, tC);
    times.advect   += msSince(tC, tD);
}

} // namespace

void stepFused(Grid& g, const Params& p, std::span<const WaterSource> sources, Field& bNext,
               Field& sNext, Field& rateField, FusedTimes& times)
{
    fusedImpl(g, p, sources, bNext, sNext, rateField, times, nullptr, false);
}

bool stepFusedSimd(Grid& g, const Params& p, std::span<const WaterSource> sources, Field& bNext,
                   Field& sNext, Field& rateField, RowSimd kind, FusedTimes& times, bool pipelined)
{
    const rows::RowKernels* rowFns = nullptr;
    if (kind == RowSimd::Avx2) {
#ifdef PRS_HAS_AVX2
        if (cpu::avx2Available())
            rowFns = &avx2::rowKernels();
#endif
    } else if (cpu::simdKernelsUsable()) {
        rowFns = &simd::rowKernels();
    }
    fusedImpl(g, p, sources, bNext, sNext, rateField, times, rowFns, pipelined);
    return rowFns != nullptr;
}

} // namespace erosion::omp
