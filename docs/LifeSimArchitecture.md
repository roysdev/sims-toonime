# Daybloom life simulation architecture

This document records the original design. The [implementation plan](LifeSimImplementation.md) identifies the systems that shipped in phases A–G. The proposed module names below describe responsibilities. The current [clock](../src/sim/clock.cpp) and [neighborhood](../src/sim/neighborhood.cpp) run on the headless household library.

**Proposal for the C++20 game.** Keep the existing headless `household` library and build specialized systems around a shared clock, persistent identities and interactions. Defer EnTT and a general-purpose ECS. The difficult rules here concern who can use an object, how people affect one another and what happens while a household is away. Give those rules explicit owners. The [game roadmap](Plan.md) and [visual roadmap](VisualOverhaul.md) can continue alongside this work.

**First playable goal** — Two housemates get ready for work. Both want the same bathroom. One changes plans, the other finishes a shower, and a player can interrupt either resident. Repainting a wall leaves their plans intact. Saving and resuming at high speed produces the same outcome as uninterrupted play.

**Longer-term goal** — Play a week across two households. Visit a friend, have dinner together, come back to the home you built, and see how work, friendships and household finances changed while you were away.

## Delivery order

| Step | Change | Evidence that it works |
| --- | --- | --- |
| A. Record current behavior | Capture old saves, repeatable commands and simulation timings. Add the conversation case below. | Existing tests pass. A separate comparison reproduces the timing difference. |
| B. Separate residents from selection | Give each resident a stable ID. Move resident state out of the `Game` base class. Pass an actor to each operation. | Switching portraits during a walk, shift or conversation changes only the view. Save and reload with a different resident selected. |
| C. Advance one timeline | Advance everyone to the same event boundary. Deliver ordered results to the app. | The conversation comparison now passes. Splitting a day into different updates changes neither event order nor pay. |
| D. Unify interactions | Convert the shower, bed and chat first. Add object identities, reservable slots and shared definitions for player and AI. | Two residents contest a shower. Cancel the winner mid-route, retry with the other, save mid-use and resume. Only the finisher gets the benefit. |
| E. Connect construction and navigation | Track affected objects and routes per edit. Share placement and interaction geometry. | Repainting preserves sleep and queued orders. Moving an occupied bed interrupts its user safely. Undo after payday preserves wages. |
| F. Deepen household life | Introduce shared meals, compatible simultaneous actions, relationship history and a small set of lasting motivations. | Friends eat and chat together. One leaves early. The other can finish eating, and the interrupted chat grants no completion reward. |
| G. Simulate the neighborhood | Persist multiple homes, transfer residents between lots and schedule background activity. | Two households complete the week above, including an overnight shift and a reload during a visit. Each shift pays once. |

Ship A–E with the current one-to-four adult household limit. F and G are feature milestones. Expand population only once there is a measured cost per active and background resident.

## Original conversation timing problem

Before phase C, `Game::tick` advanced each resident through a whole update in sequence. Finishing a chat increased both participants' social need. The partner could then lose social need for time that elapsed **before** the reward.

The following results came from a headless check with two adjacent adults on lot `(0, 0)`, autonomy off, both social needs at 90, resident 0 starting a chat with resident 1, and speed set to 3. Run each row from a copy of that same starting state.

| Elapsed real time | Game time at end | Initiator social | Partner social | Friendship |
| --- | --- | ---: | ---: | ---: |
| 2 updates × 0.125 s | 08:15 | 100 | 99.625 | 12 |
| 4 updates × 0.0625 s | 08:15 | 100 | 99.8125 | 12 |

Phase C fixed this by advancing everyone to the same boundary before applying the reward. The [conversation test](../tests/sim/scenarios.cpp) now checks partner social at 100 and friendship at 12 with both update patterns. Keep the reversed initiator and interrupted conversation cases when changing the clock.

## Where the state lives

Keep [`Game`](../src/game.hpp) as a small compatibility layer during migration. The [CMake target](../CMakeLists.txt) already builds without the renderer. Keep that dependency boundary and introduce modules inside it as responsibilities move.

