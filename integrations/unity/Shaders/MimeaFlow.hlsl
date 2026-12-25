// Mimea flow: wind and water motion for Mimea plants (HLSL core, shared by Unreal and Unity).
// Model, parameters and sources: integrations/WIND.md. Studio preview: studio/viewport.cpp (same maths, GLSL).
//
// Everything here is in the Mimea frame: Y up, metres, plant base at the origin. Engine wrappers convert their
// local frame to this one and back (Unreal: X, Z, Y in cm; Unity: -X, Y, Z).
//
// Per vertex   p, n      position and normal
//              uv1       TEXCOORD_1: x = branch bend weight 0..1, y = limb phase 0..1
//              uv2       TEXCOORD_2: x = flutter weight 0..1, y = leaf phase 0..1
// Per plant    plant     (medium 0 air / 1 water, height m, sway_hz, lean_speed m/s)
//              plant2    (max_lean rad, leaf_size m, flutter_hz, unused)
//              pivot     plant base in world metres (x, z ground plane), turned into the plant's own axes with turn():
//                        gusts and waves are coherent in the world whichever way each plant is rotated
// World        wind      (dir x, dir z, speed m/s, gustiness 0..1)          dir in the Mimea frame of this plant
//              water     (dir x, dir z, current m/s, orbital velocity m/s)
//              water2    (wave period s, wavelength m, unused, unused)
//              t         time, s
// Returns the new position (Mimea frame).
#ifndef MIMEA_FLOW_INCLUDED
#define MIMEA_FLOW_INCLUDED

