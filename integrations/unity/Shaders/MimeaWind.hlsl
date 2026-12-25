// Mimea wind and water for Unity (Shader Graph Custom Function or #include). Model and sources: integrations/WIND.md.
// The motion itself is MimeaFlow.hlsl (an exact copy of integrations/shaders/MimeaFlow.hlsl; a test keeps them equal).
//
// Shader Graph: Custom Function node, Type = File, Source = this file, Name = MimeaFlow.
//   Inputs  PositionOS (Vector3, Position node, Object), NormalOS (Vector3, Normal node, Object),
//           UV1 (Vector2, UV channel 1: wind weight, limb phase), UV2 (Vector2, UV channel 2: flutter, leaf phase),
//           Plant (Vector4), Plant2 (Vector4): the plant's wind response, from <name>.mimea.json (Tools > Mimea >
//             Apply Wind sets them on Mimea/Foliage materials),
//           PivotWS (Vector3: the Object node Position through a MimeaPivot Custom Function), FlowDirOS (Vector3: the world flow direction in object space),
//           Wind (Vector4), Water (Vector4), Water2 (Vector4): MimeaWeather's globals _MimeaWind, _MimeaWater,
//             _MimeaWater2, Time (Float)
//   Output  Out (Vector3) -> Vertex stage Position (Object space).
//
// Unity mirrors X on import (right- to left-handed): Mimea (x, y, z) = Unity (-x, y, z), measured for FBX and glTFast.
// glTFast flips V of every UV set (measured): pass (x, 1 - y) for UV1 and UV2 of .glb imports.
#ifndef MIMEA_WIND_INCLUDED
#define MIMEA_WIND_INCLUDED
#include "MimeaFlow.hlsl"

// A world position (the plant's base, an interactor) turned into the plant's own axes, for PivotWS and I0..I3 below.
// Without it, rotated plants read their gusts at a wrong place and interactors push them the wrong way.
void MimeaPivot_float(float3 PositionWS, float3 FlowDirWS, float3 FlowDirOS, out float3 Out)
{
    MimeaFlowCore F;
    float2 q = F.turn(PositionWS.xz, FlowDirWS.xz, FlowDirOS.xz);
    Out = float3(q.x, PositionWS.y, q.y);
}

// Local = this plant's conditions (wind factor, wind direction offset rad, water factor, water direction offset rad;
// (1, 0, 1, 0) = the world weather; Jenga Dunia writes them per instance). WaterDirOS = the current's direction.
void MimeaFlowLocal_float(float3 PositionOS, float3 NormalOS, float2 UV1, float2 UV2, float4 Plant, float4 Plant2, float3 PivotWS,
                          float3 FlowDirOS, float3 WaterDirOS, float4 Wind, float4 Water, float4 Water2, float4 Local, float Time,
                          out float3 Out)
{
    MimeaFlowCore F;
    float3 pm = float3(-PositionOS.x, PositionOS.y, PositionOS.z);
    float3 nm = float3(-NormalOS.x, NormalOS.y, NormalOS.z);
    // Mimea angles turn +x toward +z; Unity mirrors x, so offsets turn the other way in Unity's object space.
    float4 wv = float4(-FlowDirOS.x, FlowDirOS.z, Wind.x, Wind.y), wa = float4(-WaterDirOS.x, WaterDirOS.z, Water.x, Water.y);
    F.localize(wv, wa, Local);
    float3 q = F.run(pm, nm, UV1, UV2, Plant, Plant2, float3(-PivotWS.x, PivotWS.y, PivotWS.z), wv, wa, Water2, Time);
    Out = float3(-q.x, q.y, q.z);
}

// The world weather unchanged, wind and water flowing the same way (the earlier signature).
void MimeaFlow_float(float3 PositionOS, float3 NormalOS, float2 UV1, float2 UV2, float4 Plant, float4 Plant2, float3 PivotWS,
                     float3 FlowDirOS, float4 Wind, float4 Water, float4 Water2, float Time, out float3 Out)
{
    MimeaFlowLocal_float(PositionOS, NormalOS, UV1, UV2, Plant, Plant2, PivotWS, FlowDirOS, FlowDirOS, Wind, Water, Water2,
                         float4(1.0, 0.0, 1.0, 0.0), Time, Out);
}

// Interactors (footsteps, vehicles): up to 4 spheres, xyz (world, through MimeaPivot) + radius in metres (w = 0 = off), after
// MimeaFlow. In Shader Graph: a second Custom Function MimeaPush with the Out of MimeaFlow as Moved.
void MimeaPush_float(float3 PositionOS, float3 Moved, float4 Plant, float3 PivotWS, float4 I0, float4 I1, float4 I2, float4 I3,
                     out float3 Out)
{
    MimeaFlowCore F;
    float3 pm = float3(-PositionOS.x, PositionOS.y, PositionOS.z);
    float3 q = float3(-Moved.x, Moved.y, Moved.z);
    float3 piv = float3(-PivotWS.x, PivotWS.y, PivotWS.z);
    float4 its[4] = { I0, I1, I2, I3 };
    for (int k = 0; k < 4; ++k) q = F.push(q, pm, piv, Plant.y, float4(-its[k].x, its[k].y, its[k].z, its[k].w));
    Out = float3(-q.x, q.y, q.z);
}

void MimeaFlow_half(half3 PositionOS, half3 NormalOS, half2 UV1, half2 UV2, half4 Plant, half4 Plant2, half3 PivotWS,
                    half3 FlowDirOS, half4 Wind, half4 Water, half4 Water2, half Time, out half3 Out)
{
    float3 o;
    MimeaFlow_float(PositionOS, NormalOS, UV1, UV2, Plant, Plant2, PivotWS, FlowDirOS, Wind, Water, Water2, Time, o);
    Out = half3(o);
}

#endif
