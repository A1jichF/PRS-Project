#include "erosion/Parallel.h"

#include <exception>
#include <stdexcept>
#include <string>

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

Schedule parseSchedule(std::string_view text)
{
    Schedule         s;
    std::string_view name = text;
    if (const auto comma = text.find(','); comma != std::string_view::npos) {
        name = text.substr(0, comma);
        const std::string chunk(text.substr(comma + 1));
        std::size_t       used = 0;
        int               value = -1;
        try {
            value = std::stoi(chunk, &used);
        } catch (const std::exception&) {
            used = 0;
        }
        if (used != chunk.size() || chunk.empty() || value < 0)
            throw std::invalid_argument("neispravan chunk u schedule: " + std::string(text));
        s.chunk = value;
    }
    if (name == "static")       s.kind = ScheduleKind::Static;
    else if (name == "dynamic") s.kind = ScheduleKind::Dynamic;
    else if (name == "guided")  s.kind = ScheduleKind::Guided;
    else
        throw std::invalid_argument("nepoznat schedule: " + std::string(text) +
                                    " (static, dynamic ili guided, opcionalno ,chunk)");
    return s;
}

std::string scheduleTag(const Schedule& s)
{
    std::string tag = s.kind == ScheduleKind::Static    ? "static"
                      : s.kind == ScheduleKind::Dynamic ? "dyn"
                                                        : "guided";
    if (s.chunk > 0)
        tag += std::to_string(s.chunk);
    return tag;
}

void setSchedule(const Schedule& s)
{
#ifdef PRS_HAS_OPENMP
    const omp_sched_t kind = s.kind == ScheduleKind::Static    ? omp_sched_static
                             : s.kind == ScheduleKind::Dynamic ? omp_sched_dynamic
                                                               : omp_sched_guided;
    omp_set_schedule(kind, s.chunk);
#else
    (void)s;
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
