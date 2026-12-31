---
name: ue-input-gamepad
description: "Investigate or implement Enhanced Input, UI FSM, HUD, controller focus/navigation, menus and SteamOS Ally controller playtest in NEXTGENONE."
---

# ue-input-gamepad

Follow AGENTS.md and Docs/WorkingAgreement.md. This skill describes a method; it does not grant authorization or override task scope. Paths and commands below assume the repository root.

Read Docs/Gameplay/Gamepad.md, Docs/Gameplay/CharacterInputSetup.md, Docs/Gameplay/InteractionUI.md and owning module docs; inspect current bindings and UHFSMInputComponent/UI state transitions. Keep input policy scoped to owning LocalPlayer; release only acquired mapping handles. Avoid first-player fallback, hard-coded device assumptions, duplicated UI state or global pause.
Acceptance: mouse-free start/menu, movement/look, flight/re-entry, inventory transfer/equip/drop, modal back/cancel and focus restore after reopening. Test local and remote controller independently; check real packaged Ally/TV readability and input, not PIE-only. Record device and actual control mapping; no assumption that Proton or a Blueprint graph worked until tested.
