// Batch-mode check of the Unity integration. Do not copy into a real project: run_unity_test.py builds a throwaway
// URP project with Assets/Mimea/{Editor (this file + MimeaLodGroup.cs), Shaders, Plants, datasets} and calls
//   Unity -batchmode -nographics -quit -projectPath P -executeMethod MimeaImportTest.Run
// Every check logs "[mimea] PASS ..." or "[mimea] FAIL ..."; the exit code is the number of failures (0 = pass).
// For each <name>.glb in Plants/ (with <name>.fbx beside it), FBX and glb must each give:
//   one LODGroup, 4 LODs at 0.5/0.25/0.1/0.02, billboard last without shadows;
//   per LOD as many materials as Mimea parts (glTF primitives), with the same names, one submesh each;
//   a texture on every material; vertex colours (not on the billboard); uv1 (wind) on every LOD;
//   uv1 equal on FBX and glb up to glTFast's V flip (glb.y == 1 - fbx.y), matched by world position.
// Shaders: Mimea/Foliage and a small shader including MimeaWind.hlsl (float + half) compile without errors,
// every pass, vertex + fragment, base variant, for Metal, Vulkan, D3D and GLES3x.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using UnityEditor;
using UnityEditor.Rendering;
using UnityEngine;
using UnityEngine.Rendering;
using UnityEngine.Rendering.Universal;

public static class MimeaImportTest
{
    const string Root = "Assets/Mimea";
    const string Plants = Root + "/Plants";
    static readonly float[] Heights = { 0.5f, 0.25f, 0.1f, 0.02f };
    static int fails;

    static void Check(bool ok, string what)
    {
        if (!ok) fails++;
        Debug.Log($"[mimea] {(ok ? "PASS" : "FAIL")} {what}");
    }

    public static void Run()
    {
        Application.SetStackTraceLogType(LogType.Log, StackTraceLogType.None);
        try
        {
            UseUrp();
            CheckShaders();
            var glbs = Directory.GetFiles(Plants, "*.glb").Select(Path.GetFileNameWithoutExtension).OrderBy(n => n).ToArray();
            Check(glbs.Length > 0, $"plants found in {Plants}: {string.Join(", ", glbs)}");
            foreach (var name in glbs) CheckPlant(name);
        }
        catch (Exception e) { Check(false, "exception: " + e); }
        Debug.Log(fails == 0 ? "[mimea] ALL PASS" : $"[mimea] {fails} FAILED");
        EditorApplication.Exit(Math.Min(fails, 100));
    }

    // The project starts on the Built-in pipeline: switch to URP, then reimport so FBX and glTFast make URP materials.
    static void UseUrp()
    {
        PlayerSettings.colorSpace = ColorSpace.Linear;  // what URP projects use; -createProject starts in Gamma
        if (!(GraphicsSettings.defaultRenderPipeline is UniversalRenderPipelineAsset))
        {
            var data = ScriptableObject.CreateInstance<UniversalRendererData>();
            AssetDatabase.CreateAsset(data, Root + "/URP_Renderer.asset");
            var urp = UniversalRenderPipelineAsset.Create(data);
            AssetDatabase.CreateAsset(urp, Root + "/URP.asset");
            GraphicsSettings.defaultRenderPipeline = urp;
            AssetDatabase.SaveAssets();
        }
        Check(GraphicsSettings.currentRenderPipeline is UniversalRenderPipelineAsset, "URP is the active render pipeline");
        AssetDatabase.ImportAsset(Plants, ImportAssetOptions.ImportRecursive | ImportAssetOptions.ForceUpdate);
    }

    // ---- plants ----

    static void CheckPlant(string name)
    {
        var parts = GlbParts($"{Plants}/{name}.glb");
        var fbx = AssetDatabase.LoadAssetAtPath<GameObject>($"{Plants}/{name}.fbx");
        Check(fbx != null, $"{name}.fbx imports");
        var fbxGroup = fbx ? CheckLods(name + ".fbx", fbx, parts) : null;

        var glb = AssetDatabase.LoadAssetAtPath<GameObject>($"{Plants}/{name}.glb");
        Check(glb != null, $"{name}.glb imports (glTFast)");
        if (!glb) return;
        var inst = (GameObject)PrefabUtility.InstantiatePrefab(glb);
        try
        {
            Selection.activeGameObject = inst;  // the user path: Tools > Mimea > Add LOD Group on the selection
            Check(EditorApplication.ExecuteMenuItem("Tools/Mimea/Add LOD Group"), $"{name}.glb: Tools > Mimea > Add LOD Group runs");
            var glbGroup = CheckLods(name + ".glb", inst, parts);
            if (fbxGroup && glbGroup) CheckWindUv(name, fbxGroup, glbGroup);
        }
        finally { UnityEngine.Object.DestroyImmediate(inst); }
    }

