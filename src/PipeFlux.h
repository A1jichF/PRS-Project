#pragma once

// Novi fluks kroz jednu virtualnu cijev, zajednički za seq, omp i omp-fused.
//
//   f_novi = max(0, f_stari' + a),   a = dt*A*g*Δh/l (ubrzanje od razlike visina)
//
// Prigušenje talasa (Params::fluxDamping): stari fluks se smanji
// (f_stari' = f_stari * keep) SAMO kad razlika visina djeluje protiv toka
// (a < 0), tj. kad voda zbog inercije ide "uzbrdo" (prebačaj, ljuljanje
// talasa). Voda koja teče niz nagib (a >= 0) se ne usporava, pa rijeke i
// slivanje niz padinu ostaju brzi kao u Mei-jevom modelu, a talasi u
// jezerima i penjanje uz brdo se priguše. Uz fluxDamping = 0 je keep = 1.0f
// i f * 1.0f == f, pa je rezultat bit-identičan Mei-ju.

#include <algorithm>

namespace erosion::pipe {

inline float newFlux(float oldFlux, float accel, float keep)
{
    return std::max(0.0f, (accel < 0.0f ? oldFlux * keep : oldFlux) + accel);
}

} // namespace erosion::pipe
