# Daybloom development log

Entries follow the start of each project chat in Pacific time. The commit IDs identify where the work first landed on `main`. A later chat sometimes committed work from an earlier one.

## December 26, 2026

### 21:50 · Codex · The first playable day · `a07a79d`

Create a household, choose land, furnish a home and finish a paid shift. The first six [phases](Plan.md) established the game loop and the [four gallery illustrations](ArtPrompts.md#original-concept-art). The [lot maps and blueprint](Places.md) show today's prices and starter layouts.

## December 27, 2026

### 03:10 · Codex · Debugging in VS Code · `caa38dd`

The [launch configuration](../.vscode/launch.json) runs the [CMake tasks](../.vscode/tasks.json) before starting the x64 Debug executable. Open the repository folder in VS Code, select **Daybloom (Debug x64)** and press **F5**. Use **Ctrl+F5** to launch without attaching the debugger.

The pre-launch task builds the game target. Build `household_tests` and `scale_tests` separately before running CTest. Once the game has focus, **F5** switches the furniture placement step.

### 03:54 · Codex · Perspective, lighting and character design · `a07a79d` through `629063b`

[Phases 7–14](VisualOverhaul.md) introduced the perspective camera, painted furniture, swaying foliage and rigged residents. Use the [home material study](../large_assets/images/home-materials.png) for color and shape. The [Flor](../large_assets/concepts/florRef.png) and [Elio](../large_assets/concepts/elioRef.png) studies guide silhouette and wardrobe. Use [the fitted models](Characters.md#rebuilding-the-models) for pose and scale.

### 05:51 · Codex · Restore Flor and Elio’s faces · `f5a31d3`

The original skinned heads and hair now remain attached in Create, portraits and Live. Jaw and hair changes deform the existing mesh. The [resident guide](Characters.md) explains the shared color masks, required GLBs and limits of painted eyes and mouths. Compare a custom resident in all three views after changing hair color.

Compare the [two faces in Live](../large_assets/images/screenshots/resident-heads.png) with the creator close-ups. The jaw and hair controls should preserve the painted features.

### 05:57 · Codex · Grid construction and the cottage catalog · `1721d65`

The [Build mode studies](ArtPrompts.md#build-mode) led to an illustrated room selector, icon tools, search, favorites and placement previews. New walls snap to the corners of one-metre tiles and support 45° diagonals. Furniture uses half- or quarter-tile steps. **G** hides the lines and keeps snapping active. Existing positions and angles survive loading.

Walk orders select a tile center or a clear subcell on the clicked side. A\* searches eight directions at 25 cm intervals and smooths clear stretches. Test a diagonal doorway and a matching window. Only the doorway should admit a resident.

Compare the [placement view](../large_assets/images/screenshots/placement.png) with the [approved concept](../large_assets/concepts/BuildModeConcept.png). The transparent cottage selects categories. The game draws its active outline.

### 09:51 · Codex · Joined walls · `c90c48c`

Straight, curved and diagonal runs share mitered corners. A wall ending on another wall forms a junction for detecting rooms. Compare the full and cutaway [playthrough views](Verification.md) for a continuous trim edge. Check the preview before confirming a new junction and the refund after undo.

Compare the [full junction](../large_assets/images/screenshots/wall-joints.png) and [cutaway](../large_assets/images/screenshots/wall-joints-cutaway.png). A connecting endpoint closes a room. Two crossing segments alone do not.

### 10:05 · Claude Code · Camera and walk orders · `1bb841e`

Live and Build share smooth camera motion. Hold a right drag to keep panning, use the wheel to zoom toward the pointer and press **T** to toggle the overhead plan. Right-click a portrait to follow. Manual movement releases follow.

Keep construction lines and placement markers in Build. Hovering over open ground and opening the Live walk menu should leave the ground clear. Furniture still highlights. The hidden route grid continues to govern walk destinations.

Use the [walk menu](../large_assets/images/screenshots/go-here.png) to check that ordering movement leaves the garden unobstructed.

### 10:07 · Claude Code · Painted PBR materials · `568bcae`

The first texture pass made the world look too realistic. The revised [17 material sets](Materials.md) use broad color shapes and soft relief. Keep grain and photographic wear out of the artwork. Each set retains albedo, a tangent normal and packed occlusion, roughness and metalness. Compare the material samples with the missing-texture fallback before replacing a set.

The [blend comparison](../large_assets/authoring/reviews/material-blends.jpg) records the rejected detail levels. The [painted comparison](../large_assets/authoring/reviews/painted-materials.jpg) and [texture sheet](../large_assets/authoring/reviews/toon-samples.jpg) show how broad marks preserve the silhouettes. The game reads the 51 PNGs under [materials](../large_assets/materials).

### 11:27 · Codex · Resident autonomy · `2732c94`

New residents start in **Intelligent** mode. They explore, seek care, use objects and socialize. The first player order takes priority. **Basic** covers needs and **Off** waits for orders. The [AI controls](../README.md#resident-ai) apply per resident. Save version 8 preserves the mode, current action and random state. Older Auto care settings map to Basic or Off.

Watch [two residents explore](../large_assets/images/screenshots/exploring.png) before giving an order. Reload during a walk and check the destination and each resident's AI mode.

### 11:45 · Codex · Shared measurements · `636ca38`

One world unit is one metre. The [measurement definitions](../src/measurements.hpp) set reference heights of 1.69 m and 1.81 m and share seat, mattress, counter and doorway measurements with rendering and interaction poses. Check the **Look** height and the Build preview’s width × depth × height. The [scale test](../tests/scale_tests.cpp) measures geometry alongside the household tests.

Use the [orthographic scale view](../large_assets/images/screenshots/scale.png) to compare counter, doorway and resident heights without perspective distortion.

### 12:05 · Codex · Water at the coast, river and pool · `c0063e4`

[Water shading](Materials.md#water) uses bank distance to blend turquoise shallows with deeper blue. Low angles reflect more sky. Keep the motion broad and avoid bright ripple outlines. Inspect both riverbanks, the bay at dusk and the seam between adjacent pool tiles in the playthrough captures.

Review the [coast](../large_assets/images/screenshots/coast.png), [river](../large_assets/images/screenshots/river.png) and [pools](../large_assets/images/screenshots/pools.png). The three surfaces supply one, two and zero bank distances respectively.

## December 28, 2026

### 22:07 · Codex · Life simulation from proposal to playable week

The [architecture proposal](LifeSimArchitecture.md) landed in `3e3a6b2`. The same chat then implemented [phases A–G](LifeSimImplementation.md). The headless C++20 library owns the rules. The application presents commands and outcomes.

| Phase | Commit | What changed |
| --- | --- | --- |
| A | `f23d419` | Baseline replay, old saves and three simulation benchmarks |
| B | `6b17018` | Stable resident IDs keep state with the actor when selection changes |
| C | `ffc65ea` | One clock advances everyone before resolving simultaneous outcomes. Conversation rewards now agree across update sizes |
| D | `bb8c42a` | Persistent object and action IDs, exclusive reservations and common interaction effects |
| E | `d73f992` | Recheck affected orders after edits, preserve valid routes and share pose anchors |
| F | `4a70e8d` | Meals for two, conversations during dinner, memories, mood and cooking goals |
| G | `c26de05` | A second household, visits, scheduled shifts, bills and save recovery |

Try a [busy morning](../large_assets/images/screenshots/morning.png), [shared dinner](../large_assets/images/screenshots/dinner.png) and [visit](../large_assets/images/screenshots/visit.png). **F4** shows decisions and goals. **F6** opens Town. Each home supports up to four members, with one visitor between homes.

Household saves added resident IDs in v9, clock and movement progress in v10, object and action identity in v11, dinner and memory state in v12 and scheduled work in v13. A two-home save wraps household state in `DAYBLOOM_TOWN 1`. Continue can recover the previous readable save from `.bak`. See the [player instructions](../README.md#household-life-and-neighbors).

### 22:37 · Codex · Earlier history review · `caa38dd` through `3e3a6b2`

This review organized the ten outstanding changes from VS Code setup through the architecture proposal, including Claude Code's camera and material work. The later simulation implementation belongs to the 22:07 chat. The proposal alone describes the earlier timing issue.

## December 29, 2026

### 11:21 · Codex · Fullscreen launch · `0616e51`

[Startup](../src/main.cpp) selects the primary monitor's current resolution, color depth and refresh rate. Smoke tests keep their hidden 1440 × 810 window. Check the normal launch separately on a display whose mode differs from the test window.

### 11:24 · Codex · Clear lots and wall placement · `0616e51`

Claude Code committed both startup and the wall changes together. [Haze](../shaders/post.frag) now depends on distance from the lot center as well as camera depth. At [maximum Build zoom](../large_assets/images/screenshots/build-zoomed-out.png), the lot stays clear and the distant landscape softens.

The [wall check](../src/layout.cpp) tests the oriented furniture dimensions and only the new part of a shared run. Tree canopies may cross a wall if the trunk stays at least half a metre away. A blocked first click names the obstacle and leaves the next click free. Toolbar and keyboard undo and redo use the same path.

### 11:27 · Claude Code · Rendering, navigation and simulation audit

| Commits | Change | Regression check |
| --- | --- | --- |
| `1f6ae77`, `d3be2ca` | Prefer host-visible device memory, fall back to system memory, reuse the static world and draw transparent panels after solids without writing depth | Move the camera past glass, then edit the lot. Check that the furniture remains visible and the cache refreshes |
| `3422a06` | Skin both passes on the GPU, share appearance rules with CPU portraits and measure foot contact from the shoes | Check both walks and a customized portrait. A bad GLB must identify the file at startup |
| `d8197f6` | Cache quarter-metre links and label connected areas so a sealed target can fail before A* | Seal a fridge, then add a door and repeat the order |
| `51da60f`, `fcc830f` | Keep one world-space layout, migrate tile saves, refund incompatible trees and allow saving mid-stride around corners | Load the legacy tile fixture twice and check for a single refund. Round-trip an active route |
| `e4d20cb`, `aa55d68` | Share [object definitions](../src/sim/objects.cpp), separate building, navigation, autonomy and actions, and return a result to the caller | Compare hint, menu, cost, effects and save key. A quote must leave the home untouched |
| `cf32f16` | Record the [frame measurements](Verification.md) with a controlled sync setting | Compare like-for-like runs, including the 95th percentile |

The [phase 2](../large_assets/authoring/reviews/render-phase-2.jpg) and [phase 5](../large_assets/authoring/reviews/render-phase-5.jpg) comparison sheets preserve Claude's before, after and difference views. The right column highlights changed pixels.

### 14:56 · Codex · Project history and asset review

All 13 earlier Codex chats and three Claude Code chats had work represented on `main` through `cf32f16`. Seventeen commits followed the previous review, including the shared startup and wall commit. The new entries identify the original commits. The [asset guide](../large_assets/README.md) separates runtime files, source exports, design studies and verification captures.

### 22:28 · Codex · Recover the original visual reviews

At `bb97ec1`, all 14 prior Codex chats and three Claude Code sessions had commits on `main`. The earlier documentation series runs from `29abfbd` to `bb97ec1`. The working tree was clean. The 34 commits ahead of the local `origin/main` reference already belonged to this branch.

Twelve chats still had visual material outside Git. The [review archive](../large_assets/authoring/reviews/README.md) preserves 23 original game PNGs and 38 Claude Code previews, organized by chat start time. The other five chats covered the first playable day, VS Code setup, two history reviews and fullscreen launch. Their work was already recorded. No gameplay patch needed to be applied again.

| Earlier chat | What the recovered images clarify |
| --- | --- |
| Codex · Dec 27, 03:54 and 05:51 | The [A-pose](../large_assets/authoring/reviews/README.md#a-pose-and-portraits) review came before the [restored faces](../large_assets/authoring/reviews/README.md#restored-faces). Use the former for stance and the latter for hair and facial detail. |
| Codex · Dec 27, 05:57 and 09:51 | Compare the [catalog and diagonal](../large_assets/authoring/reviews/README.md#build-catalog-and-diagonals) with the later [joined trim](../large_assets/authoring/reviews/README.md#wall-joints). |
| Claude Code · Dec 27, 10:05 and 10:07 | The [camera sequence](../large_assets/authoring/reviews/README.md#camera-and-walk-orders) separates the transition from the settled plan. The [texture passes](../large_assets/authoring/reviews/README.md#painted-materials) show why the art changed while PBR stayed. |
| Codex · Dec 27, 11:27, 11:45 and 12:05 | Review [exploration](../large_assets/authoring/reviews/README.md#resident-autonomy), [metric proportions](../large_assets/authoring/reviews/README.md#scale) and [water at several angles](../large_assets/authoring/reviews/README.md#water). |
| Codex · Dec 28, 22:07 | The [household views](../large_assets/authoring/reviews/README.md#shared-household-time) show a busy morning, two diners and a visit. Check timing and rewards in the simulation tests. |
| Codex and Claude Code · Dec 29, 11:24 and 11:27 | The [zoomed-out lot](../large_assets/authoring/reviews/README.md#wall-clearance-and-haze) shows the haze adjustment. The [glass diagnostics](../large_assets/authoring/reviews/README.md#glass-and-visibility) show the earlier occlusion problem. |

The eight generated [concept and interface images](ArtPrompts.md) already matched the original files. All three [lot maps](Places.md) matched the installed game. The cottage SVG matched all 17 object centers and eight openings in `Game::evaluateStarter`. Future comparisons should use [two fresh playthroughs](Verification.md#regression-checks-for-changes-to-the-game) because historical screenshots can share filenames with newer captures.
