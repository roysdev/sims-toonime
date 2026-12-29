# Daybloom

Daybloom is an original single-player life sim built in C++20 and Vulkan. Create a household, choose a lot and build a one-storey home. In Live mode you can manage daily routines, make friends, take jobs and spend the income on your home. This is an early playable Windows x64 build.

See the [development log](docs/Changes.md) for design decisions, changes and checks by session.

## Move in

1. Open **Daybloom.exe**. The game starts fullscreen on the primary monitor at its current resolution and refresh rate. Keep the `large_assets` and `shaders` folders beside it. The game needs a Vulkan-capable graphics driver.
2. Select **New household**. Name and style one to four adults. Create opens in the UE5 A-pose. Turn left twice for the side view. Try **Face** for a close-up, **Wardrobe** for clothing and **Personality** for a trait. Every household starts with **$20,000**.
3. Choose Clover Bay, Maple Heights or Peachbank. Compare the [nine lots and cottage blueprint](docs/Places.md). Each town has 12 m, 16 m and 20 m square lots. **Move in furnished** includes a home with 17 objects. **Buy empty lot & build** opens the builder. On bare land you can also buy a starter cottage for $5,160 or a furnished cottage for $7,220.
4. In Live mode, residents start exploring on their own. Click the fridge and choose **Have a meal**, the ground to walk, a housemate to chat or a portrait to change residents. Click the large active portrait to center the camera on that resident, or right-click any portrait to follow them.
5. Choose **Find a job**, join a career, then **Start shift**. Press **3** to fast-forward. The resident returns with pay when the shift finishes. You can start one shift per resident per game day. Promotions follow three and six completed shifts. Switching careers resets progress.
6. Press **Ctrl+S** to save. Use **Continue** from the title screen to load. There is one manual save at `%LOCALAPPDATA%\Daybloom\home.daybloom`. Saving a new household over an existing one asks for confirmation. Undo history, camera settings and favorites last for the current session.

| Career | Shift | First paycheck | Hourly wages by level |
| --- | ---: | ---: | --- |
| Barista | 4 h | $128 | $32 / $48 / $70 |
| Florist | 6 h | $228 | $38 / $55 / $85 |
| Illustrator | 8 h | $360 | $45 / $72 / $110 |

## Resident AI

Select a resident and click the **AI** button under **Controls** to cycle through three modes.

| Mode | What the resident does |
| --- | --- |
| Intelligent | New residents start here. They explore the home and yard, pause between walks, choose activities, chat and tell jokes. |
| Basic | They use nearby furniture to meet needs and stay put between activities. |
| Off | They wait for your orders. |

Your first order replaces an AI action. Further orders queue behind yours. The **×** on an AI action stops it and gives you time to give an order. Shifts start manually by default. Once employed, open **Careers** and turn on **Daily at 9 AM** to start shifts automatically, including at an inactive home. Changing careers turns this routine off. A resident who is away visiting skips the scheduled start.

If you load an older household, Auto care on becomes Basic and Auto care off stays Off. Cycle the AI button to **Intelligent** for each resident you want to explore and socialize.

## Household life and neighbors

- Click a bed for a 30-minute **Nap** or a full sleep. If someone has reserved an object, another resident must wait or choose a different activity. Moving or selling furniture affects the relevant actions. A repaint leaves the household queue intact.
- For a shared dinner, place a counter and two chairs near a dining table. Click the counter and choose **Cook for two**. Preparation costs $20 when the cook reaches the counter. Finishing unlocks garden stew. Use **Eat dinner** on a different chair for each diner. Two people eating the same batch at one table automatically chat. Staying together for eight game minutes awards friendship and a two-hour mood boost.
- **F4** shows the selected resident's last autonomous decision, alternative, cooking experience and memories. Toggle the cooking goal here to let an autonomous resident prepare dinner when ingredients are affordable.
- **Town** or **F6** opens the neighborhood panel. **Add neighbor** puts a furnished second home on another lot in the same world and enables a $100 bill per home every seven days, starting at 8 AM on day 7 or the next weekly due date. Outstanding bills are collected as money becomes available.
- **Switch household** changes control. **Visit neighbor** takes the selected resident to the other lot in 15 game minutes. You control the hosts and can socialize with the guest. Choose **Return home** to bring the visitor back. The current version supports one visitor and up to four household members per lot.
- Continue reads existing single-household saves. New saves use household version 13 or a neighborhood file containing two households. A successful replacement retains the previous readable file as `home.daybloom.bak`. Continue tries this backup if the current file is damaged. Older builds cannot open the new formats.

## Controls

