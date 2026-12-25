// Tools > Mimea > Apply Wind: gives the selected plant (model asset or its instance) Mimea/Foliage materials and
// its wind response. Materials that are not Mimea/Foliage yet are converted: a Mimea/Foliage copy is saved next to
// the model (<Model>_Materials/) with the base colour, colour map and normal map, "Wind UV from glTF" on for .glb.
// <name>.mimea.json next to the model adds what FBX cannot carry: roughness, relief, light through leaves, emission,
// which parts are cut out or double-sided, and the wind response (without it: names decide, a 10 m tree). WIND.md
// has the wind values. Cut-out textures keep their coverage in distant mips, so crowns do not thin out.
using System.Linq;
using System.IO;
using UnityEditor;
using UnityEngine;

public static class MimeaApplyWind
{
    [System.Serializable] class Wind { public string medium = "air"; public float height = 10, sway_hz = 0.5f, lean_speed = 30, max_lean = 0.25f, leaf_size = 0.1f, flutter_hz = 6, stem_bend = 1; }
    [System.Serializable] class Mat
    {
        public string name, texture, normal_texture, roughness_texture, height_texture, emissive_texture;
        public float[] color, emissive;
        public bool alpha_mask, double_sided, solid;
        public float translucency, height_m;
    }
    [System.Serializable] class Meta { public Wind wind = new Wind(); public Mat[] materials = new Mat[0]; }

    static string Sidecar(string modelPath)
    {
        string b = Path.ChangeExtension(modelPath, null);
        return (b.EndsWith("_ascii") ? b.Substring(0, b.Length - 6) : b) + ".mimea.json";
    }

    static Meta ReadMeta(string modelPath) =>
        File.Exists(Sidecar(modelPath)) ? JsonUtility.FromJson<Meta>(File.ReadAllText(Sidecar(modelPath))) : null;

    // A texture named by the sidecar (relative to the model), imported for its use: colour, normal, or plain data.
    static Texture SideTex(string rel, string modelPath, bool normal = false, bool data = false, bool cutout = false)
    {
        if (string.IsNullOrEmpty(rel)) return null;
        string root = Path.GetFullPath(".").Replace("\\", "/") + "/";
        string p = Path.GetFullPath(Path.Combine(Path.GetDirectoryName(modelPath), rel)).Replace("\\", "/");
        if (p.StartsWith(root)) p = p.Substring(root.Length);
        if (!(AssetImporter.GetAtPath(p) is TextureImporter ti)) { Debug.LogWarning("Mimea: texture not in the project: " + p); return null; }
        var type = normal ? TextureImporterType.NormalMap : TextureImporterType.Default;
        bool srgb = !(normal || data);
        if (ti.textureType != type || (!normal && ti.sRGBTexture != srgb) || (cutout && !ti.mipMapsPreserveCoverage))
        {
            ti.textureType = type;
            ti.sRGBTexture = srgb;
            if (cutout) { ti.mipMapsPreserveCoverage = true; ti.alphaTestReferenceValue = 0.5f; }
            ti.SaveAndReimport();
        }
        return AssetDatabase.LoadAssetAtPath<Texture>(p);
    }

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
        var s = ReadMeta(modelPath)?.materials.FirstOrDefault(x => x.name == src.name);
        bool twoSided = s?.double_sided ?? cutout;
        if (s != null)
        {
            cutout = s.alpha_mask;
            var map = SideTex(s.texture, modelPath, cutout: cutout);
            if (map) m.SetTexture("_BaseMap", map);
            if (s.color?.Length == 3) m.SetColor("_BaseColor", new Color(s.color[0], s.color[1], s.color[2]).gamma);  // linear in the file
            var bump = SideTex(s.normal_texture, modelPath, normal: true);
            if (bump) m.SetTexture("_BumpMap", bump);
            var rough = SideTex(s.roughness_texture, modelPath, data: true);
            m.SetTexture("_RoughnessMap", rough);
            if (rough) m.SetFloat("_Smoothness", 0);
            var height = SideTex(s.height_texture, modelPath, data: true);
            m.SetTexture("_HeightMap", height);
            m.SetFloat("_HeightM", height ? s.height_m : 0);
            m.SetFloat("_Translucency", s.translucency);
            m.SetFloat("_Solid", s.solid ? 1 : 0);
            m.SetTexture("_EmissionMap", SideTex(s.emissive_texture, modelPath));
            if (s.emissive?.Length == 3) m.SetColor("_EmissionColor", new Color(s.emissive[0], s.emissive[1], s.emissive[2]));  // [HDR] colours are linear
        }
        m.SetFloat("_Cull", twoSided ? 0 : 2);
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
        string json = Sidecar(modelPath);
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
