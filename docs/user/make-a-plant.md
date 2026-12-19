# Make a plant your own

Every plant is a preset you can change. These examples start from the oak. Open it: Library ▸ Broadleaf Trees ▸
**oak**. Changes show in the viewport straight away; **Ctrl+Z** (⌘Z) undoes anything.

## Example 1: a taller tree, and a different crown

1. In **Properties ▸ Plant**, drag **Height** from 13.5 to **20**.
2. For a different crown, open **Properties ▸ Crown** and set **Crown shape** to **5** (umbrella) and Height to 11.

![Oak (left), 20 m oak (middle), umbrella crown at 11 m (right)](images/make-oak-sizes.jpg)

*Left: the preset. Middle: Height 20. Right: Crown shape 5 (umbrella), Height 11.*

Crown shapes: 0 conical, 1 spherical, 2 cylindrical, 3 tapered, 4 flame, 5 umbrella.

## Example 2: autumn

The oak is **Deciduous**, so it changes colour and drops leaves with the season.

1. Open **Properties ▸ Leaves**.
2. Drag **Season** from 0 (summer) toward 1 (late autumn). At 0.7 the leaves turn, and some fall.

![Summer (left) and autumn at Season 0.7 (right)](images/make-oak-season.jpg)

The autumn colour is **Autumn colour** in the same group. For African trees the same slider means the dry season.

## Example 3: leaves

Two ways to get leaves:
- **A leaf picture** (`leaf_texture` in the preset): photos from the dataset, best for realistic trees.
- **A generated leaf** (**Leaf texture ▸ Generate**, `leaf_gen = 1`): Mimea draws the outline, veins, holes,
  variegation and gloss itself. Choose the **Outline** (elliptic, heart, arrow, lanceolate, fiddle, split
  Monstera, palmate, water lily and more). The Houseplants presets use this.

Leaf size, angle, bend, cupping, waves and how many leaves per twig are in **Leaves**.

## Example 4: a dead tree

Some presets are dead or broken already, for example **mpingo_snag** next to the living **mpingo**:

![A living mpingo (left) and its dead snag (right)](images/make-mpingo-and-snag.jpg)

To make your own:
1. **Leaves ▸ Leaves per stem** to **0** (no leaves).
2. In **Branching**, open the **Branch 1** or **Branch 2** tab and raise **Break chance**: branches snap and end in blunt stubs.
3. Pick a grey, weathered **Bark colour** in **Materials**.

## Example 5: a new shape of the same species

**Seed** picks the random details. Press **+** next to Seed (or **Ctrl+R**) until you like the shape. Same species,
different tree: useful to fill a forest with variety.

## Save your work

- **File ▸ Save as...** writes a **project** (`.mimea`): your plant plus the export settings (formats, LODs,
  output folder). Double-click it later to continue.
- Or save as a **preset** (`.species`): only the plant. Put it in the presets folder to see it in the Library.

Both are plain text, so you can read them, compare them and keep them in version control.

## Check the LODs

Press **C** to compare all four LODs, or **1-4** to look at one. Every LOD keeps the plant's outline while using
fewer triangles. See [LODs and export](lods-and-export.md).

**Next:** [LODs and export](lods-and-export.md).
