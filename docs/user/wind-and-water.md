# Wind and water

Mimea plants move like real plants: a gentle breeze rustles leaves, a storm bends trees, waves sway seagrass.
The same motion runs in the Studio, Blender, Unity and Unreal. The science behind it is in
`integrations/WIND.md` and `memory/research_wind.md`.

## Wind: the Beaufort force

Wind strength is the **Beaufort force**, 0 (calm) to 12 (hurricane), the scale sailors and weather services use.

| Force | Wind | What you see |
|---|---|---|
| 0 | 0.1 m/s | Calm: smoke rises straight up |
| 2 | 2.5 m/s | Leaves rustle |
| 3 | 4.4 m/s | Leaves and small twigs move all the time |
| 4 | 6.7 m/s | Small branches move |
| 5 | 9.4 m/s | Small trees sway |
| 6 | 12.3 m/s | Large branches move |
| 7 | 15.5 m/s | Whole trees move |
| 8 | 19 m/s | Twigs break off |
| 10 | 26.5 m/s | Storm: trees uprooted |

**In the Studio:** press **Space** (wind preview) and use the weather card in the viewport: the **Force** slider,
the direction (degrees, the way the wind blows toward) and **gusts** (0 steady, 0.3 normal, 1 very gusty).

![Weather card at Force 6](images/studio-weather-wind.jpg)

### Calm to storm

Bamboo at Force 0, 6 and 10: slender culms bend far and spring back.

![Bamboo at Force 0](images/wind-bamboo-bft0.jpg) ![Bamboo at Force 6](images/wind-bamboo-bft6.jpg) ![Bamboo at Force 10](images/wind-bamboo-bft10.jpg)

A birch at Force 0 and 10: the crown leans, the trunk stays firm.

![Birch at Force 0](images/wind-birch-bft0.jpg) ![Birch at Force 10](images/wind-birch-bft10.jpg)

Grass at Force 0 and 10: every blade bends from its own base.

![Grass at Force 0](images/wind-grass-bft0.jpg) ![Grass at Force 10](images/wind-grass-bft10.jpg)

### Every plant moves its own way

Mimea works out each plant's behaviour from its shape:
- **Stiff or flexible:** thin, tall stems bend more. A baobab's thick trunk stays still in a storm while its
  branches move; bamboo and palms bend far.
- **Its own rhythm:** big trees sway slowly (about 0.3-0.4 times a second), grass quickly (about 3 times).
  Wind makes them sway further, not faster.
- **Short plants feel less wind:** air near the ground is slower, so a lawn barely moves in a breeze.
- **Leaves flutter** from about Force 2, and in a storm they stream downwind.
- **Gusts travel** across a scene, so neighbouring plants bend one after another, like waves crossing a field.

## Water: sea states

Sea plants (Library ▸ Marine: seagrass, kelp, seaweed) move with waves and currents instead of wind. Pick a
**sea state** in the weather card:

| Sea state | Waves | Depth | Current | Water speed at the seabed |
|---|---|---|---|---|
| Calm lagoon | 0.1 m every 3 s | 2 m | 0.05 m/s | 0.08 m/s |
| Reef flat | 0.3 m every 8 s | 1.5 m | 0.15 m/s | 0.37 m/s |
| Exposed monsoon coast | 1.0 m every 8 s | 5 m | 0.1 m/s | 0.63 m/s |
| Tidal channel | 0.2 m every 4 s | 4 m | 0.4 m/s | 0.10 m/s |

These come from measurements on the East African coast (Kunduchi, Chwaka Bay, Gazi Bay).

![Eelgrass in a calm lagoon](images/studio-sea-calm.jpg) ![On a reef flat](images/studio-sea-reef.jpg) ![In a tidal channel](images/studio-sea-channel.jpg)

*Eelgrass: calm lagoon (left), reef flat (middle), tidal channel (right).*

Flexible plants (seagrass, kelp, Sargassum) are swept back and forth; stiff ones (Kappaphycus) barely move; the
calcified Halimeda only flexes a few degrees.

![Halimeda: chains of hard, calcified segments](images/halimeda.jpg)

## Interactors: things that push plants

Up to four *interactors* (a walking character, a vehicle, a boat, a diver) push plants aside within a radius. Plants
lean away and lie down, keeping their length. Set them up in your engine:
- **Unreal:** `mimea_unreal.set_interactors([(x, y, z, radius_cm)])`, or the `Interactor0-3` values of
  `MPC_MimeaFlow` from a Blueprint every frame.
- **Unity:** add transforms to **MimeaWeather ▸ Interactors** with a radius each.
- **Blender:** pick objects in the modifier's **Interactor 1-4** slots, or `mimea_blender.set_interactors([(obj, 1.5)])`.
The Studio has no interactor.

## Pausing and scrubbing time

For films and screenshots you can freeze the wind at a moment:
- **Unity:** MimeaWeather ▸ **Override Time** and **Time**.
- **Unreal:** `mimea_unreal.set_time(2.0)` (None = live).
- **Blender:** the wind follows the timeline frame.
- **Maya:** `mimea_maya.set_time(2.0)` (None = follow the timeline).

## In your engine

| Tool | Wind and water |
|---|---|
| Blender | `mimea_blender.set_weather(beaufort=6, sea="Reef flat")` |
| Unity | A `MimeaWeather` component in the scene |
| Unreal | `mimea_unreal.set_wind(beaufort=6)`, `set_sea("Reef flat")`, or the `MPC_MimeaFlow` collection at runtime |
| Maya | `mimea_maya.set_weather(beaufort=6, sea="Reef flat")` |

One wind direction per scene; local wind zones are not built yet.

**Next:** [Meadows](meadows.md).
