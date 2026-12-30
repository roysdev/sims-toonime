# Daybloom visual reviews

These images record what each team saw while making a decision. Dates are chat start times in Pacific time in December 2026. Commit IDs locate the related implementation. Some views show experiments that never shipped. Use a fresh [installed playthrough](../../../docs/Verification.md) to check a new build.

The Codex entries preserve game PNGs. The Claude Code entries preserve the PNG or JPEG bytes returned by the image reader. A JPEG preview cannot recover the full source PNG. The installer skips this folder.

## A-pose and portraits

**Dec 27 · 03:54 · Codex · `629063b`**

| Resident | Front | Side | Back |
| --- | --- | --- | --- |
| Flor | [Create](poses/creator.png) | [Left](poses/quinn-side.png) | [Rear](poses/quinn-back.png) |
| Elio | [Create](poses/creator-male.png) | [Left](poses/manny-side.png) | [Rear](poses/manny-back.png) |

Use the shoulder slope, hand height and shoe contact to review the A-pose. The [portrait sheet](poses/portraits.png) predates the head restoration. These are Daybloom renders of the fitted residents. See the [fitting guide](../../../docs/Characters.md) for the source models.

## Restored faces

**Dec 27 · 05:51 · Codex · `f5a31d3`**

In the [Live close-up](faces/resident-heads.png), Flor's bob and Elio's fringe follow the original skinned heads. Match the hairline and jaw across Create, the portrait and Live. Hair color should leave the painted facial features intact.

## Build catalog and diagonals

**Dec 27 · 05:57 · Codex · `1721d65`**

Compare the [approved study](../../concepts/BuildModeConcept.png) with [placement](build-mode/placement.png). The white toolbar leaves the house visible, and mint marks the chosen item. In the [diagonal wall view](build-mode/diagonal.png), the wall follows a 45° line between grid corners. **G** changes line visibility. **F5** changes the furniture step.

## Wall joints

**Dec 27 · 09:51 · Codex · `c90c48c`**

Compare [full walls](walls/wall-joints.png) and the [cutaway](walls/wall-joints-cutaway.png) at the three-way junction. The trim should meet on both levels. Try a window and a door in the first metre beside the junction. Keep the shared outside corner and the square jamb.

## Camera and walk orders

**Dec 27 · 10:05 · Claude Code · `1bb841e`**

Compare the [old overhead view](camera/before-overhead.png) with [the transition](camera/overhead-turn.jpg) and [the settled plan](camera/overhead.jpg). Press **T**, orbit, then press **T** again. The plan should turn without tilting, then return to the previous angle.

The [earlier action menu](camera/before-actions.jpg), [Go here](camera/go-here.jpg) and [Controls](camera/controls.png) show the interface from this period. Keep the ground clear in Live when choosing a destination. Build retains its placement preview. Test held right-drag and wheel zoom in both modes.

## Painted materials

**Dec 27 · 10:07 · Claude Code · `568bcae`**

The first pass added physical surface detail. The review rejected fine grain at playing distance. The final pass kept normal, roughness and metalness data and redrew the color shapes. Compare the same views across passes.

| Stage | Interior | Roof | Noon | Other views |
| --- | --- | --- | --- | --- |
| Before textures | [Room](surfaces/baseline-interior.jpg) | [Roof](surfaces/baseline-roof.jpg) | [Yard](surfaces/baseline-noon.jpg) | [First maps](surfaces/early-maps-1.jpg) · [More maps](surfaces/early-maps-2.jpg) |
| Detailed | [Room](surfaces/detailed-interior.jpg) | [Roof](surfaces/detailed-roof.jpg) | [Yard](surfaces/detailed-noon.jpg) | [Garden](surfaces/detailed-garden.jpg) · [First comparison](surfaces/first-pass.jpg) · [Blend options](material-blends.jpg) |
| Painted | [Room](surfaces/painted-interior.jpg) | [Roof](surfaces/painted-roof.jpg) | [Yard](surfaces/painted-noon.jpg) | [Turf](surfaces/turf.png) · [House](surfaces/painted-house.jpg) · [Other scenes](surfaces/painted-scenes.jpg) |
| Simplified | [Room](surfaces/simplified-interior.jpg) | [Roof](surfaces/simplified-roof.jpg) | [Yard](surfaces/simplified-noon.jpg) | [Garden](surfaces/simplified-garden.jpg) · [Overhead](surfaces/simplified-overhead-turn.jpg) · [Final scenes](surfaces/final-scenes.jpg) |

For shading, compare [lighting](surfaces/lighting.jpg), [furniture and grounds](surfaces/furniture-and-grounds.jpg), [highlights](surfaces/highlights-1.jpg), [additional views](surfaces/highlights-2.jpg) and [relief](surfaces/relief.jpg). The sample boards show [early maps](surfaces/samples-materials.jpg), [missing maps](surfaces/samples-materials-missing.png) and [simplified maps](surfaces/simplified-materials.jpg).

Use the [painted comparison](painted-materials.jpg) and [sample sheet](toon-samples.jpg) for style. Edit the [production maps](../../materials) using the [material guide](../../../docs/Materials.md).

## Resident autonomy

**Dec 27 · 11:27 · Codex · `2732c94`**

The [move-in view](autonomy/exploring.png) shows exploration before the first player order. Try the same home with Intelligent, Basic and Off. Give one resident a manual order while the other keeps exploring. Check both modes again after a reload.

## Scale

**Dec 27 · 11:45 · Codex · `636ca38`**

Use the [orthographic lineup](scale/scale.png) to compare the residents with the seat, counter and doorway. Use [measurements](../../../src/measurements.hpp) and the [geometry test](../../../tests/scale_tests.cpp) for dimensions. The placement grid shows reserved space, which can extend beyond the visible object.

## Water

**Dec 27 · 12:05 · Codex · `c0063e4`**

Compare the [coast](water/coast.png), [low angle](water/coast-low.png) and [evening light](water/coast-evening.png) for sky reflection and shallow water. Follow both [riverbanks](water/river.png) and look across adjacent [pool tiles](water/pools.png) for seams. Check wave motion in Live. Still images can hide flicker.

## Shared household time

**Dec 28 · 22:07 · Codex · `f23d419` through `c26de05`**

Use the [morning](households/morning.png), [dinner](households/dinner.png) and [visit](households/visit.png) views to locate the active resident, decisions and host household. The [simulation scenarios](../../../tests/sim/scenarios.cpp) check the outcomes. A shared dinner needs two diners at one table eating the same batch. Interrupt one diner before eight minutes of overlap and check that the other finishes without the friendship award.

## Wall clearance and haze

**Dec 29 · 11:24 · Codex · `0616e51`**

At [maximum Build zoom](clearance/build-zoomed-out.png) check the far edge of the lot against the distant scenery. Try starting a wall inside a sofa, then click a free corner. The second click should start a fresh segment. The same commit also changed fullscreen startup, which a hidden capture cannot demonstrate.

## Glass and visibility

**Dec 29 · 11:27 · Claude Code · `d3be2ca`**

These are diagnostic views from **before** the glass fix. With [walls lowered](glass/walls-low.jpg), Flor and the red sofa are visible. With [walls raised](glass/walls-up.jpg), the glazing hides them. For the corrected behavior, draw opaque objects first and glass afterward with depth writes disabled. Check the view through a window while the resident moves.

The [phase 2](render-phase-2.jpg) and [phase 5](render-phase-5.jpg) sheets compare the renderer at later stages. The right column highlights pixel differences. Use [frame times](../../../docs/Verification.md#frame-times) to assess performance.
