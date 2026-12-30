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
