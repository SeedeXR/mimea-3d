// Tools > Mimea > Import Meadow: places a `mimea-instances` file (Jenga Dunia, `mimea scatter`; legacy meadow files
// too) in the open scene, with its FBX variants inside Assets/ (<assets_dir>/<variant>.fbx + .mimea.json):
//  - up to GameObjectLimit plants: one prefab instance per plant (editable), its local conditions in a MimeaLocal;
//  - above: one MimeaMeadowRenderer (GPU instancing, per-plant LOD and culling) holding every plant.
// Mimea (x, y, z) = Unity (-x, y, z); yaw radians turn +x toward +z; a ground normal (nx, ny, nz) tilts the plant.
// cast_shadows is honoured on both paths, cull_m on the instanced path (prefab LODGroups cull by screen size). A `mimea-weather` file beside it (<name>_weather.json or
// weather.json) configures a MimeaWeather (one is added when the scene has none).
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using UnityEditor;
using UnityEngine;

public static class MimeaMeadow
{
    public static int GameObjectLimit = 500;
    [System.Serializable] class Meta { public string name; public string assets_dir = "."; public string[] variants; public float cull_m; public string format = "mimea-instances"; public int version = 1; }

    public class Row { public int variant; public float x, y, z, yaw, scale = 1, wind = 1, windDir, water = 1, waterDir; public Vector3? normal; }

    // Rows by column name; missing columns take the contract defaults (wind 1, wind_dir 0, water 1, water_dir 0).
    public static List<Row> ReadRows(string text)
    {
        var colMatch = Regex.Match(text, "\"columns\"\\s*:\\s*\\[(.*?)\\]", RegexOptions.Singleline);
        var cols = colMatch.Success
            ? Regex.Matches(colMatch.Groups[1].Value, "\"([^\"]+)\"").Cast<Match>().Select(m => m.Groups[1].Value).ToList()
            : new List<string> { "variant", "x", "z", "yaw", "scale" };  // legacy meadow file
        int start = text.IndexOf("\"instances\"", System.StringComparison.Ordinal);
        var rows = new List<Row>();
        if (start < 0) return rows;
        var inv = CultureInfo.InvariantCulture;
        foreach (Match m in Regex.Matches(text.Substring(start), @"\[([-+0-9.eE,\s]+)\]"))
        {
            var f = m.Groups[1].Value.Split(',');
            if (f.Length != cols.Count) continue;
            var d = new Dictionary<string, float>();
            for (int i = 0; i < f.Length; ++i) d[cols[i]] = float.Parse(f[i], inv);
            float G(string k, float def) => d.TryGetValue(k, out var v) ? v : def;
            rows.Add(new Row
            {
                variant = (int)G("variant", 0), x = G("x", 0), y = G("y", 0), z = G("z", 0), yaw = G("yaw", 0), scale = G("scale", 1),
                wind = G("wind", 1), windDir = G("wind_dir", 0), water = G("water", 1), waterDir = G("water_dir", 0),
                normal = d.ContainsKey("ny") ? new Vector3(-G("nx", 0), G("ny", 1), G("nz", 0)) : (Vector3?)null,
            });
        }
        return rows;
    }

    static Matrix4x4 Placement(Row r)
    {
        var rot = Quaternion.Euler(0, Mathf.Rad2Deg * r.yaw, 0);
        if (r.normal.HasValue) rot = Quaternion.FromToRotation(Vector3.up, r.normal.Value.normalized) * rot;
        return Matrix4x4.TRS(new Vector3(-r.x, r.y, r.z), rot, Vector3.one * r.scale);
    }

