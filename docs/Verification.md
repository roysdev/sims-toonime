# Daybloom verification

The Windows x64 Release build passed the household tests and the installed Vulkan playthrough. The playthrough uses packaged models, textures and compiled shaders. Meshy, Python and the reference repositories are only needed for authoring or optional checks.

## What was checked

- Create a household and view both rigs from the front, side and back. Compare the face close-ups, haircut, fabric recoloring, walking, conversation, seated poses and sleep. Both residents started all 16 object interactions. The automated checks confirm valid positions. Hand and clothing contact still need visual judgment.
- Draw a 4 × 4 room for $960 with grid lines hidden. Resize it, undo, fit openings and draw a 45° wall. Test half- and quarter-tile furniture, 45° rotation, individual brush tiles, price, undo, redo and reload. Test a diagonal window blocking movement and a diagonal door admitting a resident. Angled and curved fills follow joined wall endpoints. Crossing segments without a joint do not create a new corner. Rectangular roof generation and finish painting have more limited shape support.
- Compare `wall-joints.png` and `wall-joints-cutaway.png` from the playthrough. The trim should meet without a notch where the diagonal meets the room, including when the middle wall drops. A wall ending partway along a longer wall forms a T junction for room detection without splitting the saved wall.
- Select a cottage room, page through the catalog, save a favorite, search, collapse and reopen. Check the selected card, placement footprint and compact toolbar. Use the playthrough's `placement.png` to review the [concept](../large_assets/concepts/BuildModeConcept.png) against the rendered game.
- Compare the two residents, chair, fridge, door opening and counter in `scale.png`. This orthographic view preserves size across the room. The `scale` test measures the actual vertices of catalog objects, working surfaces, the lawn, doorway and planted tree, and checks when the cached lot rebuilds. The Vulkan playthrough checks the residents' reference heights, foot contact through the walk, seat contact, shower tray and fit on the mattress.
- Load the [legacy fixtures](../tests/fixtures/saves), including versions 1–8 and the tile-based home. Resume the busy and walking residents, then save to a new file. The current household writer emits `DAYBLOOM 13`. Old Auto care becomes Basic or Off. Check the converted tree refund and save while rounding a corner.
- Run the [scenarios](../tests/sim/scenarios.cpp). The two conversation step sizes should both print 100 for the partner at 08:15. Check dinner interruption, a shift that crosses midnight, a visit with reload, weekly bills and recovery from a damaged primary file. A connected pair of households uses `DAYBLOOM_TOWN 1`.
- Check that both residents start walking after move-in without a player order (`exploring.png`). Switch AI modes, interrupt an automatic action, resume a saved walk, and let four residents share a furnished home for 12 in-game hours. Test a blocked fridge before and after opening a door.
- Check that a missing character model reports its file name, small and large lots, all three districts, daylight, golden hour, dusk and night. The toon shading and vegetation adapt the local renderer references to Daybloom. Exact visual equivalence to the other engines was not measured.
- Check the [PBR materials](Materials.md). The playthrough loads all 17 texture sets, repeats the load with the folder missing, and measures the texture scale of every textured triangle in a furnished home. Flat walls, floors, roofs and paving match their real size. Compare `materials.png` with `materials-missing.png`. The Vulkan validation layer reported no errors or warnings across the full playthrough.

## Water review

