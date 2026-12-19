// Tools > Mimea > Import Meadow: places a `mimea scatter` meadow (<name>_meadow.json with its FBX variants, inside
// Assets/) in the open scene: one instance of the variant's model per placement under "<name>_meadow", with
// Mimea/Foliage materials and the wind response (MimeaApplyWind), GPU instancing on. Mimea (x, y, z) = Unity
// (-x, y, z). Each plant has its own world position, so gusts and waves roll across the meadow (add a MimeaWeather).
// ponytail: one GameObject per plant (fine for hundreds); use Graphics.RenderMeshInstanced or terrain details for more.
using System.IO;
using UnityEditor;
using UnityEngine;

public static class MimeaMeadow
{
    [System.Serializable] class Meta { public string name; public string[] variants; }

    public static GameObject Import(string jsonPath)
    {
        string text = File.ReadAllText(jsonPath);
        var meta = JsonUtility.FromJson<Meta>(text);
        string dir = Path.GetDirectoryName(jsonPath).Replace("\\", "/");
        var root = new GameObject(meta.name + "_meadow");
        Undo.RegisterCreatedObjectUndo(root, "Mimea Import Meadow");
        // JsonUtility cannot read nested arrays: parse "instances":[[v,x,z,yaw,s],...] by hand.
        int i = text.IndexOf("\"instances\":[", System.StringComparison.Ordinal) + 13;
        int end = text.LastIndexOf("]]", System.StringComparison.Ordinal);
        if (i < 13 || end < i) return root;
        var models = new GameObject[meta.variants.Length];
        for (int v = 0; v < models.Length; ++v) models[v] = AssetDatabase.LoadAssetAtPath<GameObject>(dir + "/" + meta.variants[v] + ".fbx");
        int k = 0;
        foreach (var item in text.Substring(i, end - i + 1).Split(new[] { "],[" }, System.StringSplitOptions.None))
        {
            var f = item.Trim('[', ']').Split(',');
            if (f.Length < 5) continue;
            var inv = System.Globalization.CultureInfo.InvariantCulture;
            int vi = int.Parse(f[0], inv);
            if (vi < 0 || vi >= models.Length || !models[vi]) continue;
            var go = (GameObject)PrefabUtility.InstantiatePrefab(models[vi], root.transform);
            go.name = $"{meta.name}_{k++:0000}";
            go.transform.localPosition = new Vector3(-float.Parse(f[1], inv), 0, float.Parse(f[2], inv));
            go.transform.localRotation = Quaternion.Euler(0, Mathf.Rad2Deg * float.Parse(f[3], inv), 0);
            go.transform.localScale = Vector3.one * float.Parse(f[4], inv);
            MimeaApplyWind.Apply(go, AssetDatabase.GetAssetPath(models[vi]));
            foreach (var r in go.GetComponentsInChildren<Renderer>(true))
                foreach (var m in r.sharedMaterials) if (m) m.enableInstancing = true;
        }
        Debug.Log($"Mimea: meadow {meta.name}: {k} plants");
        return root;
    }

    [MenuItem("Tools/Mimea/Import Meadow...")]
    static void Menu()
    {
        string p = EditorUtility.OpenFilePanel("Mimea meadow", "Assets", "json");
        if (string.IsNullOrEmpty(p)) return;
        string rel = FileUtil.GetProjectRelativePath(p);
        if (string.IsNullOrEmpty(rel)) { Debug.LogWarning("Mimea: put the meadow and its models under Assets/"); return; }
        Selection.activeGameObject = Import(rel);
    }
}
