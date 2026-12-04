# GitHub Release Template

Recommended release tag:
`v0.3.0.0`

Recommended release title:
`NppAIAssistant v0.3.0.0`

Recommended assets:
- `NppAIAssistant-0.3.0.0-x64.zip`
- `NppAIAssistant-0.3.0.0-x64.zip.sha256`

## Release Notes

NppAIAssistant is a lightweight AI assistant plugin for Notepad++.

Highlights in this release:
- Four-tab Settings workspace (**AI Services**, **Prompt & Behavior**, **Options & Workspace**, **Right-click Edit**) with transactional **Apply / OK / Cancel** saving
- Prompt Catalog & reusable **Prompt Groups** (`.npprompt`), **Import Documents** scanner, and **Workspace** directory mode
- In-memory **Connection Log** with transport diagnostics and active-document attachment from the workbench
- Expanded provider support: **OpenAI**, **Gemini**, **Claude**, **OpenRouter**, **LM Studio**, **OpenAI Compatible**, and **OpenAI Compatible 2**, with automatic invalidation of stale model selections
- Process-scoped `NPPAI_CONFIG_DIR` override for isolated or portable Notepad++ runs
- Hardened single-turn prompt governance, structured JSON validation, and package provenance checks

Package contents:
- `NppAIAssistant.dll` (at ZIP root, x64, static CRT)
- plugin documentation under `doc/NppAIAssistant/`

Notes:
- Architecture: `Windows x64`
- Plugin DLL version: `0.3.0.0`
- GitHub release tag: `v0.3.0.0`
- Close Notepad++ before replacing `NppAIAssistant.dll` and retain the previous DLL for rollback.

## Direct Download URL

```text
https://github.com/pingqLIN/NppAIAssistant/releases/download/v0.3.0.0/NppAIAssistant-0.3.0.0-x64.zip
```
