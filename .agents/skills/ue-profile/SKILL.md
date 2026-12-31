---
name: ue-profile
description: "Profile and diagnose measured CPU, GPU, memory, frame-time, hitching or loading bottlenecks in NEXTGENONE, including comparative QA for Nanite, PCG and map UI."
---

# ue-profile

Follow AGENTS.md and Docs/WorkingAgreement.md. This skill describes a method; it does not grant authorization or override task scope. Paths and commands below assume the repository root.

Start with ue-check-env. Use fixed build/commit, map/seed, resolution, scalability, device/profile, player count and camera/route. Separate warm-up, sampling and user playtest. On a safe test session obtain stat unit or available Unreal Insights/CPU/GPU captures using verified engine tooling, not invented MCP methods. Record p50/p95/peaks and sample size when the data supports them. CPU Game/Draw and GPU are separate; report actual limiting dimension. Do not estimate absolute performance based on source alone.
Prioritize runtime evidence: compare baseline and changed version without moving multiple knobs. Distinguish frame-time spike from visual jump on steady frames. Restore CVar/visual changes made for test. No long profiling commandlet or unattended load run without appropriate scope. No trace upload to external services. Report exact scenario, evidence, suspected callsite, reproducibility and proposed smallest change.
