#pragma once

// Šta procesor i biblioteka podržavaju od SIMD-a, na jednom mjestu (kao
// Parallel.h za OpenMP). AVX2 kerneli su u posebnim fajlovima prevedenim s
// -mavx2; ostatak biblioteke ostaje običan x86-64 (SSE2), pa DLL radi i na
// procesoru bez AVX2. Prije poziva AVX2 koda se zato provjerava avx2Available().

#include <string_view>

namespace erosion::cpu {

/// Da li procesor (i operativni sistem, koji mora čuvati YMM registre) podržava AVX2.
[[nodiscard]] bool hasAvx2();

/// Da li je biblioteka prevedena s AVX2 kernelima (CMake opcija PRS_ENABLE_AVX2).
[[nodiscard]] bool avx2Compiled();

/// hasAvx2() && avx2Compiled(): smiju li se pozvati AVX2 kerneli.
[[nodiscard]] bool avx2Available();

/// Smiju li se pozvati erosion::simd kerneli: prevedeni su s -mavx2 kad je
/// avx2Compiled(), pa tada treba i AVX2 procesor; inače su obični SSE2.
[[nodiscard]] bool simdKernelsUsable();

/// Za ispis: "avx2" ako je avx2Available(), inače "sse2".
[[nodiscard]] std::string_view simdName();

} // namespace erosion::cpu
