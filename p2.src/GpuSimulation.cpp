#include "erosion_gpu/GpuSimulation.h"

#include "GlFunctions.h"
#include "GpuShaders.h"
#include "ThermalCell.h" // p1.src: iste konstante termalne erozije kao na CPU

#include "erosion/Grid.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>

namespace erosion::gpu {

namespace {

// GL_NVX_gpu_memory_info (samo NVIDIA), vrijednosti u KB.
constexpr GLenum kNvxTotalMemory = 0x9048;
constexpr GLenum kNvxFreeMemory  = 0x9049;

void loadGl()
{
    std::string error;
    if (!gl::load(&error))
        throw std::runtime_error("GPU: " + error);
}

/// Isprazni red GL grešaka (da sljedeća provjera vidi samo novu grešku).
void drainErrors()
{
    for (int k = 0; k < 16 && gl::GetError() != GL_NO_ERROR; ++k) {
    }
}

std::string glErrorName(GLenum e)
{
    switch (e) {
    case GL_INVALID_ENUM:      return "GL_INVALID_ENUM";
    case GL_INVALID_VALUE:     return "GL_INVALID_VALUE";
    case GL_INVALID_OPERATION: return "GL_INVALID_OPERATION";
    case GL_OUT_OF_MEMORY:     return "GL_OUT_OF_MEMORY";
    default: {
        char buf[32];
        std::snprintf(buf, sizeof buf, "0x%04X", e);
        return buf;
    }
    }
}

void checkGl(const char* what)
{
    const GLenum e = gl::GetError();
    if (e != GL_NO_ERROR)
        throw std::runtime_error(std::string("GPU: ") + what + ": " + glErrorName(e));
}

GLuint compileProgram(std::initializer_list<const char*> parts, const char* name)
{
    std::vector<const char*> sources(parts);
    const GLuint shader = gl::CreateShader(GL_COMPUTE_SHADER);
    gl::ShaderSource(shader, static_cast<GLsizei>(sources.size()), sources.data(), nullptr);
    gl::CompileShader(shader);
    GLint ok = 0;
    gl::GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        gl::GetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);
        std::string log(static_cast<std::size_t>(std::max(len, 1)), '\0');
        gl::GetShaderInfoLog(shader, len, nullptr, log.data());
        gl::DeleteShader(shader);
        throw std::runtime_error(std::string("GPU: shader ") + name + " se ne prevodi:\n" + log);
    }
    const GLuint program = gl::CreateProgram();
    gl::AttachShader(program, shader);
    gl::LinkProgram(program);
    gl::DeleteShader(shader); // ostaje dok je zakačen za program
    gl::GetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        gl::GetProgramiv(program, GL_INFO_LOG_LENGTH, &len);
        std::string log(static_cast<std::size_t>(std::max(len, 1)), '\0');
        gl::GetProgramInfoLog(program, len, nullptr, log.data());
        gl::DeleteProgram(program);
        throw std::runtime_error(std::string("GPU: shader ") + name + " se ne linkuje:\n" + log);
    }
    return program;
}

} // namespace

GpuInfo queryGpuInfo()
{
    loadGl();
    GpuInfo info;
    auto str = [](GLenum e) {
        const GLubyte* s = gl::GetString(e);
        return s ? std::string(reinterpret_cast<const char*>(s)) : std::string();
    };
    info.vendor   = str(GL_VENDOR);
    info.renderer = str(GL_RENDERER);
    info.version  = str(GL_VERSION);

    GLint64 maxBlock = 0;
    gl::GetInteger64v(GL_MAX_SHADER_STORAGE_BLOCK_SIZE, &maxBlock);
    info.maxBufferMB = static_cast<long long>(maxBlock / (1024 * 1024));

    drainErrors();
    GLint kb = 0;
    gl::GetIntegerv(kNvxTotalMemory, &kb);
    if (gl::GetError() == GL_NO_ERROR && kb > 0) {
        info.totalMemoryMB = kb / 1024;
        gl::GetIntegerv(kNvxFreeMemory, &kb);
        info.freeMemoryMB = gl::GetError() == GL_NO_ERROR ? kb / 1024 : -1;
    }
    drainErrors();
    return info;
}

