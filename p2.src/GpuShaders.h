#pragma once

// Compute shaderi GPU simulacije (GLSL 4.30), ugrađeni u program kao tekst,
// da gpu_bench.exe radi bez ikakvih dodatnih fajlova.
//
// Formule su iste kao u p1.src/KernelsSeq.cpp, PipeFlux.h i ThermalCell.h,
// istim redoslijedom operacija; komentari ovdje opisuju samo ono što je
// drugačije na GPU. Svaka nit je jedna ćelija (x, y); grupa je 32 × 8 niti,
// pa 32 susjedne niti (jedan NVIDIA warp) čitaju 128 uzastopnih bajtova reda.
//
// Bafer po polju (binding):
//   0 b (čita)   1 b' (piše)   2 d   3 s (čita)   4 s' (piše)
//   5 fL  6 fR  7 fT  8 fB   9 u  10 v   11 r (stijena)   12 udio (rate / factor)

namespace erosion::gpu::shaders {

inline constexpr int kGroupX = 32;
inline constexpr int kGroupY = 8;

/// Zajednički početak svih shadera.
inline constexpr const char* kCommon = R"GLSL(
#version 430
layout(local_size_x = 32, local_size_y = 8) in;

uniform ivec2 u_Size; // širina, visina mreže

uint cellIndex(int x, int y) { return uint(y) * uint(u_Size.x) + uint(x); }
)GLSL";

/// Kiša i izvori: d1 = d + dt*kiša + Σ izvori (kao seq::addWater: prvo kiša,
/// pa izvori redom). Na CPU je to poseban prolaz preko cijele mreže; ovdje se
/// računa u letu, i za susjede, pa ne treba ni prolaz ni bafer za d1.
inline constexpr const char* kWaterSources = R"GLSL(
const int kMaxSources = 32;
uniform float u_RainAdd;              // dt * rainRate (0 = bez kiše)
uniform int   u_NumSources;
uniform vec4  u_Sources[kMaxSources]; // x, y, r², dt * rate

float withWater(float d, int x, int y)
{
    if (u_RainAdd != 0.0)
        d += u_RainAdd;
    for (int k = 0; k < u_NumSources; ++k) {
        vec4  s  = u_Sources[k];
        float dx = float(x - int(s.x));
        float dy = float(y - int(s.y));
        if (dx * dx + dy * dy <= s.z)
            d += s.w;
    }
    return d;
}
)GLSL";

/// Prolaz 1: kiša + fluks kroz virtualne cijevi + udio sedimenta po jedinici
/// fluksa (prvi prolaz seq::transportSedimentFlux).
inline constexpr const char* kFlux = R"GLSL(
layout(std430, binding = 0) readonly  buffer BufB  { float b[];  };
layout(std430, binding = 2) readonly  buffer BufD  { float d[];  };
layout(std430, binding = 5) buffer BufFL { float fL[]; };
layout(std430, binding = 6) buffer BufFR { float fR[]; };
layout(std430, binding = 7) buffer BufFT { float fT[]; };
layout(std430, binding = 8) buffer BufFB { float fB[]; };
layout(std430, binding = 12) writeonly buffer BufRate { float rate[]; };

uniform float u_K;        // dt * A * g / l
uniform float u_Keep;     // max(0, 1 - fluxDamping * dt)
uniform float u_CellArea; // l²
uniform float u_Dt;
uniform int   u_Rate;     // 1 = računaj udio za transport sedimenta

float newFlux(float oldFlux, float accel)
{
    return max(0.0, (accel < 0.0 ? oldFlux * u_Keep : oldFlux) + accel);
}

