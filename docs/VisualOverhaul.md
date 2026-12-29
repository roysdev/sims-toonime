# Daybloom · A cozy, vibrant life sim

**Implementation and review checklist · Phases 7–14**

The [project plan](Plan.md) covers the build through phase 14. The review items below are visual goals. See [verification](Verification.md) for measured results and limitations.

## The first playable scene

Start at the garden gate on Shell Lane in Clover Bay. A breeze crosses the lawn and catches the leaves overhead. Follow Flor into a bright kitchen, watch her reach for the fridge, then sit on a sofa beside a sunlit window. Pull back, turn the sofa to face the garden and go back to Live. At dusk, the same room glows from a reading lamp. The garden is still visible through the window.

Review this one home and garden before producing the whole catalog. It puts faces, furniture, grass, shadows, camera movement and everyday interactions in the same shot.

## Art direction

| Reference | What Daybloom takes from it |
| --- | --- |
| The Sims 4 | Camera feel in Live and Build, tile-based construction and diagonal walls. Keep ground markers in Build. |
| Paralives | A sense of being inside a home, continuous camera movement, direct manipulation and optional building guides. |
| Cartoon Open World | The Vulkan toon PBR material system, lighting equations, depth outlines and color processing. |
| Zombie Parkour | Believable object construction and stylized painted textures that retain material detail as light moves. |
| NPR Game Engine | The primary reference for generating and shading trees and grass, including their movement and shadows. |
| Meshy and the [resident studies](../large_assets/images/residents.png) | Original adult anime residents with expressive eyes, distinct hair silhouettes, everyday outfits and natural proportions. |

**The world feels sunny, colorful and cared for.** Use warm ivory walls, honey oak, sea glass, leafy greens and occasional coral, apricot and sunflower accents. Leave quieter surfaces around faces, plants and favorite possessions. A folded throw, a mug and uneven garden flowers make a home feel occupied. Exclude post-apocalyptic styling, ruined buildings, grime overlays, emergency lighting and oppressive fog.

| Time | Lighting and color | Review in the same room |
| --- | --- | --- |
| Morning | Soft peach sunlight, pale blue sky fill, fresh greens | A face by the window stays readable on the shaded side. |
| Midday | Clear warm whites, vivid flowers, soft blue-lavender shadows | White paint, cream fabric and pale wood remain distinct. |
| Golden hour | Honey light, apricot sky, long soft-edged shadows, glowing leaf edges | Skin tones stay natural and teal upholstery retains its color. |
| Evening | Periwinkle sky, warm pools of lamplight, softly lit windows | A resident can read indoors and the garden path is still visible. |

Use restrained bloom around bright sources and fine, distance-fading outlines. Keep shadow color in the lighting so a change of paint or time of day still works. Maintain the same palette in Create, Build and Live.

## Phase 7 · A camera that can enter the home

The [camera](../src/app.cpp) uses perspective in Live and Build. T switches to orthographic drafting. Build shows the grid by default. G hides the lines while keeping placement snapped.

- Make perspective the default in Live and Build. Support low indoor views, continuous orbit, cursor-centered zoom and smooth follow. Keep an optional orthographic overhead drafting view with a return to the previous camera.
- Share projection and picking math across the game and [playthrough](../tests/playthrough.cpp). Divide projected points by clip-space W and construct rays from unprojected near and far points. Account for the catalog covering part of the view.
- Keep walls between the camera and the active resident from blocking interactions. Make the [cutaway](../src/scene.cpp), visible wall height and click targets agree. Check the horizon and neighborhood edges from the new lower angles.

**Review** — Walk through the front door, orbit a seated resident, then pull up to plan view. Select the same resident, fridge and window accurately at each distance. The view must stay steady when switching modes.

## Phase 8 · Cartoon Open World materials and lighting

The [fragment shader](../shaders/toon.frag) adapts the reference surface response to Daybloom. The [renderer](../src/renderer.cpp) separates shadow, HDR, post-processing and interface passes.

1. **Materials.** Introduce reusable meshes and material bindings per primitive. Support standard, skin, cloth, clearcoat and foliage surfaces. Read sRGB base color and emissive maps, linear normals and packed occlusion, roughness and metalness in R, G and B. Preserve alpha masks, blending, two-sided materials, UV scale and tint. Give missing maps safe defaults.
2. **Light response.** Port the reference diffuse ramp, roughness-dependent GGX highlights, warm light-facing rim, sky fill and reduced normal-map strength. Add sun shadows, sky reflections, local lamps and time-of-day lighting. Retire the duplicate night tints and painted contact ellipses as real lighting takes over.
3. **Composition.** Render the world to a linear HDR target with readable depth. Resolve multisampling where needed, apply exposure, tone mapping, color grading and depth-based ink, then draw placement guides and UI. Keep text, swatches and icons out of the world grade.

Use the Zombie Parkour settings as a comparison preset. Its values are strength **1.0**, band softness **0.045**, cool shadows **0.35**, rim **0.68** and outline **0.88**. Tune a separate Daybloom preset against the four lighting checks above.

