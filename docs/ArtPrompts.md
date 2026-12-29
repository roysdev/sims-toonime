# Daybloom art and asset prompts

## Current art direction

Adults have grounded proportions and expressive anime features. Use fine lashes, angular brows, sculpted hair clumps, clean bands of shadow, and small highlights on the eyes and hair. Design clothing around the silhouette. One world unit is one metre. Use the portrait sheet as the face reference. The first home sheet records an earlier experiment with shorter proportions.

> Create an original pair of adult characters for a modern anime life simulation. Draw the same pair from the front, three-quarter and side views. Give them natural proportions around seven heads tall, relaxed shoulders and hands with separate fingers. Dress Flor in a fitted coral hoodie and indigo jeans. Dress Elio in a white shirt and a teal vest. Use two-tone cel shadows, tapered linework and a warm reflected light. Arrange the views on a plain warm-white background with a shared floor line. Leave space around the shoes, elbows and hair. Keep the images free of lettering, branding and scenery.

## Build mode

The Build interface started with an in-game view of a furnished home. The first study explored the layout. A second pass changed the palette, and a separate transparent illustration became the clickable room selector. These studies are separate from the four images in the title gallery.

| Early study | Approved direction |
| --- | --- |
| [![Cream panels and warm trim](../large_assets/concepts/BuildModeStudy.png)](../large_assets/concepts/BuildModeStudy.png) | [![Porcelain-white panels and teal icons](../large_assets/concepts/BuildModeConcept.png)](../large_assets/concepts/BuildModeConcept.png) |

