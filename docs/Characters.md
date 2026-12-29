# Daybloom residents

See the [verification notes](Verification.md) to open the local pose comparison. Create opens on the A-pose looking straight ahead. Two left turns give the left-facing side view. Live uses the bind pose as the basis for idle, walk, seated, reach, sleep and social poses.

## Head and hair

Create, Live and household portraits use the complete Meshy GLB, including the skinned head, neck and hair. The original skin and hair swatches preserve each model's painted colors. The game reports a missing or incompatible GLB at startup and closes.

Each model has one mesh and one color atlas. The [importer](../src/resident.cpp) identifies regions from the unposed mesh. The [color function](../shaders/resident.glsl) uses those regions and the texture pigment to recolor hair, skin and clothing independently. The graphics card poses residents in Create and Live from the same file's shape functions. Portraits run them on the CPU. Replacement meshes with different proportions or paint may need adjustments to the masks.

The face control reshapes the jaw. The first hair option keeps the original silhouette. Swept, Fuller and Lifted reshape the existing hair before animation. Existing saves retain their numeric choices, with hairstyle indices 1–3 mapped to these variations. The models have painted eyes and mouths with no separate eyelid or mouth animation.

## Reference files

[Sushi Game Engine's art record](../../sushi-game-engine/Projects/ContainmentZero/source/art/tripo/ART.md) identifies the four guides. The local copies matched its SHA-256 values. Use them for joint positions and silhouette only. The game ships without the images, reference mannequin geometry or reference materials.

| Local guide | SHA-256 |
| --- | --- |
| `D:\Quinn_Front.png` | `338B015373D34816F869120608A2F2AFA53835FBA1FB2A4486DC760BF48A90AF` |
| `D:\Quinn_Side.png` | `E0503634D570581EED0BC1AFFFDEA277E0ADC5DD1EB4398067CBD851028409EB` |
| `D:\Manny_Front.png` | `B5F2EAA9FE32FCA24639D92D0D86D0BB9C15F4451A7A78EE008BE66C65706A1F` |
| `D:\Manny_Side.png` | `7B59BA85604306A75A2CE3FE205F64D78B62038338633380196A8C071BFB7953` |

The profile uses the parent-first joint names and axes of the local UE5 mannequin export. Both bodies use the same 161 joints. The fit preserves individual limb lengths, approximates the two projected arm slopes, places knees under the hips and keeps feet on the floor. The generated weights drive major joints. Fingers, helpers, twist and corrective joints do not have separate authored deformation weights.

## Rebuilding the models

The reference file here is `../sushi-game-engine/build-payne-fab/cast/authoring/assets/large_assets/authoring/SKM_Manny.glb`. Provide your own compatible reference on another machine. The fitting tool requires Python with NumPy and SciPy. Use the walking GLB from the Meshy UE5 mannequin rig export. The unposed source uses a T-pose during rigging. The fitted GLB stores an A-pose with Y up and +Z forward in metres.

```powershell
$reference = "../sushi-game-engine/build-payne-fab/cast/authoring/assets/large_assets/authoring/SKM_Manny.glb"
python tools/fit_mannequin.py build/florUEWalk.glb $reference large_assets/models/flor-meshy.glb --quinn
python tools/fit_mannequin.py build/elioUEWalk.glb $reference large_assets/models/elio-meshy.glb
```

To replace the walk, append `--walk path/to/walk.glb`. Export a skinned, in-place GLB with the same local bone axes and names, parent-first joints, linear keys and the intended walk as its first clip. The fitter checks hierarchy, matches joints by name, preserves the fitted bone lengths and scales pelvis motion. The runtime does not read native Unreal packages, FBX files, animation blueprints or arbitrary skeletons. Keep the packed color atlas with the character. The in-game wardrobe tints fabric panels, so the styles share one garment silhouette per body.

| Resident | Meshy reference | Meshy mesh | UE5 rig |
| --- | --- | --- | --- |
| Flor | 01a2b778-f376-724b-ae0e-794c6163c9b4 | 01a2b77a-ee26-7710-811e-fca676f9759c | 01a2b786-1297-72b7-90eb-b2e588851c77 |
| Elio | 01a2b78d-f3a7-7122-9e22-de0b12b22b8a | 01a2b78e-9dfb-74e3-89a1-d977139ac8f2 | 01a2b78f-ba22-75ca-9878-eafd2da99518 |
