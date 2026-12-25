// Batch render capture (run_unity_test.py --capture DIR): Unity with a renderer (Metal), not -nographics. Places
// Mimea plants with Mimea/Foliage materials (MimeaApplyWind) and a MimeaWeather in an empty URP scene and renders
// fixed moments (MimeaWeather time override): Beaufort 0, 6 and 10 for land plants, calm lagoon and reef flat for sea
// plants, plus a second moment at Beaufort 6. Writes PNGs to DIR and prints [mimea] PASS/FAIL lines: images must
// differ between calm and storm and between the two moments (the wind moves the mesh on the GPU).
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.Rendering;

public static class MimeaRenderCapture
{
    const string Plants = "Assets/Mimea/Plants";
    static int fails;

    static void Check(bool ok, string msg)
    {
        Debug.Log((ok ? "[mimea] PASS " : "[mimea] FAIL ") + msg);
        if (!ok) fails++;
    }

    static string Arg(string name)
    {
        var a = System.Environment.GetCommandLineArgs();
        int i = System.Array.IndexOf(a, name);
        return i >= 0 && i + 1 < a.Length ? a[i + 1] : null;
    }

    static Texture2D Render(Camera cam, RenderTexture rt)
    {
        var req = new RenderPipeline.StandardRequest { destination = rt };
        if (RenderPipeline.SupportsRenderRequest(cam, req)) RenderPipeline.SubmitRenderRequest(cam, req);
        else { cam.targetTexture = rt; cam.Render(); cam.targetTexture = null; }
        var prev = RenderTexture.active;
        RenderTexture.active = rt;
        var tex = new Texture2D(rt.width, rt.height, TextureFormat.RGB24, false);
        tex.ReadPixels(new Rect(0, 0, rt.width, rt.height), 0, 0);
        tex.Apply();
        RenderTexture.active = prev;
        return tex;
    }

    static float Diff(Texture2D a, Texture2D b)  // mean absolute difference, 0..255
    {
        var x = a.GetPixels32();
        var y = b.GetPixels32();
        double s = 0;
        for (int i = 0; i < x.Length; ++i) s += System.Math.Abs(x[i].r - y[i].r) + System.Math.Abs(x[i].g - y[i].g) + System.Math.Abs(x[i].b - y[i].b);
        return (float)(s / (3.0 * x.Length));
    }

