// OpenMP, korak 0: provjera da je runtime prisutan i da stvarno pokreće niti.

#include "TestFramework.h"

#include "erosion/Parallel.h"

using namespace erosion;

TEST(parallel_openmp_prisutan)
{
#ifdef PRS_HAS_OPENMP
    CHECK(parallel::openmpEnabled());
    CHECK(parallel::openmpVersion() >= 201511); // bar OpenMP 4.5
#else
    CHECK(!parallel::openmpEnabled());
#endif
    CHECK(parallel::numProcs() >= 1);
    CHECK(parallel::maxThreads() >= 1);
}

TEST(parallel_broj_niti_se_postavlja)
{
    const int before = parallel::maxThreads();

    parallel::setThreads(1);
    CHECK(parallel::probeThreads() == 1);

#ifdef PRS_HAS_OPENMP
    // Traženi broj niti se poštuje i kad je veći od broja jezgara.
    for (int n : {2, 3, 4}) {
        parallel::setThreads(n);
        CHECK(parallel::maxThreads() == n);
        CHECK(parallel::probeThreads() == n);
    }
#endif

    // n <= 0: nazad na zadano.
    parallel::setThreads(0);
    CHECK(parallel::maxThreads() == before);
}
