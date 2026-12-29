# Daybloom lot maps and cottage plan

Start with **$20,000**. Select a town, then a sign on its map. Each sign shows the land price. The right panel previews both purchase options before you commit. The maps below come from the game. The [three-town illustration](../large_assets/images/neighborhoods.png) supplies the artwork on the world cards.

| Select a map | 12 × 12 m | 16 × 16 m | 20 × 20 m |
| --- | --- | --- | --- |
| [Clover Bay](../large_assets/maps/clover-bay.png) | Shell Lane · $1,800 | Sailor's Walk · $3,200 | Lighthouse Hill · $5,100 |
| [Maple Heights](../large_assets/maps/maple-heights.png) | Acorn Bend · $1,500 | Foxglove Pass · $2,800 | Copper Ridge · $4,800 |
| [Peachbank](../large_assets/maps/peachbank.png) | Petal Court · $2,000 | Willow Quay · $3,500 | Orchard Park · $5,500 |

| Clover Bay | Maple Heights | Peachbank |
| --- | --- | --- |
| [![Coastal lots](../large_assets/maps/clover-bay.png)](../large_assets/maps/clover-bay.png) | [![Woodland lots](../large_assets/maps/maple-heights.png)](../large_assets/maps/maple-heights.png) | [![Riverside lots](../large_assets/maps/peachbank.png)](../large_assets/maps/peachbank.png) |

## Starter cottage

**Buy empty lot & build** leaves $18,200 on Shell Lane. Adding the six-object starter there leaves $13,040. **Move in furnished** leaves $10,980 and includes all 17 objects. Both layouts use the same 41 one-metre wall sections, three doors, five windows and 56 floor tiles.

[![Cottage blueprint with room dimensions, openings and both furnishing options](../large_assets/blueprints/starter-cottage.svg)](../large_assets/blueprints/starter-cottage.svg)

The [cottage illustration](../large_assets/images/build-cottage.png) filters the catalog by room. The plan above follows the actual starter geometry. Read coordinates from the rear left, with X increasing to the right and Z toward the entrance. The entrance sits at (4.5, 7). The interior doors at (3.5, 3) and (6.5, 3) open onto the living area. To try [dinner for two](../README.md#household-life-and-neighbors), add a second reachable chair at the table.

## Refresh the references

1. Compare the nine entries in [worlds](../src/game.cpp) with the prices and plot sizes shown by [the lot picker](../src/map.cpp). The lot index runs left, top, right.
2. Run the [installed playthrough](Verification.md#character-review). Copy `lots.png`, `lots-maple.png` and `lots-peachbank.png` to `large_assets/maps` as `clover-bay.png`, `maple-heights.png` and `peachbank.png`. Each image should show the first lot selected.
3. Check the SVG against `Game::evaluateStarter` in [building.cpp](../src/sim/building.cpp). Each metre spans 76 SVG units. A label marks the center of the item. For clearance use the dimensions in [objects.cpp](../src/sim/objects.cpp). The [household tests](../tests/game_tests.cpp) cover both prices, undo and access to furniture.
