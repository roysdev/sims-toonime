---
name: daybloom-history
description: Reconcile Daybloom Codex and Claude Code project chats with the current Git branch, document decisions and preserve original assets for a requested chronological commit series.
---

# Daybloom project history

1. Record the branch, HEAD, upstream, staged and unstaged paths, worktrees and stashes. Distinguish unpublished commits from work missing on this branch.
2. Scope Codex history, including archived threads, and Claude Code records to this repository. Order by chat start in Pacific time. Page through later turns of older chats and compare the actual changes with Git. Claude Code may append routing metadata long after the last project action. Use timestamped messages, edits and results to identify new work. A single commit may cover several chats, and one chat may span several commits.
3. Extend [the log](../../../docs/Changes.md) with the original commit IDs, decisions, player controls, checks and remaining limits. Keep transcripts, personal paths and temporary logs out of commits. Use [the asset guide](../../../large_assets/README.md) to locate originals. Look for original outputs linked from the chat even when a later screenshot has the same name. Compare file hashes, preserve the actual PNG or JPEG encoding, and index distinct [historical views](../../../large_assets/authoring/reviews/README.md) separately from production art. Leave ordinary test output in the build folder.
4. Update affected project skills after documenting the behavior. For a requested commit series, preserve existing history and stage only attributable changes, oldest first. Keep each intermediate revision usable. Record shared or previously committed work without replaying the code. If only images were missing, commit the recovered files and their index entry together. Skip chats with no remaining changes. Claude Code reads these shared skills through the links in `.claude/skills`.
5. Check staged paths and whitespace before each commit. Run the [affected tests](../../../docs/Verification.md), compare against a baseline and inspect the final range and clean status. Report unverified work and the local versus published state.
