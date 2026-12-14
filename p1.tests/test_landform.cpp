// Generator oblika reljefa (erosion/Landform.h): opseg, determinizam,
// BIT-IDENTIČNOST skalarno / SIMD / OpenMP (1-12 niti), nezavisnost od
// rezolucije i da svaki slajder radi ono što mu ime kaže.

#include "TestFramework.h"

#include "erosion/Landform.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <queue>
#include <cstring>
#include <stdexcept>
#include <utility>
#include <vector>

using namespace erosion;

namespace {

std::vector<float> gen(int w, int h, const LandformSettings& s, LandformExec exec = {}, float scale = 1.0f)
{
    std::vector<float> out(static_cast<std::size_t>(w) * h, -1.0f);
    generateLandform(out.data(), w, h, s, scale, exec);
    return out;
}

bool sameBits(const std::vector<float>& a, const std::vector<float>& b)
{
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}

double mean(const std::vector<float>& v)
{
    double s = 0.0;
    for (float x : v) s += x;
    return s / static_cast<double>(v.size());
}

double stddev(const std::vector<float>& v)
{
    const double m = mean(v);
    double s = 0.0;
    for (float x : v) s += (x - m) * (x - m);
    return std::sqrt(s / static_cast<double>(v.size()));
}

/// Zapremina zatvorenih udubljenja: koliko vode bi stalo u teren kad se
/// svaka "rupa" napuni do svog preliva (priority-flood od ruba mape).
double depressionVolume(const std::vector<float>& v, int w, int h)
{
    using Item = std::pair<float, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> pq;
    std::vector<char> seen(v.size(), 0);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (x == 0 || y == 0 || x == w - 1 || y == h - 1) {
                const int i = y * w + x;
                seen[i] = 1;
                pq.push({v[i], i});
            }
    double volume = 0.0;
    while (!pq.empty()) {
        const auto [level, i] = pq.top();
        pq.pop();
        const int x = i % w, y = i / w;
        const int nb[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (const auto& d : nb) {
            const int nx = x + d[0], ny = y + d[1];
            if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
            const int j = ny * w + nx;
            if (seen[j]) continue;
            seen[j] = 1;
            const float filled = std::max(v[j], level);
            volume += filled - v[j];
            pq.push({filled, j});
        }
    }
    return volume;
}

/// Kombinacije slajdera koje uključuju/isključuju svaki sloj.
std::vector<LandformSettings> settingsVariants()
{
    std::vector<LandformSettings> v;
    v.push_back(LandformSettings{});
    LandformSettings all{};
    all.seed = 7; all.featureSize = 0.0f; all.mountains = 1.0f; all.plains = 1.0f;
    all.valleys = 1.0f; all.karst = 1.0f; all.roughness = 1.0f; all.warp = 1.0f;
    v.push_back(all);
    LandformSettings none{};
    none.seed = 123456789u; none.featureSize = 1.0f; none.mountains = 0.0f; none.plains = 0.0f;
    none.valleys = 0.0f; none.karst = 0.0f; none.roughness = 0.0f; none.warp = 0.0f;
    v.push_back(none);
    LandformSettings odd{};
    odd.seed = 0xFFFFFFFFu; odd.featureSize = 0.3f; odd.mountains = 0.8f; odd.plains = 0.2f;
    odd.valleys = 0.6f; odd.karst = 0.5f; odd.roughness = 0.7f; odd.warp = 0.9f;
    v.push_back(odd);
    return v;
}

} // namespace

TEST(landform_opseg_i_determinizam)
{
    const LandformSettings s{};
    const auto a = gen(64, 48, s, {}, 80.0f);
    const auto b = gen(64, 48, s, {}, 80.0f);
    CHECK(sameBits(a, b));
    for (float x : a)
        CHECK(x >= 0.0f && x <= 80.0f);
    CHECK(stddev(a) > 1.0); // nije ravno

    LandformSettings other = s;
    other.seed = 43;
    CHECK(!sameBits(a, gen(64, 48, other, {}, 80.0f)));
}

TEST(landform_tacka_isto_kao_mreza)
{
    const LandformSettings s = settingsVariants()[3];
    const int w = 37, h = 29;
    const auto grid = gen(w, h, s);
    for (int y = 0; y < h; y += 7)
        for (int x = 0; x < w; x += 5)
            CHECK(grid[static_cast<std::size_t>(y) * w + x] == landformHeight(x, y, w, h, s));
}

TEST(landform_simd_i_niti_bit_identicno)
{
    // Širine koje nisu djeljive s 8 (ostatak reda) i sasvim uske mreže.
    const int widths[] = {1, 2, 3, 7, 8, 9, 17, 33, 100};
    for (const LandformSettings& s : settingsVariants()) {
        for (int w : widths) {
            const int h = 5 + w % 4;
            const auto ref = gen(w, h, s, {false, 1}, 80.0f);
            CHECK(sameBits(ref, gen(w, h, s, {true, 1}, 80.0f)));
            CHECK(sameBits(ref, gen(w, h, s, {false, 3}, 80.0f)));
            CHECK(sameBits(ref, gen(w, h, s, {true, 4}, 80.0f)));
        }
        const auto ref = gen(96, 80, s, {false, 1});
        for (int t = 1; t <= 12; ++t) {
            CHECK(sameBits(ref, gen(96, 80, s, {false, t})));
            CHECK(sameBits(ref, gen(96, 80, s, {true, t})));
        }
        CHECK(sameBits(ref, gen(96, 80, s, {true, 0}))); // zadani broj niti
    }
}

TEST(landform_nezavisno_od_rezolucije)
{
    // Mreža 2n-1 ima tačno iste tačke šuma kao n na parnim indeksima
    // (koordinata x * freq / (n - 1) se samo prepolovi, množenje s 2 je tačno).
    const LandformSettings s = settingsVariants()[1];
    const auto lo = gen(33, 33, s);
    const auto hi = gen(65, 65, s);
    for (int y = 0; y < 33; ++y)
        for (int x = 0; x < 33; ++x)
            CHECK(lo[static_cast<std::size_t>(y) * 33 + x] == hi[static_cast<std::size_t>(2 * y) * 65 + 2 * x]);
}

TEST(landform_slajderi)
{
    const int n = 128;
    LandformSettings base{};
    base.mountains = 0.0f; base.plains = 0.0f; base.valleys = 0.0f; base.karst = 0.0f;
    const auto flat = gen(n, n, base);

    // Planine: više i grublje.
    LandformSettings m = base;
    m.mountains = 1.0f;
    const auto mount = gen(n, n, m);
    CHECK(mean(mount) > mean(flat) + 0.05);
    CHECK(stddev(mount) > stddev(flat));

    // Ravnice: niže i mnogo ravnije.
    LandformSettings p = base;
    p.plains = 1.0f;
    const auto plain = gen(n, n, p);
    CHECK(stddev(plain) < 0.6 * stddev(flat));
    CHECK(mean(plain) < mean(flat));

    // Doline: teren se samo spušta (nikad ne raste).
    LandformSettings v = base;
    v.valleys = 1.0f;
    const auto valley = gen(n, n, v);
    bool neverHigher = true;
    for (std::size_t i = 0; i < valley.size(); ++i)
        neverHigher = neverHigher && valley[i] <= flat[i];
    CHECK(neverHigher);
    CHECK(mean(valley) < mean(flat) - 0.02);

    // Uvale: više zatvorenih udubljenja i nikad više od terena bez njih.
    LandformSettings k = base;
    k.karst = 1.0f;
    const auto karst = gen(n, n, k);
    // Šum i bez uvala ima plitkih rupa (128²: ~250), s uvalama ~400.
    CHECK(depressionVolume(karst, n, n) > 1.3 * depressionVolume(flat, n, n));
    bool karstNeverHigher = true;
    for (std::size_t i = 0; i < karst.size(); ++i)
        karstNeverHigher = karstNeverHigher && karst[i] <= flat[i];
    CHECK(karstNeverHigher);

    // Hrapavost: više sitnih detalja = veća razlika susjednih ćelija.
    auto roughness = [&](const std::vector<float>& f) {
        double s = 0.0;
        for (int y = 0; y < n; ++y)
            for (int x = 1; x < n; ++x)
                s += std::fabs(f[static_cast<std::size_t>(y) * n + x] - f[static_cast<std::size_t>(y) * n + x - 1]);
        return s;
    };
    LandformSettings r0 = base, r1 = base;
    r0.roughness = 0.0f;
    r1.roughness = 1.0f;
    CHECK(roughness(gen(n, n, r1)) > 1.3 * roughness(gen(n, n, r0)));
}

TEST(landform_neispravni_argumenti)
{
    float x = 0.0f;
    bool threw = false;
    try { generateLandform(nullptr, 4, 4, {}, 1.0f); } catch (const std::invalid_argument&) { threw = true; }
    CHECK(threw);
    threw = false;
    try { generateLandform(&x, 0, 4, {}, 1.0f); } catch (const std::invalid_argument&) { threw = true; }
    CHECK(threw);
}