    static LODGroup CheckLods(string label, GameObject root, List<string[]> parts)
    {
        var groups = root.GetComponentsInChildren<LODGroup>(true);
        Check(groups.Length == 1, $"{label}: one LODGroup (found {groups.Length})");
        if (groups.Length != 1) return null;
        var lods = groups[0].GetLODs();
        string hs = string.Join("/", lods.Select(l => l.screenRelativeTransitionHeight.ToString("0.###")));
        Check(lods.Length == Heights.Length && lods.Select((l, i) => Mathf.Abs(l.screenRelativeTransitionHeight - Heights[i]) < 1e-4f).All(b => b),
            $"{label}: {lods.Length} LODs at {hs} (want 0.5/0.25/0.1/0.02)");
        if (lods.Length != parts.Count) { Check(false, $"{label}: {lods.Length} LODs but the glb has {parts.Count} LOD meshes"); return null; }

        int last = lods.Length - 1;
        var bb = lods[last].renderers;
        Check(bb.Length > 0 && bb.All(r => r && r.shadowCastingMode == ShadowCastingMode.Off), $"{label}: billboard LOD{last} casts no shadows");
        for (int i = 0; i < lods.Length; i++)
        {
            var rs = lods[i].renderers.Where(r => r).ToArray();
            var mats = rs.SelectMany(r => r.sharedMaterials).ToArray();
            var names = mats.Select(m => m ? m.name : "<none>").OrderBy(n => n, StringComparer.Ordinal).ToArray();
            var meshes = rs.Select(Mesh).ToArray();
            bool submeshes = rs.Zip(meshes, (r, m) => m && m.subMeshCount == r.sharedMaterials.Length).All(b => b);
            Check(names.SequenceEqual(parts[i]) && submeshes,
                $"{label} LOD{i}: {rs.Length} renderer(s), materials [{string.Join(", ", names)}], parts [{string.Join(", ", parts[i])}]");

            // Parts with a plain colour (some fruit) have "texture":"" in the sidecar: nothing to resolve.
            var plain = Regex.Matches(File.ReadAllText($"{Plants}/{Path.GetFileNameWithoutExtension(label)}.mimea.json"),
                "\"name\":\"([^\"]+)\"[^}]*?\"texture\":\"\"").Cast<Match>().Select(m => m.Groups[1].Value).ToArray();
            var untextured = mats.Where(m => !m || !plain.Contains(m.name) && !m.GetTexturePropertyNames().Any(p => m.GetTexture(p))).Select(m => m ? m.name : "<none>").ToArray();
            var counts = mats.Where(m => m).Select(m => $"{m.name} {m.GetTexturePropertyNames().Count(p => m.GetTexture(p))}");
            Check(untextured.Length == 0, $"{label} LOD{i}: textures resolve ({string.Join(", ", counts)})" +
                (untextured.Length > 0 ? $" missing on {string.Join(", ", untextured)}" : ""));

            if (i < last)
                Check(meshes.All(m => m && m.HasVertexAttribute(VertexAttribute.Color)), $"{label} LOD{i}: vertex colours");
            Check(meshes.All(m => m && m.HasVertexAttribute(VertexAttribute.TexCoord1)), $"{label} LOD{i}: uv1 (wind)");
        }
        return groups[0];
    }

    static Mesh Mesh(Renderer r) =>
        r is SkinnedMeshRenderer s ? s.sharedMesh : r.TryGetComponent(out MeshFilter f) ? f.sharedMesh : null;

    // Mimea parts per LOD mesh, from the glb itself: sorted material names of each mesh's primitives, meshes by name.
    [Serializable] class Gltf { public GMesh[] meshes; public GMat[] materials; }
    [Serializable] class GMesh { public string name; public GPrim[] primitives; }
    [Serializable] class GPrim { public int material; }
    [Serializable] class GMat { public string name; }

    static List<string[]> GlbParts(string path)
    {
        var b = File.ReadAllBytes(path);
        var g = JsonUtility.FromJson<Gltf>(Encoding.UTF8.GetString(b, 20, BitConverter.ToInt32(b, 12)));
        return g.meshes.OrderBy(m => m.name, StringComparer.Ordinal)
            .Select(m => m.primitives.Select(p => g.materials[p.material].name).OrderBy(n => n, StringComparer.Ordinal).ToArray())
            .ToList();
    }

    // uv1 of LOD0, FBX vs glb, matched by world position (0.1 mm grid). glTFast flips V: glb.y == 1 - fbx.y.
    static void CheckWindUv(string name, LODGroup fbx, LODGroup glb)
    {
        var map = new Dictionary<Vector3Int, List<Vector2>>();
        foreach (var (p, uv) in Wind(fbx))
        {
            if (!map.TryGetValue(p, out var l)) map[p] = l = new List<Vector2>();
            l.Add(uv);
        }
        int n = 0, found = 0, flipped = 0, same = 0;
        foreach (var (p, uv) in Wind(glb))
        {
            n++;
            if (!map.TryGetValue(p, out var l)) continue;
            found++;
            if (l.Any(f => Mathf.Abs(f.x - uv.x) < 1e-3f && Mathf.Abs(1f - f.y - uv.y) < 1e-3f)) flipped++;
            if (l.Any(f => (f - uv).sqrMagnitude < 1e-6f)) same++;
        }
        Check(n > 0 && found >= 0.99 * n && flipped == found,
            $"{name}: LOD0 uv1 glb vs FBX: {found}/{n} vertices matched by position, {flipped} equal with V flipped, {same} equal unflipped");
    }

