#include "viewport.h"

#include <algorithm>
#include <cmath>
#include <filesystem>

#include <glad/gl.h>

#include "stb_image.h"  // implementation lives in app_state.cpp

#include "log.h"

namespace studio {
namespace {

// Wind and water motion: GLSL port of integrations/shaders/MimeaFlow.hlsl (keep the two identical; model and
// sources in integrations/WIND.md). Mimea frame: Y up, metres, plant base at the origin.
const char* kMeshVS = R"(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNrm;
layout(location = 2) in vec2 aUv;
layout(location = 3) in vec2 aWind;     // branch bend weight, limb phase
layout(location = 4) in vec3 aCol;      // vertex colour: per-leaf variation x baked AO (white when absent)
layout(location = 5) in vec2 aFlutter;  // leaf flutter weight, leaf phase
uniform mat4 uViewProj;
uniform float uTime;
uniform vec4 uPlant, uPlant2, uWindV, uWater, uWater2;
uniform int uFlowOn;
out vec3 vNrm;
out vec2 vUv;
out vec3 vCol;
out vec3 vPos;
const float TAU = 6.2831853;
float lean(float u, float s, float m, float k) { return m * (1.0 - exp(-pow(max(u, 0.0) / max(s, 1e-3), k))); }
vec3 bend(vec3 p, float phi, float H, vec3 dir, vec3 side) {
    if (abs(phi) < 1e-4) return p;
    float u = dot(p, dir), v = dot(p, side), y = max(p.y, 0.0);
    float a = phi * min(y / H, 1.0);
    float r = H / phi;
    float X = r * (1.0 - cos(a)), Y = r * sin(a) + max(p.y - H, 0.0) * cos(a);
    X += max(p.y - H, 0.0) * sin(a);
    return dir * (X + u * cos(a)) + vec3(0.0, Y - u * sin(a) + min(p.y, 0.0), 0.0) + side * v;
}
vec3 flow(vec3 p, vec3 n, vec2 uv1, vec2 uv2, vec4 plant, vec4 plant2, vec3 pivot, vec4 wind, vec4 water, vec4 water2, float t) {
    float inWater = plant.x;
    float H = max(plant.y, 0.01), swayHz = plant.z, leanSpeed = plant.w;
    float maxLean = plant2.x, leafSize = plant2.y, flutterHz = plant2.z, stemBend = plant2.w;
    vec3 p0 = p;
    float Ue = 0.0;
    vec3 up = vec3(0.0, 1.0, 0.0);
    vec2 d2 = inWater > 0.5 ? water.xy : wind.xy;
    d2 = d2 / max(length(d2), 1e-4);
    vec3 dir = vec3(d2.x, 0.0, d2.y);
    vec3 side = vec3(-d2.y, 0.0, d2.x);
    float s = dot(pivot.xz + p.xz, d2);
    float rnd = fract(dot(pivot.xz, vec2(0.7548776, 0.5698403)));
    float theta, load, osc, leafEnv;
    if (inWater > 0.5) {
        float T = max(water2.x, 0.5), L = max(water2.y, 1.0);
        float ph = TAU * (s / L - t / T);
        float A = water.w * T / TAU;
        float reach = clamp(A / (0.6 * H), 0.0, 1.0);
        float lc = lean(water.z, leanSpeed, maxLean, 1.33);
        float lw = lean(water.w, leanSpeed, maxLean, 1.33) * reach;
        float mon = clamp((water.z - 0.1) / 0.2, 0.0, 1.0) * 0.25 * lc * sin(TAU * (s / 4.0 - 0.06 * t));
        osc = -cos(ph);
        theta = clamp(lc + lw * osc + mon, -maxLean, maxLean);
        load = clamp(abs(theta) / max(maxLean, 1e-3), 0.0, 1.0);
        leafEnv = 0.3 + 0.7 * load;
        p = bend(p, theta * stemBend, H, dir, side);
    } else {
        float U = wind.z * clamp(log(max(H, 0.02) / 0.01) / 6.9078, 0.15, 1.15), G = wind.w;
        float c = max(1.5 * U, 0.3);
        float lam = max(6.0 * U, 12.0);
        float g = 0.5 + 0.5 * (0.65 * sin(TAU * (s - c * t) / lam) + 0.35 * sin(TAU * (s - c * t) / (0.37 * lam) + 1.7));
        g *= g;
        Ue = U * (1.0 + G * (2.0 * g - 0.75));
        float lm = lean(Ue, leanSpeed, maxLean, 2.0);
        float l0 = lean(U, leanSpeed, maxLean, 2.0);
        load = pow(clamp(U / 35.0, 0.0, 1.0), 1.83);
        osc = sin(TAU * (swayHz * t - s * swayHz / c) + 0.6 * rnd);
        theta = lm + 1.1 * G * l0 * osc * (0.5 + g);
        theta += 0.004 * sin(TAU * (0.3 * swayHz * t + rnd)) * clamp(U / 1.5, 0.0, 1.0);
        leafEnv = smoothstep(1.0, 2.6, Ue) * (1.0 - 0.8 * smoothstep(11.0, 35.0, U));
        theta = clamp(theta, -maxLean, 1.15 * maxLean);
        p = bend(p, theta * stemBend, H, dir, side);
    }
    float w = uv1.x, lph = uv1.y * TAU;
    float fb = (inWater > 0.5 ? 1.0 / max(water2.x, 0.5) : swayHz * 2.0) * (0.85 + 0.3 * uv1.y);
    float ab = H * 0.07 * w * w * (0.02 + load);
    vec3 db = dir * ab * (0.55 + 0.45 * sin(TAU * fb * t + lph))
            + up * ab * 0.35 * sin(TAU * fb * 1.37 * t + lph + 1.3)
            + side * ab * 0.3 * sin(TAU * fb * 0.71 * t + lph + 2.1);
    if (inWater > 0.5) db = dir * (H * 0.06 * w * w * load) * (osc + 0.25 * sin(lph)) + side * ab * 0.25 * sin(TAU * fb * t + lph);
    float wf = uv2.x, fph = uv2.y * TAU;
    float fa = leafSize * 0.1 * wf * leafEnv;
    vec3 dl = n * fa * sin(TAU * flutterHz * t + fph) + dir * fa * 0.35 * sin(TAU * flutterHz * 1.31 * t + fph + 0.9);
    // Each leaf or blade also arcs downstream from its own base (s = flutter weight). Plants without a real stem
    // (grass tufts, seagrass shoots) bend only this way; tree leaves stream like this only in strong wind
    // (they roll up above ~11 m/s, Li 2021).
    float rb = fract(uv2.y * 7.13);
    float phiL;
    if (inWater > 0.5) phiL = theta * (stemBend > 0.5 ? 1.2 : 1.0);
    else phiL = (1.0 - stemBend) * theta + stemBend * lean(Ue, 14.0, 1.2, 2.0) * (1.0 + 0.25 * osc);
    phiL *= 0.8 + 0.4 * rb;
    float aL = phiL * wf;
    float L = min(leafSize, 1.2 * H);
    vec3 dbl = abs(phiL) > 1e-3 ? dir * (L * (1.0 - cos(aL)) / phiL) + up * (L * sin(aL) / phiL - L * wf) : vec3(0.0, 0.0, 0.0);
    vec3 r = p + db + dl + dbl;
    r.y = max(r.y, min(p0.y, 0.0));  // never through the ground
    return r;
}
void localize(inout vec4 wind, inout vec4 water, vec4 local) {  // MimeaFlowCore::localize
    float c = cos(local.y), s = sin(local.y), cw = cos(local.w), sw = sin(local.w);
    wind.xy = vec2(c * wind.x - s * wind.y, s * wind.x + c * wind.y);
    water.xy = vec2(cw * water.x - sw * water.y, sw * water.x + cw * water.y);
    wind.z *= local.x;
    water.zw *= local.z;
}
vec3 push(vec3 q, vec3 p0, vec3 pivot, float H, vec4 it) {  // MimeaFlowCore::push
    vec3 wp = pivot + p0;
    vec2 d = wp.xz - it.xz;
    float dist = length(d);
    float f = it.w > 0.0 ? clamp(1.0 - dist / max(it.w, 1e-4), 0.0, 1.0) : 0.0;
    f = f * f * clamp(1.0 - abs(pivot.y - it.y) / (it.w + H), 0.0, 1.0);
    float a = 0.8 * it.w * f * clamp(p0.y / max(H, 0.01), 0.0, 1.0);
    vec2 dir = dist > 1e-4 ? d / dist : vec2(1.0, 0.0);
    q.xz += dir * a;
    if (q.y > 0.0) q.y = sqrt(max(q.y * q.y - a * a, 0.0225 * q.y * q.y));
    return q;
}
void main() {
    vec3 p = aPos;
    vCol = aCol;
    if (uFlowOn == 1) p = flow(aPos, aNrm, aWind, aFlutter, uPlant, uPlant2, vec3(0.0), uWindV, uWater, uWater2, uTime);
    vNrm = aNrm;
    vUv = aUv;
    vPos = p;
    gl_Position = uViewProj * vec4(p, 1.0);
})";

// Preview of the exported material: base colour, normal, roughness and relief maps, light through leaves, scattering
// in thick flesh, emission. Output is linear HDR; kPostFS adds bloom and encodes for the screen.
const char* kMeshFS = R"(#version 330 core
in vec3 vNrm;
in vec2 vUv;
in vec3 vCol;
in vec3 vPos;
out vec4 oColor;
uniform vec3 uBase, uEmissive, uEye, uSun, uFlatColor;
uniform sampler2D uTex, uNormalTex, uRoughTex, uGlowTex, uHeightTex;
uniform int uHasTex, uHasNormal, uHasRough, uHasGlow, uAlphaTest, uTwoSided, uSolid, uFlat;
uniform float uTrans;   // light passing through (leaves) or scattered inside (uSolid)
uniform float uHeight;  // relief depth in metres, 0 = none
void main() {
    vec3 N = normalize(vNrm), V = normalize(uEye - vPos);
    // Tangent frame from screen derivatives: dP/du and dP/dv in metres per UV unit (no tangents needed).
    vec3 dx = dFdx(vPos), dy = dFdy(vPos);
    vec2 ux = dFdx(vUv), uy = dFdy(vUv);
    float det = ux.x * uy.y - ux.y * uy.x;
    vec3 T = (dx * uy.y - dy * ux.y), B = (dy * ux.x - dx * uy.x);
    bool frame = abs(det) > 1e-14;
    if (frame) { T /= det; B /= det; }
    vec2 uv = vUv;
    if (uHeight > 0.0 && frame) {  // relief: step along the view ray until it goes under the height map
        float nv = max(dot(N, V), 0.25);
        vec2 slide = -vec2(dot(T, V) / max(dot(T, T), 1e-8), dot(B, V) / max(dot(B, B), 1e-8)) / nv * uHeight;
        const int STEPS = 14;
        float depth = 0.0, prev = 0.0, dprev = 0.0;
        vec2 q = uv - slide * 0.5;   // height 0.5 is the mesh surface
        for (int i = 0; i <= STEPS; ++i) {
            depth = float(i) / float(STEPS);
            float d = 1.0 - textureGrad(uHeightTex, q + slide * depth, ux, uy).r;
            if (d <= depth) { float k = (dprev - prev) / max((dprev - prev) + (depth - d), 1e-5); depth = mix(prev, depth, k); break; }
            prev = depth; dprev = d;
        }
        uv = q + slide * depth;
    }
    vec4 c = vec4(uBase * vCol, 1.0);
    if (uHasTex == 1) { vec4 t = textureGrad(uTex, uv, ux, uy); c.rgb *= t.rgb; c.a = t.a; }
    if (uAlphaTest == 1) {  // cutoff at 0.5, sharpened to one pixel so MSAA coverage gives smooth leaf edges
        float edge = max(fwidth(c.a), 1e-4);
        c.a = clamp((c.a - 0.5) / edge + 0.5, 0.0, 1.0);
        if (c.a <= 0.0) discard;
    }
    if (uFlat == 1) { oColor = vec4(uFlatColor, 1.0); return; }
    vec3 n = N;
    if (uHasNormal == 1 && frame) {
        vec3 m = textureGrad(uNormalTex, uv, ux, uy).xyz * 2.0 - 1.0;
        vec3 t = normalize(T - N * dot(N, T)), b = cross(N, t) * (dot(cross(N, t), B) < 0.0 ? -1.0 : 1.0);
        n = normalize(t * m.x + b * m.y + N * max(m.z, 0.05));
    }
    if (uTwoSided == 1 && !gl_FrontFacing) n = -n;  // the whole mapped normal turns over (glTF rule)
    float rough = clamp(uHasRough == 1 ? textureGrad(uRoughTex, uv, ux, uy).g : 0.9, 0.08, 1.0);
    vec3 L = uSun, H = normalize(L + V);
    const vec3 SUN = vec3(1.0, 0.96, 0.90) * 0.9;
    float nl = dot(n, L), nv = max(dot(n, V), 1e-3), nh = max(dot(n, H), 0.0);
    vec3 amb = mix(vec3(0.24, 0.21, 0.18), vec3(0.56, 0.64, 0.78), n.y * 0.5 + 0.5) * 0.5;
    float d = max(nl, 0.0);
    vec3 lit = c.rgb * (amb + SUN * d);
    if (uTrans > 0.0) {
        // Light that crossed the tissue is more saturated: chlorophyll and pigments filter it on the way.
        vec3 through = c.rgb * mix(vec3(1.0), c.rgb / max(max(c.r, max(c.g, c.b)), 1e-3), 0.6) * 1.6;
        float back = uSolid == 1 ? max((nl + 0.6) / 1.6, 0.0) - d           // thick flesh: light wraps past the terminator
                                 : max(-nl, 0.0) * (1.0 + 1.5 * pow(max(dot(V, -L), 0.0), 4.0));  // leaf: glows against the sun
        lit += through * SUN * uTrans * max(back, 0.0);
    }
    float a2 = rough * rough; a2 *= a2;                     // GGX highlight, F0 0.04
    float dn = nh * nh * (a2 - 1.0) + 1.0;
    float k = (rough + 1.0) * (rough + 1.0) / 8.0;
    float spec = a2 / (3.14159 * dn * dn) * 0.25 / ((d * (1.0 - k) + k) * (nv * (1.0 - k) + k));
    float f = 0.04 + 0.96 * pow(1.0 - max(dot(V, H), 0.0), 5.0);
    lit += SUN * d * min(spec, 16.0) * f;
    lit += uEmissive * (uHasGlow == 1 ? textureGrad(uGlowTex, uv, ux, uy).rgb : vec3(1.0));
    oColor = vec4(lit, c.a);
})";