// Lokacije uniform varijabli, po programu.
struct GpuSimulation::Locations {
    struct Sources {
        GLint rain = -1, count = -1, data = -1;
    };
    // Prolaz 1
    GLint   fSize = -1, fK = -1, fKeep = -1, fCellArea = -1, fDt = -1, fRate = -1;
    Sources fSrc;
    // Prolaz 2
    GLint uSize = -1, uDt = -1, uL = -1, uInvCellArea = -1, uMinDepth = -1, uFroude = -1, uGravity = -1;
    GLint uErosion = -1, uKs = -1, uKd = -1, uMinTilt = -1, uCapacity = -1, uInvMaxDepth = -1;
    GLint uRockK = -1, uEvap = -1, uInvOneL = -1, uInvTwoL = -1;
    Sources uSrc;
    // Termalna erozija (A i B), stijena
    GLint taSize = -1, taStraight = -1, taDiagonal = -1, taKHalf = -1;
    GLint tbSize = -1, tbStraight = -1, tbDiagonal = -1, tbKHalf = -1;
    GLint brSize = -1, brMode = -1, brSoil = -1;
};

GpuSimulation::GpuSimulation(int width, int height, float cellSize, const float* terrain, const Params& params)
    : m_params(params)
{
    init(width, height, cellSize);
    upload(m_buffers[B0], terrain);
    for (Buf b : {B1, D, S0, S1, FL, FR, FT, FB, U, V, RATE})
        fill(m_buffers[b], 0.0f);
    fill(m_buffers[R], kNoBedrock);
    checkGl("početno stanje");
}

GpuSimulation::GpuSimulation(const Grid& grid, const Params& params)
    : m_params(params)
{
    init(grid.width, grid.height, grid.cellSize);
    upload(m_buffers[B0], grid.b.data());
    upload(m_buffers[D], grid.d.data());
    upload(m_buffers[S0], grid.s.data());
    upload(m_buffers[FL], grid.fL.data());
    upload(m_buffers[FR], grid.fR.data());
    upload(m_buffers[FT], grid.fT.data());
    upload(m_buffers[FB], grid.fB.data());
    upload(m_buffers[U], grid.u.data());
    upload(m_buffers[V], grid.v.data());
    upload(m_buffers[R], grid.r.data());
    for (Buf b : {B1, S1, RATE})
        fill(m_buffers[b], 0.0f);
    checkGl("početno stanje");
}

void GpuSimulation::init(int width, int height, float cellSize)
{
    if (width < 1 || height < 1)
        throw std::invalid_argument("GPU: mreža mora imati barem 1 x 1 ćeliju");
    loadGl();
    m_width    = width;
    m_height   = height;
    m_cellSize = cellSize;

    const auto bufferBytes = static_cast<GLint64>(width) * height * static_cast<GLint64>(sizeof(float));
    GLint64 maxBlock = 0;
    gl::GetInteger64v(GL_MAX_SHADER_STORAGE_BLOCK_SIZE, &maxBlock);
    if (bufferBytes > maxBlock) {
        char buf[160];
        std::snprintf(buf, sizeof buf,
                      "GPU: polje %dx%d (%lld MB) je veće od najvećeg bafera koji drajver dozvoljava (%lld MB)",
                      width, height, static_cast<long long>(bufferBytes >> 20),
                      static_cast<long long>(maxBlock >> 20));
        throw std::runtime_error(buf);
    }

    m_loc = new Locations();
    drainErrors();
    gl::GenBuffers(kBufCount, m_buffers);
    for (GLuint buffer : m_buffers) {
        gl::BindBuffer(GL_SHADER_STORAGE_BUFFER, buffer);
        gl::BufferData(GL_SHADER_STORAGE_BUFFER, bufferBytes, nullptr, GL_DYNAMIC_COPY);
        const GLenum e = gl::GetError();
        if (e != GL_NO_ERROR) {
            gl::BindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
            gl::DeleteBuffers(kBufCount, m_buffers);
            std::fill(std::begin(m_buffers), std::end(m_buffers), 0u);
            delete m_loc;
            m_loc = nullptr;
            char buf[160];
            std::snprintf(buf, sizeof buf, "GPU: nema mjesta za mrežu %dx%d (%.2f GB na kartici): %s",
                          width, height, static_cast<double>(gpuBytes()) / (1u << 30),
                          glErrorName(e).c_str());
            throw std::runtime_error(buf);
        }
    }
    gl::BindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
    buildPrograms();
}

