# Daybloom life simulation implementation plan

**Status** — Phases A–G have a playable implementation. The first neighborhood release supports two homes, four members per household and one visiting adult. Additional storeys, larger populations and aging remain separate extensions.

The [headless scenarios](../tests/sim/scenarios.cpp) cover the clock, household, dinner and week. Run `build-sim/Release/household_tests.exe --benchmark` for the three simulation workloads. The [Vulkan playthrough](../tests/playthrough.cpp) also exercises the new controls and renders the household and visit scenes.

The [architecture proposal](LifeSimArchitecture.md) explains the design. The original implementation sequence and review criteria below follow the [game roadmap](Plan.md). The code retains the C++20, Vulkan and headless household targets. Each job has its own source file: [time](../src/sim/clock.cpp), [building](../src/sim/building.cpp), [navigation](../src/sim/navigation.cpp), [autonomy](../src/sim/autonomy.cpp), [orders and their effects](../src/sim/actions.cpp), [object facts](../src/sim/objects.cpp), [meals](../src/sim/dinner.cpp), [saves](../src/sim/save.cpp) and [neighborhoods](../src/sim/neighborhood.cpp). Lots, careers, the roster and validity checks remain in [game.cpp](../src/game.cpp).

**First decision** — Build the smallest simulation that can run a reliable morning for four people. Keep the current catalog, controls and one-to-four adult household limit for that release. Add richer behavior and more homes once shared actions survive interruptions, edits and reloads.

## Release sequence