// Bloom: bright part -> 5 half-size levels (4-tap boxes) -> summed back up with a 3x3 tent. Skipped when nothing glows.
const char* kFullVS = R"(#version 330 core
out vec2 vUv;
void main() { vUv = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0; gl_Position = vec4(vUv * 2.0 - 1.0, 0.0, 1.0); })";
const char* kBloomFS = R"(#version 330 core
in vec2 vUv;
out vec4 oColor;
uniform sampler2D uSrc;
uniform int uMode;  // 0 bright pass + down, 1 down, 2 up (additive)
void main() {
    vec2 px = 1.0 / vec2(textureSize(uSrc, 0));
    vec3 c = vec3(0.0);
    if (uMode < 2) {
        for (int i = 0; i < 4; ++i) {
            vec3 s = texture(uSrc, vUv + px * (vec2(i & 1, i >> 1) * 2.0 - 1.0)).rgb;
            if (uMode == 0) { s = min(s, vec3(64.0)); float m = max(s.r, max(s.g, s.b)); s *= max(m - 1.0, 0.0) / max(m, 1e-4); }
            c += s * 0.25;
        }
    } else {
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x) c += texture(uSrc, vUv + px * vec2(x, y)).rgb * float((2 - abs(x)) * (2 - abs(y))) / 16.0;
    }
    oColor = vec4(c, 1.0);
})";
const char* kPostFS = R"(#version 330 core
in vec2 vUv;
out vec4 oColor;
uniform sampler2D uSrc, uBloomTex;
uniform float uBloom;
void main() {
    vec3 c = texture(uSrc, vUv).rgb;
    if (uBloom > 0.0) c += texture(uBloomTex, vUv).rgb * uBloom;
    vec3 hi = 0.8 + 0.2 * (1.0 - exp(-(max(c, 0.8) - 0.8) / 0.2));  // unchanged up to 0.8, highlights roll off
    c = mix(c, hi, step(0.8, c));
    oColor = vec4(pow(c, vec3(1.0 / 2.2)), 1.0);
})";

