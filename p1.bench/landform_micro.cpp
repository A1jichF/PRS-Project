// landform_micro: zašto SIMD generator terena (LandformCell.h) s jednom niti
// daje ~2,5x, a ne 8x (AVX2 = 8 float-ova).
//
// Mjeri vrijeme po ćeliji za dijelove matematike jedne ćelije, skalarno
// (`#pragma GCC novector`) i SIMD (`#pragma omp simd`), u ISTOM fajlu
// prevedenom s -mavx2 (pa skalarna petlja koristi iste skalarne instrukcije
// kao Landform.cpp):
//   hash   lfHash: 3 množenja cijelih brojeva + xor/pomaci
//   noise  lfNoise: 4 hash-a, gradijenti (maske), quintic interpolacija
//   karst  lfKarst: Worley 3x3 (9 hash-eva, 9 sqrt i dijeljenja)
//   cell   lfCell: cijela ćelija (~25 šumova + uvale)
// Za svaku vrijednost uzima se najbolje od 7 ponavljanja.
//
// Pokretanje (Release build, vezati za P-jezgro):
//   cmd /c start "" /b /wait /affinity 1 build\landform_micro.exe

#include "../p1.src/LandformCell.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace erosion::landform;

namespace {

using Clock = std::chrono::steady_clock;

constexpr int kW = 1024; // ćelija po redu (stane u L1/L2 s izlazom)
constexpr int kRows = 64;

Consts makeConsts()
{
    // Iste vrijednosti kao zadani slajderi (Landform.cpp, makeConsts), uvale 0.5.
    Consts c{};
    c.coordScale = 4.75f / 1023.0f;
    c.persistence = 0.44f;
    c.warpAmp = 0.3f;
    c.mountT0 = 0.375f;
    c.mountHeight = 0.475f;
    c.plainT0 = 0.67f;
    c.plainOn = 1.0f;
    c.valleyInvWidth = 1.0f / 0.1f;
    c.valleyDepth = 0.14f;
    c.karstThresh = static_cast<int32_t>(0.375f * 16777216.0f);
    c.karstDepth = 0.12f;
    c.heightScale = 80.0f;
    c.seedWarpX = 1; c.seedWarpY = 2; c.seedBase = 3; c.seedMount = 4; c.seedPlain = 5;
    c.seedPlainLevel = 6; c.seedRidge = 7; c.seedValley = 8; c.seedKarst = 9;
    return c;
}

// Svaka funkcija: jedan red od kW ćelija; S = skalarno, V = SIMD.
#define ROW_PAIR(NAME, EXPR)                                                     \
    __attribute__((noinline)) void NAME##S(float* out, int y, const Consts& cr)  \
    {                                                                            \
        const Consts c = cr;                                                     \
        const float v = static_cast<float>(y) * c.coordScale;                    \
        _Pragma("GCC novector") for (int x = 0; x < kW; ++x)                     \
        {                                                                        \
            const float u = static_cast<float>(x) * c.coordScale;                \
            out[x] = (EXPR);                                                     \
        }                                                                        \
    }                                                                            \
    __attribute__((noinline)) void NAME##V(float* out, int y, const Consts& cr)  \
    {                                                                            \
        const Consts c = cr;                                                     \
        const float v = static_cast<float>(y) * c.coordScale;                    \
        _Pragma("omp simd") for (int x = 0; x < kW; ++x)                         \
        {                                                                        \
            const float u = static_cast<float>(x) * c.coordScale;                \
            out[x] = (EXPR);                                                     \
        }                                                                        \
    }

ROW_PAIR(hash, static_cast<float>(static_cast<int32_t>(lfHash(lfFloor(u * 64.0f), lfFloor(v * 64.0f), c.seedBase) >> 8)))
ROW_PAIR(noise, lfNoise(u * 8.0f, v * 8.0f, c.seedBase))
ROW_PAIR(karst, lfKarst(u * 4.0f, v * 4.0f, c.seedKarst, c.karstThresh))
ROW_PAIR(cell, lfCell(u, v, c))

using RowFn = void (*)(float*, int, const Consts&);

double nsPerCell(RowFn fn, std::vector<float>& out, const Consts& c)
{
    double best = 1e30;
    for (int rep = 0; rep < 7; ++rep) {
        const auto t0 = Clock::now();
        for (int y = 0; y < kRows; ++y)
            fn(out.data() + static_cast<std::size_t>(y % 4) * kW, y, c);
        const double ns = std::chrono::duration<double, std::nano>(Clock::now() - t0).count();
        best = std::min(best, ns / (static_cast<double>(kW) * kRows));
    }
    return best;
}

} // namespace

int main()
{
    const Consts c = makeConsts();
    std::vector<float> a(4 * kW), b(4 * kW);
    struct Item { const char* name; RowFn s, v; };
    const Item items[] = {{"hash", hashS, hashV}, {"noise", noiseS, noiseV},
                          {"karst", karstS, karstV}, {"cell", cellS, cellV}};

    std::printf("Vrijeme po celiji, najbolje od 7 (1 nit; vezati za CPU 0):\n");
    std::printf("  %-6s %10s %10s %9s\n", "dio", "skalarno", "SIMD", "ubrzanje");
    for (const Item& it : items) {
        const double ts = nsPerCell(it.s, a, c);
        const double tv = nsPerCell(it.v, b, c);
        // Provjera: obje verzije daju iste bitove (inače mjerenje ne poredi isto).
        const bool same = std::equal(a.begin(), a.end(), b.begin(), [](float x, float y) {
            return std::memcmp(&x, &y, sizeof x) == 0;
        });
        std::printf("  %-6s %10.3f %10.3f %8.2fx%s\n", it.name, ts, tv, ts / tv, same ? "" : "  (RAZLICITO!)");
    }
    return 0;
}
