---
name: ue-space-rendering
description: "Work on procedural space visuals, asteroid surfaces, Nanite tessellation, sun, PCG, shaders or scene rendering in NEXTGENONE."
---

# ue-space-rendering

Follow AGENTS.md and Docs/WorkingAgreement.md. This skill describes a method; it does not grant authorization or override task scope. Paths and commands below assume the repository root.

Read current solar/asteroid source, relevant ExecPlan and existing Tools/Space scripts as source, not commands to run blindly. Inspect actual selected scene actors, active material instances and parent graphs through ue, check map/seed/camera/exposure/resolution, screenshot baseline.
Use one visual change at a time; compare fixed close and mid views (surface silhouette, Nanite visualization when supported, warmed GPU costs). Separate shader compilation from visual acceptance. For sun, isolate actual emissive profile, bloom/exposure and corona before changing all parameters.
Many Tools/Space/Apply-*.py scripts write assets; never run them for inspection. Keep material displacement separate from collision/physics. Explicit task scope required for editor assets, save only intended packages, do not overwrite unsaved user work; capture before/after and tell what is unverified.
