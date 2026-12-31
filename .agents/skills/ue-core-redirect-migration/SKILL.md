---
name: ue-core-redirect-migration
description: "Inspect or safely migrate renamed native Unreal UCLASS/USTRUCT types between modules using Core Redirects and existing migration tooling."
---

# ue-core-redirect-migration

Follow AGENTS.md and Docs/WorkingAgreement.md. This skill describes a method; it does not grant authorization or override task scope. Paths and commands below assume the repository root.

Read existing redirects in Config and Scripts/Editor/MigrateCoreRedirects.py, AGENTS.md and Docs/WorkingAgreement.md. Identify old/new qualified type, exact packages and dependencies. Confirm redirect correctness using source and read-only references before touching assets. Keep redirects in place until migration, package loading/reference verification and fresh build are successful.
The existing migration script is executable editor Python, not inspection; review actual options, affected packages and write behavior first. Do not run migration or mass resave unless explicitly requested, separately agree on scope and safe editor window, preserve existing user changes. No deleting assets or dropping redirects merely because a build succeeded. Report exact packages, redirect mapping, logs and unresolved references; code-only analysis is not proof of asset migration.
