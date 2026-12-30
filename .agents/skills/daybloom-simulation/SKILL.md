---
name: daybloom-simulation
description: Change Daybloom household rules, navigation, construction, resident AI, social interactions, careers or save formats, and check replay and migration behavior.
---

# Daybloom simulation

Work from the repository root. Read the current module list in [LifeSimImplementation](../../../docs/LifeSimImplementation.md) before using the older architecture proposal. Keep the specialized C++20 `household` target headless. Put a rule in the system that owns the state. Introduce more infrastructure only when a scenario needs it.

## Trace the action

- Follow the actor's ID from the caller to the result. Portrait selection can change while a resident walks, visits or works. Direct the message back to the caller. Identify objects and actions by ID across moves, edits and reloads.
- Look up price, physical size, reserved tiles, save key, offers and effects together in `src/sim/objects.cpp`. Exercise both a player order and an AI choice. Preserve the three AI modes and the first manual order's priority.
- In `src/sim/clock.cpp`, advance all residents to a shared boundary before applying rewards. Use the constants in `src/sim/rules.hpp`. Check simultaneous completions, cancellation, selection changes and a reload mid-action. The conversation test expects partner social 100 and friendship 12 under both frame schedules.
- A shared dinner needs two chairs at one table, the same batch and eight minutes of overlap. Use `dinnerForTwo` in [the scenarios](../../../tests/sim/scenarios.cpp) to compare two branches of the same mid-meal save. Sending one diner to work early leaves the other fed with no friendship reward. Finishing together gives 12 friendship and a memory that outlasts the mood boost. For visits, check the host, guest and home finances across travel, a scheduled shift and a weekly bill.

## Trace the edit

Use metres in saved layouts and convert old tiles on load. Compare the quote against the applied result, then undo and redo. A quote cannot spend funds. Invalidate a preview with another edit and check that applying the stale preview leaves funds untouched. Keep grid reservations separate from oriented wall clearance. Check a rotated item, tree trunk, shared run and blocked first click. Verify that repainting preserves a valid action and removing a target releases it. For starter changes, compare both packages with the [cottage plan](../../../docs/Places.md). Measure relative to the rear left corner. Count only openings inside the floor plan, excluding the window symbol in the legend.

Check the quarter-metre links and connected areas in `src/sim/navigation.cpp` after a geometry change. Try a sealed fridge, add a door and retry. Compare the remaining route across a corner save. Preserve old rotations, a single tree refund, and the previous readable save on failure.

## Verify

Run these from a Visual Studio x64 checkout. A build configured with `DAYBLOOM_GAME=OFF` runs without Vulkan.

```powershell
cmake -S . -B build-sim -A x64 -DDAYBLOOM_GAME=OFF
cmake --build build-sim --config Release --target household_tests -- /m:1
ctest --test-dir build-sim -C Release --output-on-failure
```

For cost changes, compare `build-sim/Release/household_tests.exe --benchmark` before and after. For migration changes use the fixtures under `tests/fixtures/saves` and temporary round trips. Check both the household and town readers. For controls, visible poses or scale, also run the [installed playthrough](../../../docs/Verification.md).
