#include "erosion/Parallel.h"

#ifdef PRS_HAS_OPENMP
#include <omp.h>
#endif

namespace erosion::parallel {

namespace {

#ifdef PRS_HAS_OPENMP
// Broj niti koji je vrijedio prije prvog setThreads, da se n <= 0 može vratiti
// na zadano. omp_get_max_threads na početku programa već uzima u obzir
// OMP_NUM_THREADS.
const int kDefaultThreads = omp_get_max_threads();
#endif

} // namespace

bool openmpEnabled()
{
#ifdef PRS_HAS_OPENMP
    return true;
#else
    return false;
#endif
}

int openmpVersion()
{
#ifdef _OPENMP
    return _OPENMP;
#else
    return 0;
#endif
}

int maxThreads()
{
#ifdef PRS_HAS_OPENMP
    return omp_get_max_threads();
#else
    return 1;
#endif
}

int numProcs()
{
#ifdef PRS_HAS_OPENMP
    return omp_get_num_procs();
#else
    return 1;
#endif
}

int defaultThreads()
{
#ifdef PRS_HAS_OPENMP
    return kDefaultThreads;
#else
    return 1;
#endif
}

void setThreads(int n)
{
#ifdef PRS_HAS_OPENMP
    omp_set_num_threads(n > 0 ? n : kDefaultThreads);
#else
    (void)n;
#endif
}

int probeThreads()
{
#ifdef PRS_HAS_OPENMP
    int count = 0;
#pragma omp parallel
    {
#pragma omp single
        count = omp_get_num_threads();
    }
    return count;
#else
    return 1;
#endif
}

} // namespace erosion::parallel