// Blender-style floor grid: one large quad on y = 0, lines computed per pixel. Spacing follows the camera
// distance in powers of 10 (0.1 m, 1 m, 10 m ...); the finer level fades out as you zoom out, so there is
// no popping. Lines are anti-aliased with screen-space derivatives, fade with distance and at grazing
// angles (no moire), and the ground axes are coloured like Blender's: X red, the other ground axis green
// (Mimea's Z, which is Blender's Y after a glTF/FBX import). No vertex buffer: corners from gl_VertexID.
const char* kGridVS = R"(#version 330 core
uniform mat4 uViewProj;
uniform vec3 uCenter;
uniform float uExtent;
out vec3 vWorld;
void main() {
    vec2 c = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
    vWorld = vec3(uCenter.x + c.x * uExtent, 0.0, uCenter.z + c.y * uExtent);
    gl_Position = uViewProj * vec4(vWorld, 1.0);
})";

const char* kGridFS = R"(#version 330 core
in vec3 vWorld;
uniform vec3 uEye;
uniform float uDist;   // camera distance to its target: picks the grid level
uniform float uFade;   // distance where the grid has faded out
out vec4 oColor;
// Coverage of the lines of a grid with spacing s at p (1 on a line, 0 between), about 1 px wide.
float lines(vec2 p, float s) {
    vec2 c = p / s;
    vec2 d = fwidth(c);
    vec2 g = abs(fract(c - 0.5) - 0.5) / max(d, vec2(1e-6));
    return 1.0 - min(min(g.x, g.y), 1.0);
}
float axis(float v) {  // coverage of the line v = 0, about 1.6 px wide
    return 1.0 - min(abs(v) / max(fwidth(v) * 1.6, 1e-6), 1.0);
}
void main() {
    vec2 p = vWorld.xz;
    float lvl = log(max(uDist, 1e-3)) / log(10.0) - 1.3;   // ~2 m camera distance -> 0.1 m lines
    float s0 = pow(10.0, floor(lvl));
    float t = fract(lvl);                                   // 0 -> 1 while zooming out within a decade
    float minor = lines(p, s0) * (1.0 - t);                 // fades out as it gets dense
    float major = lines(p, s0 * 10.0);
    float a = max(minor * 0.28, major * 0.48);
    vec3 col = vec3(0.62, 0.64, 0.68);
    float ax = axis(p.y), az = axis(p.x);                   // X axis (z = 0), Z axis (x = 0)
    if (ax > 0.0) { col = mix(col, vec3(1.0, 0.20, 0.32), ax); a = max(a, ax * 0.9); }
    if (az > 0.0) { col = mix(col, vec3(0.545, 0.863, 0.0), az); a = max(a, az * 0.9); }
    vec3 v = uEye - vWorld;
    float dist = length(v);
    a *= 1.0 - smoothstep(uFade * 0.35, uFade, dist);              // fade into the distance
    a *= smoothstep(0.02, 0.25, abs(v.y) / max(dist, 1e-6));       // fade at grazing angles
    if (a < 0.003) discard;
    oColor = vec4(pow(col, vec3(2.2)), pow(a, 1.6));  // the target is linear: same look as blending in sRGB
})";

