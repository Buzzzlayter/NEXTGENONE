---
name: ue
description: Drive the Unreal Engine editor of the current project through its in-editor MCP server (registered as `unreal-mcp` in the checked-in Codex configuration). Use whenever the user wants to do something inside Unreal — inspect/place/move actors, edit blueprints, materials, Niagara, Sequencer, PCG, UMG, run PIE, read the editor log, etc. Handles the connection preflight and the meta-tool discovery loop.
---

# /ue — drive Unreal via the in-editor MCP server

The Unreal project in the current working directory hosts an MCP server **inside the
running editor** at `http://127.0.0.1:8000/mcp`. In Codex it is registered as an
HTTP-transport server — **`unreal-mcp`**, so the meta-tools appear as
`mcp__unreal-mcp__*`. If `Codex mcp list` shows a different name, substitute it
everywhere `unreal-mcp` appears below.

The server uses a **meta-tool** design: only three tools are exposed —
`mcp__unreal-mcp__list_toolsets`, `mcp__unreal-mcp__describe_toolset`,
`mcp__unreal-mcp__call_tool` — and the real Unreal tools live inside *toolsets*
reached via `call_tool`.

## 1. Preflight — is the editor up and the server connected?

```bash
Codex mcp list        # expect e.g.:  unreal-mcp: http://127.0.0.1:8000/mcp (HTTP) - ✔ Connected
```

- **If it's Connected** → go to step 2.
- **If missing/disconnected**, check the intended checkout with `python ng.py status` (Windows). Follow AGENTS.md and Docs/WorkingAgreement.md. The project uses StartEditorFast.cmd and its DDC setting. Start or build only within authorized scope, without interrupting the user's editor, PIE, unsaved assets or build. If the editor is already open but tool discovery is unavailable, inspect the verified project-specific MCP endpoint or use existing ng.py commands. Do not restart Codex or the editor on your own.

> If the native tools are unavailable, prefer the existing `ng.py` operations within authorized task scope. Do not route around approval requirements using raw HTTP or another client.

## 2. Discover the right tool

Never guess tool names or argument schemas — discover them:

1. `mcp__unreal-mcp__list_toolsets` → pick the toolset (e.g.
   `editor_toolset.toolsets.scene.SceneTools`, `...blueprint.BlueprintTools`,
   `...material.MaterialTools`, `...object.ObjectTools`, `EditorToolset.EditorAppToolset`,
   `EditorToolset.LogsToolset`, `NiagaraToolsets.*`,
   `animation_toolset.toolsets.sequencer.SequencerTools`, `PCGToolset.*`,
   `UMGToolSet.UMGToolSet`, …).
2. `mcp__unreal-mcp__describe_toolset { "toolset_name": "<toolset>" }` → exact
   `tool_name`s + input schemas.

## 3. Call a tool

```json
mcp__unreal-mcp__call_tool {
  "toolset_name": "editor_toolset.toolsets.scene.SceneTools",
  "tool_name": "get_current_level",          // SHORT name, no toolset prefix
  "arguments": { }                            // must match the schema from describe_toolset
}
```

## Gotchas (don't skip)

- **Editor must stay running** — the server lives in-process; closing the editor kills the connection.
- **Property edits:** before `ObjectTools.set_properties` / UMG edits, ALWAYS call
  `ObjectTools.list_properties` first — names vary per class and can't be guessed; wrong names
  fail silently.
- **Mutating calls:** run only within the authorized task; follow WorkingAgreement and preserve live MCP approvals. Never stop the user's PIE, overwrite unsaved work, delete assets, mass resave or restart the editor. Verify affected packages and the actual result.
- **EULA:** data sent through this plugin to the LLM is UE Licensed Technology — user is
  responsible re: their LLM provider not training on it.
- Pointers returned by tools come back as `{"refPath": "..."}` — pass them straight back into
  other tools.