    public static GameObject Import(string jsonPath)
    {
        string text = File.ReadAllText(jsonPath);
        var meta = JsonUtility.FromJson<Meta>(text);
        bool castShadows = !Regex.IsMatch(text, "\"cast_shadows\"\\s*:\\s*false");
        if (meta.format != "mimea-instances" && !string.IsNullOrEmpty(meta.format) || meta.version > 1)
            throw new System.NotSupportedException($"Mimea: {jsonPath} is {meta.format} v{meta.version}; this importer reads mimea-instances v1");
        if (meta.variants == null || meta.variants.Length == 0) throw new System.FormatException($"Mimea: {jsonPath} lists no variants");
        // AssetDatabase wants clean project paths: no "./" or "../" segments.
        string dir = Path.GetDirectoryName(jsonPath).Replace("\\", "/");
        foreach (var part in (meta.assets_dir ?? ".").Replace("\\", "/").Split('/'))
            if (part == "..") dir = Path.GetDirectoryName(dir).Replace("\\", "/");
            else if (part != "." && part.Length > 0) dir += "/" + part;
        var rows = ReadRows(text);
        var models = meta.variants.Select(v => AssetDatabase.LoadAssetAtPath<GameObject>(dir + "/" + v + ".fbx")).ToArray();
        var missing = rows.Select(r => r.variant).Distinct().Where(v => v < 0 || v >= models.Length || !models[v])
            .Select(v => v < 0 || v >= models.Length ? $"variant {v} (not listed)" : $"{dir}/{meta.variants[v]}.fbx").ToArray();
        if (missing.Length > 0) throw new FileNotFoundException("Mimea: the meadow's plants are not in the project: " + string.Join(", ", missing));
        // Importing the same file again replaces the earlier meadow (not by name: two terrains may both have a "plants").
        string source = jsonPath.Replace("\\", "/");
        foreach (var old in Object.FindObjectsByType<MimeaMeadowRenderer>(FindObjectsInactive.Include, FindObjectsSortMode.None).Where(x => x.source == source).Select(x => x.gameObject)
                 .Concat(Object.FindObjectsByType<MimeaLocal>(FindObjectsInactive.Include, FindObjectsSortMode.None).Where(x => x.source == source && x.transform.parent && x.transform.parent.name == meta.name + "_meadow").Select(x => x.transform.parent.gameObject))
                 .Distinct().ToArray())
            Undo.DestroyObjectImmediate(old);
        var root = new GameObject(meta.name + "_meadow");
        Undo.RegisterCreatedObjectUndo(root, "Mimea Import Meadow");
        if (rows.Count <= GameObjectLimit)
        {
            var converted = new Dictionary<int, Material[][]>();  // per variant: Mimea/Foliage materials of each renderer
            int k = 0;
            foreach (var r in rows)
            {
                var go = (GameObject)PrefabUtility.InstantiatePrefab(models[r.variant], root.transform);
                go.name = $"{meta.name}_{k++:0000}";
                var m = Placement(r);
                go.transform.localPosition = m.GetColumn(3);
                go.transform.localRotation = m.rotation;
                go.transform.localScale = Vector3.one * r.scale;
                var rends = go.GetComponentsInChildren<Renderer>(true);
                if (!converted.TryGetValue(r.variant, out var mats))
                {
                    MimeaApplyWind.Apply(go, AssetDatabase.GetAssetPath(models[r.variant]));
                    converted[r.variant] = rends.Select(x => x.sharedMaterials).ToArray();
                }
                else for (int i = 0; i < rends.Length; ++i) rends[i].sharedMaterials = mats[i];
                foreach (var rend in rends)
                    rend.shadowCastingMode = castShadows && !MimeaLodGroup.IsBillboard(rend) ? UnityEngine.Rendering.ShadowCastingMode.On : UnityEngine.Rendering.ShadowCastingMode.Off;
                var local = go.AddComponent<MimeaLocal>();
                (local.wind, local.windDirection, local.water, local.waterDirection) = (r.wind, r.windDir, r.water, r.waterDir);
                local.source = source;
                local.Apply();
            }
        }
        else
        {
            var mr = root.AddComponent<MimeaMeadowRenderer>();
            mr.source = source;
            mr.cullDistance = meta.cull_m;
            mr.castShadows = castShadows;
            var variants = new List<MimeaMeadowRenderer.Variant>();
            for (int v = 0; v < models.Length; ++v)
            {
                var vr = new MimeaMeadowRenderer.Variant { name = meta.variants[v] };
                if (models[v])
                {
                    var tmp = (GameObject)PrefabUtility.InstantiatePrefab(models[v]);
                    MimeaApplyWind.Apply(tmp, AssetDatabase.GetAssetPath(models[v]));  // Mimea/Foliage + wind response
                    var group = tmp.GetComponentInChildren<LODGroup>();
                    var lods = group ? group.GetLODs() : new[] { new LOD(0.01f, tmp.GetComponentsInChildren<Renderer>()) };
                    vr.lods = lods.Select(l =>
                    {
                        var rend = l.renderers.FirstOrDefault(x => x && x.GetComponent<MeshFilter>());
                        var mats = rend ? rend.sharedMaterials : new Material[0];
                        foreach (var m in mats) if (m) m.enableInstancing = true;
                        return new MimeaMeadowRenderer.Lod { mesh = rend ? rend.GetComponent<MeshFilter>().sharedMesh : null, materials = mats, castShadows = rend && !MimeaLodGroup.IsBillboard(rend) };
                    }).ToArray();
                    if (group) mr.lodScreenSizes = group.GetLODs().Select(l => l.screenRelativeTransitionHeight).ToArray();
                    vr.height = tmp.GetComponentsInChildren<Renderer>().Select(x => x.bounds.size.y).DefaultIfEmpty(1).Max();
                    Object.DestroyImmediate(tmp);
                }
                variants.Add(vr);
            }
            mr.variants = variants.ToArray();
            var keep = rows;
            mr.variantOf = keep.Select(r => r.variant).ToArray();
            mr.matrices = keep.Select(Placement).ToArray();
            mr.locals = keep.Select(r => new Vector4(r.wind, r.windDir, r.water, r.waterDir)).ToArray();
            mr.radii = keep.Select(r => variants[r.variant].height * r.scale).ToArray();
            EditorUtility.SetDirty(mr);
        }
        string folder = Path.GetDirectoryName(jsonPath);
        string wfile = new[] { Path.Combine(folder, meta.name + "_weather.json"), Path.Combine(folder, "weather.json") }.FirstOrDefault(File.Exists);
        if (wfile != null)
        {
            var weather = Object.FindFirstObjectByType<MimeaWeather>() ?? new GameObject("MimeaWeather").AddComponent<MimeaWeather>();
            weather.LoadWeatherFile(File.ReadAllText(wfile));
        }
        Debug.Log($"Mimea: meadow {meta.name}: {rows.Count} plants ({(rows.Count <= GameObjectLimit ? "GameObjects" : "instanced renderer")})");
        return root;
    }

    [MenuItem("Tools/Mimea/Import Meadow...")]
    static void Menu()
    {
        string p = EditorUtility.OpenFilePanel("Mimea meadow or Jenga Dunia instances", "Assets", "json");
        if (string.IsNullOrEmpty(p)) return;
        string rel = FileUtil.GetProjectRelativePath(p);
        if (string.IsNullOrEmpty(rel)) { Debug.LogWarning("Mimea: put the instances file and its models under Assets/"); return; }
        Selection.activeGameObject = Import(rel);
    }
}
