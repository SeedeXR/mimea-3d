// Unity integration, tested in Unity 6000.4 + URP 17.4 + glTFast 6.14 in a batch test (2026-12-19). Copy the Editor/
// folder into Assets/.
// FBX: imported automatically - children named <name>_LOD<i> get a LODGroup.
// glTF (.glb via glTFast) and others: select the instance, Tools > Mimea > Add LOD Group.
// The last LOD (billboard impostor) has shadow casting disabled: crossed quads cast poor shadows.
using System.Linq;
using System.Text.RegularExpressions;
using UnityEditor;
using UnityEngine;

public class MimeaLodGroup : AssetPostprocessor
{
    // Suggested switch heights, same defaults as the generator (mimea default_lods).
    static readonly float[] Heights = { 0.5f, 0.25f, 0.1f, 0.02f };
    static readonly Regex LodName = new Regex(@"_LOD(\d)$");

    void OnPostprocessModel(GameObject root) => Apply(root);

    [MenuItem("Tools/Mimea/Add LOD Group")]
    static void AddToSelection()
    {
        foreach (var go in Selection.gameObjects)
        {
            Undo.RegisterFullObjectHierarchyUndo(go, "Mimea LOD Group");
            Apply(go);
        }
    }

    static void Apply(GameObject root)
    {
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
            float h = i == lods.Length - 1 ? Heights[3] : Heights[Mathf.Min(i, 2)];
            levels[i] = new LOD(h, renderers);
        }
        foreach (var r in levels[lods.Length - 1].renderers)
            r.shadowCastingMode = UnityEngine.Rendering.ShadowCastingMode.Off;
        group.SetLODs(levels);
        group.RecalculateBounds();
    }
}
