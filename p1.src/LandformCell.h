#pragma once

// Matematika generatora oblika reljefa po jednoj ćeliji (erosion/Landform.h).
//
// Ovaj header uključuju i skalarna verzija (Landform.cpp, običan x86-64) i
// SIMD verzija (LandformSimd.cpp, -mavx2 -fno-trapping-math, `#pragma omp
// simd`). Zato je sve ovdje:
//   * static + always_inline: svaki fajl dobije svoju kopiju (nema dijeljenih
//     COMDAT funkcija koje bi linker mogao uzeti iz AVX2 fajla i pozvati na
//     procesoru bez AVX2), a SIMD petlja vidi cijelo tijelo i vektorizuje ga;
//   * bez grananja: izbor između dvije izračunate vrijednosti ide preko
//     bitovne maske (lfSelectMask), broj oktava je konstanta pa se petlje
//     odmotaju;
//   * bez tabela (gradijent se bira bitovima hash-a, ne indeksom u niz) i
//     bez std::floor/std::min (vlastiti floor preko int konverzije radi i na
//     SSE2, a min/max imaju fiksan redoslijed operanada).
// Iste operacije istim redom => skalarno i SIMD daju bit-identičan rezultat.

#include <bit>
#include <cmath>
#include <cstdint>

#if defined(__GNUC__) || defined(__clang__)
#define PRS_LF_INLINE static inline __attribute__((always_inline))
#else
#define PRS_LF_INLINE static inline
#endif

