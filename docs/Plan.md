# Daybloom phase plan

**Playable build** — [Phases 7–14 · A cozy, vibrant life sim](VisualOverhaul.md). The [character workflow](Characters.md) covers the UE5 rig and anime appearance. Phases 1–6 below describe the existing game.

## Playable build

The first release targets a complete first day. A player can create a household, buy land, furnish a house, finish a paid shift, meet a need, talk to a housemate and reload the household.

| Phase | Implemented scope | Acceptance check |
| --- | --- | --- |
| 1. Presentation | Original concept gallery, C++20 application, Vulkan cel shading, interface, sound effects and pause menu | Launch, view all four gallery images, change the sound setting and return |
| 2. Residents | One to four adults, two base models, frame, face, hairstyle, wardrobe, colors, traits, portrait thumbnails and zoom | Change a look, add an adult, switch between residents and inspect the live models |
| 3. Land | Three original worlds and nine selectable lots. Land and optional furnishings debit one shared $20,000 balance | Buy empty Shell Lane for $1,800 and verify $18,200 remains |
| 4. Construction | Gridless rooms, straight and curved walls, half walls, openings, floors, surface finishes, pools, fences, 16 objects, catalog and edit history | Draw a 4.2 × 3.6 m room for $936, add a door and rotate a bed. Undo the whole sequence and check the balance |
| 5. Live mode | Select residents, walk through openings, use objects, queue and cancel tasks, manage six needs, enable automatic care, chat and tell jokes | Eat a meal, sleep, have a conversation and verify that friendship increases |
| 6. Economy and return | Three careers, individual shifts, two promotions, shared spending, manual save and Continue | Complete an Illustrator shift for $360. Save and load. Verify the balance, layout and household |

The simulation tests are in `tests/game_tests.cpp`. The in-engine playthrough is in `tests/playthrough.cpp`. Screenshots from that test come from the swapchain. The separate PNGs under `large_assets/images` are concept illustrations.

## Reference mapping

The local Stories Engine checkout and its AniHito project supplied interaction and pricing references. Daybloom has its own standalone implementation.

| Relative path under `../stories-engine` | What to check |
| --- | --- |
| `Projects/AniHito/AniHito/AniHito.gameproj` and `assets/scenes/world_runtime.yaml` in that project | Project structure and camera defaults |
| `assets/libraries/life_sim_game/content/scripts/ui/HouseholdCreator.ls`, `WorldSelect.ls`, `NeedsHUD.ls` | Household setup, world choices and needs presentation |
| `LotBuildHost.ls`, `LotBuildUI.ls`, `LotBuildCatalog.ls` in the same UI script directory | Toolbar, catalog navigation, search and room browsing |
| `Runtime/src/RuntimeApp.cpp` and `Engine/buildtools/src/BuildModeController*.cpp` | Mouse gestures, camera, keyboard tools, geometry edits and history |
| `Docs/BuildModeStructuralEconomy.md` | Length pricing, shared walls, automatic room floors |

Key decisions include one metre per world unit, continuous object centers, free furniture rotation to hundredths of a degree, and optional snapping. Room costs include the enclosed floor. Arc previews use true arc length for pricing and short segments for rendering and collision. Live mode uses left-click action choices, a right-click immediate order and Shift to queue. One shared active property keeps the initial save small.

## Visual overhaul and construction

| Phase | What to review |
| --- | --- |
| 7. Perspective camera | Move from a resident's eye level to an overhead plan and pick the same objects in both views. |
| 8. Toon PBR and lighting | Bring Cartoon Open World's materials and light response into Daybloom. Review warm sunlight, colorful shade and cozy evenings. |
| 9. Furnished room | Inspect believable furniture construction, painted textures, real scale and interaction points at close range. |
| 10. Trees and grass | Use NPR Game Engine's tree and grass shaders, canopy construction, ground color and shared wind. |
| 11. Meshy resident | Follow one rigged adult from the garden into the house. Review the combined result before expanding production. |
| 12. Free building | Rotate freely, edit connected walls, resize rooms and use a home built at arbitrary angles. |
| 13. Full conversion | Replace the default cast and catalog, preserve customization and update all three neighborhoods. |
| 14. Verification | Check older saves, four residents, rendering cost and an offline installation. |

See the [implementation sequence and acceptance checks](VisualOverhaul.md). The construction and character work from the earlier roadmap is included there. The [art prompts](ArtPrompts.md) document earlier studies and exports. The new character direction uses Meshy.

## Later work

### Elevation and structure

> Add storey identifiers to walls, floors, objects and routes. Introduce stairs with verified head clearance and landings, editable roof shapes and terrain elevation. Expose a floor selector. Test walking upstairs, using a bed, returning downstairs and saving mid-route. Recheck old single-storey saves.

### Neighborhood life

> Let a household visit another property, meet neighbors and return home without losing building changes. Persist multiple households per world. Add autonomous conversations, career schedules and a weekly household budget. Test two households over one week and verify that no shift pays twice.

### Release quality

> Add multiple save slots with thumbnails and recovery, key rebinding, scalable interface text and audio settings. Test several Windows display scales, window resizing, different Vulkan drivers and a clean offline installation. Include a short first-day tutorial that the player can skip.
