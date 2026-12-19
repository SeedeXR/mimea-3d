// Tools > Mimea > Apply Wind: reads <name>.mimea.json next to the selected model asset (or the prefab instance's
// source) and sets _MimeaPlant / _MimeaPlant2 on every Mimea/Foliage material its renderers use. Without the
// sidecar the shader's defaults (a 10 m tree) apply. WIND.md describes the values.
using System.IO;
using UnityEditor;
using UnityEngine;

public static class MimeaApplyWind
{
    [System.Serializable] class Wind { public string medium = "air"; public float height = 10, sway_hz = 0.5f, lean_speed = 30, max_lean = 0.25f, leaf_size = 0.1f, flutter_hz = 6, stem_bend = 1; }
    [System.Serializable] class Meta { public Wind wind = new Wind(); }

    public static bool Apply(GameObject go, string modelPath)
    {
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