Keep the center of the lot open for placement. Use softly white panels, cool blue-gray edges, deep teal icons and pale mint selection. Pair icon buttons with hover text. Reserve red for blocked placement. The concept illustrates the intended hierarchy. Use the [game controls](../README.md#controls) for actual bindings.

### Cottage selector

[The transparent cottage](../large_assets/images/build-cottage.png) supplies the artwork. The game draws the active outline, so the source image shows every room unselected. The roof opens construction tools. Bedrooms and bathrooms occupy the upper row, with kitchen and living room below. Keep these regions aligned with the [catalog hit areas](../src/catalog.cpp) when revising the image.

To review the implementation, run the [Vulkan playthrough](Verification.md) and compare `placement.png` with the approved study. Check the tool strip, room selection, item price, placement footprint and remaining space for the house.

## Original concept art

The built-in ImageGen tool made these four PNGs. The gallery on the title screen displays them. These are the generation prompts in order.

### [moving-day.png](../large_assets/images/moving-day.png)

> Use case: stylized-concept. A full bleed widescreen 16:9 key visual for an original cosy cartoon life simulation game. It is moving day in a sunlit coastal hillside town called Clover Bay. An extremely appealing editorial illustration with crisp inked contours, bold cel shaded shapes, painterly anime sky, turquoise sea, summer yellows and tangerine rooftops, little spots of saturated teal. On the right half, two smiling young adults in their mid twenties are carrying a cardboard moving box full of a trailing green potted plant and books up to their little buttery yellow beach bungalow with teal shutters. The woman has a short dark brown bob with bangs and a coral cardigan over a white top, blue denim, the man has warm brown skin, tousled dark hair and a mint zip jacket. A curious calico cat follows. Clear lively silhouettes, three quarter view, sun glints and dappled shade. Behind them rolling seaside streets and sailboats, distant lighthouse, soaring cloud shapes. Cinematic wide framing, faces near the top right third, ensure characters and house are on the RIGHT. Left 40% calmer, with open sky, ocean and distant houses behind a separate game menu that will be added later. NO typography, no signs with lettering, no watermark, no UI, no icons, no logos. Beautifully composed finished game concept painting.

### [neighborhoods.png](../large_assets/images/neighborhoods.png)

> Use case: stylized-concept. Finished game environment concept art, wide 3:2 landscape canvas. Create a clean TRIPTYCH of exactly THREE equally wide vertical postcards side by side, edge to edge, split precisely at one third and two thirds of the image. No borders no text no UI no typography. Each panel is its own vertical landscape illustration for an original cozy life sim game world. Each is a different elevated bird's eye view of a charming little walkable town, clean dark brown outlines, pastel gouache, vibrant cel shaded cartoon anime scenery in summer sunlight with soft puffy clouds. Clear big shapes, magical color design, visually rich with tiny houses and winding paths. LEFT THIRD sunny Mediterranean coastal seaside town descending to blue turquoise ocean and striped lighthouse on a cliff with sailboats, bright blue sky, sunshine yellow cottages teal shutters orange terracotta roofs bougainvillea and seagulls. MIDDLE THIRD mountain town in autumn, copper and gold maple trees, lookout with alpine green gabled wooden cabins, a huge blue mountain peak on the horizon, and sweeping winding road. RIGHT THIRD warm Japanese cherry blossom town on a gentle winding river, charming red arched footbridge, pink blossom petals, cute white little houses with navy tiles and a distant white castle on the hill. Frame each like a travel poster. The three paintings fill the canvas with straight vertical cuts. No graphic elements.

### [first-home.png](../large_assets/images/first-home.png)

> Use case: stylized-concept. Wide landscape 16:9 production concept art board for an original anime cartoon life simulation game. On warm cream textured paper, a beautifully organized character and interior design sheet painted with thin warm ink contours and sharp cel shaded colors. On the left 45% of the sheet are two finished full-length color character designs facing the viewer with expressive upbeat poses like friends on moving day, adults in their mid twenties, side by side in 5-head-tall stylized cartoon proportions. Woman with peach skin, short dark brown bob with bangs, open coral cardigan over white T shirt, cropped blue denim and ivory sneakers holding a potted plant. Man with warm brown skin, tousled dark hair and a mint teal zip jacket over a white shirt, blue jeans, ivory sneakers holding a coffee and a sketchbook. Beautiful faces and hands. At their feet a calico kitten playing with a key. Right 55% is a large detailed isometric cutaway of a tiny one story first home with an open wall and no roof, mint kitchen with lemon yellow retro fridge, peach sofa living zone, cozy bed with striped quilt, little shower, pale pine floor and a painter's desk, afternoon sun streaming through windows. Line of five round color swatches and a few small object studies, leafy plant, golden key, red mailbox in cream space near bottom. Fully painted editorial game art. Legible silhouettes, balanced white space and fine hand drawn details. Absolutely no text, no logos, no writing, no labels and no UI.

### [residents.png](../large_assets/images/residents.png)

> Use case: stylized-concept. Polished original modern Japanese TV anime character design for a life simulation. Wide 2:1 landscape image composed of exactly two equal square head-and-shoulder portraits, side by side, no gutter, no captions. Each half features ONE original 26-year-old adult, portrait perfectly centered on their own half. They look directly into camera. Left square: a beautiful woman with a sleek short chestnut bob, side swept piecey bangs, small red hairpin by her temple, warm lightly tanned complexion, deep amber brown almond anime eyes, small earrings and a coral red zip hoodie with ivory inner t-shirt. Right square: a handsome young man with rich warm medium-brown skin, layered tousled dark midnight brown hair, elegant narrow brown eyes, thick brows, white shirt under dark teal fitted vest. Mature jawlines, characteristic fine anime nose and expressive mouth, angular refined brows, elegant adult anatomy, luminous detailed eyes. Frame both with hair fully inside each square and margin over top of hair. Full professional animation key visual style, hand inked fine tapered dark lines, sharply clipped two tone cel shadows, graphic highlight streaks in glossy hair, dramatic afternoon rim light, pale turquoise sky and soft blurred leaves in the distance. IMPORTANT: distinct, mature, attractive, cinematic anime. No chibi, no super deformed proportions, no doll faces, no flat vector, no western cartoon, no writing, no UI, no watermark.

## Character models

Flor and Elio use [full Meshy models](Characters.md) with their original skinned heads and hair, UE5 mannequin joint names and a neutral A-pose. The game does not start without them. The static Blossom and Sprout exports reproduce the earlier design.

### Historical studies

The two Tripo briefs below predate the Meshy models. These filenames are archival.

### Flor in `flor.glb`

Studio model `01a2b60f-be96-7711-89f2-cc15a8188fd2`

Studio export `01a2b610-0e05-70a4-bea8-66c19ef899be`

> A single original 3D anime cartoon adult woman in her mid twenties, stylized cozy life sim game character, full body standing upright, relaxed symmetrical pose with arms resting slightly separated from her sides, palms towards thighs, feet pointing forward. No platform, no scenery. Cute expressive face with large painted dark eyes, warm peach skin, short deep chestnut brown bob haircut with bangs, coral red open cardigan over a plain tucked white T shirt, cropped blue jeans and cream sneakers. Cheerful smile. Slightly oversized head, 5 heads tall. Clean simple shapes, saturated flat color regions, matte unlit albedo texture, designed for a toon shader.

### Elio in `elio.glb`

Studio model `01a2b610-cb18-7f22-9d2b-4c707090c3ae`

Studio export `01a2b610-ddc5-7232-80fb-f2097a5cdcac`

> A single original 3D anime cartoon adult man in his mid twenties, stylized cozy life sim game character, full body standing upright, relaxed symmetrical pose with arms resting slightly separated from his sides, palms towards thighs, feet pointing forward. No platform, no scenery. Cute expressive face with large painted brown eyes, warm brown skin, tousled dark brown hair, mint teal open zip jacket over a plain white T shirt, blue jeans and cream sneakers. Cheerful smile. Slightly oversized head, 5 heads tall. Clean simple shapes, saturated flat color regions, matte unlit albedo texture, designed for a toon shader.

## Sound

Sound generated the three effects under `large_assets/sounds`. The game plays the WAV files for interface presses, successful placement and payday. The MP3 files are the original renders.

