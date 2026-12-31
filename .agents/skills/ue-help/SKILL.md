---
name: ue-help
description: "List, select or explain available NEXTGENONE skills and automation commands, or diagnose a missing skill."
---

# ue-help

Read [AgentSkills.md](../../../Docs/AgentSkills.md) for the catalog and run `python Tools/Testing/check_skills.py` from the repository root to list and lint local skill metadata. Use `--json` for machine-readable inventory. Use `python ng.py --help` for executable commands.

Match the user's task to one or two relevant skills, distinguish documented from discovered/runnable capabilities, and show how to activate them in their current agent. Do not start editor actions, install globally, or change permissions merely to answer a help request.
