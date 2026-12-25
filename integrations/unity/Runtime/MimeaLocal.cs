// One plant's local conditions (wind factor, wind direction offset in radians, water factor, water direction offset),
// given to its Mimea/Foliage materials through a MaterialPropertyBlock. Unity does not save property blocks, so this
// component does. Added by Tools > Mimea > Import Meadow; edit the values to shelter or expose a plant by hand.
using UnityEngine;

[ExecuteAlways, DisallowMultipleComponent]
public class MimeaLocal : MonoBehaviour
{
    public float wind = 1, windDirection = 0, water = 1, waterDirection = 0;
    [HideInInspector] public string source;  // the instances file it came from

    void OnEnable() => Apply();
    void OnValidate() => Apply();

    public void Apply()
    {
        var block = new MaterialPropertyBlock();
        block.SetVector("_MimeaLocal", new Vector4(wind, windDirection, water, waterDirection));
        foreach (var r in GetComponentsInChildren<Renderer>(true)) r.SetPropertyBlock(block);
    }
}
