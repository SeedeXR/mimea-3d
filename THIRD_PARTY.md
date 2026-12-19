# Third-party notices

Mimea's code is Apache-2.0 (LICENSE). Nothing below is vendored in this repository. Data is downloaded by
`scripts/fetch_datasets.py` into git-ignored `datasets/`, and the FBX SDK is installed by the user.

| Component | Use | Licence |
|---|---|---|
| Autodesk FBX SDK | FBX export; statically linked into release binaries | Autodesk FBX SDK licence: Mimea binaries that link it may be redistributed (section 1.1.3); the SDK itself (headers/libraries) is never placed in this repository |
| Dear ImGui 1.93.1 (docking), Omar Cornut | Studio UI | MIT |
| GLFW 3.4 + glad (GLFW deps) | Studio window, OpenGL loader | zlib / MIT |
| stb_image / stb_image_write (nothings/stb) | Studio texture loading; core PNG writing (deflate) for impostors and generated leaf textures; PNG decoding in tests | public domain / MIT |
| Lucide icons 1.94.0 (lucide-static) | Studio icon font | ISC |
| Inter 4.1 (Rasmus Andersson) | Studio UI font | SIL OFL 1.1 |
| nativefiledialog-extended 1.4.1 (Bernard Teo) | Studio native Open/Save/folder dialogs | zlib |
| Tendaguru bark set (photos taken for Mimea near Tendaguru, Tanzania, and textures made from them) | bark of Tendaguru/miombo presets | CC BY 4.0, "Tendaguru bark set, Mimea project (SeedeXR)"; notice at `datasets/textures/bark/tendaguru/LICENSE.md` |
| ez-tree leaf textures (oak, ash, aspen, pine), (c) 2024 Daniel Greenheck | leaf spray cards | MIT; notice kept at `datasets/textures/leaves/eztree/LICENSE` |
| ez-tree (github.com/dgreenheck/ez-tree) | design ideas only: crossed leaf cards, rounded canopy normals, growth force, wind weights | MIT; no code copied |
| Plantarium (github.com/jim-fx/plantarium), jim-fx | design idea only: snapped stems ("break" node) | MIT; no code copied |
| Procedural Plant and Foliage Generator (github.com/adremeaux), A. Dremeaux | concepts only (leaf cup / margin waves are common botany); reviewed, nothing taken | GPL-3.0: incompatible with Apache-2.0 and the FBX SDK licence, so no code or assets may enter Mimea |
| ambientCG Bark001-015, LeafSet024/030, Foliage001, PineNeedles001 | textures | CC0 1.0 |
| Poly Haven bark_willow, pine_bark, bark_platanus, japanese_zelkova_bark | textures | CC0 1.0 |
| Tallo v1.0 (Jucker et al. 2022), Zenodo 6637599 | height/DBH calibration | CC-BY-4.0 |
| BAAD v1.0.1 | allometry reference | CC0 |
| Zenodo 10817201 (Quercus TLS) | scan reference | CC-BY-4.0 |
| weber-penn-py presets.json | Weber & Penn 1995 parameters (reference) | MIT |
| e-on/Bentley PlantCatalog species names | catalog coverage list (names and categories only) | facts from public pages; the catalogs themselves are proprietary and local only |

## Autodesk FBX SDK notice (required by its licence, section 1.1.5)

> This software contains Autodesk® FBX® code developed by Autodesk, Inc. Copyright 2019 Autodesk, Inc. All rights, reserved. Such code is provided “as is” and Autodesk, Inc. disclaims any and all warranties, whether express or implied, including without limitation the implied warranties of merchantability, fitness for a particular purpose or non-infringement of third party rights. In no event shall Autodesk, Inc. be liable for any direct, indirect, incidental, special, exemplary, or consequential damages (including, but not limited to, procurement of substitute goods or services; loss of use, data, or profits; or business interruption) however caused and on any theory of liability, whether in contract, strict liability, or tort (including negligence or otherwise) arising in any way out of such code.

Binaries built with `MIMEA_WITH_FBXSDK=ON` also print this with `mimea --licenses` and show it in Studio's About box.
