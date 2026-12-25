// Mimea foliage for URP 14+ (Unity 2022.2+). Compiled in Unity 6000.4 / URP 17.4 for Metal, Vulkan, D3D and GLES3
// (Unity batch test, --capture renders frames). Lit, alpha-clipped shader with Mimea wind and water
// (MimeaWind.hlsl: uv1 = bend weight + limb phase, uv2 = flutter + leaf phase; world weather from MimeaWeather):
// _BaseMap x _BaseColor x vertex colour (baked AO + per-leaf tint), normal, roughness and height (relief) maps,
// light through leaves or scattered in thick flesh (_Translucency, _Solid) and emission (add a Bloom override to a
// Volume to make it glow). Tools > Mimea > Apply Wind fills everything from <name>.mimea.json.
// Tick "Wind UV from glTF" on materials used by .glb imports: glTFast flips V of TEXCOORD_1 (measured), FBX does not.
// ponytail: Forward renderer only, main-light shadows (no screen-space shadows, no Forward+); no DepthNormals,
// GBuffer or Meta passes. Add them (copy URP's Lit.shader passes, call WindOS in each vertex stage) for SSAO,
// deferred or baked GI.
Shader "Mimea/Foliage"
{
    Properties
    {
        _BaseMap ("Base Map", 2D) = "white" {}
        _BaseColor ("Base Color", Color) = (1, 1, 1, 1)
        _Cutoff ("Alpha Cutoff", Range(0, 1)) = 0.5
        [Normal] _BumpMap ("Normal Map", 2D) = "bump" {}
        _BumpScale ("Normal Scale", Float) = 1
        _Smoothness ("Smoothness", Range(0, 1)) = 0.2
        [NoScaleOffset] _RoughnessMap ("Roughness Map (times 1 - Smoothness)", 2D) = "white" {}
        [NoScaleOffset] _HeightMap ("Height Map (0.5 = surface)", 2D) = "gray" {}
        _HeightM ("Relief depth, metres (0 = off)", Float) = 0
        _Translucency ("Translucency", Range(0, 1)) = 0
        [ToggleUI] _Solid ("Translucency is inside a thick body, not through a leaf", Float) = 0
        [NoScaleOffset] _EmissionMap ("Emission Map", 2D) = "white" {}
        [HDR] _EmissionColor ("Emission", Color) = (0, 0, 0, 1)
        [Enum(UnityEngine.Rendering.CullMode)] _Cull ("Cull (Off = double-sided)", Float) = 0
        _MimeaPlant ("Wind: medium, height m, sway Hz, lean speed", Vector) = (0, 10, 0.5, 30)
        _MimeaPlant2 ("Wind: max lean, leaf size, flutter Hz, stem bend", Vector) = (0.25, 0.1, 6, 1)
        _MimeaLocal ("Local conditions: wind, wind dir, water, water dir", Vector) = (1, 0, 1, 0)
        [ToggleUI] _WindGltfUV ("Wind UV from glTF (glTFast flips V)", Float) = 0
    }

    SubShader
    {
        Tags { "RenderType" = "TransparentCutout" "Queue" = "AlphaTest" "RenderPipeline" = "UniversalPipeline" }
        Cull [_Cull]

        HLSLINCLUDE
        #include "Packages/com.unity.render-pipelines.universal/ShaderLibrary/Core.hlsl"
        #include "MimeaWind.hlsl"

        TEXTURE2D(_BaseMap); SAMPLER(sampler_BaseMap);
        TEXTURE2D(_BumpMap); SAMPLER(sampler_BumpMap);
        CBUFFER_START(UnityPerMaterial)  // identical in every pass: SRP Batcher
            float4 _BaseMap_ST;
            half4 _BaseColor;
            half _Cutoff;
            half _BumpScale;
            half _Smoothness;
            float _HeightM;
            half _Translucency;
            half _Solid;
            half4 _EmissionColor;
            float4 _MimeaPlant;
            float4 _MimeaPlant2;
            float _WindGltfUV;
        CBUFFER_END
        // World weather (MimeaWeather.cs sets these globals): flow direction (world), wind (speed, gustiness),
        // water (current, orbital velocity), water2 (wave period, wavelength).
        float4 _MimeaFlowDir, _MimeaWaterDir, _MimeaWind, _MimeaWater, _MimeaWater2;
        // Per plant (MimeaMeadowRenderer instancing, or a MaterialPropertyBlock): its local conditions.
        UNITY_INSTANCING_BUFFER_START(MimeaPerInstance)
            UNITY_DEFINE_INSTANCED_PROP(float4, _MimeaLocal)
        UNITY_INSTANCING_BUFFER_END(MimeaPerInstance)
        float _MimeaUseTime, _MimeaTime;  // MimeaWeather "Override Time": scrub or pause the wind (cinematics, captures)
        float4 _MimeaInteractor0, _MimeaInteractor1, _MimeaInteractor2, _MimeaInteractor3;  // world xyz, radius (0 = off)

        float3 WindOS(float3 positionOS, float3 normalOS, float2 uv1, float2 uv2)
        {
            float3 p;
            uv1.y = lerp(uv1.y, 1.0 - uv1.y, _WindGltfUV);  // undo glTFast's V flip: phases as exported
            uv2.y = lerp(uv2.y, 1.0 - uv2.y, _WindGltfUV);
            float3 dirOS = TransformWorldToObjectDir(float3(_MimeaFlowDir.x, 0.0, _MimeaFlowDir.y), false);
            float2 wd = dot(_MimeaWaterDir.xy, _MimeaWaterDir.xy) > 0.0 ? _MimeaWaterDir.xy : _MimeaFlowDir.xy;
            float3 waterOS = TransformWorldToObjectDir(float3(wd.x, 0.0, wd.y), false);
            float3 flowWS = float3(_MimeaFlowDir.x, 0.0, _MimeaFlowDir.y), pivot;
            MimeaPivot_float(TransformObjectToWorld(float3(0.0, 0.0, 0.0)), flowWS, dirOS, pivot);
            float4 it[4] = { _MimeaInteractor0, _MimeaInteractor1, _MimeaInteractor2, _MimeaInteractor3 };
            for (int k = 0; k < 4; ++k) MimeaPivot_float(it[k].xyz, flowWS, dirOS, it[k].xyz);
            float4 local = UNITY_ACCESS_INSTANCED_PROP(MimeaPerInstance, _MimeaLocal);
            MimeaFlowLocal_float(positionOS, normalOS, uv1, uv2, _MimeaPlant, _MimeaPlant2, pivot, dirOS, waterOS, _MimeaWind,
                                 _MimeaWater, _MimeaWater2, local, _MimeaUseTime > 0.5 ? _MimeaTime : _Time.y, p);
            MimeaPush_float(positionOS, p, _MimeaPlant, pivot, it[0], it[1], it[2], it[3], p);
            return p;
        }

        half Alpha(float2 uv)
        {
            half a = SAMPLE_TEXTURE2D(_BaseMap, sampler_BaseMap, uv).a * _BaseColor.a;
            clip(a - _Cutoff);
            return a;
        }
        ENDHLSL

        Pass
        {
            Name "ForwardLit"
            Tags { "LightMode" = "UniversalForward" }

            HLSLPROGRAM
            #pragma vertex vert
            #pragma fragment frag
            #pragma multi_compile _ _MAIN_LIGHT_SHADOWS _MAIN_LIGHT_SHADOWS_CASCADE
            #pragma multi_compile _ _ADDITIONAL_LIGHTS
            #pragma multi_compile_fragment _ _SHADOWS_SOFT
            #pragma multi_compile_fog
            #pragma multi_compile_instancing
            #include "Packages/com.unity.render-pipelines.universal/ShaderLibrary/Lighting.hlsl"

            struct Attributes
            {
                float4 positionOS : POSITION;
                float3 normalOS : NORMAL;
                float4 tangentOS : TANGENT;
                float2 uv : TEXCOORD0;
                float2 uv1 : TEXCOORD1;  // Mimea wind: bend weight, limb phase
                float2 uv2 : TEXCOORD2;  // Mimea flutter: weight, leaf phase
                half4 color : COLOR;     // baked AO x per-leaf tint (white when absent)
                UNITY_VERTEX_INPUT_INSTANCE_ID
            };

            TEXTURE2D(_RoughnessMap); TEXTURE2D(_HeightMap); TEXTURE2D(_EmissionMap);  // sampled with the base map's sampler

            struct Varyings
            {
                float4 positionCS : SV_POSITION;
                float2 uv : TEXCOORD0;
                float3 positionWS : TEXCOORD1;
                half3 normalWS : TEXCOORD2;
                half4 tangentWS : TEXCOORD3;
                half4 color : COLOR;
                half fog : TEXCOORD4;
                UNITY_VERTEX_INPUT_INSTANCE_ID
            };

            Varyings vert(Attributes v)
            {
                Varyings o = (Varyings)0;
                UNITY_SETUP_INSTANCE_ID(v);
                UNITY_TRANSFER_INSTANCE_ID(v, o);
                VertexPositionInputs pos = GetVertexPositionInputs(WindOS(v.positionOS.xyz, v.normalOS, v.uv1, v.uv2));
                VertexNormalInputs nrm = GetVertexNormalInputs(v.normalOS, v.tangentOS);
                o.positionCS = pos.positionCS;
                o.positionWS = pos.positionWS;
                o.normalWS = nrm.normalWS;
                o.tangentWS = half4(nrm.tangentWS, v.tangentOS.w * GetOddNegativeScale());
                o.uv = TRANSFORM_TEX(v.uv, _BaseMap);
                o.color = v.color;
                o.fog = ComputeFogFactor(pos.positionCS.z);
                return o;
            }

            // Relief: step along the view ray until it goes under the height map (0.5 = the mesh surface). The
            // metres-per-UV frame comes from screen derivatives, so _HeightM is real depth at any texture scale.
            float2 Relief(float2 uv, float3 ws, float3 n, float3 v, float2 ux, float2 uy)
            {
                float3 dx = ddx(ws), dy = ddy(ws);
                float det = ux.x * uy.y - ux.y * uy.x;
                if (abs(det) < 1e-14) return uv;
                float3 T = (dx * uy.y - dy * ux.y) / det, B = (dy * ux.x - dx * uy.x) / det;
                float2 slide = -float2(dot(T, v) / max(dot(T, T), 1e-8), dot(B, v) / max(dot(B, B), 1e-8)) / max(dot(n, v), 0.25) * _HeightM;
                float2 q = uv - slide * 0.5;
                float depth = 0.0, prev = 0.0, dprev = 0.0;
                [loop] for (int k = 0; k <= 14; ++k)
                {
                    depth = k / 14.0;
                    float d = 1.0 - SAMPLE_TEXTURE2D_GRAD(_HeightMap, sampler_BaseMap, q + slide * depth, ux, uy).r;
                    if (d <= depth) { depth = lerp(prev, depth, (dprev - prev) / max((dprev - prev) + (depth - d), 1e-5)); break; }
                    prev = depth; dprev = d;
                }
                return q + slide * depth;
            }

            // Diffuse light that crossed the tissue: a leaf lights up from behind and glows against the sun, thick flesh
            // lets light wrap past the terminator. The tissue's pigment filters it (more saturated than the surface).
            half3 Through(half3 albedo, Light l, half3 n, half3 v)
            {
                half nl = dot(n, l.direction);
                half leaf = max(-nl, 0.0) * (1.0 + 1.5 * pow(max(dot(v, -l.direction), 0.0), 4.0));
                half flesh = max((nl + 0.6) / 1.6, 0.0) - max(nl, 0.0);
                half3 tint = lerp(half3(1, 1, 1), albedo / max(max(albedo.r, max(albedo.g, albedo.b)), 1e-3), 0.6) * 1.6;
                return albedo * tint * l.color * (l.distanceAttenuation * l.shadowAttenuation * _Translucency * max(_Solid > 0.5 ? flesh : leaf, 0.0));
            }

            half4 frag(Varyings i, FRONT_FACE_TYPE face : FRONT_FACE_SEMANTIC) : SV_Target
            {
                UNITY_SETUP_INSTANCE_ID(i);
                half3 n = normalize(i.normalWS);
                half3 v = GetWorldSpaceNormalizeViewDir(i.positionWS);
                float2 ux = ddx(i.uv), uy = ddy(i.uv), uv = i.uv;
                if (_HeightM > 0.0) uv = Relief(uv, i.positionWS, n, v, ux, uy);
                half4 base = SAMPLE_TEXTURE2D_GRAD(_BaseMap, sampler_BaseMap, uv, ux, uy) * _BaseColor;
                clip(base.a - _Cutoff);

                half sgn = IS_FRONT_VFACE(face, 1.0, -1.0);  // back faces: the whole mapped normal turns over (glTF rule)
                half3 t = normalize(i.tangentWS.xyz);
                half3 b = cross(n, t) * i.tangentWS.w;
                half3 nTS = UnpackNormalScale(SAMPLE_TEXTURE2D_GRAD(_BumpMap, sampler_BumpMap, uv, ux, uy), _BumpScale);

                InputData input = (InputData)0;
                input.positionWS = i.positionWS;
                input.normalWS = normalize(TransformTangentToWorld(nTS, half3x3(t, b, n))) * sgn;
                input.viewDirectionWS = v;
                input.shadowCoord = TransformWorldToShadowCoord(i.positionWS);
                input.fogCoord = i.fog;
                input.bakedGI = SampleSH(input.normalWS);
                input.normalizedScreenSpaceUV = GetNormalizedScreenSpaceUV(i.positionCS);
                input.shadowMask = half4(1, 1, 1, 1);

                SurfaceData s = (SurfaceData)0;
                s.albedo = base.rgb * i.color.rgb;  // vertex colour keeps multiplying base colour
                s.alpha = 1.0;
                s.normalTS = nTS;
                s.smoothness = 1.0 - (1.0 - _Smoothness) * SAMPLE_TEXTURE2D_GRAD(_RoughnessMap, sampler_BaseMap, uv, ux, uy).r;
                s.emission = _EmissionColor.rgb * SAMPLE_TEXTURE2D_GRAD(_EmissionMap, sampler_BaseMap, uv, ux, uy).rgb;
                s.occlusion = 1.0;  // AO is already baked into the vertex colour

                half4 c = UniversalFragmentPBR(input, s);
                if (_Translucency > 0.0)
                {
                    c.rgb += Through(s.albedo, GetMainLight(input.shadowCoord, input.positionWS, input.shadowMask), input.normalWS, v);
                    c.rgb += s.albedo * SampleSH(-input.normalWS) * (_Translucency * (_Solid > 0.5 ? 0.0 : 0.5));  // sky light through leaves
                    #ifdef _ADDITIONAL_LIGHTS
                    uint count = GetAdditionalLightsCount();
                    for (uint k = 0u; k < count; ++k)
                        c.rgb += Through(s.albedo, GetAdditionalLight(k, input.positionWS, input.shadowMask), input.normalWS, v);
                    #endif
                }
                c.rgb = MixFog(c.rgb, input.fogCoord);
                return c;
            }
            ENDHLSL
        }

        Pass
        {
            Name "ShadowCaster"
            Tags { "LightMode" = "ShadowCaster" }
            ZWrite On
            ColorMask 0

            HLSLPROGRAM
            #pragma vertex vert
            #pragma fragment frag
            #pragma multi_compile_instancing
            #include "Packages/com.unity.render-pipelines.universal/ShaderLibrary/Shadows.hlsl"

            float3 _LightDirection;  // set by URP for directional shadows

            struct Attributes { float4 positionOS : POSITION; float3 normalOS : NORMAL; float2 uv : TEXCOORD0; float2 uv1 : TEXCOORD1; float2 uv2 : TEXCOORD2; UNITY_VERTEX_INPUT_INSTANCE_ID };
            struct Varyings { float4 positionCS : SV_POSITION; float2 uv : TEXCOORD0; };

            Varyings vert(Attributes v)
            {
                UNITY_SETUP_INSTANCE_ID(v);
                Varyings o;
                float3 ws = TransformObjectToWorld(WindOS(v.positionOS.xyz, v.normalOS, v.uv1, v.uv2));
                o.positionCS = TransformWorldToHClip(ApplyShadowBias(ws, TransformObjectToWorldNormal(v.normalOS), _LightDirection));
                #if UNITY_REVERSED_Z
                    o.positionCS.z = min(o.positionCS.z, UNITY_NEAR_CLIP_VALUE);
                #else
                    o.positionCS.z = max(o.positionCS.z, UNITY_NEAR_CLIP_VALUE);
                #endif
                o.uv = TRANSFORM_TEX(v.uv, _BaseMap);
                return o;
            }

            half4 frag(Varyings i) : SV_Target { Alpha(i.uv); return 0; }
            ENDHLSL
        }

        Pass
        {
            Name "DepthOnly"
            Tags { "LightMode" = "DepthOnly" }
            ZWrite On
            ColorMask R

            HLSLPROGRAM
            #pragma vertex vert
            #pragma fragment frag
            #pragma multi_compile_instancing

            struct Attributes { float4 positionOS : POSITION; float3 normalOS : NORMAL; float2 uv : TEXCOORD0; float2 uv1 : TEXCOORD1; float2 uv2 : TEXCOORD2; UNITY_VERTEX_INPUT_INSTANCE_ID };
            struct Varyings { float4 positionCS : SV_POSITION; float2 uv : TEXCOORD0; };

            Varyings vert(Attributes v)
            {
                UNITY_SETUP_INSTANCE_ID(v);
                Varyings o;
                o.positionCS = TransformObjectToHClip(WindOS(v.positionOS.xyz, v.normalOS, v.uv1, v.uv2));
                o.uv = TRANSFORM_TEX(v.uv, _BaseMap);
                return o;
            }

            half4 frag(Varyings i) : SV_Target { Alpha(i.uv); return 0; }
            ENDHLSL
        }
    }
    FallBack Off
}
