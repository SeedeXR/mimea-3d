# Getting started

In this page you install Mimea, get the textures, open a baobab and export it. About 30 minutes.

## 1. Install

Pick your system. Installers come from a Mimea release (or the `mimea-macOS`, `mimea-Windows`, `mimea-Linux`
artifacts of a CI run).

**macOS**
1. Open `Mimea-<version>.dmg`.
2. Drag **Mimea** into **Applications**.
3. The first time, right-click Mimea and choose **Open** (development builds are not notarized, so macOS asks once).

**Windows**
1. Run the `Mimea-<version>-...exe` installer, or unzip the `.zip` anywhere.
2. Start **Mimea** from the Start menu (or `Mimea.exe` in the folder).

**Linux**
1. Ubuntu/Debian: `sudo apt install ./Mimea-<version>-linux-x86_64.deb`, then run `mimea-studio`.
2. Any distribution: the `.AppImage` (make it executable, then double-click) or the `.tar.gz`.

**From the source code** (any system, for developers)
```sh
cmake -S . -B build            # finds the Autodesk FBX SDK if installed; -DMIMEA_WITH_FBXSDK=OFF to skip FBX
cmake --build build
ctest --test-dir build         # optional: run the tests
open build/studio/Mimea.app    # macOS; Linux: build/studio/mimea-studio; Windows: build\studio\Mimea.exe
```

Installers register `.mimea` projects and `.species` presets, so a double-click opens them in Mimea.

## 2. Get the textures (once)

Plants need bark and leaf pictures. They are a separate, free download (about 110 MB for the textures).

1. Start Mimea.
2. Open **Help ▸ Set up datasets...** (it also opens by itself the first time if no textures are found).
3. Tick **textures** and press **Download**. You see progress; you can cancel and resume later.
4. When it finishes, Mimea switches to the new folder (`~/Documents/Mimea/datasets`) and remembers it.

Already have the dataset somewhere? In the same window, pick its folder instead. Mimea finds `textures/` inside
it, in a `datasets/` sub-folder, or in a Hugging Face download cache.

The status bar at the bottom shows how many textures Mimea found (for example **142 textures**). Click it to open
the dataset window again.

## 3. Open a plant

1. In the **Library** on the left, open **Broadleaf Trees** and click **baobab**.
2. The plant appears in the **Viewport** in the middle. It is ready in a fraction of a second.

![A baobab in Mimea Studio](images/studio-first-plant.jpg)

Tip: type in the Library's search box (for example `palm` or `seagrass`) to find plants quickly.

## 4. Look around

| Do this | To |
|---|---|
| Drag with the left mouse button | Orbit around the plant |
| Drag with the right or middle button, or Shift + left drag | Pan (move sideways) |
| Mouse wheel | Zoom |
| Press **F** | Frame the whole plant |
| Press **Space** | Wind preview on or off |
| Press **1**, **2**, **3**, **4** | Show LOD0 to LOD3 |
| Press **0** | Automatic LOD by distance |
| Press **C** | Compare all LODs side by side |
| Press **W** / **G** | Wireframe / grid |
| Press **F1** | List of all shortcuts |

## 5. Export it

1. Find the **Export** panel (bottom right).
2. Tick the formats you need: **glTF binary (.glb)** for Blender and the web, **FBX binary** for Unity, Unreal and
   Maya, **USD** for USD pipelines.
3. Leave **4 LODs**. The output folder is `~/Documents/Mimea/out` unless you change it.
4. Press the green **Export** button (or **Ctrl+E**, **⌘E** on macOS).
5. A message shows how many files were written; **Reveal** opens the folder.

![The Export panel](images/studio-export.jpg)

You get, for a baobab: `baobab.glb` (or `.fbx`, `.usda`), the billboard picture `baobab_impostor.png`, any
generated textures, and `baobab.mimea.json` (the plant's wind data and materials for game engines).

**Next:** [Studio tour](studio-tour.md), then [Make a plant](make-a-plant.md).