void GpuSimulation::buildPrograms()
{
    using namespace shaders;
    m_progFlux     = compileProgram({kCommon, kWaterSources, kFlux}, "flux");
    m_progUpdate   = compileProgram({kCommon, kWaterSources, kUpdate}, "update");
    m_progThermalA = compileProgram({kCommon, kThermalCommon, kThermalA}, "thermalA");
    m_progThermalB = compileProgram({kCommon, kThermalCommon, kThermalB}, "thermalB");
    m_progBedrock  = compileProgram({kCommon, kBedrock}, "bedrock");

    Locations& L = *m_loc;
    auto loc = [](GLuint program, const char* name) { return gl::GetUniformLocation(program, name); };
    auto sources = [&](GLuint program) {
        return Locations::Sources{loc(program, "u_RainAdd"), loc(program, "u_NumSources"),
                                  loc(program, "u_Sources")};
    };

    L.fSize     = loc(m_progFlux, "u_Size");
    L.fK        = loc(m_progFlux, "u_K");
    L.fKeep     = loc(m_progFlux, "u_Keep");
    L.fCellArea = loc(m_progFlux, "u_CellArea");
    L.fDt       = loc(m_progFlux, "u_Dt");
    L.fRate     = loc(m_progFlux, "u_Rate");
    L.fSrc      = sources(m_progFlux);

    L.uSize        = loc(m_progUpdate, "u_Size");
    L.uDt          = loc(m_progUpdate, "u_Dt");
    L.uL           = loc(m_progUpdate, "u_L");
    L.uInvCellArea = loc(m_progUpdate, "u_InvCellArea");
    L.uMinDepth    = loc(m_progUpdate, "u_MinDepth");
    L.uFroude      = loc(m_progUpdate, "u_Froude");
    L.uGravity     = loc(m_progUpdate, "u_Gravity");
    L.uErosion     = loc(m_progUpdate, "u_Erosion");
    L.uKs          = loc(m_progUpdate, "u_Ks");
    L.uKd          = loc(m_progUpdate, "u_Kd");
    L.uMinTilt     = loc(m_progUpdate, "u_MinTilt");
    L.uCapacity    = loc(m_progUpdate, "u_Capacity");
    L.uInvMaxDepth = loc(m_progUpdate, "u_InvMaxDepth");
    L.uRockK       = loc(m_progUpdate, "u_RockK");
    L.uEvap        = loc(m_progUpdate, "u_EvapFactor");
    L.uInvOneL     = loc(m_progUpdate, "u_InvOneL");
    L.uInvTwoL     = loc(m_progUpdate, "u_InvTwoL");
    L.uSrc         = sources(m_progUpdate);

    L.taSize     = loc(m_progThermalA, "u_Size");
    L.taStraight = loc(m_progThermalA, "u_DropStraight");
    L.taDiagonal = loc(m_progThermalA, "u_DropDiagonal");
    L.taKHalf    = loc(m_progThermalA, "u_KHalf");
    L.tbSize     = loc(m_progThermalB, "u_Size");
    L.tbStraight = loc(m_progThermalB, "u_DropStraight");
    L.tbDiagonal = loc(m_progThermalB, "u_DropDiagonal");
    L.tbKHalf    = loc(m_progThermalB, "u_KHalf");

    L.brSize = loc(m_progBedrock, "u_Size");
    L.brMode = loc(m_progBedrock, "u_Mode");
    L.brSoil = loc(m_progBedrock, "u_SoilDepth");
    checkGl("pravljenje shadera");
}

GpuSimulation::~GpuSimulation()
{
    if (!m_queryPending.empty())
        gl::DeleteQueries(static_cast<GLsizei>(m_queryPending.size()), m_queryPending.data());
    if (!m_queryPool.empty())
        gl::DeleteQueries(static_cast<GLsizei>(m_queryPool.size()), m_queryPool.data());
    for (GLuint p : {m_progFlux, m_progUpdate, m_progThermalA, m_progThermalB, m_progBedrock})
        if (p)
            gl::DeleteProgram(p);
    if (m_buffers[0])
        gl::DeleteBuffers(kBufCount, m_buffers);
    delete m_loc;
}

std::size_t GpuSimulation::bytesPerCell()
{
    return kBufCount * sizeof(float);
}

std::size_t GpuSimulation::gpuBytes() const
{
    return bytesPerCell() * static_cast<std::size_t>(m_width) * static_cast<std::size_t>(m_height);
}

