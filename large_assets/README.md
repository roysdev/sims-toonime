# Daybloom asset guide

## Art direction

Use clear silhouettes, warm sunlight and colorful shade. Keep the adult proportions and painted features of [Flor](concepts/florRef.png) and [Elio](concepts/elioRef.png). Use [the portrait sheet](images/residents.png) for faces and [the domestic material study](images/home-materials.png) for surfaces. The shorter figures in [the early interior](images/first-home.png) record an earlier direction.

| Reference | Role in the game |
| --- | --- |
| [Moving day](images/moving-day.png) · [Three towns](images/neighborhoods.png) · [First home](images/first-home.png) · [Residents](images/residents.png) | Four title gallery images. The world picker also uses the town panels |
| [Early Build study](concepts/BuildModeStudy.png) · [Approved Build design](concepts/BuildModeConcept.png) · [Placement](images/screenshots/placement.png) | Compare the change to white panels, teal tools and mint selection with the game. Reserve red for blocked placement |
| [Transparent cottage](images/build-cottage.png) | Interactive catalog artwork. The highlight and hit areas belong to the game |
| [Clover Bay](maps/clover-bay.png) · [Maple Heights](maps/maple-heights.png) · [Peachbank](maps/peachbank.png) | Captures of the lot picker. Refresh from the game when lots change |
| [Cottage blueprint](blueprints/starter-cottage.svg) | Measured layout for both move-in packages. Check it against the [prices and geometry](../docs/Places.md) |
| [Materials](materials) · [Painted samples](authoring/reviews/toon-samples.jpg) | Seventeen sets with sRGB albedo, tangent normal and packed occlusion, roughness and metalness. Keep surface marks broad |
| [Flor](models/flor-meshy.glb) · [Elio](models/elio-meshy.glb) | Required fitted characters. The [source exports](authoring/models) feed the [fitting workflow](../docs/Characters.md#rebuilding-the-models) |
| [Sounds](sounds) | The WAV effects play in the game. The MP3 files preserve the generated originals |

## Origins and updates

The [art guide](../docs/ArtPrompts.md) records the gallery and cottage prompts. The four gallery PNGs, material study, cottage selector and two Build studies match the eight original Codex image outputs byte for byte. The two full-body references came from the Meshy workflow. Keep third-party mannequin guides and reference geometry outside the project.

The [visual review archive](authoring/reviews/README.md) pairs each decision with the views available at the time. It includes Codex game captures and Claude Code's PNG and JPEG previews. For example, compare the [rejected and approved material passes](authoring/reviews/README.md#painted-materials) or inspect the [window visibility bug](authoring/reviews/README.md#glass-and-visibility). The texture PNGs and model GLBs are the production sources.

The [screenshots](images/screenshots) mix eleven views from the first playable build with thirteen from the later [playthrough](../docs/Verification.md). The old `lots.png` records an earlier interface. Use [maps](maps) for the current picker and the [measured blueprint](blueprints/starter-cottage.svg) for the starter home. Keep temporary runs, benchmark output and user saves outside the asset tree.

The install omits `authoring`, `images/screenshots`, `home-materials.png`, the legacy Blossom and Sprout GLBs and temporary DAT files. Verify the installed version after moving assets. New references should never become required game input just because they share this folder.