| Milestone | Phases | What the player can verify |
| --- | --- | --- |
| 1. A consistent household | [A](#phase-a) → [B](#phase-b) → [C](#phase-c) | Switch portraits, pause, fast-forward and reload a conversation or overnight shift. The same decisions produce the same results. |
| 2. The morning rush | [D](#phase-d) → [E](#phase-e) | Four people share a home. Two compete for the shower, someone sleeps through a repaint and the fourth leaves for work. |
| 3. Dinner for two | [F](#phase-f) | A resident cooks, shares a meal, talks while seated and remembers the evening. That experience affects a later choice. |
| 4. A week in town | [G](#phase-g) | Play two households, visit a neighbor, return to an edited home and reconcile a week of work and bills. |

The plan groups **32 reviewable steps** across seven phases. A step can take several changes. Keep the application buildable between them. The order reflects dependencies. Use the first milestone to measure delivery pace before setting dates for later work.

| Phase | Steps | Depends on | Main risk |
| --- | ---: | --- | --- |
| A. Baselines | 4 | Current build | A test that misses different outcomes after a reload |
| B. Identity | 4 | A | Orders following whichever portrait is selected |
| C. Time | 4 | B | Completing two-person actions twice or in the wrong order |
| D. Interactions | 5 | B and C | A canceled action blocking an object indefinitely |
| E. Editable lots | 4 | D | A valid edit breaking an unrelated route or household balance |
| F. Social life | 5 | D and E | Two activities fighting over a participant or applying rewards twice |
| G. Neighborhood | 6 | B–E for world data, F for the full visit | A person, shift or payment advancing twice during travel |

The first work that can proceed independently is save fixture collection alongside replay tests. After D, construction and dinner content can be prototyped separately. After E, start multi-household storage while testing household behavior in F. Keep the shared dinner and travel review in G until both paths are ready.

## Phase A

### Establish a trustworthy baseline

**Start in** [game_tests.cpp](../tests/game_tests.cpp), [playthrough.cpp](../tests/playthrough.cpp) and [CMakeLists.txt](../CMakeLists.txt). Keep the simulation tests independent of window creation, Vulkan, assets and real elapsed time.

| Step | Implementation | Pass condition |
| --- | --- | --- |
| A1. Replay a household | Add a helper for initial state, commanded resident, target, simulated timestamp, input order and checkpoints. Copy the initial state for each run. Report the first divergent field with time and actor. | Replay walking, eating and a paid shift twice. Both traces agree. Changing only the selected portrait leaves the gameplay comparison unchanged. |
| A2. Capture the chat fault | Reproduce the two update patterns below. Keep the comparison as a diagnostic until C fixes it. Record the old results in the report. | The diagnostic shows the current difference. C will turn the desired result into a required assertion. |
| A3. Freeze old saves | Collect a valid input for each version 1–8, including a successful v3 load. Add damaged, truncated and oversized inputs. Preserve original files and write round trips to temporary paths. | For each valid version, check the next meaningful action after loading. A failed load leaves the previous household intact. |
| A4. Measure cost | Time a furnished four-person day, a cramped lot with unreachable furniture and the same day with autonomy off. Record build, machine, seed and command list. Count searches, candidates, retries and allocations where available. | Produce repeatable headless timings separately from the [existing frame measurements](Verification.md). Retain these scenarios for E and G. |

**First diagnostic.** Start two adjacent adults on lot `(0, 0)` at 08:00. Disable autonomy. Set both social needs to 90. Have the default first resident chat with the second at speed 3. Start each run from an identical copy.

| Input to `Game::tick` | Current partner social at 08:15 | Required after C | Friendship gain |
| --- | ---: | ---: | ---: |
| 2 × 0.125 seconds | 99.625 | 100 | 12 |
| 4 × 0.0625 seconds | 99.8125 | 100 | 12 |

**Review A** — Run the existing suite, rerun the diagnostic, then inspect the saved fixtures without starting the renderer. There should be no gameplay or save-format changes in A.

## Phase B

### Give every resident a stable identity

**Start in** [game.hpp](../src/game.hpp), [game.cpp](../src/game.cpp), [creator.cpp](../src/creator.cpp), [live.cpp](../src/live.cpp) and [app.hpp](../src/app.hpp). Today `Game` inherits from `Resident`. Selection moves resident records and the simulation repeatedly changes selection. Remove the dependency in stages.

| Step | Implementation | Pass condition |
| --- | --- | --- |
| B1. Make the actor visible | Introduce selected-resident accessors over the current storage. Convert direct uses such as `game.person`, `game.hunger` and `game.working()` in the app and tests. Separate the creator's editable draft from Live mode reads. | Creator, portraits, follow camera, job panel, needs and queues still describe the correct person. |
| B2. Own one roster | Replace inheritance and the spare `others` array with compact records. Allocate typed `ResidentId` values. Maintain display order separately. Have `member(i)` resolve through that order during migration. | Selecting another resident moves no records. Remove the middle creator entry, add one and verify an old ID cannot select the new person. |
| B3. Address commands by ID | Pass the actor explicitly to work, cancel, navigate, socialize and autonomy functions. Replace partner indices, `socialTarget` and camera follow targets with IDs. Store mutual friendship once per canonical ID pair. Keep UI selection in the session. | Queue a joke for A with B, select C and change C's job. Only C's career changes. A still targets B. Ticking never calls `select`. |
| B4. Isolate serialization | Extract old readers and validation from `Game`. Read into a temporary candidate. Resolve old indices in original order, then restore the selected portrait as a session preference. Keep the v8 writer while all state is representable. | All A3 fixtures load and resume. Changing display order leaves RNG state, partners, money and friendship attached to their original owners. |

**Storage decision.** Begin with one contiguous collection of simulation records and a lookup from ID to storage position. Put large visual descriptions and histories behind IDs. Avoid retaining references across structural changes. Keep the four-person cap in household creation. It must never determine the ID range or the size of the world.

**Review B** — Save a household with one person walking, one working and two chatting. Cycle selection through all four, load, continue and compare against a control run without portrait changes. Accept a different UI focus. Reject a different route, partner, paycheck or random choice.

## Phase C

### Put the household on one clock

**Start in** `Game::tick`, `tickResident`, `finishUse` and `finishShift` in [game.cpp](../src/game.cpp), [main.cpp](../src/main.cpp) and [app.cpp](../src/app.cpp). Keep one simulation writer. Start by scanning the small active roster for the next event. A large event queue can wait for scheduled neighborhood work.

| Step | Implementation | Pass condition |
| --- | --- | --- |
| C1. Define simulation time | Introduce integer simulation time and `advanceTo(target)`. Convert wall time at the app boundary, carrying fractional units. Keep 0, 3, 12 and 60 game minutes per real second. Accept paused commands without advancing timers. | At speed 3, 0.25 real seconds advances exactly 15 game minutes. Menus and Build freeze time. A long headless advance can cross several midnights. |
| C2. Advance to boundaries | Find the next arrival, action end, command, shift end, autonomy wake-up or calendar event. Advance all participants to that instant before applying effects. Calculate a walk segment's end once and interpolate from its start. | Chat applies both residents' decay before the shared reward. A walk that ends partway through an update uses the remaining time exactly once. |
| C3. Settle simultaneous work | Adopt the order below. Process all due changes before publishing results. Bound catch-up work per frame, retain the unprocessed target and reschedule failed zero-duration retries. | Cancel immediately before, exactly at and immediately after completion. No action pays twice, no infinite retry occurs and no simulated time disappears. |
| C4. Report outcomes | Emit typed results carrying time, actor, action or shift ID and reason. Have the app consume them once. Replace comparisons of the selected resident's flags before and after a tick. | A worker finishes while another portrait is selected. The right person earns money, and the UI receives one notification even if several actions completed in the frame. |

**Proposed order at the same instant**

1. Account for elapsed movement, needs and work for every affected resident.
2. Finish due actions and shifts, apply their effects once, and release their claims. Resolve calendar boundaries against the new timestamp.
3. Apply player commands in submission order. Resolve eligible queued orders before autonomous choices.
4. Break any remaining equal-priority ties by stable ID and sequence number. Publish a read-only view and ordered outcomes.

With this rule a completed shift pays if cancellation arrives exactly at its end. Keep an accepted shift's start day and agreed pay with the shift so midnight cannot change its value. Test a 23:00 Illustrator shift across a save at 01:00. The starting wage is $45 per hour for eight hours. At 07:00 the household should have gained exactly $360.

**Review C · milestone 1** — Enable the A2 assertion. Repeat the chat with the initiator reversed and a save halfway through. Replay a 24-hour script at all three speeds and with irregular frame sizes. Require identical event order, action outcomes, funds and random state for the same build. Compare positions and needs within the [verification tolerances](#verification). Keep the original pause, queue and career tests passing.

## Phase D

### Give player commands and autonomy the same interaction rules

**Start in** the catalog, `benefit`, `schedule`, `navigate`, `chooseActivity` and `finishUse` in [game.cpp](../src/game.cpp). Update [catalog.cpp](../src/catalog.cpp) and [live.cpp](../src/live.cpp) as each definition moves. Convert one shower from menu to save file before converting every object.

| Step | Implementation | Pass condition |
| --- | --- | --- |
| D1. Separate type from instance | Give placed objects an `ObjectId`. Keep existing content keys such as `fridge`. Represent targets as a ground point, object and slot, or resident ID. Introduce the [new save format](#save-migration) when identity first needs to survive a reload. | Two identical fridges remain distinct after moving one. Selling one and replacing it at the same location does not redirect old orders to the replacement. |
| D2. Define usable objects | Add typed definitions for price, dimensions, available actions, local approach points, facing, pose and capacity. Define duration, eligibility, predicted benefit and completion effects per action. Expose the available actions and unavailable reasons to the UI. | The shower offers a 15-minute wash that restores hygiene to 100. Add a nap beside full sleep using the existing bed and pose. Both player and AI discover it. |
| D3. Run one action lifecycle | Add `ActionId`, source, actor, target, phase and deadline. Queue intent without claiming resources. On start, validate, claim, find a route, check arrival, perform, settle and release. Give cancellation and failure one cleanup path. | A blocked shower offers no benefit. Cancel during approach or use, then start another resident immediately. Reload at each stage and compare the result. |
| D4. Reserve participants and slots | Claim all required resources together or none. Associate claims with actions. Use a shared action for chat or joke, with one participant list and one completion. A partner leaving for work ends the conversation for both. | Two residents cannot use one shower. Three people cannot start two exclusive chats with the same listener. An interrupted chat gives no friendship points. |
| D5. Move autonomy onto the same rules | Filter unavailable actions, score expected benefit against travel and traits, then attempt routes in rank order. Preserve Off, Basic and Intelligent modes, six queued player orders, the current eight ranked route attempts and per-resident random streams. | A player order supersedes an autonomous activity. A second player order queues. A failed attempt releases claims and backs off. Equal seeds produce equal choices after loading. |

**What to persist and what to derive**

| Example | Persist | Recompute when needed |
| --- | --- | --- |
| Shower | Instance ID, definition key, lot, transform and finish where applicable | World-space slot and pose from the local definition |
| Wash in progress | Unique action, actor, target slot, phase, remaining time and any committed effects | Reservation lookup, progress label and animation blend |
| Chat in progress | One action with initiator, partner, timing and effect state | Each participant's UI entry and facing |
| Autonomous search | Decision deadline, RNG state and the action actually chosen | Candidate lists, scores and path search scratch space |

**Review D** — Run a two-person contest for one object. The first resident gets the shower. The second tries another valid activity. Cancel the first en route, order the second to wash, save halfway and reload. Only the second resident reaches 100 hygiene. After completion the shower has no owner. Repeat with a blocked entrance and with a manual order interrupting the AI.

## Phase E

### Make the home respond safely to edits

**Start in** [layout.hpp](../src/layout.hpp), [layout.cpp](../src/layout.cpp), `Game::commit`, `restore`, `reconcile` and `findRoute`. Homes always use world coordinates. Tile-based saves are converted on load. Details such as an old arbitrary rotation must survive a new editor session.

| Step | Implementation | Pass condition |
| --- | --- | --- |
| E1. Unify preview and commit | Return an evaluated edit with base lot revision, changed objects, affected bounds, cost and reason. Revalidate occupancy, money and revision on commit. Apply layout and cost together. Preserve the existing history limit and cost-delta accounting. | A stale preview cannot charge funds. A shared wall costs the same in preview and commit. Editing, getting paid and undoing preserves the paycheck. |
| E2. Limit invalidation | Replace blanket action resets with the rules below. Track which objects and route segments an edit may affect. Apply the same logic to move, delete, undo and redo. | A visual edit leaves all orders intact. A sold object no longer owns any slot. Undo restores geometry without reviving a canceled reward. |
| E3. Validate movement | Preserve exact current positions and the quarter-metre search. Recheck affected walk segments against doors, pools, rotated furniture and curved walls. Start with simple bounds checks. Add indexed queries or reusable path buffers only if A4 identifies a bottleneck. | A newly blocked resident reroutes or stops on valid ground. No path cuts a corner through a wall or pool. A nearby unaffected walk continues from its current position. |
| E4. Share physical anchors | Use [measurements.hpp](../src/measurements.hpp) and slot transforms for picking, approach, facing, contact and pose. Give [scene.cpp](../src/scene.cpp) and [resident.cpp](../src/resident.cpp) the same action phase. Make the renderer a read-only consumer. | Both residents sit on the same seat, lie on a rotated mattress and stand on the shower tray. Speed changes and interrupted animations never duplicate gameplay effects. |

**Proposed edit rules**

| Committed edit | Running action | Queued intent |
| --- | --- | --- |
| Paint a wall or change a finish | Keep it | Keep it |
| Move the target while walking | Recalculate the approach and route. Release the claim if unreachable. | Keep the ID and resolve its new position when starting. |
| Move an object during use | Interrupt safely and release the slot before applying the move. | Keep the ID if the object still exists. |
| Sell the target | Interrupt and release. Reject placement that would trap a resident. | Remove orders for that ID and explain why. |
| Add a wall across a path | Check the remaining path and reroute if possible. | Validate reachability at start. |
| Reject a preview | Leave all simulation state unchanged. | Leave all orders intact. |

**Review E · milestone 2** — Create a four-person household in a furnished home. Have two residents compete for the shower, one sleep and one work. Pause in Build, repaint the bedroom, change the bathroom route and undo the route change. Resume, cancel one order, save during the wash and reload at high speed. Check the sleeper's queue, the reachable shower, the completed wash and the worker's paycheck. Capture the same scene in the Vulkan playthrough and compare against the headless outcomes.

## Phase F

### Turn dinner into a social routine

**Depends on** stable action IDs, shared seating geometry and the clock. This is the first feature expansion. Add one complete example of each new rule before widening the catalog.

| Step | Implementation | Pass condition |
| --- | --- | --- |
| F1. Cook one recipe | Define one recipe with a preparation surface, cost, servings, cooking duration and skill award. Use the existing quick meal as a fallback. Commit ingredients or cost once when preparation starts. Create servings and award practice once when cooking finishes. | Cancel before preparation and spend nothing. Cancel after preparation and get no completed meal. Reload one instant before completion and receive one batch and one skill award. |
| F2. Serve two residents | Give the meal an ID and available portions. Associate chairs with reachable table seats. Claim one portion and seat per diner. Consume the portion at a defined handoff. | Two diners take two portions from a batch of two. A third cannot claim one. Cancel before handoff and recover the reservation. No extra serving appears after reload. |
| F3. Allow one compatible overlap | Let seated eating and conversation run together. Keep their timers and effects independent. A conversation owns attention and both participants. Eating owns a portion and seat. Disallow other overlaps until specified. | A diner leaves early for work. The chat ends once without a reward. The other person finishes eating. No seat or participant remains reserved after departure. |
| F4. Remember the evening | Preserve mutual friendship. Add a time-limited mood effect and a bounded personal memory keyed by source event, person and time. Define expiry, stacking and which outcomes create memories. | A good dinner changes mood once. Mood expires at the same simulated time after reload. The memory can outlast the mood. Interrupted dinners never create a success memory. |
| F5. Make choices explainable | Use one personal goal, a recipe unlock and a recent shared meal to influence utility scoring. Show the winning choice, strongest alternative, relevant needs, travel cost and a failed eligibility reason in a developer view. | With identical needs and seed, the memory can affect the next invitation. Acute hunger still wins over optional company. Opening the view consumes no random numbers. |

**Review F · milestone 3** — Run dinner twice from one checkpoint. In the first run, let both residents finish. In the second, send one to work halfway through. Compare the skill award, portions, reservations, relationship change, mood expiry and next decision. Show the player why the two evenings ended differently.

## Phase G

### Keep a neighborhood alive across visits

**Start with** two owned homes in one existing world, one active lot and a common calendar. A resident belongs to a household, has one current location and is advanced by one simulation owner. A visit changes only location. A move changes household membership in a separate transaction.

| Step | Implementation | Pass condition |
| --- | --- | --- |
| G1. Persist two homes | Separate world definitions from owned lot state. Add household and lot IDs, home ownership, independent household balances and a location per resident. Import an old save as one household on its original lot. | Switch homes, edit each and reload. The layouts, finances and family members stay with the correct owners. |
| G2. Separate visitors from household members | Replace assumptions about four visible people in [scene.hpp](../src/scene.hpp), model selection, picking and portrait UI. Draw people on the lot by ID. Show controllable household members separately from guests. | Four residents and a visitor have the right appearance and social targets. The visitor has no access to the host's household controls. |
| G3. Schedule commitments | Give a shift, bill or agreed visit a unique occurrence ID, due time, owner, amount where relevant and settlement state. Preserve player control over starting shifts. Add an opt-in routine before introducing automatic attendance. | Starting one shift twice fails. Leaving early pays nothing. A completed shift settles once even after midnight. A paid bill never repeats after load. |
| G4. Travel between homes | Validate the destination and an arrival point first. Settle both lots to the same time, release physical claims, record a travel interval and transfer each visitor once. Keep active work commitments. Retain the source if departure fails. | Save during travel and during a visit. Resume with exactly one copy of each person. A failed arrival recovers to a valid point without dropping possessions, money or relationships. |
| G5. Advance background households | Record the local last-updated time. Process scheduled events chronologically, integrate needs over elapsed intervals and use simple routines in unloaded homes. Skip mesh updates, detailed walking and object searches. Catch up once before activation. | A day away and a day on the active lot settle the same commitments. Background residents arrive with valid needs and locations. An inactive home performs zero detailed path searches. |
| G6. Verify a week and recover safely | Run the week below uninterrupted, with checkpoint reloads and with extra lot switches. Add a recoverable previous save, bounded section reads and a clear error when a candidate cannot be opened. | All three runs agree on finances, membership, settlements and home edits. A damaged newest save leaves a usable previous save. |

### Seven-day acceptance scenario

Use a controlled test world. Both households start with **$1,000 after moving in**. Disable incidental spending and optional shifts. The $20 recipe and $100 weekly bill are test values. The plant and starting wages use the existing catalog and careers.

| Day | Actions | Checkpoint |
| --- | --- | --- |
| 1 | Household A buys a $45 plant. Switch to B and return. | A owns the plant and has $955. B still has $1,000. |
| 2 | An adult in A starts an eight-hour Illustrator shift at 23:00. | One active shift. No pay yet. |
| 3 | Save at 01:00. Switch to B, advance to 07:00 and return to A. | A receives one $360 payment. Its balance is $1,315. |
| 4 | A resident visits B. Save on the journey. B cooks a $20 shared meal. | B pays for the meal and has $980. The guest still belongs to A. |
| 5 | Save during the visit. Return home. A member of B completes one four-hour Barista shift. | B gains $128 and has $1,108. A's plant is still present. |
| 6 | Switch homes twice, reload and check both relationship views. | One friendship record, one home per household and one location per resident. No extra pay. |
| 7 | Charge each household one $100 bill. Save immediately before and after the charges. | **A ends at $1,215. B ends at $1,008.** Exactly two shifts and two bills have settled. |

**Review G · milestone 4** — Repeat the week with one household left unloaded for longer periods where the script permits. Require the same agreed outcomes. Do not compare exact background walking paths. Review travel, visit and recovery through the actual game after the headless checks pass.

## Proposed source boundaries

Introduce files only when the corresponding logic is extracted. Keep one `household` library and the current `Game` entry points as thin adapters until the app and tests stop depending on them. Avoid maintaining two mutable copies of the same world.

| Proposed location | Responsibility | First introduced |
| --- | --- | --- |
| `tests/sim/` and `tests/fixtures/saves/` | Scenario runner, state comparison, imported saves and reproducible benchmark scenes | A |
| `src/sim/roster.*` | IDs, resident storage and membership lookup | B |
| `src/sim/save.*` | Version readers, migrations, validation and safe publication | B |
| `src/sim/world.*` and `clock.*` | Authoritative state, command processing, time advancement and event order | C |
| `src/sim/definitions.*` | Immutable object and action definitions and validation | D |
| `src/sim/interactions.*` and `autonomy.*` | Queues, claims, effects, scoring and decision diagnostics | D |
| `src/sim/lot.*` and `navigation.*` | Lot edits, spatial revisions, shared queries and walk requests | E |
| `src/sim/relationships.*` and `progression.*` | Social history, moods, experience and personal goals | F |
| `src/sim/neighborhood.*` and `calendar.*` | Transfers, household schedules, background updates and financial settlements | G |

**Data flow.** Input resolves the actor and target IDs when the player clicks. The simulation validates the command, updates authoritative state and publishes an ordered result. The HUD, sound, camera and character animation consume the result or a read-only view. UI code can ask whether a command is available without spending money, reserving a slot or advancing a random stream.

**Optimization policy.** Measure before moving resident fields into parallel arrays. If need decay dominates, batch the six needs and their modifiers. If routing dominates, reuse search storage and index obstacles by affected area. If idle decisions dominate, schedule decision wake-ups and filter object candidates. Compare each change with A4 and replay its scenario before keeping it. Defer worker threads until there is an isolated measured task with reproducible results.

## Save migration

Treat each format change as part of the phase that needs it. Test it before making the new writer the default.

| When | Durable state | Migration and recovery rule |
| --- | --- | --- |
| A–B | Existing versions 1–8 | Preserve pre-v8 random seeding by original world, lot and slot. Preserve v8 random streams. Resolve old partner indices, friendship rows and selection before changing order. |
| First incompatible change in B, C or D | Stable IDs, next unused IDs, clock precision, deadlines and action state as applicable | Use the next schema version when the v8 writer would lose information. Derive old IDs deterministically in saved order. Preserve old approach-cell inference for v1–2 and legacy angled geometry. |
| D–E | Action phases, object IDs, slot references, routes, queued intent and committed effects | Resolve legacy active targets by anchor. Resolve queued clicks by object hit or walk point. Rebuild claims from running actions and reject conflicting ownership. Preserve IDs across moves and undo. Never give a deleted ID to a new purchase. |
| F | Serving counts, transfers, skill grants, relationship history and mood expiry | Default old saves to no new memories or awards. Resume partially completed actions without replaying earlier costs or effects. |
| G | Lots, households, membership, travel, schedules and settled occurrences | Replace the single-home size assumption with total and per-section limits. Validate references, balances and unique ownership across sections before publishing. |

Keep the original file until the replacement has been written to a temporary path and validated. Retain a recoverable prior copy when upgrading. Keep camera state, undo history, menu state, search caches and GPU resources outside the simulation save. A failed load can report an error but cannot replace the current game.

## Verification

**Run after each simulation change** from the repository root.

```powershell
cmake -S . -B build-sim -A x64 -DDAYBLOOM_GAME=OFF -DBUILD_TESTING=ON
cmake --build build-sim --config Release --target household_tests -- /m:1
ctest --test-dir build-sim -C Release --output-on-failure
```

Register new simulation scenarios with CTest in a headless build. If separate test executables are added, include them in the build command. For presentation changes also run the [full build, scale tests and hidden playthrough](../README.md#build-from-source). Use a dedicated test save directory.

| Check | Proposed acceptance rule |
| --- | --- |
| State equivalence | Same build, seed and commands. Compare IDs, event order, money, commitments, action outcomes and RNG state exactly after ID migration. Begin with absolute tolerances of 0.001 need points and 0.001 m for positions. Investigate systematic drift. |
| Save continuation | Each important scenario has an uninterrupted run and a reload at the most sensitive instant. Compare subsequent choices and effects as well as the state immediately after load. |
| Failure handling | Check unreachable targets, duplicate IDs, impossible claims, missing definitions, stale edits and interrupted writes. Report the first bad record or rejected action. No partial mutation. |
| Performance | For each A4 scene, warm up once and measure at least five runs on the same machine and build type. Compare median time per simulated day, 95th-percentile update time, peak memory and path searches. Investigate a repeatable regression above 10% before widening scope. |
| Presentation | Check portrait identity, picking, poses, notifications and Build mode on both character models. Preserve the existing scale and playthrough coverage. |

The tolerances and performance threshold are starting review criteria. A4 establishes measured costs. They are not claims about current performance.

## Work to schedule separately

| Earliest starting point | Extension | First complete demonstration |
| --- | --- | --- |
| After E | Additional storeys and stairs | Add a floor ID to spatial records and validate stair landings. Walk upstairs, save on the way, sleep and come down. Load a single-storey home on the ground floor. |
| After F | More personality and career depth | Use one learned recipe, one preference and one work goal to change a resident's next day. Show the player which goal or trait mattered. |
| After G | Family history and aging | Store family ties independently of residence. Move an adult out, celebrate a scheduled birthday during a visit and verify one age transition after reload. |
| After G | Larger populations and release features | Increase active and background populations in measured steps. Test multiple save slots, recovery, scalable UI and a clean offline install. |

**Original starting point** — Start with A1 and A2 in the headless test suite. Deliver the repeatable chat comparison, an unchanged playable build and a command that reproduces the difference. Keep the roster refactor in B separate from this first review.
