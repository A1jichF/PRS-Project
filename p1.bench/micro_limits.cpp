// micro_limits: granice mašine za OpenMP, nezavisno od simulacije.
//
// Mjeri ono što ograničava ubrzanje simulacije, da se rezultati OpenMP verzije
// mogu porediti s "plafonom" hardvera:
//   1. čisto računanje (lanac sqrt/div kao u eroziji, podaci u L1):
//      koliko ubrzanje uopšte daju jezgra (hibridni CPU: P i E jezgra,
//      zajednički limit snage), uz static i dynamic raspodjelu;
//   2. propusnost RAM-a (triad a = b + s*c na 3 x 64 MB): koliko niti treba
//      da se memorija zasiti;
//   3. cijena prazne paralelne regije (fork + join) i jedne barijere unutar
//      već otvorene regije [µs].
//
// Pokretanje (Release build):  build\micro_limits.exe
// Za svaku vrijednost uzima se najbolje od nekoliko ponavljanja.

#include <omp.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

double msSince(Clock::time_point t0)
{
    return std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
}

template <class F>
double bestMs(int reps, F&& f)
{
    double best = 1e30;
    for (int r = 0; r < reps; ++r) {
        const auto t0 = Clock::now();
        f();
        best = std::min(best, msSince(t0));
    }
    return best;
}

// Oko 400 sqrt + 400 div po elementu: računanje, bez saobraćaja s memorijom.
inline float chain(int i)
{
    float x = 1.0f + static_cast<float>(i) * 1e-6f;
    for (int k = 0; k < 400; ++k)
        x = std::sqrt(x + 1.0f) / (1.0f + x * 1e-3f);
    return x;
}

} // namespace

int main()
{
    const int kThreads[] = {1, 2, 4, 6, 8, 10, 12};

    constexpr int      kComputeN = 1 << 16;
    std::vector<float> out(kComputeN);
    auto computeStatic = [&] {
#pragma omp parallel for schedule(static)
        for (int i = 0; i < kComputeN; ++i)
            out[i] = chain(i);
    };
    auto computeDynamic = [&] {
#pragma omp parallel for schedule(dynamic, 64)
        for (int i = 0; i < kComputeN; ++i)
            out[i] = chain(i);
    };

    constexpr long     kTriadN = 16L << 20; // 16 Mi float-ova = 64 MB po nizu
    std::vector<float> a(kTriadN, 1.0f), b(kTriadN, 2.0f), c(kTriadN, 3.0f);
    auto triad = [&] {
#pragma omp parallel for schedule(static)
        for (long i = 0; i < kTriadN; ++i)
            a[i] = b[i] + 0.5f * c[i];
    };

    constexpr int kRegions = 2000;
    std::vector<float> perThread(64, 0.0f);
    auto emptyRegions = [&] {
        for (int r = 0; r < kRegions; ++r) {
#pragma omp parallel
            perThread[omp_get_thread_num()] += 1.0f;
        }
    };
    auto barriers = [&] {
#pragma omp parallel
        for (int r = 0; r < kRegions; ++r) {
            perThread[omp_get_thread_num()] += 1.0f;
#pragma omp barrier
        }
    };

    std::printf("OpenMP %d, %d logickih procesora\n\n", _OPENMP, omp_get_num_procs());
    std::printf("niti | racunanje static  S    | racunanje dynamic S    | RAM GB/s | regija us | barijera us\n");
    std::printf("-----+------------------------+------------------------+----------+-----------+------------\n");

    double static1 = 0.0, dynamic1 = 0.0;
    for (int t : kThreads) {
        omp_set_num_threads(t);
        computeStatic(); computeDynamic(); triad(); emptyRegions(); barriers(); // zagrijavanje

        const double cs  = bestMs(5, computeStatic);
        const double cd  = bestMs(5, computeDynamic);
        const double tr  = bestMs(5, triad);
        const double reg = bestMs(3, emptyRegions) * 1000.0 / kRegions;
        const double bar = bestMs(3, barriers) * 1000.0 / kRegions;
        if (t == 1) {
            static1  = cs;
            dynamic1 = cd;
        }
        const double gbs = 3.0 * kTriadN * sizeof(float) / (tr * 1e6);
        std::printf("%4d | %9.2f ms  %6.2fx | %9.2f ms  %6.2fx | %8.1f | %9.2f | %10.2f\n", t, cs,
                    static1 / cs, cd, dynamic1 / cd, gbs, reg, bar);
    }
    std::printf("\nS = ubrzanje prema 1 niti. RAM: triad, 3 niza po 64 MB (2 citanja + 1 upis).\n");
    return out[123] > 0.0f && a[5] > 0.0f ? 0 : 1; // da kompajler ne izbaci računanje
}
