# Daybloom materials

Walls, floors, furniture and the neighborhood use tileable cartoon PBR textures. Each set is a folder in [large_assets/materials](../large_assets/materials) with three files.

| File | Contents |
| --- | --- |
| `albedo.png` | Base color in sRGB |
| `normal.png` | Tangent-space normal with green pointing up (OpenGL). Flip green on a DirectX map |
| `orm.png` | Occlusion in red, roughness in green, metalness in blue |

The game resizes other dimensions to 512 × 512. A missing file falls back to a plain value, so a household still loads without the folder.

## Art style

- **Flat shapes.** Build a surface from a few close, solid colors with clean edges. Do not add grain, speckle, scratches or photographic detail.
- **Few, large marks.** A plank gets a handful of broad strokes. A hedge gets large overlapping leaves. Small marks turn into noise from the usual camera height.
- **Painterly ground.** The lawn is broad gouache dabs in five close greens that follow one gentle flow. Chunky 3D tufts gather in drifts and leave the paint visible between them.
- **Soft relief.** Normal maps round the edges of boards, shingles, bricks and tiles. Roughness and metalness separate fabric, enamel, wood and brass.

## Replace a texture

Overwrite the three files in a folder and restart the game. No rebuild is needed for a source build. An installed copy reads the `large_assets` folder beside the executable.

The game divides the albedo by its average color, then multiplies by the paint or fabric color chosen in the game. A red brick texture therefore works under any tint, and its overall hue has no effect.

## Sets and surfaces

| Set | Used on |
| --- | --- |
| `oak` | Furniture, plank floors, window frames, and doors and trim under a layer of paint |
| `linen` | Bedding, sofas, cushions, rugs and book covers |
| `plaster` | Walls and neighboring homes |
| `terrazzo` | Kitchen worktops |
| `glaze` | Enamel appliances, bathroom ceramics, plates and waxy leaves |
| `metal` | Handles, lamp stems, taps and brass thresholds |
| `tile` | Ceramic floor finishes and the shower wall |
| `shingles`, `brick` | Roofs. Brick paths, foundations and chimneys |
| `paving`, `asphalt` | Sidewalks, patios and pool edges. Roads |
| `sand`, `turf`, `water` | Beaches, lawns, pools, rivers and the sea |
| `bark`, `foliage`, `terracotta` | Tree trunks, hedges and plant pots |

`sceneLighting` in [scene.cpp](../src/scene.cpp) sets the scale, normal strength, color strength, roughness and metalness for each surface. Leaf cards and grass blades keep their own painted shading. Residents keep the painted atlas from their models, which contain no normal or roughness maps.

## Generate the maps

[make_materials.py](../tools/make_materials.py) draws all 17 sets in about four seconds. It needs NumPy, SciPy and Pillow. Each surface is a short function that places strokes, blobs, leaves or slabs, so changing a color or a count is a small edit.

```powershell
python tools/make_materials.py
python tools/make_materials.py --only brick paving --sheet preview.png
```

The script overwrites the folders it generates, so keep a copy of any texture you replaced by hand. It prints the step across each border relative to the rest of the map. Values near or below 1 mean the seam is hidden.

## Shading

The [renderer](../src/renderer.cpp) packs every set into one texture array to stay within the 16 samplers Vulkan guarantees. The [loader](../src/materials.cpp) builds smaller levels in linear light and raises roughness where fine bumps average out, so distant surfaces do not sparkle.

The [fragment shader](../shaders/toon.frag) combines GGX sun and lamp highlights with a split-sum sky reflection. The cartoon light band follows the smooth surface, and the normal map adds relief inside it. This keeps the edge of the band clean on bumpy materials.

Compare `materials.png` from the [playthrough](Verification.md) for a sphere and slab of each surface.

## Water

The shoreline mesh in [scene.cpp](../src/scene.cpp) supplies the distance in metres to each bank. A missing bank has distance `-1`. The river has two banks, the bay has one and pools have none.

Like NPR GE, `waterPaint` in [toon.frag](../shaders/toon.frag) uses soft color steps for the shallows and reflects more sky at low angles. Broad swells and ripples move in world space, so a ripple can cross several pool tiles. Only the blurred albedo affects the water tint. The material loader still expects the full set of files.

The playthrough captures the bay in `coast.png`, `coast-low.png` and `coast-evening.png`. Check both banks in `river.png` and the two pool layouts in `pools.png`.
