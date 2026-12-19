// Mimea wind for Unity. Compiles (float and half) in Unity 6000.4 / URP 17.4 (integrations/unity/Tests); the motion
// itself has not been watched in Unity yet.
// Same motion as Mimea Studio's viewport (studio/viewport.cpp, kMeshVS). Reads UV2 = (sway weight 0..1, phase 0..1):
// FBX UV set "mimea_wind" and glTF TEXCOORD_1 both import as mesh uv1 (UV1 in Shader Graph, TEXCOORD1 in HLSL).
//
// Shader Graph: Custom Function node, Type = File, Source = this file, Name = MimeaWind.
//   Inputs  PositionOS (Vector3, Position node in Object space), UV1 (Vector2, UV node channel UV1),
//           Time (Float, Time node), Amplitude (Float, object-space units; the studio uses 1.2% of plant height),
//           Frequency (Float, 1 = studio speed)
//   Output  Out (Vector3) -> Vertex stage Position (Object space).
//
// Unity mirrors X on import (right- to left-handed): measured, FBX and glTFast vertices match at (-x, y, z) in metres.
// glTFast flips V of every UV set, TEXCOORD_1 included (measured: glb uv1.y == 1 - FBX uv1.y), FBX keeps it as is.
// For glb, feed UV1 as (x, 1 - y) (Split, One Minus, Combine) to get the studio's phases; Mimea/Foliage has a
// "Wind UV from glTF" toggle for this.
#ifndef MIMEA_WIND_INCLUDED
#define MIMEA_WIND_INCLUDED

void MimeaWind_float(float3 PositionOS, float2 UV1, float Time, float Amplitude, float Frequency, out float3 Out)
{
    float w = UV1.x * UV1.x * Amplitude;
    float ph = UV1.y * 6.2831853;
    float t = Time * Frequency;
    float dx = w * sin(t * 1.3 + ph + PositionOS.y * 0.15);
    float dz = w * 0.7 * sin(t * 1.7 + ph * 1.3 + (dx - PositionOS.x) * 0.15);  // studio uses the displaced x
    Out = PositionOS + float3(-dx, 0.0, dz);
}

void MimeaWind_half(half3 PositionOS, half2 UV1, half Time, half Amplitude, half Frequency, out half3 Out)
{
    float3 o;
    MimeaWind_float(PositionOS, UV1, Time, Amplitude, Frequency, o);
    Out = half3(o);
}

#endif