**Review** — Turn the light across the same painted wood, cloth, ceramic, skin and brushed metal samples in both renderers. Compare the band transition, highlight shape and silhouette. Then show the Daybloom lighting preset during a continuous day-to-evening transition. Look for clipped whites, dull shadows and flickering edges.

## Phase 9 · Believable objects with painted textures

Build the first room at real scale. Give furniture thickness, softened edges and functional parts that hold up at resident height. Follow Zombie Parkour's texture workflow with original domestic artwork. Use broad painted color shapes, subtle variation and separate physical surface maps. Keep highlights and directional shadows responsive to light.

| First assets | Model in geometry | Paint and shade |
| --- | --- | --- |
| Fridge and kitchen counter | Rounded enamel shell, door gap, gasket, handle, worktop overhang | Soft enamel color, brushed handle, lacquer and wood grain |
| Sofa and chair | Seat depth, cushion seams, piping, legs, space under the frame | Broad fabric folds, woven color variation, soft cloth highlights |
| Oak table and reading lamp | Joinery, edge bevels, shade thickness, switch and base | Directional grain, ceramic glaze, warm emissive shade and local light |
| Window, wall and floor | Recessed frame, sill, trim, glass, skirting and staggered boards | Painted plaster, subtle grain, transparent glazing and varied board lengths |

The [materials guide](Materials.md) lists the finished texture sets and the surfaces that use them.

Give each asset a pivot, dimensions in metres, collision shape, approach point and any seat or hand targets. Use the same asset for the catalog thumbnail, placement preview and finished room. Align texture scale to the object or wall so stretching a room preserves the plank width and grain.

**Review** — Move from a close-up of the fridge handle to the entire room. The metal, enamel and wood should remain distinguishable even in similar colors. Check that the sofa leaves room to walk, seats work and the window shows the garden. Check for repeated metre-wide seams that make floors look like an editing grid.

## Phase 10 · NPR trees and grass

Use the native **NPR Game Engine** implementation in `../npr-openworld-ge` as the visual standard for vegetation. Give leaves and grass their own shading paths within the new renderer. Share Daybloom's sun, sky, world clock, shadows and final exposure. Start with a broadleaf tree, a mown lawn and a taller garden border beside the review home.

| Part | What to adapt from NPR | What to check in Daybloom |
| --- | --- | --- |
| Tree construction | Tapered trunk and overlapping leaf cards. Large clusters fill the crown and smaller sprays break up its silhouette. Keep common cluster positions as detail falls with distance. | The crown looks full from the sidewalk, below the branches and directly overhead. |
| Tree lighting | Separate bark and leaf materials. Aim leaf normals outward and upward, independent of camera rotation. Use matte two-sided leaves, a soft light threshold and warm light through backlit leaves. | The sun lights a rounded canopy. Individual cards do not flash as the camera orbits. |
| Wind Meadow grass | Scatter seeded groups of four blades. Sample the same world-space color on the ground and blades, with lighter tips. Thin and widen distant blades, then fade them into the lawn. | A close lawn shows individual blades. A distant lawn keeps its color without bare rings or obvious repetition. |
| Motion and shadows | Use one traveling gust for grass and leaves. Anchor roots and trunks, bend blades near residents and match leaf movement in the shadow pass. | A breeze passes from lawn to canopy. Grass springs back after a walk. Shadows stay attached and motion pauses with the game. |

Keep the lot editable. Derive grass exclusions from the actual footprints of rooms, paths, paving, pools and trunks. Rebuild affected patches after edits and undo. Preserve nearby planting with stable seeds. Keep tree trunks selectable and let obstructing crowns fade when they hide the resident or a build handle. Avoid drawing an ink outline around every blade.

**Review** — Compare noon and backlit captures against NPR, then walk from the street through tall grass. Add a path, move a wall and undo both. Check the same patch after reloading. Measure visible grass and shadow cost at low and high camera angles before choosing draw distances for these small lots.

## Phase 11 · First playable Meshy anime resident

Flor and Elio use [UE5 mannequin profiles](Characters.md), fitted to the front and left-facing guides. The [importer](../src/resident.cpp) uses weighted skinning, an embedded walk and an editable head. Create opens in the fitted A-pose.

1. **Appearance.** Prepare a full-body reference from the existing portrait direction. Preserve Flor's chestnut bob, amber eyes, coral layer and ivory shirt. Review front, side and back views for mature proportions, an expressive face and a readable silhouette.
2. **Generation.** Use Meshy's hosted image-to-3D tools, smart topology and a temporary T-pose for rigging. Bake the mannequin A-pose for the game. Set a game mesh budget, inspect the textured model, set height in metres and put the origin at the feet. Check rigging eligibility, rig the character and inspect the skinned GLB. Verify texture regions and skin weights before making variants.
3. **Animation.** Import joints, inverse bind matrices, weights and clips. Map the rig to common poses. Match walking pace to movement and align hands and hips to the fridge, chair and sofa. Check blinking, expression, turns, planted feet and clothing deformation.
4. **Customization.** Separate or mask skin, eyes, hair, clothing and shoes. Plan manual cleanup for fused garments or hair. Test one hairstyle change and one wardrobe change before expanding the cast. Render [portraits](../src/portraits.cpp) from the same dressed model as Create and Live.