    // A `mimea scatter` meadow: the GameObject path (all plants placed) and the instanced renderer (draws, moves).
    static void Meadow(string outDir)
    {
        var json = Directory.GetFiles(Plants, "*_meadow.json").FirstOrDefault();
        if (json == null) return;
        int n = MimeaMeadow.ReadRows(File.ReadAllText(json)).Count;
        EditorSceneManager.NewScene(NewSceneSetup.EmptyScene);
        MimeaMeadow.GameObjectLimit = 1000;
        var a = MimeaMeadow.Import(json);
        Check(a.transform.childCount == n, $"meadow GameObject path: {a.transform.childCount} of {n} plants placed");
        var plant = a.GetComponentInChildren<MimeaLocal>();
        var block = new MaterialPropertyBlock();
        plant.GetComponentInChildren<Renderer>().GetPropertyBlock(block);
        Check(block.GetVector("_MimeaLocal").x == plant.wind && plant.wind > 0, "meadow plants carry their local wind");
        a = MimeaMeadow.Import(json);
        Check(Object.FindObjectsByType<MimeaLocal>(FindObjectsSortMode.None).Length == n, "importing a meadow again replaces it");
        string twin = Path.Combine(Path.GetDirectoryName(json), "twin.json").Replace("\\", "/");  // same name, another file
        File.Copy(json, twin, true);
        MimeaMeadow.Import(twin);
        Check(Object.FindObjectsByType<MimeaLocal>(FindObjectsSortMode.None).Length == 2 * n, "another meadow with the same name leaves the first alone");
        string bad = json.Replace("_meadow.json", "_bad.json");
        File.WriteAllText(bad, "{\"name\":\"bad\",\"variants\":[\"nowhere\"],\"columns\":[\"variant\",\"x\",\"z\"],\"instances\":[\n[0,\n1,2e+0]]}");
        try { MimeaMeadow.Import(bad); Check(false, "a meadow without its models is refused"); }
        catch (FileNotFoundException e) { Check(e.Message.Contains("nowhere.fbx"), "a meadow without its models is refused: " + e.Message); }
        EditorSceneManager.NewScene(NewSceneSetup.EmptyScene);
        MimeaMeadow.GameObjectLimit = 0;
        var root = MimeaMeadow.Import(json);
        var mr = root.GetComponent<MimeaMeadowRenderer>();
        Check(mr && mr.matrices.Length == n && mr.variants.Length > 0 && mr.variants.All(v => v.lods.Length > 0),
              $"meadow instanced path: renderer with {(mr ? mr.matrices.Length : 0)} of {n} plants, {(mr ? mr.variants.Length : 0)} variants");
        if (!mr) return;
        var sun = new GameObject("Sun").AddComponent<Light>();
        sun.type = LightType.Directional;
        sun.transform.rotation = Quaternion.Euler(50, -30, 0);
        var weather = Object.FindFirstObjectByType<MimeaWeather>() ?? new GameObject("Weather").AddComponent<MimeaWeather>();
        weather.overrideTime = true;
        weather.sea = MimeaWeather.Sea.TidalChannel;
        var cam = new GameObject("Camera").AddComponent<Camera>();
        cam.clearFlags = CameraClearFlags.SolidColor;
        cam.backgroundColor = new Color(0.72f, 0.74f, 0.76f);
        cam.transform.position = new Vector3(0, 0.6f, -1.4f);
        cam.transform.LookAt(new Vector3(0, 0.15f, 0));
        cam.nearClipPlane = 0.01f;
        var rt = new RenderTexture(800, 600, 24) { antiAliasing = 4 };
        var img = new Texture2D[2];
        float[] times = { 2.0f, 6.0f };
        for (int i = 0; i < 2; ++i)
        {
            weather.time = times[i];
            weather.Apply();
            img[i] = Render(cam, rt);
            File.WriteAllBytes(Path.Combine(outDir, $"meadow_instanced_{i}.png"), img[i].EncodeToPNG());
        }
        var px = img[0].GetPixels32();
        int lit = px.Count(p => System.Math.Abs(p.r - 184) + System.Math.Abs(p.g - 189) + System.Math.Abs(p.b - 194) > 30);
        Check(lit > px.Length / 100, $"meadow instanced renderer draws the plants ({100f * lit / px.Length:F1}% of pixels)");
        Check(Diff(img[0], img[1]) > 0.05f, $"meadow instanced renderer: two moments differ by {Diff(img[0], img[1]):F2}/255 (motion)");
        rt.Release();
    }

