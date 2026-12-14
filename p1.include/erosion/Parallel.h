#pragma once

// Informacije o OpenMP-u i broju niti, na jednom mjestu, da CLI, DLL i testovi
// ne moraju sami uključivati <omp.h> niti provjeravati da li je OpenMP preveden.
// Bez OpenMP-a (PRS_ENABLE_OPENMP=OFF) funkcije rade, ali uvijek s 1 niti.

#include <string>
#include <string_view>

namespace erosion::parallel {

/// Raspodjela iteracija petlje po nitima (OpenMP schedule). Petlje u
/// erosion::omp koriste schedule(runtime), pa se ovo bira bez novog prevođenja.
enum class ScheduleKind { Static, Dynamic, Guided };

struct Schedule {
    ScheduleKind kind  = ScheduleKind::Static;
    int          chunk = 0; ///< 0 = zadano (static: jednaki blokovi; dynamic: 1; guided: 1)

    bool operator==(const Schedule&) const = default;
};

/// "static", "dynamic", "dynamic,64", "guided,4" -> Schedule. Baca
/// std::invalid_argument za nepoznat naziv ili chunk < 0.
[[nodiscard]] Schedule parseSchedule(std::string_view text);

/// Kratak naziv za CSV oznake: "static", "dyn64", "dyn", "guided4", ...
[[nodiscard]] std::string scheduleTag(const Schedule& s);

/// Postavlja raspodjelu za schedule(runtime) petlje (omp_set_schedule) u
/// niti koja poziva. Bez OpenMP-a ne radi ništa.
void setSchedule(const Schedule& s);

/// Da li je biblioteka prevedena s OpenMP-om.
[[nodiscard]] bool openmpEnabled();

/// Verzija OpenMP specifikacije kao yyyymm (makro _OPENMP, npr. 202111 = 5.2),
/// ili 0 bez OpenMP-a.
[[nodiscard]] int openmpVersion();

/// Koliko niti bi dobila sljedeća paralelna regija (omp_get_max_threads).
[[nodiscard]] int maxThreads();

/// Broj logičkih procesora koje OpenMP vidi (omp_get_num_procs).
[[nodiscard]] int numProcs();

/// Zadani broj niti: OMP_NUM_THREADS ako je zadan, inače broj logičkih
/// procesora (vrijednost na početku programa, prije ijednog setThreads).
[[nodiscard]] int defaultThreads();

/// Postavlja broj niti za sljedeće paralelne regije (omp_set_num_threads).
/// n <= 0 vraća na zadano (OMP_NUM_THREADS ili broj logičkih procesora).
void setThreads(int n);

/// Pokreće jednu paralelnu regiju i vraća koliko niti je stvarno radilo.
/// Služi testovima i ispisu, da se vidi da runtime zaista pokreće niti.
[[nodiscard]] int probeThreads();

} // namespace erosion::parallel