namespace erosion::landform {

/// Vrijednosti izvedene iz LandformSettings, izračunate jednom po pozivu.
struct Consts {
    float coordScale;     ///< x * coordScale = koordinata šuma (1/(max(W,H)-1) * frekvencija)
    float persistence;    ///< fBm persistence (hrapavost)
    float warpAmp;        ///< pomak domain warp-a u jedinicama šuma
    float mountT0;        ///< prag maske planina
    float mountHeight;    ///< visina grebena planina
    float plainT0;        ///< prag maske ravnica
    float plainOn;        ///< 0 ako su ravnice isključene, inače 1
    float valleyInvWidth; ///< 1 / širina doline (u vrijednosti šuma)
    float valleyDepth;    ///< dubina doline
    int32_t karstThresh;  ///< uvala postoji ako je 24-bitni hash < karstThresh (vjerovatnoća * 2^24)
    float karstDepth;     ///< dubina uvale
    float heightScale;    ///< izlaz = h * heightScale
    uint32_t seedWarpX, seedWarpY, seedBase, seedMount, seedPlain, seedPlainLevel,
             seedRidge, seedValley, seedKarst;
};

/// mask ? a : b, bez grananja: maska 0 ili 0xFFFFFFFF bira bitove (tačna
/// vrijednost a ili b, kao ternarni operator). GCC ternarne izraze u ovako
/// velikoj petlji ostavi kao skokove ("unsupported control flow"), a ovo je
/// čista cjelobrojna aritmetika koja se uvijek vektorizuje.
PRS_LF_INLINE float lfSelectMask(uint32_t mask, float a, float b)
{
    return std::bit_cast<float>((std::bit_cast<uint32_t>(a) & mask) | (std::bit_cast<uint32_t>(b) & ~mask));
}

/// Maska od bita k: 0xFFFFFFFF ako je bit k od h postavljen, inače 0.
/// Bit se pomjeri na mjesto predznaka, pa aritmetički pomak >> 31 (ne
/// `0 - ((h >> k) & 1)`: to GCC prepozna kao bool, a bool od jednog bita ne
/// zna vektorizovati).
template <int K>
PRS_LF_INLINE uint32_t lfBitMask(uint32_t h)
{
    return static_cast<uint32_t>(static_cast<int32_t>(h << (31 - K)) >> 31);
}

PRS_LF_INLINE float lfMin(float a, float b) { return b < a ? b : a; }
PRS_LF_INLINE float lfMax(float a, float b) { return a < b ? b : a; }
PRS_LF_INLINE float lfClamp01(float x) { return lfMin(lfMax(x, 0.0f), 1.0f); }
PRS_LF_INLINE float lfLerp(float a, float b, float t) { return a + (b - a) * t; }

/// smoothstep(e0, e1, x) s unaprijed izračunatim 1 / (e1 - e0).
PRS_LF_INLINE float lfSmooth(float e0, float invWidth, float x)
{
    const float t = lfClamp01((x - e0) * invWidth);
    return t * t * (3.0f - 2.0f * t);
}

/// Hash (x, y, seed) -> 32 bita; samo množenja, xor i pomaci (vektorizuje se).
PRS_LF_INLINE uint32_t lfHash(int32_t x, int32_t y, uint32_t seed)
{
    uint32_t h = seed ^ (static_cast<uint32_t>(x) * 0x8DA6B343u) ^ (static_cast<uint32_t>(y) * 0xD8163841u);
    h ^= h >> 16;
    h *= 0x7FEB352Du;
    h ^= h >> 15;
    h *= 0x846CA68Bu;
    h ^= h >> 16;
    return h;
}

/// Gornja 24 bita hash-a kao float u [0, 1).
PRS_LF_INLINE float lfUnit(uint32_t h)
{
    return static_cast<float>(static_cast<int32_t>(h >> 8)) * (1.0f / 16777216.0f);
}

/// floor(x) za |x| < 2^31 (osim x = -0.0): konverzija u int ide prema nuli,
/// pa se za negativne ne-cijele brojeve oduzme 1. Isto kao std::floor, ali
/// bez SSE4.1 (roundps) i bez poređenja, pa se vektorizuje i u SSE2 buildu.
PRS_LF_INLINE int32_t lfFloor(float x)
{
    const int32_t i = static_cast<int32_t>(x);
    // x - i < 0 (konverzija je zaokružila naviše) => bit predznaka => -1.
    return i + (std::bit_cast<int32_t>(x - static_cast<float>(i)) >> 31);
}

/// Skalarni proizvod s jednim od 8 gradijenata (4 ose, 4 dijagonale),
/// izabranim bitovima hash-a: bit 0/1 predznak x/y, bit 2 dijagonala,
/// bit 3 koja osa.
PRS_LF_INLINE float lfGradDot(uint32_t h, float dx, float dy)
{
    // Promjena predznaka = xor bita predznaka (tačno kao -dx).
    const float sx   = std::bit_cast<float>(std::bit_cast<uint32_t>(dx) ^ ((h & 1u) << 31));
    const float sy   = std::bit_cast<float>(std::bit_cast<uint32_t>(dy) ^ ((h & 2u) << 30));
    const float axis = lfSelectMask(lfBitMask<3>(h), sx, sy);
    const float diag = (sx + sy) * 0.70710678f;
    return lfSelectMask(lfBitMask<2>(h), diag, axis);
}

/// Gradient šum, približno u [-1, 1]. Quintic fade (Perlin 2002).
PRS_LF_INLINE float lfNoise(float x, float y, uint32_t seed)
{
    const int32_t ix = lfFloor(x);
    const int32_t iy = lfFloor(y);
    const float   dx = x - static_cast<float>(ix);
    const float   dy = y - static_cast<float>(iy);

    const float n00 = lfGradDot(lfHash(ix,     iy,     seed), dx,        dy);
    const float n10 = lfGradDot(lfHash(ix + 1, iy,     seed), dx - 1.0f, dy);
    const float n01 = lfGradDot(lfHash(ix,     iy + 1, seed), dx,        dy - 1.0f);
    const float n11 = lfGradDot(lfHash(ix + 1, iy + 1, seed), dx - 1.0f, dy - 1.0f);

    const float sx = dx * dx * dx * (dx * (dx * 6.0f - 15.0f) + 10.0f);
    const float sy = dy * dy * dy * (dy * (dy * 6.0f - 15.0f) + 10.0f);
    return lfLerp(lfLerp(n00, n10, sx), lfLerp(n01, n11, sx), sy) * 1.41421356f;
}

/// fBm s N oktava, normalizovan zbirom amplituda (približno [-1, 1]).
/// Lakunarnost 2.03 (ne tačno 2) da se rešetke oktava ne poklapaju.
template <int N>
PRS_LF_INLINE float lfFbm(float x, float y, uint32_t seed, float persistence)
{
    float sum = 0.0f, amp = 1.0f, norm = 0.0f;
#pragma GCC unroll 8
    for (int o = 0; o < N; ++o) {
        sum  += amp * lfNoise(x, y, seed + static_cast<uint32_t>(o) * 0x9E3779B9u);
        norm += amp;
        amp  *= persistence;
        x *= 2.03f;
        y *= 2.03f;
    }
    return sum / norm;
}

/// Ridged multifractal (Musgrave): (1 - |šum|)^2, a svaka oktava je
/// otežana prethodnom, pa se detalji gomilaju na grebenima. U [0, 1].
template <int N>
PRS_LF_INLINE float lfRidged(float x, float y, uint32_t seed, float persistence)
{
    float sum = 0.0f, amp = 1.0f, norm = 0.0f, weight = 1.0f;
#pragma GCC unroll 8
    for (int o = 0; o < N; ++o) {
        float n = 1.0f - std::fabs(lfNoise(x, y, seed + static_cast<uint32_t>(o) * 0x9E3779B9u));
        n = n * n * weight;
        weight = lfClamp01(n * 2.0f);
        sum  += amp * n;
        norm += amp;
        amp  *= persistence;
        x *= 2.03f;
        y *= 2.03f;
    }
    return sum / norm;
}

/// Kraške uvale: Worley mreža, u svakoj jediničnoj ćeliji (s vjerovatnoćom
/// thresh / 2^24) jedna okrugla udubina slučajnog poluprečnika. Vraća dubinu udubine
/// u [0, 1]: 1 na ravnom dnu (unutar pola poluprečnika), 0 izvan.
PRS_LF_INLINE float lfKarst(float x, float y, uint32_t seed, int32_t thresh)
{
    const int32_t ix = lfFloor(x);
    const int32_t iy = lfFloor(y);
    const float   fx = x - static_cast<float>(ix);
    const float   fy = y - static_cast<float>(iy);
    float best = 0.0f;
#pragma GCC unroll 3
    for (int j = -1; j <= 1; ++j) {
#pragma GCC unroll 3
        for (int i = -1; i <= 1; ++i) {
            const uint32_t h = lfHash(ix + i, iy + j, seed);
            // Centar uvale u [0.15, 0.85] ćelije, da susjedne ne srastu.
            const float cx = static_cast<float>(i) + 0.15f + 0.7f * lfUnit(h) - fx;
            const float cy = static_cast<float>(j) + 0.15f + 0.7f * lfUnit(h * 0x2C1B3C6Du) - fy;
            const float radius  = 0.28f + 0.2f * lfUnit(h * 0x297A2D39u);
            // Maska 0xFFFFFFFF ako uvala postoji: (r - thresh) < 0 za r < thresh,
            // a aritmetički pomak >> 31 od bita predznaka napravi masku (bez poređenja).
            const int32_t  r       = static_cast<int32_t>((h * 0x9E3779B9u) >> 8);
            const uint32_t present = static_cast<uint32_t>((r - thresh) >> 31);
            const float d = std::sqrt(cx * cx + cy * cy) / radius;
            const float bowl = lfSelectMask(present, 1.0f - lfSmooth(0.5f, 1.0f / 0.5f, d), 0.0f);
            best = lfMax(best, bowl);
        }
    }
    return best;
}

/// Meko ograničenje na [0, 1]: ispod 0.08 i iznad 0.8 se visina sabija
/// (racionalna funkcija), pa vrhovi i dna ne budu odsječeni u ravan plato.
PRS_LF_INLINE float lfSoftRange(float h)
{
    const float hi = lfMax(h - 0.8f, 0.0f);
    h = h - hi + hi / (1.0f + 5.0f * hi);
    const float lo = lfMax(0.08f - h, 0.0f);
    h = h + lo - lo / (1.0f + 12.5f * lo);
    return lfClamp01(h);
}

/// Normalizovana visina [0, 1] u tački šuma (u, v) = (x, y) * coordScale.
PRS_LF_INLINE float lfCell(float u, float v, const Consts& c)
{
    // Domain warp: koordinate se pomjere niskofrekventnim šumom, pa oblici
    // nisu okrugle mrlje nego izvijeni grebeni i doline.
    const float wx = u + c.warpAmp * lfFbm<3>(u * 0.5f + 3.1f, v * 0.5f + 7.7f, c.seedWarpX, 0.5f);
    const float wy = v + c.warpAmp * lfFbm<3>(u * 0.5f + 11.4f, v * 0.5f + 1.9f, c.seedWarpY, 0.5f);

    // Regije: gdje su planine, a gdje ravnice (niska frekvencija, ~[0, 1]).
    const float mountN = 0.5f + 0.9f * lfFbm<3>(wx * 0.45f, wy * 0.45f, c.seedMount, 0.5f);
    const float plainN = 0.5f + 0.9f * lfFbm<3>(wx * 0.45f + 5.3f, wy * 0.45f + 2.6f, c.seedPlain, 0.5f);
    const float plainMask = lfSmooth(c.plainT0, 1.0f / 0.22f, plainN) * c.plainOn;
    const float mountMask = lfSmooth(c.mountT0, 1.0f / 0.30f, mountN) * (1.0f - plainMask);

    // Osnova: blaga brda.
    float h = 0.36f + 0.42f * lfFbm<5>(wx, wy, c.seedBase, c.persistence);

    // Planine: oštri grebeni (ridged), samo unutar maske.
    const float ridge = lfRidged<5>(wx * 1.4f + 1.7f, wy * 1.4f + 4.2f, c.seedRidge, c.persistence);
    h += mountMask * c.mountHeight * ridge;

    // Ravnice: visina se povuče prema niskom nivou i spljošti (ostane 12 % reljefa).
    const float plainLevel = 0.2f + 0.06f * lfFbm<2>(wx * 0.3f, wy * 0.3f, c.seedPlainLevel, 0.5f);
    h = lfLerp(h, plainLevel + (h - plainLevel) * 0.12f, plainMask);

    // Doline: gdje je šum blizu nule (|n| malo) nastaje vijugava linija;
    // smoothstep daje dolinu s blagim stranama, dublju u višem terenu, da
    // prosiječe i planine.
    const float valleyN = lfFbm<2>(wx * 0.6f + 2.3f, wy * 0.6f + 9.1f, c.seedValley, 0.5f);
    const float valley  = 1.0f - lfSmooth(0.0f, c.valleyInvWidth, std::fabs(valleyN));
    h -= c.valleyDepth * valley * (0.2f + h);

    // Uvale: zatvorena udubljenja (voda u njima napravi jezero, sediment ravno dno).
    const float bowl = lfKarst(wx * 1.0f + 0.37f, wy * 1.0f + 0.61f, c.seedKarst, c.karstThresh);
    h -= c.karstDepth * bowl;

    return lfSoftRange(h);
}

} // namespace erosion::landform
