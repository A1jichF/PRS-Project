// SIMD, korak 0: provjera AVX2 podrške. Kasniji koraci ovdje dodaju testove
// da su SIMD kerneli bit-identični sekvencijalnoj verziji.

#include "TestFramework.h"

#include "erosion/Cpu.h"

using namespace erosion;

TEST(simd_avx2_detekcija)
{
    // Dostupno samo ako je i prevedeno i podržano od procesora.
    CHECK(cpu::avx2Available() == (cpu::avx2Compiled() && cpu::hasAvx2()));
    CHECK(cpu::simdName() == (cpu::avx2Available() ? "avx2" : "sse2"));
#ifdef PRS_HAS_AVX2
    CHECK(cpu::avx2Compiled());
#else
    CHECK(!cpu::avx2Compiled());
#endif
}