| Proposed owner | Owns | Boundary |
| --- | --- | --- |
| `App` and session | Selected resident ID, camera, dialogs, tool preview, presentation preferences | Submits commands with explicit actors. Reads views and consumes notifications. |
| `SimulationWorld` | Clock, ID allocation, household and lot records, system execution order | Single writer. Accepts timestamped commands. Exposes read-only queries. |
| `Residents` and `Relationships` | Identity, needs, traits, skills, routines, location, random state and social ties | Households hold member IDs and shared finances. Visiting a lot does not change membership. |
| `Interactions` | Player queues, autonomous choices, running actions, participants and reservations | Requests paths and applies effects at defined points. Reports why an action failed. |
| `Lot` and `Navigation` | Authored layout, object instances, walkable space, doors and approach points | Build edits change the layout. Spatial indexes and paths can be revalidated against a revision. |
| `Definitions` | Object types, possible actions, need effects, prices and timing | Immutable, validated content shared by menus, AI, simulation and presentation. |
| `SaveGame` | Version readers, migrations, validation and durable writes | Constructs a candidate world and publishes it only after validation succeeds. |

Use typed `ResidentId`, `HouseholdId`, `LotId`, `ObjectId` and `ActionId` as each becomes necessary. A catalog key such as `fridge` identifies a type. Two fridges on the same lot need separate instance IDs. Moving one preserves its ID. Selling it and buying another at the same position creates a new ID.

Start with compact resident records and an ID lookup. Keep appearance, long histories and large queues out of frequent need updates. Move needs into a structure of arrays if profiling shows a benefit from updating them in batches. Store mutual friendship once under `(lowerId, higherId)`, with separate directional values when feelings can differ. Keep kinship independent of friendship and shared housing.

## How time and commands work

1. The app translates elapsed time into a requested simulation time. Preserve pause, Build mode, dialogs and the current 3, 12 and 60 simulated minutes per real second. A headless test can advance directly to a target time.
2. Find the earliest relevant boundary across residents, such as arrival, action completion, a shift ending, a scheduled decision or the next player command. Advance movement and continuous decay for everyone to that instant. Use a common integer time unit with fractional input carried forward.
3. Settle completions and release claims. Apply player commands in submission order. Start eligible queued actions, then resolve autonomous choices. Break remaining ties by stable ID and sequence. With this rule, a cancellation exactly at completion arrives after the reward.
4. Repeat until the target time. Bound work per rendered frame and carry any backlog forward. Detect failed actions that repeatedly reschedule at the same instant and give them a retry delay.
5. Publish results such as `ShiftPaid`, `ActionInterrupted` and `FriendshipChanged` with IDs and time. Replace the focused-resident flag comparisons in [app.cpp](../src/app.cpp). Paying an unselected worker must still generate one notification.

Keep per-resident random streams. AI considers a new choice when idle, a need becomes urgent or a relevant action fails. Preserve Off, Basic and Intelligent modes, player priority, six queued orders and the existing cap of eight ranked path attempts initially. Let the renderer interpolate motion independently. Animation playback never decides whether someone got paid or finished eating.

## Make interactions the unit of gameplay

Today a `Tool` value helps identify build tools, furniture and resident activities. Labels, benefits and completion effects are spread across [game.cpp](../src/game.cpp), [live.cpp](../src/live.cpp) and [catalog.cpp](../src/catalog.cpp). Separate them gradually, starting with typed C++ tables.

| Example | Definition or runtime data |
| --- | --- |
| Shower definition | Price, physical dimensions, one usable slot, local approach point, facing and pose anchor |
| Take a shower | Requires an available slot and reachable approach. Runs for 15 game minutes. Sets hygiene to 100 at completion. |
| Current action | Actor, specific shower ID and slot, source of order, phase, remaining time and unique action ID |
| Presentation | Name, icon, pose cue and progress derived from the current action |

**One path for player orders and AI.** Check eligibility, estimate benefit and travel cost, reserve the required slots together, route to them, verify on arrival, perform the action, commit effects once and release claims. A queued order reserves nothing until it starts. Recheck availability then. Failed routing, cancellation, starting work and removal of the target all release claims. Report a reason such as “in use” or “no reachable side.”

**A small content test.** Add a short nap alongside full sleep on the same bed. The menu and AI should discover it from its definition. Both use the same bed slot and pose, with different duration and energy effects. Keep unusual behavior in named C++ handlers. Consider editable data files once the definitions have proven useful across several objects.

**A stronger gameplay test.** Build dinner for two in stages. A meal has servings, a table has separate seats and a conversation has participants. Eating uses a seat and hands, while talking uses attention. Give only these activities explicit permission to overlap at first. A shared conversation owns one outcome for both participants. Add a time-limited mood effect for a good dinner, a memory tied to the other resident and a preference to dine together again. Show the reasons behind an autonomous choice in a debug view. This tests personality and social continuity before adding many traits, skills or age groups.

