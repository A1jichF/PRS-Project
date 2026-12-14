#pragma once

// Termalna erozija (odronjavanje), matematika za jednu ćeliju.
//
// Interni header: koriste ga seq::thermalErosion, omp::thermalErosion i
// omp::stepFused, da formula postoji samo na jednom mjestu i da su sve
// verzije bit-identične.
//
// Dva prolaza (kao konzervativni transport sedimenta), bez konflikta pisanja:
//   1. factor_i = odneseno_i / Σ_k e_ik      (0 ako ništa ne klizi)
//        e_ik      = max(0, (b_i - b_k) - dist_k * tan(talus))   višak nagiba prema k
//        odneseno_i = min(tlo_i, Kt*dt * max_k(e_ik) / 2)          tlo = b - stijena
//   2. b_i' = b_i - Σ_k factor_i * e_ik + Σ_k factor_k * e_ki
// Susjed k dobija tačno ono što i šalje (isti izraz za e_ik u obje ćelije),
// pa se materijal čuva do greške zaokruživanja. Polovina najvećeg viška
// znači da se par ćelija najviše izjednači (nema prebacivanja preko).
//
// 8 susjeda (dijagonale na udaljenosti l·√2), a ne 4 kao kod vode: tako
// odronjavanje nema preferirani smjer mreže, pa ravna kanale i u x/y i
// dijagonalno.

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace erosion::thermal {

/// Konstante jednog koraka (iz Params i Grid), računaju se jednom.
struct Consts {
    int   W = 0, H = 0;
    float maxDrop[3][3] = {}; ///< dist_k * tan(talus) po pomaku (dy+1, dx+1)
    float kHalf = 0.0f;       ///< min(1, Kt*dt) / 2
};

inline Consts makeConsts(int W, int H, float cellSize, float talusAngleDeg, float thermalRate, float dt)
{
    Consts c;
    c.W = W;
    c.H = H;
    const float tanTalus = std::tan(talusAngleDeg * 3.14159265358979f / 180.0f);
    const float straight = cellSize * tanTalus;
    const float diagonal = cellSize * 1.41421356237f * tanTalus;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
            c.maxDrop[dy + 1][dx + 1] = (dx != 0 && dy != 0) ? diagonal : straight;
    c.kHalf = std::min(1.0f, thermalRate * dt) * 0.5f;
    return c;
}

/// Prolaz 1 za ćeliju (x, y): factor = odneseno / Σ višaka (0 ako ništa).
inline float factorAt(const float* b, const float* rock, int x, int y, const Consts& c)
{
    const std::size_t i  = static_cast<std::size_t>(y) * c.W + x;
    const float       bi = b[i];
    float sum = 0.0f, maxExcess = 0.0f;
    for (int dy = -1; dy <= 1; ++dy) {
        const int ny = y + dy;
        if (ny < 0 || ny >= c.H)
            continue;
        for (int dx = -1; dx <= 1; ++dx) {
            const int nx = x + dx;
            if ((dx == 0 && dy == 0) || nx < 0 || nx >= c.W)
                continue;
            const float e = (bi - b[static_cast<std::size_t>(ny) * c.W + nx]) - c.maxDrop[dy + 1][dx + 1];
            if (e > 0.0f) {
                sum += e;
                maxExcess = std::max(maxExcess, e);
            }
        }
    }
    if (sum <= 0.0f)
        return 0.0f;
    const float soil = bi - std::min(rock[i], bi); // stijena ne klizi
    const float out  = std::min(soil, c.kHalf * maxExcess);
    return out > 0.0f ? out / sum : 0.0f;
}

/// Prolaz 2 za ćeliju (x, y): nova visina terena.
inline float newHeightAt(const float* b, const float* rock, const float* factor, int x, int y,
                         const Consts& c)
{
    const std::size_t i  = static_cast<std::size_t>(y) * c.W + x;
    const float       bi = b[i];
    const float       fi = factor[i];
    float lost = 0.0f, gained = 0.0f;
    for (int dy = -1; dy <= 1; ++dy) {
        const int ny = y + dy;
        if (ny < 0 || ny >= c.H)
            continue;
        for (int dx = -1; dx <= 1; ++dx) {
            const int nx = x + dx;
            if ((dx == 0 && dy == 0) || nx < 0 || nx >= c.W)
                continue;
            const std::size_t j    = static_cast<std::size_t>(ny) * c.W + nx;
            const float       drop = c.maxDrop[dy + 1][dx + 1]; // simetrično: isto i za j -> i
            const float       eOut = (bi - b[j]) - drop;      // = e_ij
            const float       eIn  = (b[j] - bi) - drop;      // = e_ji, isti izraz kao u ćeliji j
            if (eOut > 0.0f)
                lost += fi * eOut;
            if (eIn > 0.0f)
                gained += factor[j] * eIn;
        }
    }
    // Zaokruživanje (lost ≈ tlo) ne smije spustiti teren ispod stijene.
    return std::max(bi - lost + gained, std::min(rock[i], bi));
}

} // namespace erosion::thermal
