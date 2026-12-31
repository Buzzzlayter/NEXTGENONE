---
name: ue-playtest
description: "Cook, package, stage and verify privately delivered NEXTGENONE playtest candidates for Windows or SteamOS ROG Ally; plan delivery and rollback."
---

# ue-playtest

Follow AGENTS.md and Docs/WorkingAgreement.md. This skill describes a method; it does not grant authorization or override task scope. Paths and commands below assume the repository root.

Preflight ue-check-env and read Docs/Plans/ExperimentPipeline.md. Distinguish editor build, dedicated server and playable cooked game. Scripts/PackageDedicatedServer.ps1 packages dedicated server only; root Build.bat and ng.py build are not playable package delivery.
Client draft Scripts/PackageClient.ps1 exists on tools/playtest-delivery, not merged into main or verified on Windows as of this writing. Confirm current branch/version and review its help before execution; do not assume installed. Its intended flow is DryRun then actual Win64 Development package from a clean authorized checkout, versioned Saved/PlaytestBuilds with manifest. Use actual UAT help if adapting. Verify executable, cooked maps, smoke launch and state explicitly before marking candidate ready.
ROG Ally runs SteamOS. Start by testing Win64 via Proton in a non-Steam game entry (compatibility unverified); evaluate native Linux only after measured blockers. Record controller behavior, graphics settings, frame timing and logs. Preserve previous working build. Transfer complete archives privately only to authorized destination; no public upload, sharing setup or deployment implied. Owner playtest precedes mechanical integration.