struct MimeaFlowCore {
    // Mean lean (radians) in a steady flow u: grows as u^k at first (trees: deflection ~ U^2, Jackson 2021; blades in
    // water: drag ~ U^(4/3), Luhar & Nepf 2011), then saturates at maxLean. leanSpeed = where it reaches 63%.
    float lean(float u, float leanSpeed, float maxLean, float k) {
        return maxLean * (1.0 - exp(-pow(max(u, 0.0) / max(leanSpeed, 1e-3), k)));
    }
    // Bend the plant downstream into an arc of constant curvature whose tip slope is phi (radians, signed). Stem
    // length is kept exactly (a straight stem point at height y lands on the arc at arc length y); everything off
    // the axis turns with the local slope, like a bend deformer.
    float3 bend(float3 p, float phi, float H, float3 dir, float3 side) {
        if (abs(phi) < 1e-4) return p;
        float u = dot(p, dir), v = dot(p, side), y = max(p.y, 0.0);
        float a = phi * min(y / H, 1.0);
        float r = H / phi;
        float X = r * (1.0 - cos(a)), Y = r * sin(a) + max(p.y - H, 0.0) * cos(a);
        X += max(p.y - H, 0.0) * sin(a);
        return dir * (X + u * cos(a)) + float3(0.0, Y - u * sin(a) + min(p.y, 0.0), 0.0) + side * v;
    }
    float3 run(float3 p, float3 n, float2 uv1, float2 uv2, float4 plant, float4 plant2, float3 pivot,
               float4 wind, float4 water, float4 water2, float t) {
        const float TAU = 6.2831853;
        float inWater = plant.x;
        float H = max(plant.y, 0.01), swayHz = plant.z, leanSpeed = plant.w;
        float maxLean = plant2.x, leafSize = plant2.y, flutterHz = plant2.z, stemBend = plant2.w;
        float3 p0 = p;
        float Ue = 0.0;
        float3 up = float3(0.0, 1.0, 0.0);
        float2 d2 = inWater > 0.5 ? water.xy : wind.xy;
        d2 = d2 / max(length(d2), 1e-4);
        float3 dir = float3(d2.x, 0.0, d2.y);
        float3 side = float3(-d2.y, 0.0, d2.x);
        float s = dot(pivot.xz + p.xz, d2);                // metres along the flow, in the world
        float rnd = frac(dot(pivot.xz, float2(0.7548776, 0.5698403)));  // per-plant phase; stable in float32 (no sin hash)

        float theta, load, osc, leafEnv;
        if (inWater > 0.5) {
            // Water: current plus wave orbital velocity (linear wave theory). Flexible plants go with the flow:
            // their sway follows the water displacement, a quarter period behind the velocity; excursion A = u_b T/2pi.
            float T = max(water2.x, 0.5), L = max(water2.y, 1.0);
            float ph = TAU * (s / L - t / T);
            float A = water.w * T / TAU;
            float reach = saturate(A / (0.6 * H));          // blades longer than the excursion move only near the tip
            float lc = lean(water.z, leanSpeed, maxLean, 1.33);
            float lw = lean(water.w, leanSpeed, maxLean, 1.33) * reach;
            // Monami: slow coherent waving of meadows in currents above ~0.1 m/s (0.01-0.11 Hz).
            float mon = saturate((water.z - 0.1) / 0.2) * 0.25 * lc * sin(TAU * (s / 4.0 - 0.06 * t));
            osc = -cos(ph);
            theta = clamp(lc + lw * osc + mon, -maxLean, maxLean);
            load = saturate(abs(theta) / max(maxLean, 1e-3));
            leafEnv = 0.3 + 0.7 * load;
            p = bend(p, theta * stemBend, H, dir, side);
        } else {
            // Air. U is the wind at 10 m; a plant of height H feels the log-profile wind at its top (z0 = 1 cm:
            // a 5 cm lawn ~0.23 U, 1 m ~0.67 U). Gusts peak ~1.4x the mean (IEC) and, like the honami waves, travel
            // at ~1.5x the canopy-top wind (Py et al. 2006, Dupont et al. 2010).
            float U = wind.z * clamp(log(max(H, 0.02) / 0.01) / 6.9078, 0.15, 1.15), G = wind.w;
            float c = max(1.5 * U, 0.3);
            float lam = max(6.0 * U, 12.0);
            float g = 0.5 + 0.5 * (0.65 * sin(TAU * (s - c * t) / lam) + 0.35 * sin(TAU * (s - c * t) / (0.37 * lam) + 1.7));
            g *= g;                                          // short strong gusts, longer lulls
            Ue = U * (1.0 + G * (2.0 * g - 0.75));
            float lm = lean(Ue, leanSpeed, maxLean, 2.0);
            float l0 = lean(U, leanSpeed, maxLean, 2.0);
            load = pow(saturate(U / 35.0), 1.83);            // branch loading (Tadrist 2018: amplitude ~ U^(11/6))
            // Sway at the plant's own frequency at every wind speed (lock-in); the phase travels with the wind,
            // so a field of plants waves in turn (honami: c ~ U, Py et al. 2006). RMS ~0.6 of the mean lean.
            osc = sin(TAU * (swayHz * t - s * swayHz / c) + 0.6 * rnd);
            theta = lm + 1.1 * G * l0 * osc * (0.5 + g);
            theta += 0.004 * sin(TAU * (0.3 * swayHz * t + rnd)) * saturate(U / 1.5);  // breath of air
            // Leaves: flutter starts ~1.35 m/s, full by ~2.6 m/s, fades above ~11 m/s as leaves roll up (Tadrist
            // 2018, Li 2021).
            leafEnv = smoothstep(1.0, 2.6, Ue) * (1.0 - 0.8 * smoothstep(11.0, 35.0, U));
            theta = clamp(theta, -maxLean, 1.15 * maxLean);
            p = bend(p, theta * stemBend, H, dir, side);
        }

        // Limbs bend as units (shared phase), more toward the tips, at ~2x the trunk frequency.
        float w = uv1.x, lph = uv1.y * TAU;
        float fb = (inWater > 0.5 ? 1.0 / max(water2.x, 0.5) : swayHz * 2.0) * (0.85 + 0.3 * uv1.y);
        float ab = H * 0.07 * w * w * (0.02 + load);
        float3 db = dir * ab * (0.55 + 0.45 * sin(TAU * fb * t + lph))
                  + up * ab * 0.35 * sin(TAU * fb * 1.37 * t + lph + 1.3)
                  + side * ab * 0.3 * sin(TAU * fb * 0.71 * t + lph + 2.1);
        if (inWater > 0.5) db = dir * (H * 0.06 * w * w * load) * (osc + 0.25 * sin(lph)) + side * ab * 0.25 * sin(TAU * fb * t + lph);

        // Leaves flutter along their normal at their own frequency (6-8 Hz broadleaves).
        float wf = uv2.x, fph = uv2.y * TAU;
        float fa = leafSize * 0.1 * wf * leafEnv;
        float3 dl = n * fa * sin(TAU * flutterHz * t + fph) + dir * fa * 0.35 * sin(TAU * flutterHz * 1.31 * t + fph + 0.9);

        // Each leaf or blade also arcs downstream from its own base (s = flutter weight). Plants without a real stem
        // (grass tufts, seagrass shoots) bend only this way; tree leaves stream like this only in strong wind
        // (they roll up above ~11 m/s, Li 2021).
        float rb = frac(uv2.y * 7.13);
        float phiL;
        if (inWater > 0.5) phiL = theta * (stemBend > 0.5 ? 1.2 : 1.0);
        else phiL = (1.0 - stemBend) * theta + stemBend * lean(Ue, 14.0, 1.2, 2.0) * (1.0 + 0.25 * osc);
        phiL *= 0.8 + 0.4 * rb;
        float aL = phiL * wf;
        float L = min(leafSize, 1.2 * H);
        float3 dbl = abs(phiL) > 1e-3 ? dir * (L * (1.0 - cos(aL)) / phiL) + up * (L * sin(aL) / phiL - L * wf) : float3(0.0, 0.0, 0.0);
        float3 r = p + db + dl + dbl;
        r.y = max(r.y, min(p0.y, 0.0));  // never through the ground
        return r;
    }

