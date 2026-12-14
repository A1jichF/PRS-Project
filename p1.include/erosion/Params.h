#pragma once

namespace erosion {

/// Kako sediment putuje s vodom (korak 5).
enum class SedimentTransport {
    /// Konzervativno, kroz iste virtualne cijevi kao voda: ćelija šalje susjedu
    /// isti udio svog sedimenta kao i vode. Masa se čuva tačno.
    /// Odstupanje od Mei et al. (vidi README, korak 5).
    Flux,
    /// Mei et al. 2007: semi-Lagrangian advekcija s(x - v*dt). Ne čuva masu:
    /// gdje se tok usporava i skuplja (dno padine), sediment nestaje.
    SemiLagrangian,
};

/// Parametri simulacije (Mei, Decaudin, Hu 2007: virtual pipe model).
///
/// Razmak ćelija (dužina cijevi l) nije ovdje nego u Grid::cellSize, da ne
/// postoji na dva mjesta. Konstante erozije (Kc, Ks, Kd, Ke) su početne
/// vrijednosti i podešavat ćemo ih u koracima 4–6.
struct Params {
    float dt = 0.02f; ///< Vremenski korak [s]

    // ── Virtualne cijevi ─────────────────────────────────────────────────────
    float gravity  = 9.81f; ///< g
    /// A, poprečni presjek cijevi. Napomena: brzina talasa u pipe modelu ne
    /// zavisi od stvarne dubine vode, nego se ponaša kao da je dubina A / l.
    float pipeArea = 1.0f;
    /// Prigušenje talasa [1/s] (p1.src/PipeFlux.h): kad razlika visina djeluje
    /// PROTIV toka (voda zbog inercije ide uzbrdo, talas se ljulja), stari
    /// fluks se pomnoži s max(0, 1 - fluxDamping * dt). Tok niz nagib se ne
    /// usporava, pa rijeke teku jednako brzo. Mei-jev model (0, zadano) nema
    /// prigušenja: talasi u dubokim jezerima nikad ne zamru, njihova lažna
    /// brzina erodira dno, a promjena dna pravi nove talase (nazubljena,
    /// "skakutava" voda). 1.0 to smiri (README, "Prigušenje talasa").
    float fluxDamping = 0.0f;

    // ── Voda ─────────────────────────────────────────────────────────────────
    float rainRate        = 0.0f;   ///< Visina vode dodana svakoj ćeliji u sekundi
    float evaporationRate = 0.015f; ///< Ke: udio vode koji ispari u sekundi (0 = bez isparavanja)
    /// Ispod ove prosječne dubine brzina se postavlja na 0, jer bi dijeljenje
    /// malom dubinom dalo ogromne (nefizikalne) brzine na skoro suhim ćelijama.
    float minDepthForVelocity = 1e-4f;
    /// Najveći Froudeov broj: |v| <= maxFroude * sqrt(g * d̄) (p1.src/PipeFlux.h).
    /// Bez toga (0, zadano, kao Mei) tanak sloj vode dobija brzinu ≈ l/dt
    /// (100 m/s za nekoliko cm vode), pa erozija odnese cijelo tlo za sekundu
    /// i zatrpa doline. README, "Ograničenje brzine".
    float maxFroude = 0.0f;

    // ── Erozija i depozicija (korak 4) ───────────────────────────────────────
    //   C = Kc * max(sin α, minTilt) * |v| * lmax(d)
    //   C > s: erozija    b -= Ks*dt*(C - s),  s += isto
    //   C ≤ s: depozicija b += Kd*dt*(s - C),  s -= isto
    //
    // Razlika u odnosu na Mei et al.: tamo su Ks i Kd udio po koraku, a ovdje
    // su brzine [1/s] pomnožene s dt (ograničeno na 1), da rezultat ne zavisi
    // od izbora dt.
    bool  erosionEnabled   = true;
    float sedimentCapacity = 0.5f;  ///< Kc
    float dissolvingRate   = 0.5f;  ///< Ks [1/s]
    float depositionRate   = 1.0f;  ///< Kd [1/s]
    float minTilt          = 0.05f; ///< Donja granica za sin α, da C ne padne na 0 na ravnom
    /// Kdmax iz Šťava et al. 2008: lmax(d) raste linearno od 0 (d = 0) do 1
    /// (d >= Kdmax). Tanak sloj vode tako ne erodira punom snagom, što bi
    /// inače radio zbog umjetno velike brzine na ćelijama koje se isprazne
    /// u jednom koraku (u = l / dt). 0 isključuje faktor.
    /// 0.5 je izabrano mjerenjem (README, "Podešavanje parametara"): u odnosu
    /// na 0.1 daje 6–8× manje jama (numeričkih artefakata), za svaki dt.
    float maxErosionDepth  = 0.5f;

    // ── Stijena (bedrock, Grid::r) ───────────────────────────────────────────
    /// Tvrdoća stijene kao udio u [0, 1]: koliko se brzo erodira stijena u
    /// odnosu na tlo. 0 = stijena se ne može erodirati (zadano); 0.05 = 20×
    /// sporije od tla (rijeka polako usijeca kanjon); 1 = isto kao tlo.
    /// Nema uticaja dok stijena nije zadana (Grid::r == kNoBedrock).
    float rockErodibility = 0.0f;

    // ── Transport sedimenta (korak 5) ────────────────────────────────────────
    SedimentTransport sedimentTransport = SedimentTransport::Flux;

    // ── Termalna erozija (odronjavanje) ──────────────────────────────────────
    // Gdje je nagib prema nekom od 8 susjeda veći od ugla talusa, dio tla
    // sklizne niže (Musgrave et al. 1989; Olsen 2004):
    //   višak prema susjedu k:  e_k = max(0, (b - b_k) - dist_k * tan(talus))
    //   odneseno iz ćelije:     min(tlo, Kt*dt * max_k(e_k) / 2)
    //   raspodjela susjedima:   proporcionalno e_k
    // Klizi samo tlo iznad stijene (b - r); stijena ostaje. Masa se čuva.
    // Isključeno po defaultu, da referentni rezultati (golden test, T_seq)
    // ostanu isti; renderer je uključuje.
    bool  thermalEnabled = false;
    float talusAngleDeg  = 33.0f; ///< Ugao talusa [°]: strmije od ovoga se obrušava (tipično 30–35° za tlo)
    float thermalRate    = 1.0f;  ///< Kt [1/s]: koliko brzo se višak obrušava (× dt, najviše 1)
};

/// Parametri za pravljenje terena (ne utiču na samu simulaciju).
/// Zadane vrijednosti odgovaraju opengl-forward-rendereru: 512 jedinica
/// širine na 256 ćelija (cellSize = 2) i maksimalna visina 80.
struct WorldSettings {
    float cellSize    = 2.0f;
    float heightScale = 80.0f;
};

} // namespace erosion