unsigned compile(GLenum type, const char* src, std::string& err) {
    const GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof log, nullptr, log);
        err = std::string(type == GL_VERTEX_SHADER ? "vertex" : "fragment") + " shader: " + log;
        glDeleteShader(s);
        return 0;
    }
    return s;
}

unsigned link(const char* vs, const char* fs, std::string& err) {
    const GLuint v = compile(GL_VERTEX_SHADER, vs, err), f = v ? compile(GL_FRAGMENT_SHADER, fs, err) : 0;
    if (!v || !f) return 0;
    const GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(p, sizeof log, nullptr, log);
        err = std::string("link: ") + log;
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

struct Mat4 {
    float m[16];
};
Mat4 mul(const Mat4& a, const Mat4& b) {  // column-major
    Mat4 r{};
    for (int c = 0; c < 4; ++c)
        for (int rr = 0; rr < 4; ++rr) {
            float s = 0;
            for (int k = 0; k < 4; ++k) s += a.m[k * 4 + rr] * b.m[c * 4 + k];
            r.m[c * 4 + rr] = s;
        }
    return r;
}
Mat4 perspective(float fovy, float aspect, float zn, float zf) {
    const float f = 1.0f / std::tan(fovy * 0.5f);
    Mat4 r{};
    r.m[0] = f / aspect, r.m[5] = f, r.m[10] = (zf + zn) / (zn - zf), r.m[11] = -1, r.m[14] = 2 * zf * zn / (zn - zf);
    return r;
}
Mat4 look_at(const float e[3], const float t[3]) {
    float f[3] = {t[0] - e[0], t[1] - e[1], t[2] - e[2]};
    const float fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    for (float& x : f) x /= fl;
    float s[3] = {f[1] * 0 - f[2] * 1, f[2] * 0 - f[0] * 0, f[0] * 1 - f[1] * 0};  // f x up(0,1,0)
    const float sl = std::max(1e-6f, std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]));
    for (float& x : s) x /= sl;
    const float u[3] = {s[1] * f[2] - s[2] * f[1], s[2] * f[0] - s[0] * f[2], s[0] * f[1] - s[1] * f[0]};
    Mat4 r{};
    r.m[0] = s[0], r.m[4] = s[1], r.m[8] = s[2];
    r.m[1] = u[0], r.m[5] = u[1], r.m[9] = u[2];
    r.m[2] = -f[0], r.m[6] = -f[1], r.m[10] = -f[2];
    r.m[12] = -(s[0] * e[0] + s[1] * e[1] + s[2] * e[2]);
    r.m[13] = -(u[0] * e[0] + u[1] * e[1] + u[2] * e[2]);
    r.m[14] = f[0] * e[0] + f[1] * e[1] + f[2] * e[2];
    r.m[15] = 1;
    return r;
}

}  // namespace