void GpuSimulation::upload(unsigned buffer, const float* data)
{
    const auto bytes = static_cast<GLsizeiptr>(static_cast<std::size_t>(m_width) * m_height * sizeof(float));
    gl::BindBuffer(GL_COPY_WRITE_BUFFER, buffer);
    gl::BufferSubData(GL_COPY_WRITE_BUFFER, 0, bytes, data);
    gl::BindBuffer(GL_COPY_WRITE_BUFFER, 0);
}

void GpuSimulation::fill(unsigned buffer, float value)
{
    gl::BindBuffer(GL_COPY_WRITE_BUFFER, buffer);
    gl::ClearBufferData(GL_COPY_WRITE_BUFFER, GL_R32F, GL_RED, GL_FLOAT, &value);
    gl::BindBuffer(GL_COPY_WRITE_BUFFER, 0);
}

void GpuSimulation::download(unsigned buffer, float* out) const
{
    // Upisi iz shadera moraju biti vidljivi glGetBufferSubData-u.
    gl::MemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);
    const auto bytes = static_cast<GLsizeiptr>(static_cast<std::size_t>(m_width) * m_height * sizeof(float));
    gl::BindBuffer(GL_COPY_READ_BUFFER, buffer);
    gl::GetBufferSubData(GL_COPY_READ_BUFFER, 0, bytes, out);
    gl::BindBuffer(GL_COPY_READ_BUFFER, 0);
}

void GpuSimulation::bindStepBuffers() const
{
    const int curB = m_cur & 1;        // bit 0: koji teren
    const int curS = (m_cur >> 1) & 1; // bit 1: koji sediment
    gl::BindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, m_buffers[B0 + curB]);
    gl::BindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, m_buffers[B0 + (curB ^ 1)]);
    gl::BindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, m_buffers[D]);
    gl::BindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, m_buffers[S0 + curS]);
    gl::BindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, m_buffers[S0 + (curS ^ 1)]);
    for (int k = 0; k < 4; ++k)
        gl::BindBufferBase(GL_SHADER_STORAGE_BUFFER, 5 + k, m_buffers[FL + k]);
    gl::BindBufferBase(GL_SHADER_STORAGE_BUFFER, 9, m_buffers[U]);
    gl::BindBufferBase(GL_SHADER_STORAGE_BUFFER, 10, m_buffers[V]);
    gl::BindBufferBase(GL_SHADER_STORAGE_BUFFER, 11, m_buffers[R]);
    gl::BindBufferBase(GL_SHADER_STORAGE_BUFFER, 12, m_buffers[RATE]);
}

void GpuSimulation::dispatch() const
{
    gl::DispatchCompute(static_cast<GLuint>((m_width + shaders::kGroupX - 1) / shaders::kGroupX),
                        static_cast<GLuint>((m_height + shaders::kGroupY - 1) / shaders::kGroupY), 1);
}

void GpuSimulation::addSource(const WaterSource& source)
{
    if (static_cast<int>(m_sources.size()) >= kMaxSources - 1) // jedno mjesto za četkicu
        throw std::length_error("GPU: najviše " + std::to_string(kMaxSources - 1) + " izvora");
    m_sources.push_back(source);
}

void GpuSimulation::setSourceUniforms(unsigned /*program*/, int locSources, int locCount, int locRain)
{
    gl::Uniform1f(locRain, m_params.rainRate != 0.0f ? m_params.dt * m_params.rainRate : 0.0f);
    const int n = static_cast<int>(m_sourceData.size() / 4);
    gl::Uniform1i(locCount, n);
    if (n > 0)
        gl::Uniform4fv(locSources, n, m_sourceData.data());
}