Compare `coast.png`, `coast-low.png` and `coast-evening.png` for changes in reflection and lighting. Inspect `river.png` for shallows on both banks. Inspect `pools.png` for seams and bright ripple lines. Watch the pool in Live to check that the waves move smoothly across tile boundaries. The [water notes](Materials.md#water) explain the bank-distance data checked by the playthrough.

## Camera and input

Launch normally and check the primary monitor's resolution and refresh rate. The automated `--smoke` path deliberately uses a hidden 1440 × 810 window and cannot verify fullscreen. In the [lot picker](Places.md), select the middle sign in Maple Heights and Peachbank, then return to Worlds. The next town should open with its first lot selected and the original $20,000 intact.

Hold a right drag in Live and Build and release it to check that the view settles. Wheel zoom should keep the point under the cursor fixed. Press **T**, orbit in the overhead view and press **T** again to return. Right-click a portrait to follow, then pan away. In Live, hover on grass and open the walk menu. Neither step should draw a tile. Switch to Build and check the placement footprint with grid lines hidden.

Check `build-zoomed-out.png` at the farthest Build zoom. The whole lot should remain clear. Start a wall inside a sofa, then click a clear corner. The blocked start should name the sofa and leave no pending segment. Try a shared wall, a tree canopy and a rotated item. Compare Ctrl+Z and Ctrl+Y with the toolbar and check that neither restores a stale wall start.

## Regression checks for changes to the game

Run the [build and tests](../README.md#build-from-source) for Debug and Release. Install Release into a fresh folder before the hidden playthrough. Use separate capture folders for the two revisions. Compare matching filenames, report missing or extra views separately, and inspect visible differences. With the two added lot maps, the playthrough produces 87 PNGs. Compare the same configuration, driver and resolution.

After both installed runs exit successfully, compare their capture folders from the repository root. The [comparison script](../tests/compare_playthrough.py) needs only Python 3. It ignores saves and timing files.

```powershell
python tests/compare_playthrough.py build/before/verification build/after/verification --check-maps
```

Expect 87 byte-identical PNGs for a documentation or archive change on this build. The command reports added, missing and changed names separately and exits with a nonzero status for differences. The optional map check compares the second run with the [three saved maps](Places.md). For an intentional visual change, inspect the affected frames before refreshing any reference. The [historical review images](../large_assets/authoring/reviews/README.md) include rejected designs and examples of bugs.

For simulation timing, run `build/Release/household_tests.exe --benchmark`. Scenes 0, 1 and 2 cover a furnished home, an unreachable fridge and autonomy off. Each uses four residents and discards one warm-up day. Compare the median of five simulated days and the 95th percentile per update separately from the Vulkan frame measurements below.

## Character review

Compare `face.png` and `elio-face.png` with `flor-custom.png` and `elio-custom.png` for skin, hair, jaw shape and thumbnail changes. The `resident-heads.png` capture shows both residents under Live lighting. The playthrough checks that the original atlas covers the entire mesh, the portrait uses the same geometry, the head masks stay off the torso, and changes to jaw shape and hair height move the expected vertices.

The [character guide](Characters.md) records the four local reference files, the fitting procedure and compatibility limits. To regenerate the comparison views in a source checkout, run these commands from the repository root after a Release build.

```powershell
cmake --install build --config Release --prefix out/Daybloom-UE5
$folder = (Resolve-Path out/Daybloom-UE5).Path
Start-Process -FilePath (Join-Path $folder Daybloom.exe) -WorkingDirectory $folder -ArgumentList '--smoke','verification' -WindowStyle Hidden -Wait
python tests/verify_mannequin.py
```

Open `tools/pose_review.html` in the source checkout. It reads the four original PNGs from the D drive and the 1440 × 810 creator captures in `out/Daybloom-UE5/verification`. Drag the overlay slider to compare the front and side projections. Each view scales to the same crown-to-sole height. The original reference art stays on the authoring machine.

The optional Python check uses NumPy and SciPy. It checks the 161 joint names and parents, local bind matrices, arm direction in both projections, leg spacing, sole height, normalized weights and 32 walk samples per model. The alternate walk import was tested with a fitted GLB. A separate Unreal animation pack has yet to be tested.

## Frame times

The benchmark uses a hidden 1440 × 810 Vulkan window, a furnished 20 m Peachbank lot, four residents and 18 additional plantings. Each row measures 120 frames after 20 warmups on this Windows machine.

The lot and neighborhood now stay in video memory between edits, and the graphics card poses the residents. This table compares the build just before that work (`0616e51`) with the one after it. Both had vertical sync turned off, because the normal build stops at this 240 Hz display's 4.2 ms per frame. Three runs of each build alternated, and the table shows the middle run.

| Configuration | Before, median | After, median | Before, 95th percentile | After, 95th percentile |
| --- | ---: | ---: | ---: | ---: |
| Full | 21.65 ms | 1.38 ms | 25.60 ms | 1.79 ms |
| Full without sun shadows | 17.54 ms | 1.32 ms | 19.89 ms | 1.58 ms |
| Full without grass blades | 21.67 ms | 1.37 ms | 24.46 ms | 1.85 ms |

At 3840 × 2160, one run of the new build measured 4.44 ms in Full. Posing the four residents takes 0.22 ms of processor time per frame.

The older measurements below include vertical sync. Their baseline is commit `a07a79d` with the same benchmark fixture added in a separate build directory. The renderer and camera differ between builds.

| Configuration | Median | 95th percentile | Process working set |
| --- | ---: | ---: | ---: |
| Original build | 11.63 ms | 14.39 ms | 196 MiB |
| Full | 17.05 ms | 19.44 ms | 261 MiB |
| Full without sun shadows | 10.30 ms | 12.39 ms | 262 MiB |
| Full without grass blades | 13.15 ms | 15.26 ms | 262 MiB |
| Light | 8.95 ms | 9.96 ms | 235 MiB |

The PBR materials were compared separately against the build just before them, in alternating runs on the same machine. The older build measured 19.6 and 14.4 ms in Full. The first PBR build measured 17.4 and 17.3 ms. The spread between identical runs is larger than any difference between the builds. The cartoon texture set that followed has the same dimensions and fewer grass blades. One run with it measured 13.4 ms. The texture array uses about 48 MB of GPU memory.

F9 switches between Full and Light for this session. Light halves grass density and disables directional shadows. Working set is sampled after each run and excludes dedicated GPU memory. These frame times include CPU work and frame synchronization. They are not isolated GPU timings or predictions for other machines.