void main()
{
    int x = int(gl_GlobalInvocationID.x);
    int y = int(gl_GlobalInvocationID.y);
    int W = u_Size.x, H = u_Size.y;
    if (x >= W || y >= H)
        return;
    uint i = cellIndex(x, y);

    float di = withWater(d[i], x, y);
    float h  = b[i] + di;

    float l_ = 0.0, r_ = 0.0, t_ = 0.0, b_ = 0.0;
    if (x > 0)     l_ = newFlux(fL[i], u_K * (h - (b[i - 1u] + withWater(d[i - 1u], x - 1, y))));
    if (x < W - 1) r_ = newFlux(fR[i], u_K * (h - (b[i + 1u] + withWater(d[i + 1u], x + 1, y))));
    if (y > 0)     t_ = newFlux(fT[i], u_K * (h - (b[i - uint(W)] + withWater(d[i - uint(W)], x, y - 1))));
    if (y < H - 1) b_ = newFlux(fB[i], u_K * (h - (b[i + uint(W)] + withWater(d[i + uint(W)], x, y + 1))));

    float sum = l_ + r_ + t_ + b_;
    if (sum > 0.0) {
        float K = min(1.0, di * u_CellArea / (sum * u_Dt));
        l_ *= K;
        r_ *= K;
        t_ *= K;
        b_ *= K;
    }
    fL[i] = l_;
    fR[i] = r_;
    fT[i] = t_;
    fB[i] = b_;

    if (u_Rate != 0) {
        float outVol = (l_ + r_ + t_ + b_) * u_Dt;
        rate[i] = outVol > 1e-20 ? u_Dt / max(di * u_CellArea, outVol) : 0.0;
    }
}
)GLSL";

/// Prolaz 2: sve što od susjeda čita samo fluks, udio i teren (koji se u
/// ovom prolazu ne mijenjaju): transport sedimenta (drugi prolaz),
/// voda + brzina, erozija/depozicija, isparavanje. Kao "C" prolaz
/// omp::stepFused, samo što je ovdje cijela mreža jedan dispatch.
inline constexpr const char* kUpdate = R"GLSL(
layout(std430, binding = 0)  readonly  buffer BufB    { float bIn[];  };
layout(std430, binding = 1)  writeonly buffer BufBOut { float bOut[]; };
layout(std430, binding = 2)  buffer BufD { float d[]; };
layout(std430, binding = 3)  readonly  buffer BufS    { float sIn[];  };
layout(std430, binding = 4)  writeonly buffer BufSOut { float sOut[]; };
layout(std430, binding = 5)  readonly  buffer BufFL { float fL[]; };
layout(std430, binding = 6)  readonly  buffer BufFR { float fR[]; };
layout(std430, binding = 7)  readonly  buffer BufFT { float fT[]; };
layout(std430, binding = 8)  readonly  buffer BufFB { float fB[]; };
layout(std430, binding = 9)  writeonly buffer BufU  { float u[];  };
layout(std430, binding = 10) writeonly buffer BufV  { float v[];  };
layout(std430, binding = 11) buffer BufR { float r[]; };
layout(std430, binding = 12) readonly  buffer BufRate { float rate[]; };

uniform float u_Dt;
uniform float u_L;            // cellSize
uniform float u_InvCellArea;
uniform float u_MinDepth;     // minDepthForVelocity
uniform float u_Froude;       // maxFroude (0 = bez ograničenja)
uniform float u_Gravity;
uniform int   u_Erosion;      // erosionEnabled (uz flux transport)
uniform float u_Ks;           // min(1, Ks * dt)
uniform float u_Kd;           // min(1, Kd * dt)
uniform float u_MinTilt;
uniform float u_Capacity;
uniform float u_InvMaxDepth;  // 1 / Kdmax (0 = bez faktora)
uniform float u_RockK;        // clamp(rockErodibility, 0, 1)
uniform float u_EvapFactor;   // max(0, 1 - Ke * dt), 1 = bez isparavanja
uniform float u_InvOneL;      // 1 / l
uniform float u_InvTwoL;      // 1 / (2 l)

float invSpacing(int lo, int hi)
{
    return hi - lo == 2 ? u_InvTwoL : (hi > lo ? u_InvOneL : 0.0);
}