**Longer progression.** Use cooking as the first skill. Award practice at a defined action milestone, unlock a recipe and let a personal goal influence future choices. A repeat load must never grant the same practice twice. Once the neighborhood clock works, add birthdays as scheduled transitions. Check that moving out preserves family ties, a birthday changes eligible activities and an unloaded household ages only once.

## Keep homes editable during play

- Use the same evaluator for preview, price and commit in [layout.cpp](../src/layout.cpp) and [game.cpp](../src/game.cpp). Return the proposed change, affected IDs and area, cost and base lot revision. Recheck the revision, funds and occupancy before applying it. Preserve the current cost-delta approach to undo.
- Replace blanket `resetActions()` calls with targeted checks. Paint changes visuals only. A moved object invalidates its old approach. A new wall can block paths to several unrelated objects. Replan affected walks or interrupt with a reason. Apply the same checks on undo and redo.
- Share local slot transforms across pathfinding, picking, [activity effects](../src/scene.cpp) and [resident poses](../src/resident.cpp). Residents walk with one A* search over quarter-metre cells. Test diagonal beds, curved walls, doorways and pools.
- After E, storeys can proceed independently of social features. Add a floor ID to spatial records and stair connections between validated landings. Walk upstairs to bed, save on the way, resume and return downstairs. Old homes default to the ground floor.

## Grow from a household to a neighborhood

Start with one fully simulated lot. Give every resident one current location, a separate home household and one owner responsible for advancing their time.

| Where the resident is | Work to perform |
| --- | --- |
| Active lot, including visitors | Routes, reservations, interactions, needs and full autonomy |
| Away at work or traveling | Scheduled departure and arrival, elapsed need changes and agreed outcomes |
| Unloaded home | Scheduled routines, finances and bounded need changes. Skip walking, poses and per-object searches. |

Before a transfer, settle the source up to the transfer time, release physical claims and record any continuing commitments. Advance the destination to that same time, then transfer ownership once. Use a durable occurrence ID for each shift or bill and record settlement alongside the balance change. Test travel across midnight, saving just before payday, loading twice from the same checkpoint and returning to a remodeled home. Require identical money and schedule outcomes across levels of detail. Background residents may take different routes.

## Save compatibility and verification

Keep writing version 8 while the state can round-trip faithfully. Introduce a new version as soon as persistent IDs or action state would otherwise be lost. Preserve the existing temporary-file write and validation before replacing live state.

1. Freeze valid fixtures for versions 1–8. Add a successful version 3 example alongside the rejection cases in [game_tests.cpp](../tests/game_tests.cpp). Keep version 8 fixtures after updating the current writer assertion.
2. Run the original version readers before assigning IDs in resident and object order. Keep the version 1–2 approach-cell lookup and pre-8 random seeding. Resolve selection, partners and friendships. Active object targets use anchors. Queued clicks may hit another part of an object or open ground. Preserve coordinates, rotations, autonomy defaults, saved random state and in-progress shifts.
3. Save committed action phases, remaining times, routes, queues, future obligations and the next unused IDs. Reconstruct reservation indexes from active actions and reject conflicting claims. Rebuild derived spatial caches. Reject malformed or oversized records without changing the current game.
4. Replay the same timestamped commands with different frame sizes and a save halfway through. Compare action outcomes, event order, friendships, funds and random state exactly on the same build. Compare positions and need values with explicit tolerances. Keep camera, notification history and selected portrait out of the gameplay comparison.

Run the simulation suite independently of Vulkan.

```powershell
cmake -S . -B build-sim -A x64 -DDAYBLOOM_GAME=OFF -DBUILD_TESTING=ON
cmake --build build-sim --config Release --target household_tests -- /m:1
ctest --test-dir build-sim -C Release --output-on-failure
```

Also run the [scale tests](../tests/scale_tests.cpp) and [Vulkan playthrough](../tests/playthrough.cpp) when presentation, picking or poses change. The [existing frame measurements](Verification.md) include rendering. Track simulation cost separately with a furnished four-resident day, a crowded room with unreachable items and eventually a week across two households. Record time per simulated day, 95th-percentile update cost, path searches, failed reservations and memory. Let those results guide spatial indexes, layout changes or parallel work.

## First three changes to review

1. **Tests only.** Add the conversation comparison, save fixtures and replay helper. Keep the known discrepancy visible until the timeline fix.
2. **Roster only.** Replace `Game : public Resident` with owned resident records. Migrate direct fields to explicit actor access, keep index adapters for the UI and version 8 reader, and stop moving records on selection.
3. **Clock only.** Advance all residents to shared boundaries and settle conversations once. Require both chat runs to end at 100, and repeat the existing overnight shift, fast-forward, autonomy and load tests before changing interaction content.
