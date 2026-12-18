# Engineering Philosophy

1. **The best code is the code never written.** Climb the ladder before adding anything: is it needed at all -> does the codebase already have it -> standard library -> platform-native feature -> an installed dependency -> one line -> only then new code.
2. **Native and lean.** One small static binary; no runtime, no garbage collector, no GPU requirement. Memory is streamed (text exporters write through a 64 KB buffer), and indices drop to 16 bits when a part fits.
3. **Determinism is a feature.** We use our own SplitMix64 RNG, never `<random>` distributions, whose output differs between MSVC, libc++ and libstdc++. LOD leaf subsets come from a stateless hash, so LOD2 leaves are a subset of LOD1 leaves (no popping).
4. **Correctness is proven, not asserted.** Formats are checked by their reference tools: the Khronos validator, an Autodesk FBX SDK readback, and Blender importers. An unverified integration is labelled UNTESTED until it has been run in its host application.
5. **Clean boundaries.** Parse -> generate -> mesh/LOD -> export. Each stage is a plain function over plain data (`Species`, `Skeleton`, `Mesh`, `Model`). There are no singletons, global state or inheritance hierarchies.
6. **Errors carry context.** `bool` plus a message naming the file, line and value. Unknown preset keys are errors, because typos must not pass silently.
7. **Use the host's native features.** Rely on what each tool already reads: FBX LOD groups (Maya, Unreal), `_LOD<n>` naming (Unity), USD variant sets, and glTF extras. We do not invent custom formats.
8. **Robust at the boundaries, simple inside.** Validate preset values, CLI arguments, MCP arguments and plant names, since names become file paths. Internally, trust the types.
9. **Explicit shortcuts.** Every deliberate simplification carries a `ponytail:` comment with its limit and its upgrade path, so technical debt is visible and harvestable.
10. **Extensible by data first.** New species are presets, not code. Add a parameter only when no existing combination can express the plant.
11. **Developer experience counts.** Three commands build and test it. The docs say where things are and why. The tests print performance numbers every run.
12. **Respect licences.** Clean-room code, never vendor proprietary SDKs, and never redistribute proprietary data.
