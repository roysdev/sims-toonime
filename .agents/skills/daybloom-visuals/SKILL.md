---
name: daybloom-visuals
description: Update Daybloom's Vulkan rendering, Build tools, camera, character rigs, materials, concept art, lot maps or cottage blueprint and verify the installed game.
---

# Daybloom visual and asset work

Use the [asset guide](../../../large_assets/README.md) to distinguish game inputs, authoring sources and captures. Check the approved study alongside the matching rendered view. Use real object measurements from `src/sim/objects.cpp` and `src/measurements.hpp`.

## Choose the relevant checks

- **Camera and Build.** Keep the same smooth pan and pointer zoom in Live and Build. Live walk orders leave the ground clear. Hiding the grid in Build preserves snapping. Check T overhead, follow release, a blocked first click and both toolbar and keyboard undo. Keep the lot clear of haze at maximum zoom. In the [camera sequence](../../../large_assets/authoring/reviews/README.md#camera-and-walk-orders), `overhead-turn` is mid-transition. Compare settled pitch in `overhead`. Test normal fullscreen separately from hidden smoke runs.
- **Catalog and lots.** White panels, teal icons and mint selection keep the lot visible. Red signals a rejected placement. Use the transparent cottage for filters. For lot or starter changes, refresh [the three maps and measured plan](../../../docs/Places.md) using the actual town data and `Game::evaluateStarter`.
- **Surfaces.** Preserve broad painted shapes and subtle relief. Check [the three maps per set](../../../docs/Materials.md), tiling, scale and missing-texture fallback. Back up hand edits before running the material generator. For water inspect both riverbanks, low-angle coast reflections and adjacent pool tiles.
- **Residents.** Both fitted Meshy GLBs are required. Use [the fitting guide](../../../docs/Characters.md) and compare Create, CPU portraits and Live. Keep `shaders/resident.glsl` consistent across portraits, shadow and scene passes. Check shoe contact throughout the walk and hip and mattress height at rest.
- **Rendering.** Check cache reuse and invalidation after an edit, a view setting change and a lighting change. Look through a window and shower panel at a moving resident. The [old glass views](../../../large_assets/authoring/reviews/README.md#glass-and-visibility) reproduce the defect. Furniture and residents should remain visible behind glass. Compare median and p95 with the same driver, resolution and sync setting.

## Review and preserve

Build Daybloom, household_tests and scale_tests using the [source instructions](../../../README.md#build-from-source). Use a fresh install and a new capture folder for each side of a [playthrough comparison](../../../docs/Verification.md). Run `python tests/compare_playthrough.py BEFORE AFTER --check-maps` with the two capture folders. Inspect missing, added and changed views. Confirm the package works with its installed shaders and fitted models.

Keep original art under `large_assets`. Put source-only inputs in `authoring`, reviewed gameplay captures in `images/screenshots`, and concept studies, maps and blueprints in the matching directories. Check CMake install rules and update the asset guide when a file moves.