void GpuSimulation::step()
{
    const Params& p = m_params;
    const bool erosion = p.erosionEnabled;
    if (erosion && p.sedimentTransport != SedimentTransport::Flux)
        throw std::invalid_argument("GPU: podržan je samo konzervativni transport (SedimentTransport::Flux)");

    // Izvori ovog koraka: trajni + četkica. Isti izrazi kao seq::addWater.
    m_sourceData.clear();
    auto pushSource = [&](const WaterSource& s) {
        m_sourceData.insert(m_sourceData.end(), {static_cast<float>(s.x), static_cast<float>(s.y),
                                                 s.radius * s.radius, p.dt * s.rate});
    };
    for (const WaterSource& s : m_sources)
        pushSource(s);
    if (m_hasBrush)
        pushSource(m_brush);

    GLuint q[4] = {};
    if (m_profiling) {
        if (m_queryPool.size() < 4) {
            const std::size_t old = m_queryPool.size();
            m_queryPool.resize(old + 64);
            gl::GenQueries(64, m_queryPool.data() + old);
        }
        for (GLuint& id : q) {
            id = m_queryPool.back();
            m_queryPool.pop_back();
            m_queryPending.push_back(id);
        }
        gl::QueryCounter(q[0], GL_TIMESTAMP);
    }

    const Locations& L = *m_loc;
    const float l = m_cellSize;
    bindStepBuffers();

    // ── Prolaz 1: kiša + fluks + udio ────────────────────────────────────────
    gl::UseProgram(m_progFlux);
    gl::Uniform2i(L.fSize, m_width, m_height);
    gl::Uniform1f(L.fK, p.dt * p.pipeArea * p.gravity / l);
    gl::Uniform1f(L.fKeep, std::max(0.0f, 1.0f - p.fluxDamping * p.dt));
    gl::Uniform1f(L.fCellArea, l * l);
    gl::Uniform1f(L.fDt, p.dt);
    gl::Uniform1i(L.fRate, erosion ? 1 : 0);
    setSourceUniforms(m_progFlux, L.fSrc.data, L.fSrc.count, L.fSrc.rain);
    dispatch();
    gl::MemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
    if (m_profiling)
        gl::QueryCounter(q[1], GL_TIMESTAMP);

    // ── Prolaz 2: transport + voda + erozija + isparavanje ───────────────────
    gl::UseProgram(m_progUpdate);
    gl::Uniform2i(L.uSize, m_width, m_height);
    gl::Uniform1f(L.uDt, p.dt);
    gl::Uniform1f(L.uL, l);
    gl::Uniform1f(L.uInvCellArea, 1.0f / (l * l));
    gl::Uniform1f(L.uMinDepth, p.minDepthForVelocity);
    gl::Uniform1f(L.uFroude, p.maxFroude);
    gl::Uniform1f(L.uGravity, p.gravity);
    gl::Uniform1i(L.uErosion, erosion ? 1 : 0);
    gl::Uniform1f(L.uKs, std::min(1.0f, p.dissolvingRate * p.dt));
    gl::Uniform1f(L.uKd, std::min(1.0f, p.depositionRate * p.dt));
    gl::Uniform1f(L.uMinTilt, p.minTilt);
    gl::Uniform1f(L.uCapacity, p.sedimentCapacity);
    gl::Uniform1f(L.uInvMaxDepth, p.maxErosionDepth > 0.0f ? 1.0f / p.maxErosionDepth : 0.0f);
    gl::Uniform1f(L.uRockK, std::clamp(p.rockErodibility, 0.0f, 1.0f));
    gl::Uniform1f(L.uEvap, p.evaporationRate == 0.0f ? 1.0f
                                                     : std::max(0.0f, 1.0f - p.evaporationRate * p.dt));
    gl::Uniform1f(L.uInvOneL, 1.0f / (1.0f * l));
    gl::Uniform1f(L.uInvTwoL, 1.0f / (2.0f * l));
    setSourceUniforms(m_progUpdate, L.uSrc.data, L.uSrc.count, L.uSrc.rain);
    dispatch();
    gl::MemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
    m_cur ^= 3; // novi teren i sediment su u drugom baferu
    if (m_profiling)
        gl::QueryCounter(q[2], GL_TIMESTAMP);

    // ── Prolazi 3 i 4: termalna erozija ──────────────────────────────────────
    if (p.thermalEnabled) {
        const thermal::Consts c = thermal::makeConsts(m_width, m_height, l, p.talusAngleDeg,
                                                      p.thermalRate, p.dt);
        const float straight = c.maxDrop[1][0];
        const float diagonal = c.maxDrop[0][0];
        const int   curB     = m_cur & 1;
        gl::BindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, m_buffers[B0 + curB]);
        gl::BindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, m_buffers[B0 + (curB ^ 1)]);

        gl::UseProgram(m_progThermalA);
        gl::Uniform2i(L.taSize, m_width, m_height);
        gl::Uniform1f(L.taStraight, straight);
        gl::Uniform1f(L.taDiagonal, diagonal);
        gl::Uniform1f(L.taKHalf, c.kHalf);
        dispatch();
        gl::MemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);

        gl::UseProgram(m_progThermalB);
        gl::Uniform2i(L.tbSize, m_width, m_height);
        gl::Uniform1f(L.tbStraight, straight);
        gl::Uniform1f(L.tbDiagonal, diagonal);
        gl::Uniform1f(L.tbKHalf, c.kHalf);
        dispatch();
        gl::MemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
        m_cur ^= 1; // samo teren
    }
    if (m_profiling)
        gl::QueryCounter(q[3], GL_TIMESTAMP);
    gl::UseProgram(0);

    ++m_stepCount;
    m_time += p.dt;

    // Ne gomilati previše neočitanih upita.
    if (m_queryPending.size() >= 4096)
        resolveQueries();
}

