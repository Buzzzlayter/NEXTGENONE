---
name: ue-architecture-review
description: "Review C++ architecture, Unreal lifetime, ownership, module dependencies, GAS, replication, code quality or a risky diff in NEXTGENONE."
---

# ue-architecture-review

Follow AGENTS.md and Docs/WorkingAgreement.md. This skill describes a method; it does not grant authorization or override task scope. Paths and commands below assume the repository root.

Read applicable Source/*/ARCHITECTURE.md (or verified module-specific docs), Docs/HFSMContextOwnership.md, Docs/Architecture/ScenarioFlow.md, Docs/Networking/ALSAuthority.md and Docs/WorkingAgreement.md selectively. Review actual diff against HEAD, not guessed historical behavior.
Trace state owner/lifetime, replication authority, RPC validation, GC/reflection, event subscription and teardown, local-player context, and module dependency direction. Verify public APIs and ownership before proposing fixes; prefer one bounded change over generic abstraction. Distinguish confirmed issue, code-derived risk, and style preference. Report precise file/symbol/line, effect and smallest reproducing test with severity. No code change, PR comment or rule change unless separately requested.
