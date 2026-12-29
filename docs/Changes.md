# Daybloom development log

This log covers changes missing from the [phase 14 build](Verification.md) at `629063b`. Entries use each chat’s start time in Pacific time. The VS Code session began before phase 14.

## December 27, 2026

### 03:10 · Codex · Debugging in VS Code

The [launch configuration](../.vscode/launch.json) runs the [CMake tasks](../.vscode/tasks.json) before starting the x64 Debug executable. Open the repository folder in VS Code, select **Daybloom (Debug x64)** and press **F5**. Use **Ctrl+F5** to launch without attaching the debugger.

### 05:51 · Codex · Restore Flor and Elio’s faces

The original skinned heads and hair now remain attached in Create, portraits and Live. Jaw and hair changes deform the existing mesh. The [resident guide](Characters.md) explains the shared color masks, fallback models and limits of painted eyes and mouths. Compare a custom resident in all three views after changing hair color.