    // A world ground-plane position (x, z) in the axes of a rotated plant, before run() and push(). dw = the flow
    // direction in the world, dl = the same direction in the plant's frame (what run() gets as wind.xy): the angle
    // between them is the plant's yaw. Without it every rotated plant reads its gusts and waves at a wrong place.
    float2 turn(float2 p, float2 dw, float2 dl) {
        dw /= max(length(dw), 1e-4);
        dl /= max(length(dl), 1e-4);
        float c = dot(dw, dl), s = dw.x * dl.y - dw.y * dl.x;
        return float2(c * p.x - s * p.y, s * p.x + c * p.y);
    }

    // Local conditions of one plant (terrain wind exposure, valley channelling, water depth; written per instance
    // by Jenga Dunia, integrations/JENGA_DUNIA.md): local = (wind speed factor, wind direction offset in radians,
    // water speed factor, water (current) direction offset in radians). (1, 0, 1, 0) = the world weather unchanged.
    // Call before run().
    void localize(inout float4 wind, inout float4 water, float4 local) {
        float c = cos(local.y), s = sin(local.y), cw = cos(local.w), sw = sin(local.w);
        wind.xy = float2(c * wind.x - s * wind.y, s * wind.x + c * wind.y);
        water.xy = float2(cw * water.x - sw * water.y, sw * water.x + cw * water.y);
        wind.z *= local.x;
        water.zw *= local.z;
    }

    // Interaction (footsteps, vehicles, a boat or diver in a seagrass bed): an interactor at it.xyz (world, Mimea
    // frame, metres) with radius it.w (0 = off) pushes plants aside: outward, more toward the tips, up to 80% of the
    // radius, sinking to keep their length. q = the moved vertex from run(), p0 = its rest position, H = plant height.
    // pivot and it are in the plant's axes: turn() both (x, z) for rotated plants. A tilted plant is taken as upright.
    float3 push(float3 q, float3 p0, float3 pivot, float H, float4 it) {
        float3 wp = pivot + p0;
        float2 d = wp.xz - it.xz;
        float dist = length(d);
        float f = it.w > 0.0 ? saturate(1.0 - dist / max(it.w, 1e-4)) : 0.0;
        f = f * f * saturate(1.0 - abs(pivot.y - it.y) / (it.w + H));
        float a = 0.8 * it.w * f * saturate(p0.y / max(H, 0.01));
        float2 dir = dist > 1e-4 ? d / dist : float2(1.0, 0.0);
        q.xz += dir * a;
        if (q.y > 0.0) q.y = sqrt(max(q.y * q.y - a * a, 0.0225 * q.y * q.y));
        return q;
    }
};

#endif
