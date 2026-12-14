#include "erosion/Cpu.h"

namespace erosion::cpu {

bool hasAvx2()
{
#if (defined(__GNUC__) || defined(__clang__)) && (defined(__x86_64__) || defined(__i386__))
    // __builtin_cpu_supports provjerava CPUID i XGETBV (da OS čuva YMM
    // registre). __builtin_cpu_init je potreban ako se ovo pozove prije
    // konstruktora libgcc-a (npr. iz statičkog inicijalizatora).
    __builtin_cpu_init();
    return __builtin_cpu_supports("avx2");
#else
    return false;
#endif
}

bool avx2Compiled()
{
#ifdef PRS_HAS_AVX2
    return true;
#else
    return false;
#endif
}

bool avx2Available()
{
    static const bool available = avx2Compiled() && hasAvx2();
    return available;
}

bool simdKernelsUsable()
{
    return !avx2Compiled() || avx2Available();
}

std::string_view simdName()
{
    return avx2Available() ? "avx2" : "sse2";
}

} // namespace erosion::cpu
