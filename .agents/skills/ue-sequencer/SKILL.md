---
name: ue-sequencer
description: "Author or validate local cinematic Level Sequence integration with existing GCFSM/HFSM for NEXTGENONE prologue and multiplayer."
---

# ue-sequencer

Follow AGENTS.md and Docs/WorkingAgreement.md. This skill describes a method; it does not grant authorization or override task scope. Paths and commands below assume the repository root.

Read Docs/Architecture/ScenarioFlow.md, existing HFSM state/component and input ownership. PR #38 (feature/local-cinematic-state) is draft, not merged or built as of this writing. Review its LocalCinematicState.md and source on that branch only if relevant. Draft supports Sequence and one local CinematicCamera binding, Finished/Skipped/Failed; no stock multi-camera cuts, no split-screen. One local controller per world, no replicated playback or global pause; local-only cosmetic scene bindings, not authoritative replicated Pawn/world actors.
Use ue to discover Sequencer tools only on the correct editor; do not author an alternative framework. First make a minimal temporary test sequence, validate normal completion/skip/failure, death/re-entry/travel cleanup and camera/input/HUD restore. Test two actual PIE clients and listen-host; A's cutscene and skip must not stop or change B's own camera/play. Dedicated creates no cinematic. Do not claim arbitrary assets are isolated or draft ready before UBT/UHT/PIE.
