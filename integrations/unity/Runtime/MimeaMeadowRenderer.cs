// Draws a large Mimea meadow or forest (a `mimea-instances` file: Jenga Dunia, `mimea scatter`) with GPU instancing:
// Graphics.RenderMeshInstanced per variant, LOD and material, in batches of 1023, each plant with its own transform and
// local conditions (_MimeaLocal: wind, wind dir, water, water dir). Per camera: frustum culling (bounding spheres),
// LOD by screen height like a LODGroup (the plant's lod_screen_sizes), distance cull (cull_m), shadows (cast_shadows).
// Built by Tools > Mimea > Import Meadow for files above the GameObject threshold; works in edit and play mode (URP).
// ponytail: CPU culling and LOD each frame (a loop over all plants: ~1-3 ms per 10^5); a compute-shader path
// (indirect draws) is the upgrade when worlds reach 10^6 visible candidates.
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.Rendering;

[ExecuteAlways]
public class MimeaMeadowRenderer : MonoBehaviour
{
    [System.Serializable] public class Lod { public Mesh mesh; public Material[] materials; public bool castShadows = true; }
    [System.Serializable] public class Variant { public string name; public float height = 1; public Lod[] lods = new Lod[0]; }

    public Variant[] variants = new Variant[0];
    [Tooltip("Screen-height fraction where each LOD ends (the plant's lod_screen_sizes); below the last, culled")]
    public float[] lodScreenSizes = { 0.5f, 0.25f, 0.1f, 0.02f };
    public float cullDistance = 0;  // metres; 0 = no distance cull
    public bool castShadows = true;
    [HideInInspector] public string source;  // the instances file it came from
    // Per instance, in this object's space (Unity frame). Filled by the importer.
    [HideInInspector] public int[] variantOf = new int[0];
    [HideInInspector] public Matrix4x4[] matrices = new Matrix4x4[0];
    [HideInInspector] public Vector4[] locals = new Vector4[0];
    [HideInInspector] public float[] radii = new float[0];  // bounding-sphere radius (height x scale)

    List<Matrix4x4>[][] mats;
    List<Vector4>[][] locs;
    MaterialPropertyBlock mpb;
    static readonly int LocalId = Shader.PropertyToID("_MimeaLocal");
    readonly Matrix4x4[] batchM = new Matrix4x4[1023];
    readonly Vector4[] batchL = new Vector4[1023];
    readonly Plane[] planes = new Plane[6];

    void OnEnable() { RenderPipelineManager.beginCameraRendering += Draw; }
    void OnDisable() { RenderPipelineManager.beginCameraRendering -= Draw; }

    void Ensure()
    {
        if (mats != null && mats.Length == variants.Length) return;
        mats = new List<Matrix4x4>[variants.Length][];
        locs = new List<Vector4>[variants.Length][];
        for (int v = 0; v < variants.Length; ++v)
        {
            int n = variants[v].lods.Length;
            mats[v] = new List<Matrix4x4>[n];
            locs[v] = new List<Vector4>[n];
            for (int l = 0; l < n; ++l) { mats[v][l] = new List<Matrix4x4>(1024); locs[v][l] = new List<Vector4>(1024); }
        }
        mpb ??= new MaterialPropertyBlock();
    }

    void Draw(ScriptableRenderContext ctx, Camera cam)
    {
        if (variants.Length == 0 || matrices.Length == 0) return;
        Ensure();
        foreach (var a in mats) foreach (var b in a) b.Clear();
        foreach (var a in locs) foreach (var b in a) b.Clear();
        GeometryUtility.CalculateFrustumPlanes(cam, planes);
        var toWorld = transform.localToWorldMatrix;
        float k = 1f / (2f * Mathf.Tan(0.5f * cam.fieldOfView * Mathf.Deg2Rad));
        Vector3 eye = cam.transform.position;
        for (int i = 0; i < matrices.Length; ++i)
        {
            var m = toWorld * matrices[i];
            Vector3 p = m.GetColumn(3);
            float r = radii[i];
            Vector3 c = p + Vector3.up * (0.5f * r);
            bool visible = true;
            for (int f = 0; f < 6 && visible; ++f) visible = planes[f].GetDistanceToPoint(c) > -r;
            if (!visible) continue;
            float dist = Vector3.Distance(eye, c);
            if (cullDistance > 0 && dist > cullDistance) continue;
            float screen = cam.orthographic ? r / (2f * cam.orthographicSize) : r * k / Mathf.Max(dist, 0.01f);
            int v = variantOf[i], lod = -1;
            for (int l = 0; l < lodScreenSizes.Length && l < variants[v].lods.Length; ++l)
                if (screen >= lodScreenSizes[l]) { lod = l; break; }
            if (lod < 0) continue;
            mats[v][lod].Add(m);
            locs[v][lod].Add(locals[i]);
        }
        var shadows = castShadows ? ShadowCastingMode.On : ShadowCastingMode.Off;
        for (int v = 0; v < variants.Length; ++v)
            for (int l = 0; l < variants[v].lods.Length; ++l)
            {
                var lod = variants[v].lods[l];
                var list = mats[v][l];
                if (lod.mesh == null || list.Count == 0) continue;
                for (int s = 0; s < list.Count; s += 1023)
                {
                    int n = Mathf.Min(1023, list.Count - s);
                    list.CopyTo(s, batchM, 0, n);
                    locs[v][l].CopyTo(s, batchL, 0, n);
                    mpb.Clear();
                    mpb.SetVectorArray(LocalId, batchL);
                    for (int sm = 0; sm < lod.mesh.subMeshCount && sm < lod.materials.Length; ++sm)
                    {
                        if (!lod.materials[sm]) continue;
                        var rp = new RenderParams(lod.materials[sm])
                        {
                            camera = cam, matProps = mpb, shadowCastingMode = lod.castShadows ? shadows : ShadowCastingMode.Off,
                            receiveShadows = true, layer = gameObject.layer,
                            worldBounds = new Bounds(transform.position, Vector3.one * 1e6f),
                        };
                        Graphics.RenderMeshInstanced(rp, lod.mesh, sm, batchM, n);
                    }
                }
            }
    }
}
