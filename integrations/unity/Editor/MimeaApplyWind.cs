// Tools > Mimea > Apply Wind: gives the selected plant (model asset or its instance) Mimea/Foliage materials and
// its wind response. Materials that are not Mimea/Foliage yet are converted: a Mimea/Foliage copy is saved next to
// the model (<Model>_Materials/) with the base colour, colour map and normal map, double-sided and alpha-clipped for
// leaves, flowers and the billboard, "Wind UV from glTF" on for .glb. Then _MimeaPlant / _MimeaPlant2 come from
// <name>.mimea.json next to the model (without it the shader's defaults, a 10 m tree, apply). WIND.md has the values.
using System.IO;
using UnityEditor;
using UnityEngine;

public static class MimeaApplyWind
{
    [System.Serializable] class Wind { public string medium = "air"; public float height = 10, sway_hz = 0.5f, lean_speed = 30, max_lean = 0.25f, leaf_size = 0.1f, flutter_hz = 6, stem_bend = 1; }
    [System.Serializable] class Meta { public Wind wind = new Wind(); }

    static Texture Tex(Material m, params string[] names)
    {
        foreach (var n in names) if (m.HasProperty(n) && m.GetTexture(n)) return m.GetTexture(n);
        return null;
    }

    static Color Col(Material m, params string[] names)
    {
        foreach (var n in names) if (m.HasProperty(n)) return m.GetColor(n);
        return Color.white;
    }

    // A Mimea/Foliage copy of an imported material (URP Lit from FBX, glTFast's shader graphs from glb).
    public static Material Convert(Material src, string modelPath)
    {
        var shader = Shader.Find("Mimea/Foliage");
        if (!src || !shader || src.shader == shader) return src;
        string dir = Path.Combine(Path.GetDirectoryName(modelPath), Path.GetFileNameWithoutExtension(modelPath) + "_Materials");
        if (!AssetDatabase.IsValidFolder(dir)) AssetDatabase.CreateFolder(Path.GetDirectoryName(modelPath), Path.GetFileName(dir));
        string path = Path.Combine(dir, src.name + ".mat").Replace("\\", "/");
        var m = AssetDatabase.LoadAssetAtPath<Material>(path);
        if (!m) { m = new Material(shader); AssetDatabase.CreateAsset(m, path); }
        m.shader = shader;
        m.SetTexture("_BaseMap", Tex(src, "_BaseMap", "baseColorTexture", "_MainTex"));
        m.SetColor("_BaseColor", Col(src, "_BaseColor", "baseColorFactor", "_Color"));
        var n = Tex(src, "_BumpMap", "normalTexture");
        if (n) m.SetTexture("_BumpMap", n);
        string low = src.name.ToLowerInvariant();
        bool cutout = low.Contains("leaf") || low.Contains("flower") || low.Contains("impostor") ||
                      src.renderQueue >= (int)UnityEngine.Rendering.RenderQueue.AlphaTest;
        m.SetFloat("_Cull", cutout ? 0 : 2);
        m.SetFloat("_Cutoff", cutout ? 0.5f : 0);
        m.SetFloat("_WindGltfUV", modelPath.EndsWith(".glb") || modelPath.EndsWith(".gltf") ? 1 : 0);
        EditorUtility.SetDirty(m);
        return m;
    }

    public static bool Apply(GameObject go, string modelPath)
    {
        foreach (var r in go.GetComponentsInChildren<Renderer>(true))
        {
            var mats = r.sharedMaterials;
            for (int i = 0; i < mats.Length; ++i) mats[i] = Convert(mats[i], modelPath);
            Undo.RecordObject(r, "Mimea Apply Wind");
            r.sharedMaterials = mats;
        }
        string json = Path.ChangeExtension(modelPath, null) + ".mimea.json";
        if (!File.Exists(json)) { Debug.LogWarning("Mimea: no " + json); return false; }
        var w = JsonUtility.FromJson<Meta>(File.ReadAllText(json)).wind;
        var p1 = new Vector4(w.medium == "water" ? 1 : 0, w.height, w.sway_hz, w.lean_speed);
        var p2 = new Vector4(w.max_lean, w.leaf_size, w.flutter_hz, w.stem_bend);
        int n = 0;
        foreach (var r in go.GetComponentsInChildren<Renderer>(true))
            foreach (var m in r.sharedMaterials)
                if (m && m.shader && m.shader.name == "Mimea/Foliage")
                {
                    Undo.RecordObject(m, "Mimea Apply Wind");
                    m.SetVector("_MimeaPlant", p1);
                    m.SetVector("_MimeaPlant2", p2);
                    EditorUtility.SetDirty(m);
                    ++n;
                }
        AssetDatabase.SaveAssets();
        Debug.Log($"Mimea: wind response on {n} material(s) from {json}");
        return n > 0;
    }

    [MenuItem("Tools/Mimea/Apply Wind")]
    static void ApplySelection()
    {
        foreach (var go in Selection.gameObjects)
        {
            var src = PrefabUtility.GetCorrespondingObjectFromOriginalSource(go) ?? go;
            string path = AssetDatabase.GetAssetPath(src);
            if (string.IsNullOrEmpty(path)) { Debug.LogWarning("Mimea: select an imported plant (model asset or its instance)"); continue; }
            Apply(go, path);
        }
    }
}