bool GlViewport::init(std::string& err) {
    prog_ = link(kMeshVS, kMeshFS, err);
    if (!prog_) return false;
    grid_prog_ = link(kGridVS, kGridFS, err);
    if (!grid_prog_) return false;
    bloom_prog_ = link(kFullVS, kBloomFS, err);
    if (!bloom_prog_) return false;
    post_prog_ = link(kFullVS, kPostFS, err);
    if (!post_prog_) return false;
    glGenVertexArrays(1, &grid_vao_);  // core profile needs a bound VAO even without attributes
    const unsigned char white[4] = {255, 255, 255, 255};
    glGenTextures(1, &white_tex_);
    glBindTexture(GL_TEXTURE_2D, white_tex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    GLint max_samples = 0;
    glGetIntegerv(GL_MAX_SAMPLES, &max_samples);
    samples_ = std::clamp(max_samples, 1, 4);
    info_ = std::string(reinterpret_cast<const char*>(glGetString(GL_RENDERER))) + " - OpenGL " +
            reinterpret_cast<const char*>(glGetString(GL_VERSION)) + " - " + std::to_string(samples_) + "x MSAA";
    MIMEA_LOG_INFO("viewport: %s", info_.c_str());
    return true;
}

GlViewport::~GlViewport() {
    clear_model();
    for (auto& [p, t] : tex_cache_) glDeleteTextures(1, &t);
    if (white_tex_) glDeleteTextures(1, &white_tex_);
    for (unsigned t : uploaded_) glDeleteTextures(1, &t);
    for (auto& [name, id] : generated_) glDeleteTextures(1, &id);
    glDeleteProgram(prog_);
    glDeleteProgram(grid_prog_);
    glDeleteProgram(bloom_prog_);
    glDeleteProgram(post_prog_);
    glDeleteFramebuffers(1, &hdr_fbo_);
    glDeleteTextures(1, &hdr_tex_);
    glDeleteFramebuffers(kBloomLevels, bloom_fbo_);
    glDeleteTextures(kBloomLevels, bloom_tex_);
    glDeleteVertexArrays(1, &grid_vao_);
    glDeleteFramebuffers(1, &ms_fbo_);
    glDeleteFramebuffers(1, &fbo_);
    glDeleteRenderbuffers(1, &ms_color_);
    glDeleteRenderbuffers(1, &ms_depth_);
    glDeleteTextures(1, &color_tex_);
}

void GlViewport::clear_model() {
    for (auto& lod : lods_)
        for (DrawPart& d : lod) {
            glDeleteVertexArrays(1, &d.vao);
            glDeleteBuffers(1, &d.vbo);
            glDeleteBuffers(1, &d.ebo);
        }
    lods_.clear();
}

ImTextureID GlViewport::upload_image(const mimea::Image& img) {
    if (img.rgba.empty()) return ImTextureID(0);
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, img.width, img.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.rgba.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    uploaded_.push_back(id);
    return ImTextureID(id);
}

namespace {
// Uploads one map with mipmaps. Colour maps are sRGB RGBA, normal maps RGB, roughness and height a single channel
// (a quarter of the memory; swizzled so shaders can read any channel).
unsigned upload_map(const unsigned char* rgba, int w, int h, GlViewport::Map kind) {
    using Map = GlViewport::Map;
    unsigned id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    std::vector<unsigned char> px;
    const size_t n = size_t(w) * size_t(h), ch = kind == Map::Normal ? 3 : 1;
    if (kind != Map::Color) {
        px.resize(n * ch);
        for (size_t i = 0; i < n; ++i) std::copy_n(rgba + i * 4, ch, &px[i * ch]);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (kind == Map::Color) glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    else if (kind == Map::Normal) glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    else {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, px.data());
        const GLint red[4] = {GL_RED, GL_RED, GL_RED, GL_ONE};
        glTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_RGBA, red);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    return id;
}
}  // namespace

unsigned GlViewport::texture(const std::string& path, Map kind) {
    const std::string key = path + (kind == Map::Color ? "" : kind == Map::Normal ? "|n" : "|g");
    auto it = tex_cache_.find(key);
    if (it != tex_cache_.end()) return it->second;
    int w = 0, h = 0, n = 0;
    stbi_set_flip_vertically_on_load_thread(1);  // per-thread flag: the thumbnail worker loads unflipped
    unsigned char* px = stbi_load(path.c_str(), &w, &h, &n, 4);
    unsigned id = 0;
    if (!px) {
        MIMEA_LOG_WARN("texture %s: %s", path.c_str(), stbi_failure_reason());
    } else {
        id = upload_map(px, w, h, kind);
        stbi_image_free(px);
        MIMEA_LOG_DEBUG("texture %s %dx%d", path.c_str(), w, h);
    }
    tex_cache_[key] = id;  // cache failures too: do not retry for every part
    return id;
}

void GlViewport::set_model(const mimea::Model* m, const mimea::Species&, const std::string& datasets_dir) {
    clear_model();
    if (!m) return;
    for (auto it = tex_cache_.begin(); it != tex_cache_.end();) {  // files missing earlier may have been downloaded since
        std::error_code ec;
        if (it->second == 0 && std::filesystem::exists(it->first.substr(0, it->first.find('|')), ec)) it = tex_cache_.erase(it);
        else ++it;
    }
    // Images that exist only in memory (impostor, generated leaves and bark): rows flipped to GL order, uploaded when used.
    for (auto& [name, id] : generated_) glDeleteTextures(1, &id);
    generated_.clear();
    auto map_of = [&](const std::string& file, Map kind) -> unsigned {
        if (file.empty()) return 0;
        const mimea::Image* img = file == m->materials[mimea::kImpostor].texture ? &m->impostor : nullptr;
        for (const auto& [name, i] : m->images) if (name == file) img = &i;
        if (!img || img->rgba.empty()) return texture((std::filesystem::path(datasets_dir) / file).string(), kind);
        const auto [it, fresh] = generated_.try_emplace(file, 0u);
        if (fresh) {
            std::vector<unsigned char> flipped(img->rgba.size());
            const size_t row = size_t(img->width) * 4;
            for (int y = 0; y < img->height; ++y) std::copy_n(&img->rgba[size_t(img->height - 1 - y) * row], row, &flipped[size_t(y) * row]);
            it->second = upload_map(flipped.data(), img->width, img->height, kind);
        }
        return it->second;
    };
    float ymin = 1e30f, ymax = -1e30f;
    for (const mimea::Mesh& mesh : m->lods) {
        std::vector<DrawPart> lod;
        for (const mimea::Part& p : mesh) {
            DrawPart d;
            std::vector<float> v(p.vertex_count() * 15);
            const bool has_col = p.col.size() == 3 * p.vertex_count();
            for (size_t i = 0; i < p.vertex_count(); ++i) {
                float* o = &v[i * 15];
                o[10] = has_col ? p.col[3 * i] : 1.0f, o[11] = has_col ? p.col[3 * i + 1] : 1.0f, o[12] = has_col ? p.col[3 * i + 2] : 1.0f;
                o[0] = p.pos[i].x, o[1] = p.pos[i].y, o[2] = p.pos[i].z;
                o[3] = p.nrm[i].x, o[4] = p.nrm[i].y, o[5] = p.nrm[i].z;
                o[6] = p.uv[2 * i], o[7] = p.uv[2 * i + 1];
                o[8] = p.uv2.size() == 2 * p.vertex_count() ? p.uv2[2 * i] : 0.0f;
                o[9] = p.uv2.size() == 2 * p.vertex_count() ? p.uv2[2 * i + 1] : 0.0f;
                o[13] = p.uv3.size() == 2 * p.vertex_count() ? p.uv3[2 * i] : 0.0f;
                o[14] = p.uv3.size() == 2 * p.vertex_count() ? p.uv3[2 * i + 1] : 0.0f;
                ymin = std::min(ymin, o[1]), ymax = std::max(ymax, o[1]);
            }
            glGenVertexArrays(1, &d.vao);
            glGenBuffers(1, &d.vbo);
            glGenBuffers(1, &d.ebo);
            glBindVertexArray(d.vao);
            glBindBuffer(GL_ARRAY_BUFFER, d.vbo);
            glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d.ebo);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(p.idx.size() * 4), p.idx.data(), GL_STATIC_DRAW);
            const GLsizei stride = 15 * sizeof(float);
            const int sizes[6] = {3, 3, 2, 2, 3, 2};
            size_t off = 0;
            for (GLuint a = 0; a < 6; ++a) {
                glEnableVertexAttribArray(a);
                glVertexAttribPointer(a, sizes[a], GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(off * sizeof(float)));
                off += size_t(sizes[a]);
            }
            glBindVertexArray(0);
            d.count = int(p.idx.size());
            const mimea::Material& mt = m->materials[size_t(p.material)];
            std::copy(mt.color, mt.color + 3, d.color);
            d.two_sided = mt.double_sided;
            d.alpha_mask = mt.alpha_mask;
            d.solid = mt.solid;
            d.translucency = mt.translucency;
            std::copy(mt.emissive, mt.emissive + 3, d.emissive);
            d.tex = map_of(mt.texture, Map::Color);
            d.normal = map_of(mt.normal_texture, Map::Normal);
            d.rough = map_of(mt.roughness_texture, Map::Grey);
            d.glow = mt.emissive[0] + mt.emissive[1] + mt.emissive[2] > 0 ? map_of(mt.emissive_texture, Map::Color) : 0;
            d.height = mt.height_m > 0 ? map_of(mt.height_texture, Map::Grey) : 0;
            d.height_m = d.height ? mt.height_m : 0;
            if (!mt.texture.empty() && !d.tex) std::fill(d.color, d.color + 3, 0.6f);  // missing texture: neutral grey
            lod.push_back(d);
        }
        lods_.push_back(std::move(lod));
    }
    height_ = ymax > ymin ? ymax - ymin : 1.0f;
    wind_ = m->wind;
}

