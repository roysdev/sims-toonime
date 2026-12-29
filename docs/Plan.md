# Daybloom phase plan

The [life simulation architecture proposal](LifeSimArchitecture.md) covers resident identity, shared time, object interactions, editable homes and persistent neighborhoods. All seven phases have playable implementations. The [implementation plan](LifeSimImplementation.md) explains the four milestones and the limits of this release.

**Playable build** — [Phases 7–14 · A cozy, vibrant life sim](VisualOverhaul.md). The [character workflow](Characters.md) covers the UE5 rig and anime appearance. Phases 1–6 below describe the existing game.

## Playable build

The first release targets a complete first day. A player can create a household, buy land, furnish a house, finish a paid shift, meet a need, talk to a housemate and reload the household.

| Phase | Implemented scope | Acceptance check |
| --- | --- | --- |
| 1. Presentation | Original concept gallery, C++20 application, Vulkan cel shading, interface, sound effects and pause menu | Launch, view all four gallery images, change the sound setting and return |
| 2. Residents | One to four adults, two base models, frame, face, hairstyle, wardrobe, colors, traits, portrait thumbnails and zoom | Change a look, add an adult, switch between residents and inspect the live models |
| 3. Land | Three original worlds and nine selectable lots. Land and optional furnishings debit one shared $20,000 balance | Buy empty Shell Lane for $1,800 and verify $18,200 remains |
| 4. Construction | Grid rooms, straight, diagonal and curved walls, half walls, openings, floors, finishes, pools, fences, furniture, catalog and edit history | Draw a 4 × 4 room for $960, add a door and rotate a bed. Undo the whole sequence and check the balance |
| 5. Live mode | Select residents, walk through openings, use objects, queue and cancel tasks, manage six needs, choose an AI mode, chat and tell jokes | Let a household explore on its own, direct a resident to eat, and verify that a conversation increases friendship |
| 6. Economy and return | Three careers, individual shifts, two promotions, shared spending, manual save and Continue | Complete an Illustrator shift for $360. Save and load. Verify the balance, layout and household |

The [lot maps and blueprint](Places.md) show all nine plots and both starter layouts. The simulation tests are in `tests/game_tests.cpp`. The in-engine playthrough is in `tests/playthrough.cpp`. Screenshots from that test come from the swapchain. The [art guide](ArtPrompts.md) distinguishes concept illustrations from the interactive cottage selector.

## Reference mapping

The local Stories Engine checkout and its AniHito project supplied interaction and pricing references. Daybloom has its own standalone implementation.

| Relative path under `../stories-engine` | What to check |
| --- | --- |
| `Projects/AniHito/AniHito/AniHito.gameproj` and `assets/scenes/world_runtime.yaml` in that project | Project structure and camera defaults |
| `assets/libraries/life_sim_game/content/scripts/ui/HouseholdCreator.ls`, `WorldSelect.ls`, `NeedsHUD.ls` | Household setup, world choices and needs presentation |
| `LotBuildHost.ls`, `LotBuildUI.ls`, `LotBuildCatalog.ls` in the same UI script directory | Toolbar, catalog navigation, search and room browsing |
| `Runtime/src/RuntimeApp.cpp` and `Engine/buildtools/src/BuildModeController*.cpp` | Mouse gestures, camera, keyboard tools, geometry edits and history |
| `Docs/BuildModeStructuralEconomy.md` | Length pricing, shared walls, automatic room floors |
| `Engine/lifesim_gameplay/src/AniBehavior.cpp` and `Engine/lifesim/include/engine/lifesim/AutonomyMode.hpp` | Home range, variable pauses between walks and the three autonomy modes |
| `Engine/scene/src/system/character/LifeSimSystem.cpp` and `BehaviorSystem.cpp` | Need urgency, interaction scoring, reservations and player priority |

The [Build mode concept](../large_assets/concepts/BuildModeConcept.png) guides the icon toolbar, cottage filters and catalog. Grid input uses one-metre tiles, half- or quarter-tile object positions and 45° turns. Existing world-space saves keep their original geometry. Room costs include the enclosed floor. Arc previews use true arc length for pricing and short segments for rendering and collision. In Live mode a click targets a tile, right-click acts immediately and Shift queues. A* searches eight neighbors on a quarter-metre grid and clear walking segments allow smooth motion.

Residents normally seek care below 70. Urgency rises with the square of a need's deficit and increases more sharply below 35. Expected benefit, distance and traits help rank activities. Intelligent residents can also seek company and entertainment between walks. Each resident tries up to eight ranked options and uses the same routes and reservations as player orders.

## Visual overhaul and construction

| Phase | What to review |
| --- | --- |
| 7. Perspective camera | Move from a resident's eye level to an overhead plan and pick the same objects in both views. |
| 8. Toon PBR and lighting | Bring Cartoon Open World's materials and light response into Daybloom. Review warm sunlight, colorful shade and cozy evenings. |
| 9. Furnished room | Inspect believable furniture construction, painted textures, real scale and interaction points at close range. |
| 10. Trees and grass | Use NPR Game Engine's tree and grass shaders, canopy construction, ground color and shared wind. |
| 11. Meshy resident | Follow one rigged adult from the garden into the house. Review the combined result before expanding production. |
| 12. Grid building | Rotate in 45° steps, edit connected walls, resize rooms and load homes built at arbitrary angles. |
| 13. Full conversion | Replace the default cast and catalog, preserve customization and update all three neighborhoods. |
| 14. Verification | Check older saves, four residents, rendering cost and an offline installation. |

See the [implementation sequence and acceptance checks](VisualOverhaul.md). The construction and character work from the earlier roadmap is included there. The [art prompts](ArtPrompts.md) document earlier studies and exports. The new character direction uses Meshy.

## Later work

### Elevation and structure

> Add storey identifiers to walls, floors, objects and routes. Introduce stairs with verified head clearance and landings, editable roof shapes and terrain elevation. Expose a floor selector. Test walking upstairs, using a bed, returning downstairs and saving mid-route. Recheck old single-storey saves.

### Neighborhood life

The first two-home milestone supports visits, optional scheduled careers, weekly bills and save recovery. The [seven-day scenario](LifeSimImplementation.md#seven-day-acceptance-scenario) verifies both household balances across visits and reloads. Additional lots and larger visiting groups are future extensions.

### Release quality

> Add multiple save slots with thumbnails and recovery, key rebinding, scalable interface text and audio settings. Test several Windows display scales, window resizing, different Vulkan drivers and a clean offline installation. Include a short first-day tutorial that the player can skip.