void GpuSimulation::run(int n)
{
    for (int i = 0; i < n; ++i)
        step();
}

void GpuSimulation::finish() const
{
    gl::Finish();
}

void GpuSimulation::resolveQueries()
{
    for (std::size_t k = 0; k + 3 < m_queryPending.size(); k += 4) {
        GLuint64 t[4] = {};
        for (int j = 0; j < 4; ++j)
            gl::GetQueryObjectui64v(m_queryPending[k + j], GL_QUERY_RESULT, &t[j]);
        m_timings.flux    += static_cast<double>(t[1] - t[0]) * 1e-6;
        m_timings.update  += static_cast<double>(t[2] - t[1]) * 1e-6;
        m_timings.thermal += static_cast<double>(t[3] - t[2]) * 1e-6;
        ++m_timings.steps;
    }
    m_queryPool.insert(m_queryPool.end(), m_queryPending.begin(), m_queryPending.end());
    m_queryPending.clear();
}

const GpuTimings& GpuSimulation::timings()
{
    resolveQueries();
    return m_timings;
}

void GpuSimulation::resetTimings()
{
    resolveQueries();
    m_timings = {};
}

void GpuSimulation::setBedrockUniformSoil(float soilDepth)
{
    if (!std::isfinite(soilDepth)) { // beskonačno tlo = nema stijene (kao Bedrock.cpp)
        clearBedrock();
        return;
    }
    bindStepBuffers();
    gl::UseProgram(m_progBedrock);
    gl::Uniform2i(m_loc->brSize, m_width, m_height);
    gl::Uniform1i(m_loc->brMode, 0);
    gl::Uniform1f(m_loc->brSoil, std::max(0.0f, soilDepth));
    dispatch();
    gl::MemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
    gl::UseProgram(0);
}

void GpuSimulation::setBedrockHeights(const float* heights)
{
    upload(m_buffers[R], heights);
    bindStepBuffers();
    gl::UseProgram(m_progBedrock);
    gl::Uniform2i(m_loc->brSize, m_width, m_height);
    gl::Uniform1i(m_loc->brMode, 1);
    dispatch();
    gl::MemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
    gl::UseProgram(0);
}

void GpuSimulation::clearBedrock()
{
    fill(m_buffers[R], kNoBedrock);
}

unsigned GpuSimulation::terrainBuffer() const { return m_buffers[B0 + (m_cur & 1)]; }
unsigned GpuSimulation::waterBuffer() const { return m_buffers[D]; }
unsigned GpuSimulation::sedimentBuffer() const { return m_buffers[S0 + ((m_cur >> 1) & 1)]; }
unsigned GpuSimulation::bedrockBuffer() const { return m_buffers[R]; }

void GpuSimulation::downloadTerrain(float* out) const { download(terrainBuffer(), out); }
void GpuSimulation::downloadWater(float* out) const { download(waterBuffer(), out); }
void GpuSimulation::downloadSediment(float* out) const { download(sedimentBuffer(), out); }
void GpuSimulation::downloadBedrock(float* out) const { download(bedrockBuffer(), out); }

void GpuSimulation::download(Grid& grid) const
{
    if (grid.width != m_width || grid.height != m_height || grid.cellSize != m_cellSize)
        grid.resize(m_width, m_height, m_cellSize);
    downloadTerrain(grid.b.data());
    downloadWater(grid.d.data());
    downloadSediment(grid.s.data());
    download(m_buffers[FL], grid.fL.data());
    download(m_buffers[FR], grid.fR.data());
    download(m_buffers[FT], grid.fT.data());
    download(m_buffers[FB], grid.fB.data());
    download(m_buffers[U], grid.u.data());
    download(m_buffers[V], grid.v.data());
    downloadBedrock(grid.r.data());
}

} // namespace erosion::gpu
