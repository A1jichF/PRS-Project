#include "erosion/Grid.h"
#include "erosion/Kernels.h"
#include "erosion/Params.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

// OpenMP verzija kernela (namespace erosion::omp).
//
// Matematika po ćeliji je PREPISANA iz KernelsSeq.cpp bez ijedne izmjene;
// razlika su samo OpenMP direktive. Zašto je paralelizacija ispravna:
// svaka faza piše samo polja vlastite ćelije, a od susjeda čita samo polja
// koja se u toj fazi ne mijenjaju (ili su u drugom baferu, double buffering).
// Zato nema data race-a, a rezultat ne zavisi od broja niti ni od podjele
// posla: mora biti BIT-IDENTIČAN sekvencijalnom (tests/test_omp.cpp).
// Ako se mijenja formula u seq verziji, mora se isto promijeniti i ovdje.
//
// Podjela: po redovima mreže (petlja po y), schedule(static), tj. svaka nit
// dobije jedan uzastopni blok redova. Unutrašnja petlja po x ostaje ista,
// da je kasnije može vektorizovati SIMD. Granica između niti je granica
// reda, pa niti dijele samo keš linije na krajevima svojih blokova
// (zanemarivo false sharing).
//
// Bez OpenMP-a (PRS_ENABLE_OPENMP=OFF) direktive se ignorišu i ovo je
// obična sekvencijalna verzija.
namespace erosion::omp {

void addWater(Grid& g, const Params& p, std::span<const WaterSource> sources)
{
    if (p.rainRate != 0.0f) {
        const float       add = p.dt * p.rainRate;
        float*            d   = g.d.data();
        const std::size_t n   = g.cellCount();
#pragma omp parallel for schedule(static)
        for (std::size_t i = 0; i < n; ++i)
            d[i] += add;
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
    const float  dt       = p.dt;
    const float* b        = g.b.data();
    const float* d        = g.d.data();
    float*       fL       = g.fL.data();
    float*       fR       = g.fR.data();
    float*       fT       = g.fT.data();
    float*       fB       = g.fB.data();

    // Čita b, d susjeda (ovdje se ne mijenjaju) i svoj stari fluks; piše svoj fluks.
#pragma omp parallel for schedule(static)
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const std::size_t i = g.idx(x, y);
            const float       h = b[i] + d[i];

            float l_ = 0.0f, r_ = 0.0f, t_ = 0.0f, b_ = 0.0f;
            if (x > 0)     l_ = std::max(0.0f, fL[i] + k * (h - (b[i - 1] + d[i - 1])));
            if (x < W - 1) r_ = std::max(0.0f, fR[i] + k * (h - (b[i + 1] + d[i + 1])));
            if (y > 0)     t_ = std::max(0.0f, fT[i] + k * (h - (b[i - W] + d[i - W])));
            if (y < H - 1) b_ = std::max(0.0f, fB[i] + k * (h - (b[i + W] + d[i + W])));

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
    const float* fL          = g.fL.data();
    const float* fR          = g.fR.data();
    const float* fT          = g.fT.data();
    const float* fB          = g.fB.data();
    float*       d           = g.d.data();
    float*       u           = g.u.data();
    float*       v           = g.v.data();

    // Čita fluks susjeda (ovdje se ne mijenja); piše svoje d, u, v.
#pragma omp parallel for schedule(static)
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
            u[i] = dWX * inv;
            v[i] = dWY * inv;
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
#pragma omp parallel for schedule(static)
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
#pragma omp parallel for schedule(static)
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
    const std::size_t n   = g.cellCount();

    constexpr float kMinOutVolume = 1e-20f;

    // Jedna paralelna regija, dvije petlje. Prolaz 2 čita r susjeda, pa svi
    // r moraju biti gotovi prije njega: to daje implicitna barijera na kraju
    // prvog `omp for` (zato tu NE smije stajati nowait).
#pragma omp parallel
    {
#pragma omp for schedule(static)
        for (std::size_t i = 0; i < n; ++i) {
            const float out    = fL[i] + fR[i] + fT[i] + fB[i];
            const float outVol = out * dt;
            r[i] = outVol > kMinOutVolume ? dt / std::max(d[i] * cellArea, outVol) : 0.0f;
        }
        // <- implicitna barijera

#pragma omp for schedule(static)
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
    const std::size_t n      = g.cellCount();
#pragma omp parallel for schedule(static)
    for (std::size_t i = 0; i < n; ++i)
        d[i] *= factor;
}

} // namespace erosion::omp
