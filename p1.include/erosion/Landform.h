#pragma once

// Generator terena po oblicima reljefa (planine, ravnice, doline, uvale).
//
// Za razliku od generateFbmTerrain (jedan fBm, normalizovan na [min, max]),
// ovdje svaki slajder ima apsolutno značenje: visina je zbir slojeva u
// [0, 1] (pa * heightScale), bez normalizacije po cijeloj mapi. Zato
// "ravnica" ostaje ravna i nisko, a ne razvuče se nazad na pun opseg.
//
// Svaka ćelija se računa nezavisno (nema susjeda ni globalnih suma), pa je
// generisanje savršeno paralelno: OpenMP niti po redovima, SIMD po ćelijama
// u redu. Sve varijante daju BIT-IDENTIČAN rezultat (p1.tests/test_landform.cpp).

#include <cstdint>

namespace erosion {

/// Slajderi generatora. Svi "količina" parametri su u [0, 1]; 0 isključuje
/// sloj (vrijednosti izvan opsega se ograniče).
struct LandformSettings {
    uint32_t seed        = 42;
    float    featureSize = 0.5f;  ///< Veličina oblika: 0 = mnogo sitnih brda, 1 = nekoliko velikih
    float    mountains   = 0.5f;  ///< Planine: udio mape pod planinama i njihova visina
    float    plains      = 0.3f;  ///< Ravnice: udio mape koji je ravan i nizak
    float    valleys     = 0.4f;  ///< Doline: mreža vijugavih dolina (korita za rijeke)
    float    karst       = 0.0f;  ///< Uvale: zatvorena kraška udubljenja s ravnim dnom
    float    roughness   = 0.5f;  ///< Hrapavost: udio sitnih detalja (persistence fBm-a)
    float    warp        = 0.5f;  ///< Krivudavost: izvijanje oblika (domain warp)
};

/// Kako se generiše: SIMD (#pragma omp simd po ćelijama reda, s AVX2 kad ga
/// procesor ima) i/ili OpenMP niti po redovima. Rezultat je isti za sve.
struct LandformExec {
    bool simd    = false; ///< false = skalarna (referentna) petlja
    int  threads = 1;     ///< 1 = bez paralelne regije; > 1 = OpenMP s toliko niti; <= 0 = zadano
};

/// Normalizovana visina [0, 1] jedne ćelije (x, y) na mreži width x height.
/// Koordinate šuma su normalizovane preko veće dimenzije mreže, pa isti
/// seed daje isti oblik na 256², 512², 1024² (samo s više detalja).
[[nodiscard]] float landformHeight(int x, int y, int width, int height, const LandformSettings& s);

/// Popunjava out[y * width + x] visinama u [0, heightScale].
/// Baca std::invalid_argument za width/height < 1 ili out == nullptr.
void generateLandform(float* out, int width, int height, const LandformSettings& s,
                      float heightScale, const LandformExec& exec = {});

/// Da li se exec.simd stvarno izvršava kao SIMD (inače pada na skalarnu
/// petlju, npr. biblioteka prevedena s AVX2 na procesoru bez AVX2).
[[nodiscard]] bool landformSimdUsable();

} // namespace erosion