void GlViewport::resize(int w, int h) {
    if (w == w_ && h == h_ && fbo_) return;
    w_ = w, h_ = h;
    if (!fbo_) {
        glGenFramebuffers(1, &ms_fbo_);
        glGenFramebuffers(1, &fbo_);
        glGenRenderbuffers(1, &ms_color_);
        glGenRenderbuffers(1, &ms_depth_);
        glGenTextures(1, &color_tex_);
        glGenFramebuffers(1, &hdr_fbo_);
        glGenTextures(1, &hdr_tex_);
        glGenFramebuffers(kBloomLevels, bloom_fbo_);
        glGenTextures(kBloomLevels, bloom_tex_);
    }
    auto target = [](unsigned fbo, unsigned tex, GLint format, int tw, int th) {
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, format, tw, th, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
        for (GLenum p : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, p, GL_LINEAR);
        for (GLenum p : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, p, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) MIMEA_LOG_ERROR("viewport: framebuffer incomplete");
    };
    glBindRenderbuffer(GL_RENDERBUFFER, ms_color_);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples_, GL_R11F_G11F_B10F, w, h);  // HDR in the 4 bytes RGBA8 takes
    glBindRenderbuffer(GL_RENDERBUFFER, ms_depth_);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples_, GL_DEPTH_COMPONENT24, w, h);
    glBindFramebuffer(GL_FRAMEBUFFER, ms_fbo_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, ms_color_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, ms_depth_);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) MIMEA_LOG_ERROR("viewport: MSAA framebuffer incomplete");
    target(hdr_fbo_, hdr_tex_, GL_R11F_G11F_B10F, w, h);
    target(fbo_, color_tex_, GL_RGBA8, w, h);
    bloom_ready_ = false;  // its targets are made when something glows
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void GlViewport::draw_bloom(int w, int h) {
    auto size = [&](int i, int full) { return std::max(1, full >> (i + 1)); };
    if (!bloom_ready_) {
        for (int i = 0; i < kBloomLevels; ++i) {
            glBindTexture(GL_TEXTURE_2D, bloom_tex_[i]);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_R11F_G11F_B10F, size(i, w), size(i, h), 0, GL_RGB, GL_FLOAT, nullptr);
            for (GLenum p : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, p, GL_LINEAR);
            for (GLenum p : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, p, GL_CLAMP_TO_EDGE);
            glBindFramebuffer(GL_FRAMEBUFFER, bloom_fbo_[i]);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bloom_tex_[i], 0);
        }
        bloom_ready_ = true;
    }
    glUseProgram(bloom_prog_);
    glUniform1i(glGetUniformLocation(bloom_prog_, "uSrc"), 0);
    const GLint mode = glGetUniformLocation(bloom_prog_, "uMode");
    auto pass = [&](unsigned src, int dst, int m) {
        glBindFramebuffer(GL_FRAMEBUFFER, bloom_fbo_[dst]);
        glViewport(0, 0, size(dst, w), size(dst, h));
        glUniform1i(mode, m);
        glBindTexture(GL_TEXTURE_2D, src);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    };
    for (int i = 0; i < kBloomLevels; ++i) pass(i ? bloom_tex_[i - 1] : hdr_tex_, i, i ? 1 : 0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    for (int i = kBloomLevels - 1; i > 0; --i) pass(bloom_tex_[i], i - 1, 2);
    glDisable(GL_BLEND);
}

