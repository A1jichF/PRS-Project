// SIMD red generatora oblika reljefa: ista matematika kao skalarni red
// (LandformCell.h), samo `#pragma omp simd` po ćelijama. Ćelije su potpuno
// nezavisne, pa se cijeli red vektorizuje (8 ćelija po AVX2 instrukciji).

#include "LandformRows.h"

namespace erosion::landform {

void rowSimd(float* out, int y, int width, const Consts& cref)
{
    // Lokalna kopija: inače kompajler mora pretpostaviti da upis u out[x]
    // (float) može promijeniti polja od c (isto float), pa ih čita u svakoj
    // iteraciji i petlja se ne vektorizuje ("latch block not empty").
    const Consts c = cref;
    const float v  = static_cast<float>(y) * c.coordScale;
    const float hs = c.heightScale;
#pragma omp simd
    for (int x = 0; x < width; ++x)
        out[x] = lfCell(static_cast<float>(x) * c.coordScale, v, c) * hs;
}

} // namespace erosion::landform