**Combined review** — Play the garden-to-kitchen scene in real time. Show Flor's face close up, her seated pose, the furnished room and the whole garden. Repeat at dusk, then save and reload. Resolve any mismatch between resident scale, furniture, lighting and foliage here before expanding production.

## Phase 12 · Grid building and movement

- Preserve world coordinates in old saves. Snap new walls to whole tiles, objects to half or quarter tiles, and rotation to 45° increments. Use the [Build mode concept](../large_assets/concepts/BuildModeConcept.png) for the toolbar, room selector and placement feedback.
- Add editable wall endpoints, room resize handles, connected angled walls, rounded rooms and floor fill for closed outlines. Preserve attached doors and windows. Preview shared-wall cost differences and reject invalid edits without charging the household.
- Keep [placement and collision](../src/layout.cpp), previews, reach points, routing and undo consistent. Select the center of the clicked tile or a clear cell on the same side of an obstruction. Smooth the route through rotated furniture.
- Align starter cottage furniture with the grid and leave clear walking routes.

**Review** — Draw a 4 × 4 room for $960, move a connected wall, fit a door and rotate a chair to 45°. Walk through the door and sit. Verify undo, redo, insufficient funds, save and reload. Check that a path laid across the lawn still excludes grass.

## Phase 13 · Replace the cast, catalog and neighborhoods

Make the Meshy residents the default across household creation, portraits, Live and all furniture actions. Add Elio and fit both bases to the shared animation set. Preserve skin, build, face, hair, outfit and color choices. Verify sitting, sleeping, reaching and synchronized conversations. Keep a missing-asset fallback during migration.

Convert the remaining bedroom, bathroom, kitchen, living, work and garden items in groups. Check the catalog, collision, previews and use animations together for each group. Extend the same materials to doors, roofs, fences, sidewalks and neighboring homes.

| Neighborhood | Distinctive palette and planting |
| --- | --- |
| Clover Bay | Sky blue, sunlit cream, sea glass, breezy lawns and broadleaf shade |
| Maple Heights | Amber wood, moss green, copper accents, tall pines and layered maple crowns |
| Peachbank | Petal pink, apricot, jade green, flowering trees and riverside grasses |

**Review** — Create four distinct residents, furnish a home in each town and compare the same outfit and oak table across all three lighting environments. Check every usable item with both character bases.

## Phase 14 · Compatibility and performance

- Version the save format for continuous angles and stable character and asset identifiers. Preserve the existing version 1–5 readers. Convert legacy rotation codes through their old angle mapping. Retain appearance choices, prices, funds, placement and active tasks.
- Extend [gameplay tests](../tests/game_tests.cpp) and the [Vulkan playthrough](../tests/playthrough.cpp) throughout the phases. Include camera picking, rotated object use, save migration, missing assets, grass exclusions and time-of-day captures.
- Compare frame times and memory against the current game on the same machine and resolution. Record median and 95th-percentile frame time with four residents, the largest lot and a planted garden. Measure shadows, grass and character skinning separately. Set quality levels from those measurements.

**Final review** — Install into a clean folder and play offline without either reference repository or a Meshy connection. Load an older household, edit the home, finish a day, save and continue. Review the four lighting captures alongside the original [furnished home](../large_assets/images/screenshots/furnish.png) and [follow view](../large_assets/images/screenshots/follow.png).

## Local source map

Paths below are relative to the Daybloom repository root. They identify the reference implementations used during the overhaul.

| Source | Files to consult |
| --- | --- |
| `../cartoon-open-world/engine/src/render/` | `material.h`, `material_state.h` for texture roles, alpha and surface models |
| `../cartoon-open-world/assets/shaders/` | `vulkan_surface.glsl`, `vulkan_pbr_impl.glsl`, `vulkan_shadows.glsl`, `vulkan_sky_impl.glsl`, `vulkan_post.frag` |
| `../cartoon-open-world/Projects/ZombieParkour/` | `ZombieParkour.sushiroll`, `tools/cook_cel_art.cpp`, `assets/textures/Cel/` for the rendering controls and painted texture workflow |
| `../npr-openworld-ge/src/` | `world/BakedFoliage.cpp` for tree generation, `render/ScatterLayers.cpp` for grass placement and `render/SceneRenderer.cpp` for level of detail and shadows |
| `../npr-openworld-ge/shaders/` | `meadow.glsl` for shared ground pigment and blade shape, `npr.vert` for canopy and grass motion, `npr.frag` for leaf and grass lighting |
| `../npr-openworld-ge/Docs/` | `FoliageScatterChecks.md` for Wind Meadow comparisons, canopy shading and distance transitions |