ImTextureID GlViewport::render(int w, int h, const ViewState& v, double time) {
    if (w < 8 || h < 8 || !prog_) return ImTextureID(0);
    resize(w, h);
    GLint prev_fbo = 0, prev_vp[4];
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
    glGetIntegerv(GL_VIEWPORT, prev_vp);
    glBindFramebuffer(GL_FRAMEBUFFER, ms_fbo_);
    glViewport(0, 0, w, h);
    glClearColor(0.00908f, 0.01105f, 0.01701f, 1.0f);  // #1E2128, linear
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);

    const float cp = std::cos(v.pitch), sp = std::sin(v.pitch);
    const float eye[3] = {v.target[0] + v.distance * cp * std::sin(v.yaw), v.target[1] + v.distance * sp,
                          v.target[2] + v.distance * cp * std::cos(v.yaw)};
    // Compare mode: one column per LOD, same camera, so differences are directly visible.
    const int columns = v.compare && !lods_.empty() ? int(lods_.size()) : 1;
    const int cw = w / columns;
    bool glowing = false;
    for (int col = 0; col < columns; ++col) {
    glViewport(col * cw, 0, cw, h);
    const int lod_index = columns > 1 ? col : (lods_.empty() ? 0 : std::clamp(v.lod, 0, int(lods_.size()) - 1));
    const Mat4 vpm = mul(perspective(0.7f, float(cw) / float(h), std::max(0.01f, v.distance * 0.01f), v.distance * 200.0f), look_at(eye, v.target));

    if (v.grid) {  // before the plant, no depth write: the plant always draws over it
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glUseProgram(grid_prog_);
        const float fade = std::max(v.distance * 6.0f, 30.0f);
        glUniformMatrix4fv(glGetUniformLocation(grid_prog_, "uViewProj"), 1, GL_FALSE, vpm.m);
        glUniform3f(glGetUniformLocation(grid_prog_, "uCenter"), eye[0], 0.0f, eye[2]);
        glUniform1f(glGetUniformLocation(grid_prog_, "uExtent"), fade);
        glUniform3fv(glGetUniformLocation(grid_prog_, "uEye"), 1, eye);
        glUniform1f(glGetUniformLocation(grid_prog_, "uDist"), v.distance);
        glUniform1f(glGetUniformLocation(grid_prog_, "uFade"), fade);
        glBindVertexArray(grid_vao_);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }
    if (!lods_.empty()) {
        glUseProgram(prog_);
        glUniformMatrix4fv(glGetUniformLocation(prog_, "uViewProj"), 1, GL_FALSE, vpm.m);
        glUniform1f(glGetUniformLocation(prog_, "uTime"), float(time));
        {  // world flow (WIND.md): Beaufort wind, or the chosen sea state for underwater plants
            const float a = v.wind_dir_deg * mimea::kPi / 180.0f;
            int n = 0;
            const mimea::SeaState* ss = mimea::sea_states(n);
            const mimea::SeaState& sea = ss[std::clamp(v.sea_state, 0, n - 1)];
            float orbital = 0, wavelength = 1;
            mimea::wave_at_bed(sea.wave_height, sea.period, sea.depth, orbital, wavelength);
            const mimea::Model::Wind& w = wind_;
            glUniform1i(glGetUniformLocation(prog_, "uFlowOn"), v.wind ? 1 : 0);
            glUniform4f(glGetUniformLocation(prog_, "uPlant"), float(w.medium), w.height, w.sway_hz, w.lean_speed);
            glUniform4f(glGetUniformLocation(prog_, "uPlant2"), w.max_lean, w.leaf_size, w.flutter_hz, w.stem_bend);
            glUniform4f(glGetUniformLocation(prog_, "uWindV"), std::cos(a), std::sin(a), mimea::beaufort_speed(v.beaufort), v.gustiness);
            glUniform4f(glGetUniformLocation(prog_, "uWater"), std::cos(a), std::sin(a), sea.current, orbital);
            glUniform4f(glGetUniformLocation(prog_, "uWater2"), sea.period, wavelength, 0.0f, 0.0f);
        }
        const float sun[3] = {0.40f, 0.80f, 0.45f};
        const float sl = std::sqrt(sun[0] * sun[0] + sun[1] * sun[1] + sun[2] * sun[2]);
        glUniform3f(glGetUniformLocation(prog_, "uSun"), sun[0] / sl, sun[1] / sl, sun[2] / sl);
        glUniform3fv(glGetUniformLocation(prog_, "uEye"), 1, eye);
        const char* samplers[5] = {"uTex", "uNormalTex", "uRoughTex", "uGlowTex", "uHeightTex"};
        for (int i = 0; i < 5; ++i) glUniform1i(glGetUniformLocation(prog_, samplers[i]), i);
        const GLint loc_hn = glGetUniformLocation(prog_, "uHasNormal"), loc_hr = glGetUniformLocation(prog_, "uHasRough"),
                    loc_hg = glGetUniformLocation(prog_, "uHasGlow"), loc_em = glGetUniformLocation(prog_, "uEmissive"),
                    loc_tr = glGetUniformLocation(prog_, "uTrans"), loc_so = glGetUniformLocation(prog_, "uSolid"),
                    loc_hm = glGetUniformLocation(prog_, "uHeight");
        const GLint loc_base = glGetUniformLocation(prog_, "uBase"), loc_has = glGetUniformLocation(prog_, "uHasTex"),
                    loc_alpha = glGetUniformLocation(prog_, "uAlphaTest"), loc_two = glGetUniformLocation(prog_, "uTwoSided"),
                    loc_flat = glGetUniformLocation(prog_, "uFlat"), loc_fc = glGetUniformLocation(prog_, "uFlatColor");
        const auto& lod = lods_[size_t(lod_index)];
        auto draw = [&](bool wire) {
            for (const DrawPart& d : lod) {
                if (d.two_sided) glDisable(GL_CULL_FACE);
                else glEnable(GL_CULL_FACE), glCullFace(GL_BACK);
                if (d.alpha_mask && !wire) glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);  // soft leaf edges with MSAA
                glUniform3fv(loc_base, 1, d.color);
                glUniform1i(loc_has, d.tex ? 1 : 0);
                glUniform1i(loc_alpha, d.alpha_mask ? 1 : 0);
                glUniform1i(loc_two, d.two_sided ? 1 : 0);
                glUniform1i(loc_flat, wire ? 1 : 0);
                glUniform3f(loc_fc, 0.0656f, 0.736f, 0.2177f);
                glUniform1i(loc_hn, d.normal ? 1 : 0);
                glUniform1i(loc_hr, d.rough ? 1 : 0);
                glUniform1i(loc_hg, d.glow ? 1 : 0);
                glUniform3fv(loc_em, 1, d.emissive);
                glUniform1f(loc_tr, d.translucency);
                glUniform1i(loc_so, d.solid ? 1 : 0);
                glUniform1f(loc_hm, d.height_m);
                if (!wire && d.emissive[0] + d.emissive[1] + d.emissive[2] > 0) glowing = true;
                const unsigned maps[5] = {d.tex, d.normal, d.rough, d.glow, d.height};
                for (unsigned i = 0; i < 5; ++i) glActiveTexture(GL_TEXTURE0 + i), glBindTexture(GL_TEXTURE_2D, maps[i] ? maps[i] : white_tex_);
                glBindVertexArray(d.vao);
                glDrawElements(GL_TRIANGLES, d.count, GL_UNSIGNED_INT, nullptr);
                glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
            }
        };
        draw(false);
        if (v.wireframe) {  // wireframe overlay on top of the shaded model
            glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
            glEnable(GL_POLYGON_OFFSET_LINE);
            glPolygonOffset(-1.0f, -1.0f);
            draw(true);
            glDisable(GL_POLYGON_OFFSET_LINE);
            glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        }
        glDisable(GL_CULL_FACE);
    }
    }  // columns
    glBindFramebuffer(GL_READ_FRAMEBUFFER, ms_fbo_);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, hdr_fbo_);
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glDisable(GL_DEPTH_TEST);
    glBindVertexArray(grid_vao_);
    glActiveTexture(GL_TEXTURE0);
    const bool bloom = v.bloom && glowing;
    if (bloom) draw_bloom(w, h);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, w, h);
    glUseProgram(post_prog_);
    glUniform1i(glGetUniformLocation(post_prog_, "uSrc"), 0);
    glUniform1i(glGetUniformLocation(post_prog_, "uBloomTex"), 1);
    glUniform1f(glGetUniformLocation(post_prog_, "uBloom"), bloom ? 0.22f : 0.0f);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloom ? bloom_tex_[0] : white_tex_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, hdr_tex_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, GLuint(prev_fbo));
    glViewport(prev_vp[0], prev_vp[1], prev_vp[2], prev_vp[3]);
    glDisable(GL_DEPTH_TEST);
    return ImTextureID(color_tex_);
}

}  // namespace studio
