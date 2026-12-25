# Mimea in Unity

Tested in Unity 6000.4 with URP 17.4 and glTFast 6.14 (batch tests on macOS, including rendered frames of the wind).
Details: `integrations/unity/README.md`.

## 1. Install

Copy three folders from `integrations/unity/` into your project's `Assets/`: **Editor**, **Runtime** and **Shaders**.
Use the Universal Render Pipeline (URP 14 or newer).

## 2. Import a plant

1. Export the plant as **FBX** (best) or glb into a folder inside `Assets/`.
2. Copy the textures it uses into `Assets/` too, and export with `-t` pointing at them (Unity only sees files
   under `Assets/`).
3. **FBX:** a LODGroup is added automatically (switch at 50%, 25%, 10%, 2%). **glb:** drop it in the scene,
   select it and run **Tools ▸ Mimea ▸ Add LOD Group**.

## 3. Wind

1. Drag the plant into the scene, select it, run **Tools ▸ Mimea ▸ Apply Wind**. Its materials become
   **Mimea/Foliage** with the plant's wind behaviour and its full look from `<name>.mimea.json`: roughness maps, light
   through leaves, glow, bark relief. Keep that file beside the model.
2. Add one **MimeaWeather** component to any object in the scene: **Beaufort** (0-12), **Direction**,
   **Gustiness**, and the **Sea** state for sea plants.
3. For glb imports tick **Wind UV from glTF** on the materials.

![Unity: bamboo at Force 0 and 10, oak at Force 10](images/unity-trees.jpg)

![Unity: eelgrass in a calm lagoon and a tidal channel](images/unity-sea.jpg)

**Glow:** glowing parts are brighter than white (HDR). For a halo around them add a **Volume** with **Bloom** and tick
**HDR** on the URP asset.

**Colours look washed out?** Set **Project Settings ▸ Player ▸ Color Space** to **Linear** (the default in URP
templates).

## 4. Push plants aside, freeze time

- **MimeaWeather ▸ Interactors:** up to four transforms (player, vehicle) with a radius each.
- **MimeaWeather ▸ Override Time / Time:** pause or scrub the wind (cinematics, screenshots).

## 5. Meadows

Export the meadow with `-f fbx` into `Assets/`, then **Tools ▸ Mimea ▸ Import Meadow...** and pick the
`<name>_meadow.json`. Importing it again replaces the earlier one. See [Meadows](meadows.md).

## 6. Shader Graph

`Shaders/MimeaWind.hlsl` works in a **Custom Function** node (Type File, Name `MimeaFlow`, then a second
`MimeaPush` for interactors). The inputs are listed at the top of that file. No ready-made Shader Graph asset
ships: Mimea/Foliage covers URP.

## Troubleshooting

| Problem | Fix |
|---|---|
| Plants do not move | Is there a **MimeaWeather** in the scene? Did you run **Apply Wind**? |
| Magenta materials | Use URP; the shader is URP-only |
| Wind phases look odd on glb | Tick **Wind UV from glTF** |
