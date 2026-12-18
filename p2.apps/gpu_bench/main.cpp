// gpu_bench: GPU verzija simulacije erozije na velikim mrežama (do 8192² i
// više), poređenje s najbržom CPU verzijom, provjera ispravnosti i test
// opterećenja grafičke.
//
// Primjeri:
//   gpu_bench --validate                      GPU prema CPU (seq) na 512², izlaz 1 ako se razlikuju
//   gpu_bench --sizes 1024,2048,4096,8192     ms po koraku na grafičkoj
//   gpu_bench --cpu --cpu-max 4096            + ista mjerenja na procesoru (ubrzanje)
//   gpu_bench --stress 120 --stress-size 8192 dvije minute punog opterećenja
//   gpu_bench --erode 5000 --erode-size 8192 --images out   eroziran teren kao BMP slike

#include "erosion/Bedrock.h"
#include "erosion/Cpu.h"
#include "erosion/Diagnostics.h"
#include "erosion/Grid.h"
#include "erosion/Landform.h"
#include "erosion/Parallel.h"
#include "erosion/Params.h"
#include "erosion/Simulation.h"
#include "erosion_gpu/GlContext.h"
#include "erosion_gpu/GpuSimulation.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <exception>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// Laptopi s dvije grafičke (Intel + NVIDIA/AMD): traži jaču karticu za ovaj program.
extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement                = 1;
__declspec(dllexport) int   AmdPowerXpressRequestHighPerformance = 1;
}

