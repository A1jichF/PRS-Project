#pragma once

// Redovi generatora oblika reljefa: skalarni (Landform.cpp) i SIMD
// (LandformSimd.cpp, preveden s -mavx2 kad je PRS_ENABLE_AVX2 uključen).

#include "LandformCell.h"

namespace erosion::landform {

/// out[0..width) = visine reda y, `#pragma omp simd` po ćelijama.
/// Zvati samo kad je cpu::simdKernelsUsable().
void rowSimd(float* out, int y, int width, const Consts& c);

} // namespace erosion::landform
