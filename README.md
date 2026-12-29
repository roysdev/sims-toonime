# Daybloom

Daybloom is an original single-player life sim built in C++20 and Vulkan. Create a household, choose a lot and build a one-storey home. In Live mode you can manage daily routines, make friends, take jobs and spend the income on your home. This is an early playable Windows x64 build.

See the [development log](docs/Changes.md) for design decisions, changes and checks by session.

## Move in

1. Open **Daybloom.exe**. Keep the `large_assets` and `shaders` folders beside it. The game needs a Vulkan-capable graphics driver.
2. Select **New household**. Name and style one to four adults. Create opens in the UE5 A-pose. Turn left twice for the side view. Try **Face** for a close-up, **Wardrobe** for clothing and **Personality** for a trait. Every household starts with **$20,000**.
3. Choose Clover Bay, Maple Heights or Peachbank. Click one of three lots on the map. Each town has 12 m, 16 m and 20 m square lots. **Move in furnished** includes a home with 17 objects. **Buy empty lot & build** opens the builder. On bare land you can also buy a starter cottage for $5,160 or a furnished cottage for $7,220.
4. In Live mode, click the fridge and choose **Have a meal**. Click the ground to walk, a housemate to chat, or a portrait to change residents. The large active portrait centers the camera on that resident. **Auto care** lets a resident look for furniture when a need gets low.
5. Choose **Find a job**, join a career, then **Start shift**. Press **3** to fast-forward. The resident returns with pay when the shift finishes. You can start one shift per resident per game day. Promotions follow three and six completed shifts. Switching careers resets progress.
6. Press **Ctrl+S** to save. Use **Continue** from the title screen to load. There is one manual save at `%LOCALAPPDATA%\Daybloom\home.daybloom`. Saving a new household over an existing one asks for confirmation. Undo history, camera settings and favorites last for the current session.

| Career | Shift | First paycheck | Hourly wages by level |
| --- | ---: | ---: | --- |
| Barista | 4 h | $128 | $32 / $48 / $70 |
| Florist | 6 h | $228 | $38 / $55 / $85 |
| Illustrator | 8 h | $360 | $45 / $72 / $110 |

## Controls

| Action | Input |
| --- | --- |
| Live, Furnish, Build | F1, F2, F3. B toggles Live and Build |
| Pan | Right drag, WASD, arrows or move the cursor to a window edge. Hold Shift for faster keyboard movement |
| Follow the active resident, toggle overhead view | F in Live, T in either mode. Panning releases the follow camera |
| Orbit and tilt | Middle drag. Q and E turn the camera |
| Zoom at cursor, reset camera | Wheel, Home |
| Cycle cutaway, low walls, full walls, roof | V |
| Toggle full and light rendering | F9. Light mode halves blade density and turns off sun shadows |
| Live interaction menu | Left-click an item or the ground |
| Act immediately, queue an action | Right-click, Shift+click. Use × on the action list to cancel |
| Select another resident, careers | Tab, J |
| Pause or resume, speed | Space, 0–3 |
| Hand tool | H, G or M. Click an item then click its destination, or drag it |
| Clone, hammer, sell held item | Ctrl+E, K or X, Delete |
| Rotate furniture | Shift+left drag to aim the front. R turns 90°. Comma and period turn 45°. Hold Shift for 15° steps |
| End a wall chain, cancel tool, menu | Right-click or Enter ends a chain. Esc unwinds the current action. Menu always pauses |
| Undo, redo, save | Ctrl+Z, Ctrl+Y, Ctrl+S |

## Build a home

Build mode pauses time. Placement is gridless by default. Drag **Room** from corner to corner. Add a **Door** to an exterior wall so residents can enter. Click a wall face or its base to place an opening. Drag a wall or click endpoints in sequence. For **Curved wall**, R cycles through 90° and 180° arcs on either side of the chord. Curves are stored as short wall segments. Put doors on runs at least one metre long.

- **Free** toggles the optional grid. Hold Alt to bypass alignment or Ctrl for 10 cm increments. For walls, Shift removes the angle guide.
- The placement preview shows dimensions and price. Straight wall costs $60 per metre, curved wall $90 and half wall $45. Reusing a shared wall avoids buying the same section twice. Rooms include flooring. Joined wall endpoints also fill closed angled and curved outlines. In **Move**, drag a gold handle to move a joint or resize a room. Openings retain their width. Selling furniture returns 80% rounded down.
- **Furnish** groups objects by use. **Browse by room** filters by room type. Search the catalog or star items to find them again. **Terrain** offers ground finishes, pools, plants and borders. Pools are decorative and block walking.
- **Day** and **Night** preview lighting. **Hide** collapses the catalog. Press **V** to check the roof or see through walls.
- Close placement can make a bed or door hard to reach. Use the hand tool to leave space around the object if a resident reports no path.

## Build from source

Use CMake 3.24 or newer, Visual Studio with Desktop development with C++, Git and the Vulkan SDK with `glslc`. The first configuration fetches pinned versions of GLFW, GLM, stb and tinygltf. Existing checkouts can be supplied through the corresponding `FETCHCONTENT_SOURCE_DIR_*` CMake variables.

In VS Code on Windows, install the Microsoft C/C++ extension and open the repository folder. Choose **Daybloom (Debug x64)** in Run and Debug. **F5** configures CMake, builds and starts the debugger. **Ctrl+F5** runs the same build without debugging.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --target Daybloom household_tests -- /m:1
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

The [phase plan](docs/Plan.md) lists shipped work and remaining scope. See the [character guide](docs/Characters.md) for the Meshy models, UE5 A-pose references and walk import process. The [art prompts](docs/ArtPrompts.md) include the original concept gallery.

Version 7 saves use stable resident and furniture identifiers. Versions 1 through 6 load in this build. Keep a copy before saving if you plan to open the home in an older build.