    public static void Capture()
    {
        string outDir = Arg("-mimeaOut") ?? "MimeaCapture";
        Directory.CreateDirectory(outDir);
        Debug.Log("[mimea] graphics " + SystemInfo.graphicsDeviceType + ", pipeline " + (GraphicsSettings.currentRenderPipeline ? GraphicsSettings.currentRenderPipeline.GetType().Name : "built-in"));
        foreach (var model in Directory.GetFiles(Plants, "*.fbx").Where(f => !f.EndsWith("_ascii.fbx") && !Regex.IsMatch(f, "_v[0-9]+\\.fbx$")).OrderBy(f => f))
        {
            string name = Path.GetFileNameWithoutExtension(model);
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene);
            var sun = new GameObject("Sun").AddComponent<Light>();
            sun.type = LightType.Directional;
            sun.transform.rotation = Quaternion.Euler(50, -30, 0);
            sun.intensity = 1.2f;
            RenderSettings.ambientLight = new Color(0.45f, 0.47f, 0.5f);
            var weather = new GameObject("Weather").AddComponent<MimeaWeather>();
            weather.overrideTime = true;
            var go = (GameObject)PrefabUtility.InstantiatePrefab(AssetDatabase.LoadAssetAtPath<GameObject>(model));
            bool ok = MimeaApplyWind.Apply(go, model);
            Check(ok, $"{name}: Mimea/Foliage materials with the sidecar's wind response");
            var mats = go.GetComponentsInChildren<Renderer>(true).SelectMany(r => r.sharedMaterials).Distinct().ToArray();
            Debug.Log($"[mimea] {name}: " + string.Join("; ", mats.Select(m => $"{m.name} cull {m.GetFloat("_Cull")} cut {m.GetFloat("_Cutoff")} " +
                $"translucency {m.GetFloat("_Translucency")} relief {m.GetFloat("_HeightM")} rough {(m.GetTexture("_RoughnessMap") ? "map" : "-")} glow {m.GetColor("_EmissionColor").maxColorComponent}")));
            Check(mats.All(m => m.GetFloat("_Cutoff") == 0 || (AssetImporter.GetAtPath(AssetDatabase.GetAssetPath(m.GetTexture("_BaseMap"))) as TextureImporter)?.mipMapsPreserveCoverage == true),
                $"{name}: cut-out textures keep their coverage in the mips");
            var lod = go.GetComponentInChildren<LODGroup>();
            if (lod) lod.ForceLOD(0);
            bool water = File.ReadAllText(Path.ChangeExtension(model, null) + ".mimea.json").Contains("\"medium\":\"water\"");
            var b = new Bounds(go.transform.position, Vector3.zero);
            foreach (var r in go.GetComponentsInChildren<Renderer>()) if (r.enabled && r.gameObject.activeInHierarchy && r.name.EndsWith("_LOD0")) b.Encapsulate(r.bounds);
            var cam = new GameObject("Camera").AddComponent<Camera>();
            cam.clearFlags = CameraClearFlags.SolidColor;
            cam.backgroundColor = new Color(0.72f, 0.74f, 0.76f);
            cam.fieldOfView = 35;
            float d = Mathf.Max(b.size.y, b.size.x) / (2f * Mathf.Tan(17.5f * Mathf.Deg2Rad)) * 1.35f;
            cam.transform.position = b.center + new Vector3(0, 0, -d);  // wind toward +X: it pushes the plant to the right
            cam.transform.LookAt(b.center);
            cam.nearClipPlane = 0.01f;
            cam.farClipPlane = d * 4 + 10;
            var rt = new RenderTexture(800, 600, 24) { antiAliasing = 4 };
            var shots = water
                ? new[] { ("calm_lagoon", 0f, MimeaWeather.Sea.CalmLagoon, 2.0f), ("reef_flat_a", 0f, MimeaWeather.Sea.ReefFlat, 2.0f), ("reef_flat_b", 0f, MimeaWeather.Sea.ReefFlat, 6.0f), ("tidal_channel", 0f, MimeaWeather.Sea.TidalChannel, 2.0f) }
                : new[] { ("bft0", 0f, MimeaWeather.Sea.ReefFlat, 2.0f), ("bft6_a", 6f, MimeaWeather.Sea.ReefFlat, 2.0f), ("bft6_b", 6f, MimeaWeather.Sea.ReefFlat, 2.4f), ("bft10", 10f, MimeaWeather.Sea.ReefFlat, 2.0f) };
            var img = new Texture2D[shots.Length];
            for (int i = 0; i < shots.Length; ++i)
            {
                weather.beaufort = shots[i].Item2;
                weather.sea = shots[i].Item3;
                weather.time = shots[i].Item4;
                weather.Apply();
                img[i] = Render(cam, rt);
                File.WriteAllBytes(Path.Combine(outDir, $"{name}_{shots[i].Item1}.png"), img[i].EncodeToPNG());
            }
            float calmStorm = Diff(img[0], img[3]), moments = Diff(img[1], img[2]);
            Check(calmStorm > 0.5f, $"{name}: {shots[0].Item1} vs {shots[3].Item1} differ by {calmStorm:F2}/255 per pixel");
            Check(moments > 0.1f, $"{name}: two moments of {shots[1].Item1.TrimEnd('a', '_')} differ by {moments:F2}/255 (motion)");
            rt.Release();
        }
        Meadow(outDir);
        Debug.Log(fails == 0 ? "[mimea] CAPTURE PASS" : $"[mimea] CAPTURE FAIL {fails}");
        EditorApplication.Exit(fails == 0 ? 0 : 1);
    }
}
