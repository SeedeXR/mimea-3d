# Quercus TLS calibration check (oak preset)

## Source
Davenport, I. & Carr, S. (2024). *Terrestrial LiDAR data for article "Intra- and interspecific variations in allometry in rural and urban trees"*. Zenodo, doi:10.5281/zenodo.10817201, CC-BY-4.0. The scans come from urban parks in Manchester (UK) for the NERC/ESRC/AHRC project Voices of the Future (NE/V021370/1). The record holds point clouds for two genera, `Acer.zip` and `Quercus.zip`, plus TreeQSM 2.0 models, `Paper Scans Metadata.csv` and `Method.docx`.

`datasets/scans/Quercus.zip` (167 MB) holds 22 files, one per tree. Each file is plain `x,y,z` text in metres, z up, already cut out from its surroundings. The number that starts each file name is the tree height: the measured height agrees within 0.2 m for 9 of the 11 trees below. The metadata CSV gives the scan dates, December to April, so the trees were bare. It also gives the species: mostly "Oak", plus *Q. rubra* (`Ang_*`) and hybrid oaks (`FOG_*`). The QSM files are not in our copy.

## Trees used
I used 11 trees labelled plain "Oak" (probably *Q. robur*) with heights from 7.9 to 25.8 m. I left out the red oaks, the hybrids, the tree marked "tiny" (`SP_05`), and the partial or repeat scans of the same trees (`Wh_02b`, `Wh_02#16`, `Wy_02#11`, `Pl_02#25`, `Oak_SP_Sec`). Every number below was computed with Python's standard library, reading the files straight out of the zip.

## Method
I used the same procedure on the scans and on the Mimea oak. For the model I took the bark-only LOD0 of the glb, because the scans are leaf-off, and swapped its y-up axes for z-up.
- **Ground z0**: the 0.1th percentile of z for a scan; the minimum for the model. **Height H** = max z − z0.
- **Trunk axis**: for a scan, a Kåsa circle fitted to the points between 1.2 and 1.4 m that lie within 1 m of the slice median. The same fit gives the DBH. For the model, the axis is the origin.
- **Crown base height (CBH)**: the 1st percentile of height among points more than 1 m above the ground and more than 1.5 m from the trunk axis. This is the lowest woody material that reaches out sideways.
- **Crown radius (CR)**: split the crown into 16 azimuth sectors around the trunk axis and take the 99th-percentile horizontal distance in each sector, counting only points above the CBH. CR is the mean of those 16 values. `CR_bbox` is the half mean x/y extent, the measure `tests/test_allometry.py` uses.
- **Profile**: the 99th-percentile radius in each tenth of the height, from the ground up.
- **Branch angles**: not derived. Separating the main limbs in a raw point cloud needs a skeleton or a QSM. The TreeQSM models are in the Zenodo record but not in our copy, and a crude r–z regression mixes limbs at different heights.

## Scan results
| file | H m | DBH cm | CBH m | CBH/H | CR m | CR/H | CR_bbox m |
|---|---|---|---|---|---|---|---|
| 07.9-230305_Wy_02 | 7.90 | 23.2 | 2.43 | 0.307 | 2.80 | 0.354 | 3.67 |
| 12.3-230416_SP_04 | 12.47 | 22.2 | 2.66 | 0.213 | 2.84 | 0.228 | 3.32 |
| 12.5-230102_AP_oak | 12.42 | 92.1* | 1.25 | 0.100 | 3.61 | 0.291 | 3.96 |
| 12.9-230416_SP_01 | 12.87 | 31.1 | 2.26 | 0.175 | 3.90 | 0.303 | 4.32 |
| 13.3-230404_Pl_01 | 13.23 | 60.6 | 2.66 | 0.201 | 6.98 | 0.527 | 7.84 |
| 15.9-230418_AP_04 | 16.08 | 66.4 | 1.33 | 0.083 | 7.54 | 0.469 | 7.96 |
| 16.2-230402_Ho_03 | 16.20 | 49.7 | 2.21 | 0.136 | 5.18 | 0.320 | 6.66 |
| 17.6-230106_Oak_SP | 17.56 | 59.6 | 2.21 | 0.126 | 7.28 | 0.415 | 8.28 |
| 18.2-230306_Wh_02a | 18.10 | 53.1 | 3.82 | 0.211 | 6.17 | 0.341 | 6.67 |
| 23.2-240131_WOR_01 | 26.06** | 61.1 | 6.84 | 0.263 | 5.38 | 0.206 | 6.45 |
| 25.8-230305_Ax_02 | 25.01 | 89.6 | 3.22 | 0.129 | 7.14 | 0.285 | 8.81 |
| **median** | | | | **0.175** | | **0.320** | |

\* This tree branches at about 1 m, so the 1.3 m slice probably catches some limb points and the DBH is too high. \*\* The measured height is 2.9 m more than the 23.2 m in the file name. The scan may contain stray points or an uneven ground level.

## Mimea oak, same method (6 seeds: 1-5 and 7; bark only)
| preset | H m | CBH/H | CR/H |
|---|---|---|---|
| oak, level0 `start = 0.3` (before) | 14.4-16.6 | 0.26-0.32 (mean 0.292) | 0.41-0.48 (mean 0.447) |
| oak, level0 `start = 0.2` (after) | 13.9-16.1 | 0.20-0.26 (mean 0.223) | 0.43-0.49 (mean 0.460) |

## Findings
1. **Crown base is too high: changed.** Nine of the 11 scans have CBH/H below 0.26, the lowest value from any of the six seeds; the median is 0.175. Urban crown lifting would push scan crown bases *up*, so this gap is not caused by pruning. I lowered `[level0] start` from 0.3 to 0.2. The model's mean CBH/H falls from 0.29 to 0.22, just above the scans' upper quartile (0.213). I did not go down to the median (0.15 gives 0.186). The scans are open-grown park trees, and forest oaks have higher crown bases. The preset has a comment line explaining the change, and the oak baseline was updated (LOD0 36945 → 36977 triangles).
2. **Crown is wide: not changed.** The model's CR/H (0.43-0.49) is larger than in 9 of 11 scans (median 0.32). Tallo agrees: the *Quercus* median is 0.286 (`tests/test_allometry.py`). The model still sits inside Tallo's p5-p95 range (0.107-0.667). UK park trees are often crown-reduced, which would bias the scans narrow. I don't think that is clear enough to change level1 `length`. If the oak should look like a typical oak rather than an open-grown one, try level1 `length` 0.5 → about 0.4 next.
3. **Total height exceeds `height`.** The model trees stand 14-16.6 m tall with `height = 13.5 ± 1.5`, because the crown branches rise above the top of the trunk. Every preset does this, and it means Tallo-calibrated heights come out about 15% too tall. It is a generator convention, not something to tune per preset, so I left it alone.
4. **Crown profile.** In the scans the crown radius peaks between 20% and 60% of the height and narrows to about half of that in the top tenth. The model's radius peaks between 50% and 70% of the height and narrows less, to about 0.7 of the peak. That fits `crown_shape = 1` (spherical) well enough; no change.
