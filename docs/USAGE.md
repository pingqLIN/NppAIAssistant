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
- Older roaming secure blobs are migrated automatically on first launch of the updated build.

## Workbench and AI Services (unreleased development branch)

The AI Services tab starts with default-provider preferences, followed by a
selector for the service being configured. Only relevant connection details
are shown. The two workbench menu shortcuts, Edit prompt and Edit context
templates, navigate directly to their corresponding settings editors. The
four former standalone selection commands are no longer on those menus;
the corresponding task presets and right-click templates remain supported.

Generation parameter overrides start at Auto: no extra tuning field is added
to requests. Identified OpenAI reasoning models offer Low/Medium/High reasoning;
recognized OpenAI non-reasoning models, Gemini, and compatible Chat Completions
models offer Temperature and Top-P. Unsupported options are disabled. Provider
support still varies by actual model and endpoint. The Prompt and Behavior
tab now starts with the assembled prompt preview, including active/disabled
sections and an added/removed/changed summary when scenarios change.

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

In the development source, select text and hold **Ctrl** while clicking the
right mouse button to open the AI menu. Ordinary right-click, Shift+F10 and the
keyboard Menu key retain Notepad++'s native menu, including when Ctrl is held.
To disable the AI popup entirely, clear **Enable Ctrl + right-click AI menu for
selected text** in Settings and click OK. The choice persists after restarting;
Cancel leaves the saved choice unchanged. Plugin menu commands remain available.

The option defaults to enabled for new and existing configurations, but only the
explicit Ctrl + mouse gesture activates it. This change is not in the published
v0.1.0 download.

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