| Action | Input |
| --- | --- |
| Live, Furnish, Build | F1, F2, F3. B toggles Live and Build |
| Move | Hold the right button and pull towards where you want to go. The camera keeps moving, faster the further you pull. WASD, arrows and the window edges also work. Hold Shift to go faster |
| Follow a resident | Right-click a portrait to keep the current angle, or F for eye level. Moving the camera releases it |
| Overhead view | T. Orbiting turns the plan, T returns to the previous angle |
| Turn and tilt | Middle drag or Ctrl+right drag. Q and E turn the camera |
| Zoom, reset camera | Wheel zooms at the cursor. Z and X, or + and −, zoom at the center. Home resets |
| Cycle cutaway, low walls, full walls, roof | V |
| Toggle full and light rendering | F9. Light mode halves blade density and turns off sun shadows |
| Live interaction menu | Left-click an item or the ground |
| Act immediately, queue an action | Right-click, Shift+click. Use × on the action list to cancel |
| Select another resident, careers | Tab, J |
| Decision details and cooking goal, neighborhood | F4, F6 |
| Pause or resume, speed | Space, 0–3 |
| Hand tool | H or M. Click an item then click its destination, or drag it |
| Show or hide grid lines | G. Snapping stays on |
| Half-tile or quarter-tile object placement | F5 or the tile button on the left |
| Clone, hammer, sell held item | Ctrl+E, K, Delete |
| Rotate furniture | Shift+left drag to aim in 45° steps. R turns 90°. Comma and period turn 45° |
| End a wall chain, cancel tool, menu | Right-click or Enter ends a chain. Esc unwinds the current action. Menu always pauses |
| Undo, redo, save | Ctrl+Z, Ctrl+Y, Ctrl+S |

## Build a home

Build mode pauses time. Click the cottage roof for construction tools or one of the four rooms for matching furniture. The tabs open construction, furniture, garden, room collections and favorites. Hover over an icon for its name and controls. Use the search box to find any item and the arrows or mouse wheel to page through results. Click a heart on a card to save it for this session.

- Each large square is one metre across. Drag **Room** between grid corners. Drag a wall or click successive corners to draw straight runs and 45° diagonals. Right-click to finish. The curved wall tool snaps its endpoints to corners. R cycles through 90° and 180° arcs.
- If a wall starts inside furniture, click a clear corner to start again. The warning names the blocking item. A wall can pass through the spare space around furniture inside its reserved tiles. Keep the wall clear of the actual object, pools, residents and the half-metre around a tree trunk.
- Click a wall face or base to place a door or window, including on a diagonal. Openings need a wall at least one metre long. Click a tile or drag across several to lay floors, paint or build a pool.
- The hand moves furniture and wall joints. The overlapping squares copy an item. The hammer sells furniture or removes a wall section. The double chevron folds the catalog away.
- Furniture snaps to half tiles, or quarter tiles with F5. Mint previews show valid placements. Red previews explain what is blocking placement. Existing saves retain their original positions and angles until you edit them.
- Furniture previews give **width × depth × overall height** in metres, including attached parts like the desk monitor. The shaded grid shows the whole tiles reserved for placement. The **Look** tab shows the resident's reference height before hairstyle changes.
- Wall previews show the actual length in metres, including diagonals. Straight wall costs $60 per metre, curved wall $90 and half wall $45. Reusing a shared wall avoids buying the same section twice. Rooms include flooring. Joined wall endpoints also fill closed angled and curved outlines. In **Move**, drag a gold handle to move a joint or resize a room. Openings retain their width. Selling furniture returns 80% rounded down.
- The sun and moon cycle through daylight, night and game time. Press **V** to check the roof or see through walls.
- In Live mode, click open ground to walk to the center of the tile. The walking grid stays hidden. A partially obstructed tile can use a smaller walking cell on the clicked side. Residents follow smooth routes through doors and around objects and pools.
- Close placement can make a bed or door hard to reach. Use the hand tool to leave space around the object if a resident reports no path.

## Build from source

Use CMake 3.24 or newer, Visual Studio with Desktop development with C++, Git and the Vulkan SDK with `glslc`. The first configuration fetches pinned versions of GLFW, GLM, stb and tinygltf. Existing checkouts can be supplied through the corresponding `FETCHCONTENT_SOURCE_DIR_*` CMake variables.

In VS Code on Windows, install the Microsoft C/C++ extension and open the repository folder. Choose **Daybloom (Debug x64)** in Run and Debug. **F5** configures CMake, builds and starts the debugger. **Ctrl+F5** runs the same build without debugging.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --target Daybloom household_tests scale_tests -- /m:1
ctest --test-dir build -C Release --output-on-failure
.\build\bin\Release\Daybloom.exe
cmake --install build --config Release --prefix out/Daybloom
```

For an automated Vulkan playthrough, run the following from the repository. It opens a hidden window and writes its own save and screenshots to the specified folder. A successful run exits with code 0. A failure writes `failure.txt` in that folder.

```powershell
$run = Start-Process -FilePath .\build\bin\Release\Daybloom.exe -ArgumentList '--smoke','build/playthrough' -WindowStyle Hidden -Wait -PassThru
$run.ExitCode
```

For gameplay-only tests configure with `-DDAYBLOOM_GAME=OFF`. This path needs only CMake and a C++20 compiler.

The [phase plan](docs/Plan.md) lists shipped work and remaining scope. The [life simulation implementation plan](docs/LifeSimImplementation.md) covers shared time, resident identity, interactions and neighborhood tests. See the [character guide](docs/Characters.md) for the Meshy models, UE5 A-pose references and walk import process. The [materials guide](docs/Materials.md) explains the PBR textures and how to replace them. The [art prompts](docs/ArtPrompts.md) include the original concept gallery.

Saves remember each resident's AI mode, current action and future random choices. This build writes version 13 and loads every earlier version. Homes from the first tile-based editor are converted when they load. Their trees can be too wide for the tile they stood on. Any that overlap other furniture, water or the edge of the lot are refunded. Keep a copy before saving if you plan to open the home in an older build.