namespace {

using namespace erosion;
using Clock = std::chrono::steady_clock;

double msSince(Clock::time_point t0)
{
    return std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
}

/// Sve što program ispiše ide i u --log fajl (UTF-8), da kolega pošalje jedan fajl.
std::FILE* g_log = nullptr;

// gnu_printf: MinGW uz "printf" provjerava po starim MS pravilima (bez %zu),
// a UCRT-ov vprintf ga podržava.
#if defined(__MINGW32__)
__attribute__((format(gnu_printf, 1, 2)))
#elif defined(__GNUC__)
__attribute__((format(printf, 1, 2)))
#endif
void say(const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    if (g_log) {
        va_list copy;
        va_copy(copy, args);
        std::vfprintf(g_log, fmt, copy);
        va_end(copy);
        std::fflush(g_log);
    }
    std::vprintf(fmt, args);
    va_end(args);
    std::fflush(stdout);
}

void sayLine(const char* text)
{
    say("%s\n", text);
}

void printUsage()
{
    sayLine(
        "Upotreba: gpu_bench [opcije]\n"
        "\n"
        "Mjerenje (zadano, ako nije izabrano --validate/--stress/--erode samo):\n"
        "  --sizes A,B,...     mreže N x N (zadano 1024,2048,4096,8192)\n"
        "  --steps N           mjerenih koraka po mreži (zadano 300)\n"
        "  --warmup N          koraka prije mjerenja (zadano 30)\n"
        "  --cpu               izmjeri i CPU (omp-pipe-avx2, sve niti) i ispiši ubrzanje\n"
        "  --cpu-max N         najveća mreža za CPU (zadano 4096; 8192 traži ~4 GB RAM-a)\n"
        "  --cpu-steps N       mjerenih koraka na CPU (zadano 20)\n"
        "  --cpu-threads N     niti za CPU (zadano sve)\n"
        "\n"
        "Ostali načini (mogu se kombinovati; redom validate, mjerenje, stress, erode):\n"
        "  --validate          GPU prema CPU (seq) na 512², 300 koraka, sve uključeno;\n"
        "                      izlazni kod 1 ako razlika pređe toleranciju\n"
        "  --stress S          S sekundi bez prekida na --stress-size (zadano 8192);\n"
        "                      ispisuje ms/korak svakih 10 s (zagrijavanje, throttling)\n"
        "  --stress-size N\n"
        "  --erode N           N koraka na --erode-size (zadano 4096) i upiši slike (BMP)\n"
        "  --erode-size N\n"
        "  --images DIR        folder za slike od --erode (zadano trenutni)\n"
        "  --image-max N       slike se smanje na najviše N x N (zadano 2048)\n"
        "  --no-bench          preskoči mjerenje (samo validate/stress/erode)\n"
        "\n"
        "Simulacija (zadano kao u rendereru):\n"
        "  --rain R            kiša (zadano 0.01)\n"
        "  --no-thermal        bez termalne erozije\n"
        "  --seed S            seed terena (zadano 42)\n"
        "\n"
        "Izlaz:\n"
        "  --csv file.csv      dopiši red po mreži (zaglavlje ako fajl ne postoji)\n"
        "  --tag T             oznaka u CSV-u (zadano ime računara)\n"
        "  --log file.txt      sve što se ispiše i u ovaj fajl (dopisuje)\n"
        "  --help");
}

std::vector<int> parseSizes(std::string_view s)
{
    std::vector<int> out;
    std::size_t pos = 0;
    while (pos < s.size()) {
        const std::size_t comma = s.find(',', pos);
        const std::string part(s.substr(pos, comma == std::string_view::npos ? s.size() - pos : comma - pos));
        if (!part.empty())
            out.push_back(std::stoi(part));
        if (comma == std::string_view::npos)
            break;
        pos = comma + 1;
    }
    if (out.empty())
        throw std::invalid_argument("--sizes: prazna lista");
    return out;
}

std::string registryString(const char* key, const char* value)
{
    char  buf[256] = {};
    DWORD size     = sizeof buf;
    if (RegGetValueA(HKEY_LOCAL_MACHINE, key, value, RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS)
        return "?";
    std::string s(buf);
    while (!s.empty() && s.back() == ' ')
        s.pop_back();
    return s;
}

std::string cpuName()
{
    return registryString("HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "ProcessorNameString");
}

std::string computerName()
{
    char  buf[MAX_COMPUTERNAME_LENGTH + 1] = {};
    DWORD size = sizeof buf;
    return GetComputerNameA(buf, &size) ? std::string(buf) : std::string("pc");
}

/// Parametri kao u rendereru (ErosionScene): prigušenje, ograničenje brzine,
/// termalna erozija, kiša.
Params benchParams(float rain, bool thermal)
{
    Params p;
    p.rainRate       = rain;
    p.fluxDamping    = 1.0f;
    p.maxFroude      = 1.0f;
    p.thermalEnabled = thermal;
    return p;
}

constexpr float kCellSize = 2.0f;
constexpr float kSoilDepth = 1.0f;

/// Visina terena raste s mrežom (80 na 256², kao u rendereru), da nagibi
/// ostanu isti: veća mreža je veći svijet s istim brdima, a ne ista brda
/// razvučena na više ćelija.
float heightScaleFor(int n)
{
    return 80.0f * static_cast<float>(n) / 256.0f;
}

std::vector<float> makeTerrain(int n, uint32_t seed, double* ms)
{
    std::vector<float> b(static_cast<std::size_t>(n) * n);
    LandformSettings s;
    s.seed = seed;
    LandformExec exec;
    exec.simd    = true;
    exec.threads = 0; // sve niti
    const auto t0 = Clock::now();
    generateLandform(b.data(), n, n, s, heightScaleFor(n), exec);
    if (ms)
        *ms = msSince(t0);
    return b;
}

/// Procjena prometa s memorijom kartice po ćeliji i koraku [B]: svako polje se
/// pročita/upiše jednom (susjedi su u cache-u). Prolaz 1: čita b, d, 4 fluksa
/// (24 B), piše 4 fluksa + udio (20 B). Prolaz 2: čita b, d, s, 4 fluksa,
/// stijenu, udio (36 B), piše b', s', d, u, v (20 B). Termalna: 12 + 16 B.
double bytesPerCellStep(bool thermal)
{
    return 44.0 + 56.0 + (thermal ? 28.0 : 0.0);
}

struct BenchRow {
    int    n = 0;
    double genMs = 0, gpuMs = 0, fluxMs = 0, updateMs = 0, thermalMs = 0;
    double cpuMs = -1;
    int    cpuThreads = 0;
    std::string cpuBackend;
};

void appendCsv(const std::string& path, const std::string& tag, const gpu::GpuInfo& info,
               const std::string& cpu, const BenchRow& r, int steps, bool thermal)
{
    bool needHeader = true;
    if (std::FILE* probe = std::fopen(path.c_str(), "rb")) {
        needHeader = std::fgetc(probe) == EOF;
        std::fclose(probe);
    }
    std::FILE* f = std::fopen(path.c_str(), "ab");
    if (!f)
        throw std::runtime_error("ne mogu otvoriti " + path);
    if (needHeader)
        std::fputs("tag,gpu,cpu,size,cells,steps,thermal,gpu_ms_step,gpu_mcells_s,gpu_gb_s_est,"
                   "flux_ms,update_ms,thermal_ms,gpu_mem_mb,cpu_backend,cpu_threads,cpu_ms_step,speedup\n",
                   f);
    const double cells = static_cast<double>(r.n) * r.n;
    auto quoted = [](std::string s) {
        std::replace(s.begin(), s.end(), ',', ' ');
        return s;
    };
    std::fprintf(f, "%s,%s,%s,%d,%.0f,%d,%d,%.4f,%.1f,%.1f,%.4f,%.4f,%.4f,%.0f,%s,%d,%.4f,%.2f\n",
                 tag.c_str(), quoted(info.renderer).c_str(), quoted(cpu).c_str(), r.n, cells, steps,
                 thermal ? 1 : 0, r.gpuMs, cells / (r.gpuMs * 1e3),
                 bytesPerCellStep(thermal) * cells / (r.gpuMs * 1e6), r.fluxMs, r.updateMs, r.thermalMs,
                 static_cast<double>(gpu::GpuSimulation::bytesPerCell()) * cells / (1 << 20),
                 r.cpuBackend.empty() ? "-" : r.cpuBackend.c_str(), r.cpuThreads, r.cpuMs,
                 r.cpuMs > 0 ? r.cpuMs / r.gpuMs : 0.0);
    std::fclose(f);
}

/// Da li mreža n x n stane u memoriju kartice (ako drajver to kaže; inače da).
bool fitsInGpu(const gpu::GpuInfo& info, int n)
{
    const double needMB = static_cast<double>(gpu::GpuSimulation::bytesPerCell()) * n * n / (1 << 20);
    if (static_cast<double>(n) * n * 4.0 / (1 << 20) > static_cast<double>(info.maxBufferMB)) {
        say("  %5d²: preskačem, polje od %.0f MB je veće od najvećeg bafera (%lld MB)\n", n,
                    static_cast<double>(n) * n * 4.0 / (1 << 20), info.maxBufferMB);
        return false;
    }
    if (info.freeMemoryMB > 0 && needMB > 0.92 * static_cast<double>(info.freeMemoryMB)) {
        say("  %5d²: preskačem, treba %.0f MB, a na kartici je slobodno %lld MB\n", n, needMB,
                    info.freeMemoryMB);
        return false;
    }
    return true;
}

// ── Načini rada ─────────────────────────────────────────────────────────────

bool runValidate()
{
    sayLine("\n== Provjera: GPU prema CPU (seq), 512 x 512, 300 koraka, sve uključeno ==");
    const int n = 512;
    Grid g(n, n, kCellSize);
    std::vector<float> b = makeTerrain(n, 7, nullptr);
    std::copy(b.begin(), b.end(), g.b.begin());
    setBedrockUniformSoil(g, kSoilDepth);
    Params p = benchParams(0.02f, true);
    p.rockErodibility = 0.05f;
    const WaterSource source{120, 200, 6.0f, 0.5f};
    const WaterSource brush{300, 260, 12.0f, 0.5f};

    Simulation cpu(g, p);
    cpu.setBackend(Backend::OmpPipeAvx2); // bit-identično seq (p1.tests/test_simd.cpp), samo brže
    cpu.addSource(source);
    cpu.setRainBrush(brush);
    gpu::GpuSimulation gpuSim(g, p);
    gpuSim.addSource(source);
    gpuSim.setRainBrush(brush);
    cpu.run(300);
    gpuSim.run(300);
    Grid out;
    gpuSim.download(out);

    // Razlika |CPU - GPU| relativno prema najvećoj vrijednosti polja: najveća
    // i 99,9. percentil. Najveća sama nije dobra mjera: u par ćelija mali
    // pomak zaokruživanja prebaci prag (npr. ograničenje brzine) i razlika
    // tamo naraste, pa se ocjenjuje percentil (stroga tolerancija) i najveća
    // (blaga). Prava greška u kodu pomjeri cijelo polje (oboje).
    struct Stats {
        double max = 0, p999 = 0;
    };
    auto stats = [](const Field& a, const Field& c) {
        double scale = 1e-6;
        for (float x : a)
            scale = std::max(scale, static_cast<double>(std::abs(x)));
        std::vector<double> diff(a.size());
        for (std::size_t i = 0; i < a.size(); ++i)
            diff[i] = std::abs(static_cast<double>(a[i]) - static_cast<double>(c[i])) / scale;
        const std::size_t k = diff.size() * 999 / 1000;
        std::nth_element(diff.begin(), diff.begin() + static_cast<std::ptrdiff_t>(k), diff.end());
        Stats s;
        s.p999 = diff[k];
        s.max  = *std::max_element(diff.begin(), diff.end());
        return s;
    };
    Field dbCpu(g.cellCount()), dbGpu(g.cellCount());
    for (std::size_t i = 0; i < g.cellCount(); ++i) {
        dbCpu[i] = cpu.grid().b[i] - g.b[i];
        dbGpu[i] = out.b[i] - g.b[i];
    }
    struct Item {
        const char* name;
        Stats       s;
        double      tolP999, tolMax;
    } items[] = {
        {"teren b", stats(cpu.grid().b, out.b), 1e-5, 1e-3},
        {"promjena terena b - b0", stats(dbCpu, dbGpu), 1e-4, 1e-2},
        {"voda d", stats(cpu.grid().d, out.d), 3e-4, 2e-2},
        {"sediment s", stats(cpu.grid().s, out.s), 1e-4, 2e-2},
        {"stijena r", stats(cpu.grid().r, out.r), 1e-5, 1e-4},
    };
    bool ok = allFinite(out.b) && allFinite(out.d) && allFinite(out.s);
    sayLine("  polje                      99,9 % ćelija (tol.)     najveća (tol.)");
    for (const Item& it : items) {
        const bool pass = it.s.p999 < it.tolP999 && it.s.max < it.tolMax;
        ok = ok && pass;
        say("  %-24s %10.2e (%.0e) %10.2e (%.0e)  %s\n", it.name, it.s.p999, it.tolP999, it.s.max,
                    it.tolMax, pass ? "OK" : "GREŠKA");
    }
    const double m0 = totalMaterial(g);
    say("  materijal b + s: CPU %.9g, GPU %.9g (razlika %.1e relativno)\n", totalMaterial(cpu.grid()),
                totalMaterial(out), std::abs(totalMaterial(out) - totalMaterial(cpu.grid())) / m0);
    say("  => %s\n", ok ? "GPU daje isti rezultat kao CPU (do zaokruživanja float-a)"
                                : "GPU REZULTAT SE RAZLIKUJE OD CPU-a");
    return ok;
}

BenchRow benchSize(int n, int warmup, int steps, const Params& p, uint32_t seed, bool withCpu, int cpuMax,
                   int cpuSteps, int cpuThreads)
{
    BenchRow row;
    row.n = n;
    std::vector<float> terrain = makeTerrain(n, seed, &row.genMs);
    {
        gpu::GpuSimulation sim(n, n, kCellSize, terrain.data(), p);
        sim.setBedrockUniformSoil(kSoilDepth);
        sim.run(warmup);
        sim.finish();

        const auto t0 = Clock::now();
        sim.run(steps);
        sim.finish();
        row.gpuMs = msSince(t0) / steps;

        // Faze posebno (GPU tajmeri); kratko, jer tajmeri malo usporavaju.
        sim.setProfiling(true);
        sim.resetTimings();
        sim.run(std::max(10, steps / 5));
        const gpu::GpuTimings& t = sim.timings();
        row.fluxMs    = t.flux / t.steps;
        row.updateMs  = t.update / t.steps;
        row.thermalMs = t.thermal / t.steps;
    } // bafere na kartici oslobodi prije CPU dijela

    if (withCpu && n <= cpuMax) {
        Grid g(n, n, kCellSize);
        std::copy(terrain.begin(), terrain.end(), g.b.begin());
        std::vector<float>().swap(terrain);
        setBedrockUniformSoil(g, kSoilDepth);
        Simulation cpu(std::move(g), p);
        cpu.setBackend(Backend::OmpPipeAvx2);
        cpu.setThreads(cpuThreads);
        row.cpuBackend = backendName(cpu.effectiveBackend());
        row.cpuThreads = cpu.effectiveThreads();
        cpu.run(2);
        const auto t0 = Clock::now();
        cpu.run(cpuSteps);
        row.cpuMs = msSince(t0) / cpuSteps;
    }
    return row;
}

void runStress(int n, int seconds, const Params& p, uint32_t seed)
{
    say("\n== Opterećenje: %d x %d, %d s bez prekida ==\n", n, n, seconds);
    std::vector<float> terrain = makeTerrain(n, seed, nullptr);
    gpu::GpuSimulation sim(n, n, kCellSize, terrain.data(), p);
    std::vector<float>().swap(terrain);
    sim.setBedrockUniformSoil(kSoilDepth);
    sim.run(10);
    sim.finish();

    const auto start = Clock::now();
    auto       windowStart = start;
    long       windowSteps = 0;
    double     best = 1e30, worst = 0;
    long       total = 0;
    while (msSince(start) < seconds * 1000.0) {
        // Paket od 20 koraka, pa sinhronizacija: drajver ne gomila beskonačno
        // komandi, a mjerenje prozora je tačno.
        sim.run(20);
        sim.finish();
        windowSteps += 20;
        total += 20;
        const double winMs = msSince(windowStart);
        if (winMs >= 10000.0) {
            const double ms = winMs / static_cast<double>(windowSteps);
            best  = std::min(best, ms);
            worst = std::max(worst, ms);
            say("  %4.0f s: %.3f ms/korak (%.0f koraka/s)\n", msSince(start) / 1000.0, ms, 1000.0 / ms);
                        windowStart = Clock::now();
            windowSteps = 0;
        }
    }
    say("  ukupno %ld koraka (%.1f s simuliranog vremena); najbrži prozor %.3f, najsporiji %.3f ms/korak",
                total, sim.time(), best, worst);
    if (worst > 0 && best < 1e29)
        say(" (%+.1f %%)", 100.0 * (worst - best) / best);
    sayLine("");
}

/// Smanji polje n x n na m x m (prosjek bloka), za slike razumne veličine.
std::vector<float> downsample(const std::vector<float>& f, int n, int m)
{
    if (m >= n)
        return f;
    std::vector<float> out(static_cast<std::size_t>(m) * m);
    for (int y = 0; y < m; ++y) {
        const int y0 = y * n / m, y1 = (y + 1) * n / m;
        for (int x = 0; x < m; ++x) {
            const int x0 = x * n / m, x1 = (x + 1) * n / m;
            double sum = 0;
            for (int yy = y0; yy < y1; ++yy)
                for (int xx = x0; xx < x1; ++xx)
                    sum += f[static_cast<std::size_t>(yy) * n + xx];
            out[static_cast<std::size_t>(y) * m + x] = static_cast<float>(sum / ((y1 - y0) * (x1 - x0)));
        }
    }
    return out;
}

struct Rgb {
    float r, g, b;
};

Rgb mix(Rgb a, Rgb b, float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

/// 24-bitni BMP (otvara ga svaki preglednik slika na Windowsu, bez biblioteka).
bool writeBmp(const std::string& path, const std::vector<Rgb>& px, int w, int h)
{
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f)
        return false;
    const int      rowBytes = (w * 3 + 3) & ~3;
    const uint32_t dataSize = static_cast<uint32_t>(rowBytes) * static_cast<uint32_t>(h);
    unsigned char  hdr[54] = {'B', 'M'};
    auto put32 = [&](int at, uint32_t v) {
        for (int k = 0; k < 4; ++k)
            hdr[at + k] = static_cast<unsigned char>(v >> (8 * k));
    };
    put32(2, 54 + dataSize);
    put32(10, 54);
    put32(14, 40);
    put32(18, static_cast<uint32_t>(w));
    put32(22, static_cast<uint32_t>(h));
    hdr[26] = 1;  // ravni
    hdr[28] = 24; // bita po pikselu
    put32(34, dataSize);
    bool ok = std::fwrite(hdr, 1, sizeof hdr, f) == sizeof hdr;
    std::vector<unsigned char> row(static_cast<std::size_t>(rowBytes), 0);
    auto byte = [](float v) { return static_cast<unsigned char>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    for (int y = h - 1; y >= 0 && ok; --y) { // BMP: redovi odozdo
        for (int x = 0; x < w; ++x) {
            const Rgb& c = px[static_cast<std::size_t>(y) * w + x];
            row[3 * x + 0] = byte(c.b);
            row[3 * x + 1] = byte(c.g);
            row[3 * x + 2] = byte(c.r);
        }
        ok = std::fwrite(row.data(), 1, row.size(), f) == row.size();
    }
    return std::fclose(f) == 0 && ok;
}

/// Sjenčenje reljefa (svjetlo sa sjeverozapada) za ćeliju (x, y) slike m x m.
float hillshade(const std::vector<float>& h, int m, int x, int y, float spacing)
{
    auto at = [&](int xx, int yy) {
        xx = std::clamp(xx, 0, m - 1);
        yy = std::clamp(yy, 0, m - 1);
        return h[static_cast<std::size_t>(yy) * m + xx];
    };
    const float gx = (at(x + 1, y) - at(x - 1, y)) / (2.0f * spacing);
    const float gy = (at(x, y + 1) - at(x, y - 1)) / (2.0f * spacing);
    const float nx = -gx, ny = -gy, nz = 1.0f;
    const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
    const float lx = -0.5f, ly = -0.5f, lz = 0.7071f; // normalizovano
    return std::max(0.0f, (nx * lx + ny * ly + nz * lz) / len);
}

/// Boja tla po visini (t = visina / najveća visina): nizina, trava, zemlja, stijena, snijeg.
Rgb terrainColor(float t)
{
    const Rgb low{0.42f, 0.55f, 0.27f}, grass{0.33f, 0.50f, 0.22f}, dirt{0.55f, 0.47f, 0.33f},
        rock{0.55f, 0.53f, 0.50f}, snow{0.95f, 0.96f, 0.98f};
    if (t < 0.25f) return mix(low, grass, t / 0.25f);
    if (t < 0.50f) return mix(grass, dirt, (t - 0.25f) / 0.25f);
    if (t < 0.75f) return mix(dirt, rock, (t - 0.50f) / 0.25f);
    return mix(rock, snow, (t - 0.75f) / 0.15f);
}

void runErode(int n, int steps, const Params& p, uint32_t seed, const std::string& dir, int imageMax)
{
    say("\n== Erozija: %d x %d, %d koraka (%.0f s simuliranog vremena) ==\n", n, n, steps,
                steps * p.dt);
    std::vector<float> b0 = makeTerrain(n, seed, nullptr);
    gpu::GpuSimulation sim(n, n, kCellSize, b0.data(), p);
    sim.setBedrockUniformSoil(kSoilDepth);

    const auto t0 = Clock::now();
    for (int done = 0; done < steps;) {
        const int batch = std::min(500, steps - done);
        sim.run(batch);
        sim.finish();
        done += batch;
        say("  %d / %d koraka, %.1f s\n", done, steps, msSince(t0) / 1000.0);
            }
    const double ms = msSince(t0);
    say("  %d koraka za %.1f s (%.3f ms/korak)\n", steps, ms / 1000.0, ms / steps);

    const std::size_t cells = static_cast<std::size_t>(n) * n;
    std::vector<float> b(cells), d(cells), diff(cells);
    sim.downloadTerrain(b.data());
    sim.downloadWater(d.data());
    for (std::size_t i = 0; i < cells; ++i)
        diff[i] = b[i] - b0[i];
    std::vector<float>().swap(b0);

    const int   m       = std::min(n, imageMax);
    const float spacing = kCellSize * static_cast<float>(n) / static_cast<float>(m);
    const float hs      = heightScaleFor(n);
    const std::vector<float> bs = downsample(b, n, m), ds = downsample(d, n, m), dfs = downsample(diff, n, m);

    // Opseg slike promjene: 99,5. percentil |b - b0| na smanjenoj slici (par
    // ekstremnih ćelija ne smije sve ostalo ostaviti blijedim).
    std::vector<float> absDiff(dfs.size());
    for (std::size_t i = 0; i < dfs.size(); ++i)
        absDiff[i] = std::abs(dfs[i]);
    const std::size_t k = absDiff.size() * 995 / 1000;
    std::nth_element(absDiff.begin(), absDiff.begin() + static_cast<std::ptrdiff_t>(k), absDiff.end());
    const float range = std::max(1e-3f, absDiff[k]);

    std::vector<Rgb> relief(static_cast<std::size_t>(m) * m), change(relief.size());
    const Rgb water{0.10f, 0.30f, 0.52f}, eroded{0.80f, 0.20f, 0.10f}, deposited{0.10f, 0.40f, 0.90f};
    for (int y = 0; y < m; ++y) {
        for (int x = 0; x < m; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * m + x;
            const float shade = 0.35f + 0.75f * hillshade(bs, m, x, y, spacing);
            Rgb c = terrainColor(bs[i] / hs);
            c = {c.r * shade, c.g * shade, c.b * shade};
            // Voda: tanak sloj kiše se ne vidi, jezera i rijeke su plavi.
            relief[i] = mix(c, water, (ds[i] - 0.03f) / 0.6f);

            const float v    = std::clamp(dfs[i] / range, -1.0f, 1.0f);
            const Rgb   gray = {0.55f * shade, 0.55f * shade, 0.55f * shade};
            change[i] = v < 0.0f ? mix(gray, eroded, -v) : mix(gray, deposited, v);
        }
    }

    const std::string prefix = dir.empty() ? std::string() : dir + "/";
    const std::string tag    = std::to_string(n);
    bool ok = writeBmp(prefix + "teren_" + tag + ".bmp", relief, m, m);
    ok = writeBmp(prefix + "erozija_" + tag + ".bmp", change, m, m) && ok;
    say("  slike %s (%d x %d):\n"
                "    teren_%s.bmp    reljef poslije erozije, voda plavo\n"
                "    erozija_%s.bmp  promjena terena: crveno = odneseno, plavo = nataloženo (do ±%.2f)%s\n",
                prefix.empty() ? "u trenutnom folderu" : prefix.c_str(), m, m, tag.c_str(), tag.c_str(), range,
                ok ? "" : "\n  GREŠKA PRI UPISU SLIKA");
}

} // namespace

int main(int argc, char** argv)
{
    std::vector<int> sizes = {1024, 2048, 4096, 8192};
    int  steps = 300, warmup = 30;
    bool withCpu = false;
    int  cpuMax = 4096, cpuSteps = 20, cpuThreads = 0;
    bool validate = false, bench = true;
    int  stressSeconds = 0, stressSize = 8192;
    int  erodeSteps = 0, erodeSize = 4096, imageMax = 2048;
    std::string imagesDir;
    float rain = 0.01f;
    bool  thermal = true;
    uint32_t seed = 42;
    std::string csvPath, tag;

    try {
        for (int i = 1; i < argc; ++i) {
            const std::string_view arg = argv[i];
            auto next = [&]() -> const char* {
                if (i + 1 >= argc)
                    throw std::invalid_argument("nedostaje vrijednost za " + std::string(arg));
                return argv[++i];
            };
            if (arg == "--help" || arg == "-h") { printUsage(); return 0; }
            else if (arg == "--sizes")        { sizes = parseSizes(next()); }
            else if (arg == "--steps")        { steps = std::max(1, std::stoi(next())); }
            else if (arg == "--warmup")       { warmup = std::max(0, std::stoi(next())); }
            else if (arg == "--cpu")          { withCpu = true; }
            else if (arg == "--cpu-max")      { cpuMax = std::stoi(next()); withCpu = true; }
            else if (arg == "--cpu-steps")    { cpuSteps = std::max(1, std::stoi(next())); }
            else if (arg == "--cpu-threads")  { cpuThreads = std::max(0, std::stoi(next())); }
            else if (arg == "--validate")     { validate = true; }
            else if (arg == "--no-bench")     { bench = false; }
            else if (arg == "--stress")       { stressSeconds = std::max(0, std::stoi(next())); }
            else if (arg == "--stress-size")  { stressSize = std::stoi(next()); }
            else if (arg == "--erode")        { erodeSteps = std::max(0, std::stoi(next())); }
            else if (arg == "--erode-size")   { erodeSize = std::stoi(next()); }
            else if (arg == "--images")       { imagesDir = next(); }
            else if (arg == "--image-max")    { imageMax = std::max(16, std::stoi(next())); }
            else if (arg == "--rain")         { rain = std::stof(next()); }
            else if (arg == "--no-thermal")   { thermal = false; }
            else if (arg == "--seed")         { seed = static_cast<uint32_t>(std::stoul(next())); }
            else if (arg == "--csv")          { csvPath = next(); }
            else if (arg == "--tag")          { tag = next(); }
            else if (arg == "--log") {
                const char* path = next();
                g_log = std::fopen(path, "ab");
                if (!g_log)
                    throw std::runtime_error(std::string("ne mogu otvoriti ") + path);
            }
            else {
                std::fprintf(stderr, "Nepoznata opcija: %s\n\n", argv[i]);
                printUsage();
                return 2;
            }
        }
        if (tag.empty())
            tag = computerName();

        std::string error;
        auto ctx = gpu::GlContext::createHidden(&error);
        if (!ctx)
            throw std::runtime_error("OpenGL kontekst: " + error);
        const gpu::GpuInfo info = gpu::queryGpuInfo();
        const std::string cpu = cpuName();
        char when[32] = "?";
        const std::time_t now = std::time(nullptr);
        if (const std::tm* tm = std::localtime(&now))
            std::strftime(when, sizeof when, "%Y-%m-%d %H:%M", tm);
        say("\ngpu_bench, %s, računar %s\n", when, computerName().c_str());
        say("GPU:  %s (%s)\n", info.renderer.c_str(), info.version.c_str());
        if (info.totalMemoryMB > 0)
            say("      memorija %lld MB, slobodno %lld MB; najveći bafer %lld MB\n", info.totalMemoryMB,
                        info.freeMemoryMB, info.maxBufferMB);
        else
            say("      najveći bafer %lld MB (memoriju kartice drajver ne javlja)\n", info.maxBufferMB);
        say("CPU:  %s, %d logičkih procesora%s\n", cpu.c_str(), parallel::defaultThreads(),
                    cpu::avx2Available() ? ", AVX2" : "");
        const Params p = benchParams(rain, thermal);
        say("Sim:  kiša %.3g, termalna erozija %s, dt %.3g, ćelija %.1f, %zu B po ćeliji na kartici\n",
                    static_cast<double>(p.rainRate), thermal ? "da" : "ne", static_cast<double>(p.dt),
                    static_cast<double>(kCellSize), gpu::GpuSimulation::bytesPerCell());

        int exitCode = 0;
        if (validate && !runValidate())
            exitCode = 1;

        if (bench) {
            say("\n== Mjerenje: %d koraka po mreži (+%d zagrijavanje)%s ==\n", steps, warmup,
                        withCpu ? ", uz CPU" : "");
            sayLine("   mreža     ćelija   GPU ms/korak  Mćelija/s  ~GB/s   fluks  ostalo  termal   MB na GPU"
                      "   CPU ms/korak  ubrzanje");
            for (int n : sizes) {
                if (!fitsInGpu(info, n))
                    continue;
                BenchRow r;
                try {
                    r = benchSize(n, warmup, steps, p, seed, withCpu, cpuMax, cpuSteps, cpuThreads);
                } catch (const std::exception& e) {
                    say("  %5d²: %s\n", n, e.what());
                    continue;
                }
                const double cells = static_cast<double>(n) * n;
                say("  %5d²  %9.0f   %10.3f  %9.0f  %5.0f  %6.3f  %6.3f  %6.3f  %10.0f", n, cells, r.gpuMs,
                            cells / (r.gpuMs * 1e3), bytesPerCellStep(thermal) * cells / (r.gpuMs * 1e6), r.fluxMs,
                            r.updateMs, r.thermalMs,
                            static_cast<double>(gpu::GpuSimulation::bytesPerCell()) * cells / (1 << 20));
                if (r.cpuMs > 0)
                    say("   %10.2f  %7.1fx", r.cpuMs, r.cpuMs / r.gpuMs);
                sayLine("");
                                if (!csvPath.empty())
                    appendCsv(csvPath, tag, info, cpu, r, steps, thermal);
            }
            if (withCpu)
                say("  (CPU: omp-pipe-avx2 ili najbliži dostupan, %s niti)\n",
                            cpuThreads > 0 ? std::to_string(cpuThreads).c_str() : "sve");
        }

        if (stressSeconds > 0 && fitsInGpu(info, stressSize))
            runStress(stressSize, stressSeconds, p, seed);
        if (erodeSteps > 0 && fitsInGpu(info, erodeSize))
            runErode(erodeSize, erodeSteps, p, seed, imagesDir, imageMax);
        return exitCode;
    } catch (const std::exception& e) {
        if (g_log)
            std::fprintf(g_log, "Greška: %s\n", e.what());
        std::fprintf(stderr, "Greška: %s\n", e.what());
        return 1;
    }
}
