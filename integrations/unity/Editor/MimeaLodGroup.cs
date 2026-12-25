// Unity integration, tested in Unity 6000.4 + URP 17.4 + glTFast 6.14 in a batch test (2026-12-19). Copy the Editor/
// folder into Assets/.
// FBX: imported automatically - children named <name>_LOD<i> get a LODGroup when <name>.mimea.json is beside the model
// (other FBX files in the project are left alone). Switch heights come from that file.
// glTF (.glb via glTFast) and others: select the instance, Tools > Mimea > Add LOD Group.
// The billboard impostor has shadow casting disabled: crossed quads cast poor shadows.
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using UnityEditor;
using UnityEngine;

public class MimeaLodGroup : AssetPostprocessor
{
    // Suggested switch heights, same defaults as the generator (mimea default_lods).
    static readonly float[] Heights = { 0.5f, 0.25f, 0.1f, 0.02f };
    static readonly Regex LodName = new Regex(@"_LOD(\d)$");

    [System.Serializable] class Meta { public float[] lod_screen_sizes; }

    static string Sidecar(string model)
    {
        string b = Path.ChangeExtension(model, null);
        return (b.EndsWith("_ascii") ? b.Substring(0, b.Length - 6) : b) + ".mimea.json";
    }

    void OnPostprocessModel(GameObject root)
    {
        if (File.Exists(Sidecar(assetPath))) Apply(root, assetPath);
    }

    public static bool IsBillboard(Renderer r) => r.sharedMaterials.Any(m => m && m.name.Contains("impostor"));

    [MenuItem("Tools/Mimea/Add LOD Group")]
    static void AddToSelection()
    {
        foreach (var go in Selection.gameObjects)
        {
            Undo.RegisterFullObjectHierarchyUndo(go, "Mimea LOD Group");
            var src = PrefabUtility.GetCorrespondingObjectFromOriginalSource(go) ?? go;
            Apply(go, AssetDatabase.GetAssetPath(src));
        }
    }

    static void Apply(GameObject root, string model)
    {
        float[] heights = Heights;
        if (!string.IsNullOrEmpty(model) && File.Exists(Sidecar(model)))
            heights = JsonUtility.FromJson<Meta>(File.ReadAllText(Sidecar(model))).lod_screen_sizes ?? Heights;
        var lods = root.GetComponentsInChildren<Transform>(true)
            .Select(t => (t, m: LodName.Match(t.name)))
            .Where(x => x.m.Success && x.t.parent != null)
            .OrderBy(x => int.Parse(x.m.Groups[1].Value))
            .Select(x => x.t).ToArray();
        if (lods.Length < 2) return;
        var owner = lods[0].parent.gameObject;
        // Not GetComponent() ?? AddComponent(): in the Editor a missing component is a fake-null object that ?? keeps.
        if (!owner.TryGetComponent(out LODGroup group)) group = owner.AddComponent<LODGroup>();
        var levels = new LOD[lods.Length];
        for (int i = 0; i < lods.Length; i++)
        {
            var renderers = lods[i].GetComponentsInChildren<Renderer>(true);
            // The last LOD stays until the plant is culled, whether it is the billboard or (-l 1..3) a mesh.
            float h = i == lods.Length - 1 ? heights[heights.Length - 1] : heights[Mathf.Min(i, heights.Length - 1)];
            levels[i] = new LOD(h, renderers);
            foreach (var r in renderers)
                if (IsBillboard(r)) r.shadowCastingMode = UnityEngine.Rendering.ShadowCastingMode.Off;
        }
        group.SetLODs(levels);
        group.RecalculateBounds();
    }
}
