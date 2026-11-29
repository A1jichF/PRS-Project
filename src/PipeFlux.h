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
#include <cmath>

namespace erosion::pipe {

inline float newFlux(float oldFlux, float accel, float keep)
{
    return std::max(0.0f, (accel < 0.0f ? oldFlux * keep : oldFlux) + accel);
}

/// Ograničenje brzine prema dubini (Params::maxFroude): |v| <= Fr * sqrt(g * d̄).
/// Ćelija s tankim slojem vode se u pipe modelu isprazni u jednom koraku, pa
/// formula u = ΔW / (l * d̄) daje |v| ≈ l / dt (100 uz l = 2, dt = 0,02) za
/// sloj od nekoliko centimetara. Ta lažna brzina pokreće eroziju (kapacitet
/// ∝ |v|) i tanak sloj odnese cijelo tlo za sekundu. sqrt(g * d) je brzina
/// talasa u vodi dubine d; prirodni tokovi rijetko idu brže od 1–2 puta toga.
/// froude <= 0: bez ograničenja (Mei, bit-identično).
inline void limitVelocity(float& u, float& v, float dBar, float froude, float gravity)
{
    if (froude <= 0.0f)
        return;
    const float vmax  = froude * std::sqrt(gravity * dBar);
    const float speed2 = u * u + v * v;
    if (speed2 > vmax * vmax) {
        const float scale = vmax / std::sqrt(speed2);
        u *= scale;
        v *= scale;
    }
}

} // namespace erosion::pipe
