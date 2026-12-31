---
name: ue-check-env
description: "Check NEXTGENONE local Unreal development environment, editor connection, build readiness or missing tools before a build, test, cook or editor session."
---

# ue-check-env

Follow AGENTS.md and Docs/WorkingAgreement.md. This skill describes a method; it does not grant authorization or override task scope. Paths and commands below assume the repository root.

Use repository root, not guessed paths. Verify git status, HEAD, EngineAssociation in NEXTGENONE.uproject, actual Win64 engine install (5.9 expected), Git LFS availability and Python/PowerShell as applicable. Read the actual engine path before running any scripts.
Run python ng.py status on the intended Windows checkout; it reports branch, commit, changes, editor window, scene, dirty maps, PIE and MCP error. Confirm intended project and available task access. If the editor is closed, no MCP result is expected; if another project is open, stop.
Report READY / BLOCKED / NOT CHECKED for each prerequisite. No install, global tool configuration, connection grants, process termination, editor restart or cleanup implied. Ask before changing user setup.