void main()
{
    int x = int(gl_GlobalInvocationID.x);
    int y = int(gl_GlobalInvocationID.y);
    int W = u_Size.x, H = u_Size.y;
    if (x >= W || y >= H)
        return;
    uint i  = cellIndex(x, y);
    uint uW = uint(W);

    float d1 = withWater(d[i], x, y);
    float out_ = fL[i] + fR[i] + fT[i] + fB[i];

    // Transport sedimenta: ostatak + ono što susjedi pošalju (gather).
    float s = sIn[i];
    if (u_Erosion != 0) {
        float value = s * max(0.0, 1.0 - out_ * rate[i]);
        if (x > 0)     value += sIn[i - 1u] * fR[i - 1u] * rate[i - 1u];
        if (x < W - 1) value += sIn[i + 1u] * fL[i + 1u] * rate[i + 1u];
        if (y > 0)     value += sIn[i - uW] * fB[i - uW] * rate[i - uW];
        if (y < H - 1) value += sIn[i + uW] * fT[i + uW] * rate[i + uW];
        s = value;
    }

    // Voda i brzina.
    float inL = x > 0     ? fR[i - 1u] : 0.0;
    float inR = x < W - 1 ? fL[i + 1u] : 0.0;
    float inT = y > 0     ? fB[i - uW] : 0.0;
    float inB = y < H - 1 ? fT[i + uW] : 0.0;
    float inflow = inL + inR + inT + inB;
    float d2 = max(0.0, d1 + u_Dt * (inflow - out_) * u_InvCellArea);

    float dWX  = 0.5 * (inL - fL[i] + fR[i] - inR);
    float dWY  = 0.5 * (inT - fT[i] + fB[i] - inB);
    float dBar = 0.5 * (d1 + d2);
    float inv  = dBar > u_MinDepth ? 1.0 / (u_L * max(dBar, u_MinDepth)) : 0.0;
    float ui = dWX * inv;
    float vi = dWY * inv;
    if (u_Froude > 0.0) {
        float vmax   = u_Froude * sqrt(u_Gravity * dBar);
        float speed2 = ui * ui + vi * vi;
        if (speed2 > vmax * vmax) {
            float scale = vmax / sqrt(speed2);
            ui *= scale;
            vi *= scale;
        }
    }
    u[i] = ui;
    v[i] = vi;

    // Erozija i depozicija (teren susjeda iz bIn, koji se ovdje ne mijenja).
    float bi = bIn[i];
    float bNew = bi;
    if (u_Erosion != 0) {
        int xl = x > 0 ? x - 1 : x;
        int xr = x < W - 1 ? x + 1 : x;
        int yu = y > 0 ? y - 1 : y;
        int yd = y < H - 1 ? y + 1 : y;
        float gx = (bIn[cellIndex(xr, y)] - bIn[cellIndex(xl, y)]) * invSpacing(xl, xr);
        float gy = (bIn[cellIndex(x, yd)] - bIn[cellIndex(x, yu)]) * invSpacing(yu, yd);
        float grad2 = gx * gx + gy * gy;
        float sinA  = max(u_MinTilt, sqrt(grad2 / (1.0 + grad2)));
        float speed = sqrt(ui * ui + vi * vi);
        float lmax  = u_InvMaxDepth > 0.0 ? min(1.0, d2 * u_InvMaxDepth) : 1.0;
        float C     = u_Capacity * sinA * speed * lmax;

        if (C > s) {
            float wanted = u_Ks * (C - s);
            float rock   = min(r[i], bi);
            float soil   = bi - rock;
            if (wanted < soil) {
                bNew = bi - wanted;
                s += wanted;
            } else {
                float fromRock = (wanted - soil) * u_RockK;
                float rockNew  = rock - fromRock;
                r[i] = rockNew;
                bNew = rockNew;
                s += soil + fromRock;
            }
        } else {
            float amount = u_Kd * (s - C);
            bNew = bi + amount;
            s -= amount;
        }
    }

    bOut[i] = bNew;
    sOut[i] = s;
    d[i]    = d2 * u_EvapFactor;
}
)GLSL";

/// Zajedničko za termalnu eroziju (p1.src/ThermalCell.h).
inline constexpr const char* kThermalCommon = R"GLSL(
uniform float u_DropStraight; // l * tan(talus)
uniform float u_DropDiagonal; // l * sqrt(2) * tan(talus)
uniform float u_KHalf;        // min(1, Kt * dt) / 2

float maxDrop(int dx, int dy) { return (dx != 0 && dy != 0) ? u_DropDiagonal : u_DropStraight; }
)GLSL";

