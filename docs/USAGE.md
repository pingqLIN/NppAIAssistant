# Usage Guide

## What This Plugin Is Good At

`NppAIAssistant` is built for quick, explicit, editor-side AI assistance inside Notepad++.

Best fit scenarios:
- explain selected code
- refactor a selected block
- add comments to selected code
- fix a selected block
- ask one-off implementation questions in the AI panel

It is intentionally not designed as a long-memory chat workspace. Each request is treated as independent.

## Install into Notepad++

### Manual install
1. Build the plugin DLL.
2. Create this folder if it does not exist:
   `<Notepad++>\plugins\NppAIAssistant\`
3. Copy:
   `NppAIAssistant.dll`
4. Restart Notepad++.

### Helper script
You can also use:
`scripts/install-npp-ai-plugin.ps1`

Default script assumptions:
- Notepad++ is installed in `C:\Program Files\Notepad++`
- the built DLL is in the repo `build/` output tree

## First-Time Setup

1. Open the plugin settings.
2. Enter an API key for OpenAI, Gemini, or Claude.
3. Choose the default provider.
4. Click `Test Default Connection`.
5. Confirm models are loaded dynamically for that provider.
6. Choose the UI language if needed.

## Settings and Secret Storage

- API keys and OAuth tokens are stored in `%LocalAppData%\Notepad++\AIAssistant`.
- Secret values are protected with Windows DPAPI.
- Non-secret preferences are stored in `%AppData%\Notepad++\plugins\config\NppAIAssistant.ini`.
- Set the `NPPAI_CONFIG_DIR` environment variable before launching Notepad++ to redirect non-secret settings to a process-scoped directory (useful for isolated or portable runs).
- Older roaming secure blobs are migrated automatically on first launch of the updated build.

## Settings Workspace and Workbench (v0.3.0.0)

Settings is organized into four top-level tabs with transactional **Apply / OK / Cancel** controls (**Apply** saves without closing; **Cancel** discards edits made since the last save):

1. **AI Services:** Configure the default provider, UI language (`Follow Notepad++`, `en`, `TW-Zh`, `ja`, `es`), **Context-menu modifier** (`Ctrl`, `Shift`, `Alt`, `Ctrl+Shift`, or `Disabled`), and **Require Ctrl+Enter to send**. The provider pane displays only the relevant connection fields for the selected service across **OpenAI**, **Gemini**, **Claude**, **OpenRouter**, **LM Studio**, **OpenAI Compatible**, and **OpenAI Compatible 2** (both generic compatible profiles support custom display names, HTTPS or HTTP base URLs, and Chat Completions or Responses API modes). Stale model selections are invalidated automatically when switching or refreshing providers.
2. **Prompt & Behavior:** Switch the top **View** selector between **Prompt Sections** (lock/unlock and edit individual sections, insert template variables, or reset defaults), **Effective Prompt (Read-only)** (inspect the assembled prompt with per-section and total local estimated input tokens), and **Legacy Full Prompt Override** (explicit opt-in toggle; disabling it preserves a recoverable backup).
3. **Options & Workspace:**
   - **Prompt Groups:** Select, open, create (**New Blank**), or **Reload** local Prompt Catalog template group files.
   - **Import Documents:** Choose a local **Folder** (**Browse**, **Open**, **Scan**) to inventory external reference documents.
   - **Workspace:** Choose **Current file directory** or a **Custom path** (**Browse**).
   - **Prompt Options:** Set default **Preset**, **Response language**, **Response detail**, **Output format** (`Text`, `Markdown`, `JSON`, `Structured JSON` with `Generic Structured Result` / `Document Review`, **Strict schema**, **Validate response**), and open **Reference notes...**.
4. **Right-click Edit:** Manage up to three custom right-click templates (name, enable toggle, prompt text, and optional **Replace selected text**).

The workbench also provides an optional **Attach active document** checkbox beside the preview control. When enabled, the next request includes the current editor buffer (including unsaved edits) as untrusted **Source Context**. Only the active text buffer is read; the plugin does not open files from disk or attach other tabs. Attachments are limited to **256 KiB** and must be readable as text. The Composer preview identifies when the active document is attached, and the document contributes to the local input-token estimate. Leave the option unchecked when the request should use only your task and selected context.
The workbench **Menu ▾** and Plugins menu include **Edit prompt...** and **Edit context templates...** shortcuts that jump directly to the relevant Settings tabs, as well as **Connection Log** (in the workbench menu) to inspect per-session transport stages and errors in memory without recording credentials, prompts, or document text. The four former standalone selection commands are no longer on those menus; task presets and the modifier-key right-click menu remain supported.

Generation parameter overrides start at **Auto (model default)**: no extra tuning field is added to requests. Identified OpenAI reasoning models offer **Low / Medium / High** reasoning; recognized OpenAI non-reasoning models, Gemini, and compatible Chat Completions models offer **Temperature** and **Top-P**. Unsupported options are disabled. Provider support still varies by actual model and endpoint.

## Prompt Builder

The settings window includes a single-turn prompt builder.

You can control:
- preset
- response language
- encoding suggestion
- response detail
- scenario modules
- output rules
- built-in policy and template sections through `Prompt Sections...`

The prompt preview updates as these options change. It now shows the prompt as
visible sections:

- Prompt Policy
- Identity
- Rules
- Manual Reference (optional local text)
- Runtime Context
- Assignment
- Scenario Modules
- Output Contract
- Task Instruction
- Source Context

Runtime behavior is not enforced by prompt text alone. Provider capability
checks, Structured JSON request transport, local JSON/schema validation,
diagnostic redaction, and editor replacement safeguards remain program-enforced
runtime paths.

The preview also includes per-section and total estimated tokens. These values
are local estimates, not exact provider billing or context-window counts.

Use `Prompt Sections...` to inspect Prompt Policy, Identity, Rules, Assignment,
Scenario Modules, and Output Contract. These built-in sections are locked by
default. Clear `Lock section` before editing or resetting a section. The token
dropdown inserts supported variables such as
`{{PROVIDER}}`, `{{MODEL}}`, `{{LANGUAGE}}`, and `{{TIMESTAMP}}` into the
focused template editor. Each prompt-section template is limited to 30,000
characters so it can safely round-trip through the local settings file. Reset
buttons restore the built-in defaults without changing the lock state. Pressing
`OK` in this dialog only updates the containing Settings draft; the changes are
saved only when the outer Settings dialog is also confirmed with `OK`.

## Presets

Current presets are designed for fast one-off tasks:
- Custom
- Code Fix
- Refactor
- Explain Code
- Generate Tests
- Write Docs

These presets do not add hidden memory. They only reshape the prompt for the current request.

## Manual Reference Notes (not automatic memory)

The former Memory field is manually entered local reference text, optionally
added to requests as untrusted data. It has no automatic recall of previous
conversations and no vector retrieval. Existing text is preserved when the
interface name changes. This text is stored in ordinary plaintext plugin
preferences, not DPAPI secret storage; never enter API keys, tokens, passwords,
or private customer information.

## Capability Boundaries

These items are planned but not shipped in the current build:

- real OAuth sign-in for OpenAI, Gemini, Claude, or a hosted broker
- floating inline editor overlay

The existing paused Copilot OAuth code is not the same as a shipped OAuth login
feature. OAuth work must be reported separately as storage model implemented,
provider UI prepared, and real provider sign-in validated.

## Waiting State

Provider requests run off the UI thread. While a request is active, the panel
uses a dedicated status strip to report preparation, connection, sending,
waiting, response receipt, parsing/validation, completion, or failure. Provider,
model, and send controls are disabled as appropriate. Historical chat text is
not redrawn for a waiting animation. When the request completes, the result is
posted back to the UI thread before the chat display or selected editor text is
updated.

## Custom Context Templates

Use `Context Templates...` in settings to configure up to three right-click
templates. Each slot has:

- enable toggle
- menu name
- prompt template
- optional replacement mode

Enabled templates appear under the standard AI context-menu actions when text is
selected in Notepad++. Replacement mode writes the AI result back to the original
selection after the async request completes and the original buffer is still
active.

## Prompt Preview

The `Prompt Preview` area shows the effective prompt structure that will be sent for a request.

What it helps with:
- checking whether the language is correct
- checking whether output should be concise or detailed
- checking whether the prompt is optimized for fix, refactor, tests, or docs
- understanding what the plugin is really sending

## Single-Turn Behavior

This plugin is intentionally single-turn.

That means:
- no long-running hidden memory
- each request stands on its own
- safer and easier prompt inspection
- easier to predict why a response was generated

## Context Menu Actions

Select text and hold your configured **Context-menu modifier** (default **Ctrl**; configurable to **Ctrl**, **Shift**, **Alt**, **Ctrl+Shift**, or **Disabled** on the **AI Services** tab) while clicking the right mouse button to open the AI menu. Ordinary right-click, **Shift+F10**, and the keyboard **Menu** key always retain Notepad++'s native menu. To disable the AI popup entirely, set **Context-menu modifier** to **Disabled** and click **Apply** or **OK**. The choice persists after restarting; **Cancel** leaves the saved choice unchanged. Plugin menu commands remain available.

## Connection Log

Open **Menu ▾ → Connection Log** in the docked Workbench panel to inspect transport-stage diagnostics and error messages collected in memory during the current Notepad++ session. Use **Clear** to reset the view or **Close** to dismiss it. The log stores connection metadata only (never API keys, prompts, or document text); still redact any private URLs before sharing diagnostics in an issue report.

Available AI context actions:
- AI: Explain Selection
- AI: Refactor Selection
- AI: Add Comments
- AI: Fix Selection

These actions are optimized for fast in-editor use.

## AI Panel Workflow

1. Open the AI panel.
2. Pick provider and model.
3. Type a request.
4. Send.
5. Review the formatted response.

If `Ctrl+Enter` mode is enabled, plain Enter will no longer send directly.

Use `A+` and `A-` in the panel toolbar to adjust display scale for the chat and
input text. The scale is stored as a non-secret preference and is clamped between
80% and 150%.

## Model Loading

Local loopback services, including LM Studio, use a 900-second (15-minute)
generation timeout for Chat Completions and Responses requests. Model discovery
keeps its 1.5-second timeout; remote services retain their existing timeout.
The generation timeout applies to WinHTTP transport phases, not a guaranteed
total request deadline. Error 12002 indicates a transport timeout.

Models are loaded dynamically after the relevant provider is configured and available.
This helps avoid stale hardcoded model lists and makes the plugin better aligned with the actual provider account state.

## Recommended GitHub Demo Flow

If you are preparing screenshots or a short demo:
1. Show the settings dialog with prompt preview
2. Show preset switching
3. Select text, hold Ctrl and right-click to show the AI actions (when enabled)
4. Show a single request in the AI panel
5. Highlight that the system is lightweight and single-turn