    static IEnumerable<(Vector3Int, Vector2)> Wind(LODGroup g)
    {
        foreach (var r in g.GetLODs()[0].renderers)
        {
            var m = Mesh(r);
            if (!m) continue;
            var v = m.vertices;
            var uv = new List<Vector2>();
            m.GetUVs(1, uv);
            var w = r.transform.localToWorldMatrix;
            for (int i = 0; i < v.Length && i < uv.Count; i++)
                yield return (Vector3Int.RoundToInt(w.MultiplyPoint3x4(v[i]) * 10000f), uv[i]);
        }
    }

    // ---- shaders ----

    const string IncludeTest = @"Shader ""Hidden/MimeaWindIncludeTest""
{
    SubShader { Pass {
        HLSLPROGRAM
        #pragma vertex vert
        #pragma fragment frag
        #include ""MimeaWind.hlsl""
        float _T;
        float4 _P, _P2, _W, _Wa, _Wa2;
        struct A { float4 p : POSITION; float3 n : NORMAL; float2 uv1 : TEXCOORD1; float2 uv2 : TEXCOORD2; };
        float4 vert(A v) : SV_POSITION
        {
            float3 f; half3 h;
            MimeaFlow_float(v.p.xyz, v.n, v.uv1, v.uv2, _P, _P2, float3(0, 0, 0), float3(1, 0, 0), _W, _Wa, _Wa2, _T, f);
            MimeaFlow_half(v.p.xyz, v.n, v.uv1, v.uv2, _P, _P2, half3(0, 0, 0), half3(1, 0, 0), _W, _Wa, _Wa2, _T, h);
            return float4(f + h, 1.0);
        }
        half4 frag() : SV_Target { return 1; }
        ENDHLSL
    } }
}";

    static void CheckShaders()
    {
        var foliage = Shader.Find("Mimea/Foliage");
        Check(foliage != null, "Mimea/Foliage found");
        if (foliage) Compile("Mimea/Foliage", foliage);

        string path = Root + "/Shaders/MimeaWindIncludeTest.shader";
        File.WriteAllText(path, IncludeTest);
        AssetDatabase.ImportAsset(path, ImportAssetOptions.ForceSynchronousImport);
        var inc = AssetDatabase.LoadAssetAtPath<Shader>(path);
        Check(inc != null, "MimeaWind.hlsl include test shader imports");
        if (inc) Compile("MimeaWind.hlsl (float + half)", inc);
    }

    static void Compile(string label, Shader s)
    {
        var errs = ShaderUtil.GetShaderMessages(s).Where(m => m.severity == ShaderCompilerMessageSeverity.Error).Select(m => m.message).ToArray();
        Check(!ShaderUtil.ShaderHasError(s) && errs.Length == 0, $"{label}: no import errors {string.Join("; ", errs)}");
        var data = ShaderUtil.GetShaderData(s);
        var targets = new[]
        {
            (ShaderCompilerPlatform.Metal, BuildTarget.StandaloneOSX),
            (ShaderCompilerPlatform.Vulkan, BuildTarget.StandaloneLinux64),
            (ShaderCompilerPlatform.D3D, BuildTarget.StandaloneWindows64),
            (ShaderCompilerPlatform.GLES3x, BuildTarget.Android),
        };
        foreach (var (platform, target) in targets)
        {
            var passes = new List<string>();
            var bad = new List<string>();
            for (int si = 0; si < data.SubshaderCount; si++)
            {
                var sub = data.GetSubshader(si);
                for (int pi = 0; pi < sub.PassCount; pi++)
                {
                    var pass = sub.GetPass(pi);
                    passes.Add(pass.Name);
                    foreach (var stage in new[] { ShaderType.Vertex, ShaderType.Fragment })
                    {
                        var r = pass.CompileVariant(stage, new string[0], platform, target);
                        if (!r.Success)
                            bad.Add($"{pass.Name} {stage}: " + string.Join("; ", r.Messages.Where(m => m.severity == ShaderCompilerMessageSeverity.Error).Select(m => m.message)));
                    }
                }
            }
            Check(passes.Count > 0 && bad.Count == 0, $"{label}: {platform} compiles [{string.Join(", ", passes)}]" + (bad.Count > 0 ? " ERRORS " + string.Join(" | ", bad) : ""));
        }
    }
}