/// Termalna erozija, prolaz 1: factor = odneseno / Σ višaka.
inline constexpr const char* kThermalA = R"GLSL(
layout(std430, binding = 0)  readonly  buffer BufB    { float b[];      };
layout(std430, binding = 11) readonly  buffer BufR    { float rock[];   };
layout(std430, binding = 12) writeonly buffer BufRate { float factor[]; };

void main()
{
    int x = int(gl_GlobalInvocationID.x);
    int y = int(gl_GlobalInvocationID.y);
    int W = u_Size.x, H = u_Size.y;
    if (x >= W || y >= H)
        return;
    uint  i  = cellIndex(x, y);
    float bi = b[i];
    float sum = 0.0, maxExcess = 0.0;
    for (int dy = -1; dy <= 1; ++dy) {
        int ny = y + dy;
        if (ny < 0 || ny >= H)
            continue;
        for (int dx = -1; dx <= 1; ++dx) {
            int nx = x + dx;
            if ((dx == 0 && dy == 0) || nx < 0 || nx >= W)
                continue;
            float e = (bi - b[cellIndex(nx, ny)]) - maxDrop(dx, dy);
            if (e > 0.0) {
                sum += e;
                maxExcess = max(maxExcess, e);
            }
        }
    }
    float f = 0.0;
    if (sum > 0.0) {
        float soil = bi - min(rock[i], bi);
        float out_ = min(soil, u_KHalf * maxExcess);
        f = out_ > 0.0 ? out_ / sum : 0.0;
    }
    factor[i] = f;
}
)GLSL";

/// Termalna erozija, prolaz 2: nova visina = b - poslano + primljeno.
inline constexpr const char* kThermalB = R"GLSL(
layout(std430, binding = 0)  readonly  buffer BufB    { float b[];      };
layout(std430, binding = 1)  writeonly buffer BufBOut { float bOut[];   };
layout(std430, binding = 11) readonly  buffer BufR    { float rock[];   };
layout(std430, binding = 12) readonly  buffer BufRate { float factor[]; };

void main()
{
    int x = int(gl_GlobalInvocationID.x);
    int y = int(gl_GlobalInvocationID.y);
    int W = u_Size.x, H = u_Size.y;
    if (x >= W || y >= H)
        return;
    uint  i  = cellIndex(x, y);
    float bi = b[i];
    float fi = factor[i];
    float lost = 0.0, gained = 0.0;
    for (int dy = -1; dy <= 1; ++dy) {
        int ny = y + dy;
        if (ny < 0 || ny >= H)
            continue;
        for (int dx = -1; dx <= 1; ++dx) {
            int nx = x + dx;
            if ((dx == 0 && dy == 0) || nx < 0 || nx >= W)
                continue;
            uint  j    = cellIndex(nx, ny);
            float drop = maxDrop(dx, dy);
            float eOut = (bi - b[j]) - drop;
            float eIn  = (b[j] - bi) - drop;
            if (eOut > 0.0)
                lost += fi * eOut;
            if (eIn > 0.0)
                gained += factor[j] * eIn;
        }
    }
    bOut[i] = max(bi - lost + gained, min(rock[i], bi));
}
)GLSL";

/// Postavljanje stijene (kao p1.src/Bedrock.cpp):
///   u_Mode 0: r = b - soilDepth            (setBedrockUniformSoil)
///   u_Mode 1: r = min(b, r), ne-konačno -> kNoBedrock (setBedrockHeights,
///             r je prethodno upisan s CPU-a)
inline constexpr const char* kBedrock = R"GLSL(
layout(std430, binding = 0)  readonly buffer BufB { float b[];    };
layout(std430, binding = 11) buffer BufR { float rock[]; };
uniform int   u_Mode;
uniform float u_SoilDepth;
const float kNoBedrock = -3.40282347e+38;

void main()
{
    int x = int(gl_GlobalInvocationID.x);
    int y = int(gl_GlobalInvocationID.y);
    if (x >= u_Size.x || y >= u_Size.y)
        return;
    uint i = cellIndex(x, y);
    if (u_Mode == 0) {
        rock[i] = b[i] - u_SoilDepth;
    } else {
        float h = rock[i];
        rock[i] = (isinf(h) || isnan(h)) ? kNoBedrock : min(b[i], h);
    }
}
)GLSL";

} // namespace erosion::gpu::shaders
