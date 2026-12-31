---
name: ue-project-context
description: "Orient in NEXTGENONE, identify current milestones, task ownership, constraints and the next bounded experiment before changing project code or assets."
---

# ue-project-context

Follow AGENTS.md and Docs/WorkingAgreement.md. This skill describes a method; it does not grant authorization or override task scope. Paths and commands below assume the repository root.

Read AGENTS.md, Docs/WorkingAgreement.md, Docs/ProjectMap.md and relevant architecture file. Then read Docs/Plans/VerticalSlice_ExecPlan.md and Docs/Plans/ExperimentPipeline.md only where relevant.
1. Record branch/commit and git status; use python ng.py status if appropriate on Windows. Do not equate public main with unsaved local edits.
2. Identify one observable player-facing goal, owning subsystem, current implementation, acceptance check and allowed files. Check current cards and other agents' changes before editing.
3. Give short options and estimated risk for substantial decisions; keep active tasks small and nonoverlapping. Integrate mechanics only after technical checks and owner playtest.
Report completed evidence, blockers and next action; never invent completion. No automatic branch switching, cleanup or PR.
