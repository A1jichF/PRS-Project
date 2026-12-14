#include "erosion/Landform.h"

#include "LandformRows.h"

#include "erosion/Cpu.h"
#include "erosion/Parallel.h"

#include <algorithm>
#include <stdexcept>

namespace erosion {

namespace {

float clamp01(float x) { return std::clamp(x, 0.0f, 1.0f); }

landform::Consts makeConsts(int width, int height, const LandformSettings& s)
{
    using landform::lfHash;
    const float size      = clamp01(s.featureSize);
    const float mountains = clamp01(s.mountains);
    const float plains    = clamp01(s.plains);
    const float valleys   = clamp01(s.valleys);
    const float karst     = clamp01(s.karst);
    const float rough     = clamp01(s.roughness);
    const float warp      = clamp01(s.warp);

    landform::Consts c{};
    // Broj osnovnih brda preko mape: 8 (sitno) .. 1.5 (krupno).
    const float freq   = 8.0f + (1.5f - 8.0f) * size;
    const int   extent = std::max(width, height) - 1;
    c.coordScale  = freq / static_cast<float>(extent > 0 ? extent : 1);
    c.persistence = 0.30f + 0.28f * rough;
    c.warpAmp     = 0.6f * warp;
    // Planine: prag maske od 0.85 (rijetko) do -0.1 (svuda), a visina
    // grebena raste s količinom; 0 => tačno bez planina (visina 0).
    c.mountT0     = 0.85f - 0.95f * mountains;
    c.mountHeight = mountains > 0.0f ? 0.30f + 0.35f * mountains : 0.0f;
    c.plainT0     = 1.0f - 1.1f * plains;
    c.plainOn     = plains > 0.0f ? 1.0f : 0.0f;
    c.valleyInvWidth = 1.0f / (0.06f + 0.10f * valleys);
    c.valleyDepth    = 0.35f * valleys;
    c.karstThresh = static_cast<int32_t>(0.75f * karst * 16777216.0f);
    c.karstDepth  = karst > 0.0f ? 0.06f + 0.12f * karst : 0.0f;
    c.heightScale = 1.0f; // postavlja generateLandform

    // Poseban seed za svaki sloj, da slojevi nisu korelisani.
    c.seedWarpX      = lfHash(1, 0, s.seed);
    c.seedWarpY      = lfHash(2, 0, s.seed);
    c.seedBase       = lfHash(3, 0, s.seed);
    c.seedMount      = lfHash(4, 0, s.seed);
    c.seedPlain      = lfHash(5, 0, s.seed);
    c.seedPlainLevel = lfHash(6, 0, s.seed);
    c.seedRidge      = lfHash(7, 0, s.seed);
    c.seedValley     = lfHash(8, 0, s.seed);
    c.seedKarst      = lfHash(9, 0, s.seed);
    return c;
}

void rowScalar(float* out, int y, int width, const landform::Consts& cref)
{
    const landform::Consts c = cref; // isto kao rowSimd

    const float v  = static_cast<float>(y) * c.coordScale;
    const float hs = c.heightScale;
    // Referenca mora ostati skalarna: matematika ćelije je bez grananja (zbog
    // SIMD-a), pa bi GCC -O3 ovu petlju sam vektorizovao sa SSE2 (4 ćelije), i
    // "skalarno" mjerenje bi zapravo bilo SSE2 (izmjereno: 2,3x brže).
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 14
#pragma GCC novector
#elif defined(__clang__)
#pragma clang loop vectorize(disable)
#endif
    for (int x = 0; x < width; ++x)
        out[x] = landform::lfCell(static_cast<float>(x) * c.coordScale, v, c) * hs;
}

} // namespace

bool landformSimdUsable()
{
    return cpu::simdKernelsUsable();
}

float landformHeight(int x, int y, int width, int height, const LandformSettings& s)
{
    const landform::Consts c = makeConsts(width, height, s);
    return landform::lfCell(static_cast<float>(x) * c.coordScale,
                            static_cast<float>(y) * c.coordScale, c);
}

void generateLandform(float* out, int width, int height, const LandformSettings& s,
                      float heightScale, const LandformExec& exec)
{
    if (out == nullptr || width < 1 || height < 1)
        throw std::invalid_argument("generateLandform: prazna mreža ili out == nullptr");

    landform::Consts c = makeConsts(width, height, s);
    c.heightScale = heightScale;

    using RowFn = void (*)(float*, int, int, const landform::Consts&);
    const RowFn row = exec.simd && landformSimdUsable() ? &landform::rowSimd : &rowScalar;

    if (exec.threads == 1 || !parallel::openmpEnabled()) {
        for (int y = 0; y < height; ++y)
            row(out + static_cast<std::size_t>(y) * width, y, width, c);
        return;
    }

    // Redovi su jednako skupi, ali P i E jezgra nisu jednako brza, pa
    // dynamic raspodjela (kao guided kod erozije) bolje uravnoteži niti.
    [[maybe_unused]] const int threads = exec.threads > 0 ? exec.threads : parallel::defaultThreads();
#pragma omp parallel for schedule(dynamic, 2) num_threads(threads)
    for (int y = 0; y < height; ++y)
        row(out + static_cast<std::size_t>(y) * width, y, width, c);
}

} // namespace erosion
