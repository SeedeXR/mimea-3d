# Third-party notices

Mimea's code is Apache-2.0 (LICENSE). Nothing below is vendored in this repository. Data is downloaded by
`scripts/fetch_datasets.py` into git-ignored `datasets/`, and the FBX SDK is installed by the user.

| Component | Use | Licence |
|---|---|---|
| Autodesk FBX SDK | FBX export (optional build dependency) | Autodesk proprietary (free), never redistributed |
| ez-tree leaf textures (oak, ash, aspen, pine), (c) 2024 Daniel Greenheck | leaf spray cards | MIT; notice kept at `datasets/textures/leaves/eztree/LICENSE` |
| ez-tree (github.com/dgreenheck/ez-tree) | design ideas only: crossed leaf cards, rounded canopy normals, growth force, wind weights | MIT; no code copied |
| ambientCG Bark001-015, LeafSet024/030, Foliage001, PineNeedles001 | textures | CC0 1.0 |
| Poly Haven bark_willow, pine_bark, bark_platanus, japanese_zelkova_bark | textures | CC0 1.0 |
| Tallo v1.0 (Jucker et al. 2022), Zenodo 6637599 | height/DBH calibration | CC-BY-4.0 |
| BAAD v1.0.1 | allometry reference | CC0 |
| Zenodo 10817201 (Quercus TLS) | scan reference | CC-BY-4.0 |
| weber-penn-py presets.json | Weber & Penn 1995 parameters (reference) | MIT |
| e-on/Bentley PlantCatalog species names | catalog coverage list (names and categories only) | facts from public pages; the catalogs themselves are proprietary and local only |
