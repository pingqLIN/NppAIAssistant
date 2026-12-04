# NppAIAssistant Workbench Reference

Project & issue tracker: [GitHub](https://github.com/pingqLIN/NppAIAssistant). The workspace menu also provides **Help / About** and **GitHub project**.

---

## 1. Layout & Menu Structure

### 1.1 Panel Regions (Top to Bottom)
1. **Header bar:** Workspace title and **Menu ▾** button (mirrors the main Plugins menu commands and adds **Connection Log**).
2. **Provider & model row:** Switch the active AI provider and dynamically loaded model list.
3. **Preset & reply-format row:** Choose the task preset and **Reply format**.
4. **Conversation toolbar:** **New**, **Branch**, **A− / A+** (80%–150% display scale), and **View** mode switcher.
5. **Generation controls row:** Provider-aware **Reasoning**, **Temperature**, and **Top-P** selectors (default: `Auto (model default)`).
6. **Status strip & transcript:** Live request phase indicator and role-labeled conversation transcript.
7. **Insertion & composer area:** Reply selector, **Insert reply**, draggable splitter, task input box, **Output to** destination, **Preview: On**, and **Send**.

### 1.2 Menu Groups
- Separators group actions into four sections: **Open workspace** → **Conversations & branching** → **Edit prompt... / Edit context templates... shortcuts** → **Connection Log, Settings & Help**.

---

## 2. Preset Prompts & Conversation Roles

### 2.1 Task Presets & Scenario Editing
1. **Select a preset:** Pick the preset above the transcript to control instructions for the next request.
2. **Edit scenario instructions:** Open **Menu ▾ → Edit prompt...** (or **Settings → Prompt & Behavior → Prompt Sections**) and select **Scenario Modules**:
   - Built-in sections remain locked (**Lock section**) by default; clear the lock to edit.
   - Click **Apply** (save without closing) or **OK** (save and close); **Cancel** discards unsaved changes since the last save.
3. **Per-preset storage & reset scope:**
   - Scenario instructions are stored independently per preset; on first migration from an older shared override, existing custom text is preserved across presets.
   - Resetting a preset restores only that preset's generated instructions.
   - Other prompt sections, including **Output Contract**, remain shared settings.

### 2.2 Send Preview & Input Drafts
1. **Verify before sending:** Leave **Preview: On** checked next to **Send** to open **Compose AI Prompt** before transmission.
2. **Inspect & adjust:** Review assembly status, local estimated input tokens, and optionally edit the final task, preset, or output choice.
3. **Attach active document (optional):** Enable **Attach active document** beside the preview control to include the live Scintilla buffer, including unsaved edits, up to **256 KiB**. It is passed as untrusted **Source Context**; the plugin does not open files from disk or inspect other tabs. The Composer preview discloses the attachment and counts it in the local token estimate.
4. **Safe cancel:** Cancelling the preview starts no network request and preserves your composer draft.

### 2.3 Reply Format vs. Local View
- **Reply format** asks the model for `Text`, `Markdown`, `JSON`, or `Structured JSON`.
- **View** controls only local rendering of the received reply (for example, requesting `Markdown` and toggling between formatted display and raw source).
- **Zero extra calls:** Switching **View** makes no new AI request and never modifies the original text used for [editor output](EDITOR_OUTPUT.md).
### 2.4 Role Styling & High-Contrast Support
- Conversation entries use explicit bold role headers, distinct paragraph margins, and pale blue/green text backgrounds.
- Code keeps a monospace font, and both display modes preserve role distinction.
- Windows **High Contrast** mode switches automatically to system text and background colors.

---

## 3. Conversation Branches

### 3.1 Creating & Switching Branches
1. Click **Branch** to copy the entire visible transcript into a new local branch and switch to it immediately.
2. Return to earlier branches via **Menu ▾ → Previous conversation / Next conversation**.

### 3.2 Single-Turn Limits
- Conversations are held in memory for the current Notepad++ run only, up to a maximum of **8 local conversations**.
- Branching never sends prior messages automatically to the provider; subsequent requests remain strictly single-turn.
- **Branch** is disabled while a request is active.

---

## 4. Reply Display Rules

### 4.1 Formatted View (Markdown / JSON)
- **Markdown support:** Headings, bold, inline code, fenced code blocks, bullet lists, and blockquotes.
- **Not rendered:** Tables, nested Markdown, HTML, images, and clickable links; no external resources are ever fetched.
- **JSON formatting:** Indented in a monospace font only after valid parsing, retaining original numeric and string lexemes (invalid JSON is never repaired). Formatting is bounded to **1 MiB** and the parser's depth/node limits.

### 4.2 Raw View & Write Fidelity
- Raw view displays the exact extracted model reply.
- Display formatting never alters the original reply written into Notepad++.

---

## 5. Request Status Indicator

### 5.1 Active Phases
- A rotating indicator and text label track: **Preparing** → **Connecting** → **Sending** → **Waiting** → **Receiving** → **Validating**.

### 5.2 Terminal States & Reduced Motion
- **Success**, **Request error (HTTP error)**, and **Connection failure (send/receive)** use distinct indicators.
- Terminal animations stop after 8 ticks (350 ms each); Windows **Reduced Motion** disables animation while keeping text labels.

### 5.3 Diagnostics & Retry Boundary
- There is no automatic retry and no idle "connection healthy" claim; open **Menu ▾ → Connection Log** for session transport metadata.

---

## 6. Built-in Preset Prompt Behavior

| Preset | Default Instruction Focus |
| --- | --- |
| **Code Fix** | Requests the smallest correct fix without inventing dependencies. |
| **Refactor** | Preserves existing behavior and public interfaces. |
| **Explain Code** | Separates direct source evidence from assumptions. |
| **Generate Tests** | Covers normal, boundary, and error cases without claiming test execution. |
| **Write Docs** | Stays strictly within supported source facts. |
| **Review** | Prioritizes evidence, impact, and minimal fixes. |

- Replacement-only output excludes conflicting Markdown fencing and extra risk prose.
- Custom prompt sections and Prompt Groups remain untouched and override built-in defaults cleanly.

---

## 7. Language Coverage

| Surface | English (`en`) | Traditional Chinese (`TW-Zh`) | Japanese (`ja`) | Spanish (`es`) |
| --- | --- | --- | --- | --- |
| Existing `TextId` dictionary | 113 entries | 113 entries | 12 overrides | 12 overrides |
| Main menu, destination, view, request status, help, preset names | Supported | Supported | Supported | Supported |
| Response-language preference | Supported | Supported | Supported | Supported |
| Advanced settings & technical diagnostics | Baseline | Mixed translation / English | English fallback | English fallback |

- **Note 1:** Dictionary counts reflect code-level coverage rather than overall translation percentage; additional strings live outside `TextId`.
- **Note 2:** Some placeholder, notification, and structured-output labels remain English. Japanese and Spanish are partial workspace localizations pending native linguistic review and full layout acceptance.
