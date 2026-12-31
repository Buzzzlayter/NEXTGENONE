---
name: ue-content-audit
description: "Audit UE assets, Git LFS materialization, asset references, risky redirectors and content validation without changing assets."
---

# ue-content-audit

Follow AGENTS.md and Docs/WorkingAgreement.md. This skill describes a method; it does not grant authorization or override task scope. Paths and commands below assume the repository root.

Read .gitattributes and inspect git status, git ls-files and (where installed) git lfs ls-files. A pointer text file is not a materialized .uasset/.umap; report missing LFS separately. Never infer Blueprint graphs or material contents from LFS pointers.
Use ue for editor project/context verification, then inspect selected assets through available AssetRegistry/DataValidation toolset or read-only Unreal Python APIs after discovering schemas. Scope to changed packages/selected map; record object/package paths and actual validation messages. Distinguish missing refs from unknown dependencies.
Do not fix redirectors, resave packages, mutate Blueprint/materials or delete assets automatically. Avoid bulk commands and hidden uploads. If deeper validation is required and tools aren't present, give precise blocked checks.
