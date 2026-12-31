---
name: ue-test
description: "Run or author native Unreal automation tests, CQTest, multiplayer PIE tests, world smoke scenarios and regression checks in NEXTGENONE."
---

# ue-test

Follow AGENTS.md and Docs/WorkingAgreement.md. This skill describes a method; it does not grant authorization or override task scope. Paths and commands below assume the repository root.

Read Plugins/NextGenOneTests/ARCHITECTURE.md and existing tests for the relevant subsystem. Add the smallest test around behavior that can fail before the change; use CQTest/UE Automation, native objects/world fixtures, existing FPIENetworkComponent where applicable. Put tests in existing test plugin and keep test dependencies out of Shipping runtime modules.
Use python ng.py status first. Choose python ng.py test runtime, test network, test inventory, test gas or test all from actual --help. For a single filter use Tools/Testing/Run-NGAutomation.ps1 with -Filter; inspect summary.json and Run.log. Runtime suite is not a full network run. For scene smoke use verify solar or verify radial; those start/stop only their own PIE. test gravity merely inspects configuration. Do not use standalone ng.py stop on user PIE. Don't infer visibility or co-op correctness from a NullRHI test.
For CLI changes, python -m unittest discover -s Tools/Testing -p test_ng.py exercises mocked CLI scenarios, not UE. Record suite, commit, map/seed, setup, passed/failed/notRun and artifacts; use NOT RUN if blocked.
