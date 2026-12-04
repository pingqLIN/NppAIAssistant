# Prompt Policy and Runtime Policy

## Status

- **VERIFIED:** NppAIAssistant is a single-turn editor assistant. It does not
  expose model-invoked file, shell, network, MCP, or workflow tools.
- **VERIFIED:** Provider transport, structured-output capability checks, JSON
  parsing, schema validation, response diagnostics, and selection replacement
  are runtime code paths. A user editing Task Instructions cannot remove them.
- **VERIFIED:** Prompt source data and optional local memory are labelled as
  untrusted data in the assembled request.
- **NOT VERIFIED:** Prompt wording alone prevents every prompt injection. The
  runtime has no general-purpose tool execution surface to protect in this
  release.

## Boundary

| Layer | Responsibility | Enforcement |
| --- | --- | --- |
| Runtime Policy | Provider requests, timeouts, structured validation, editor writes, redaction | C++ runtime |
| Prompt Policy | Single-turn disclosure, evidence limits, honesty, untrusted-data handling | Assembled prompt; editable only after an explicit unlock |
| Task Profile | General, Review, Transform, Code Change, Documentation | Prompt assembly |
| Request Data | Task Instructions, selection, visible local memory | User data; never policy |

`Prompt Policy` is deliberately short. It instructs the model to use visible
data, state material unknowns, avoid claims of unavailable actions, preserve
the source boundary, follow the runtime-selected output contract, and prefer a
smallest correct editor transformation.

## Glass-box prompt workflow (v0.3.0.0)

NppAIAssistant structures prompt authoring around three operational guarantees:

### 1. Inspect and budget before sending

- **Effective Prompt (Read-only):** Inside **Settings → Prompt & Behavior**, switch **View** to **Effective Prompt (Read-only)** to inspect the exact assembled sections for your current draft along with local per-section and total estimated input token counts (local heuristic estimates, not exact provider billing totals).
- **Preview before send (`Preview: On`):** Keeping **Preview: On** enabled in the Workbench opens **Compose AI Prompt** right before transmission so you can verify the final task instruction, runtime summary, and estimated input tokens or cancel with zero network calls.

### 2. Editable layers with guardrails

- **Per-section locking (`Lock section`):** Built-in **Prompt Policy** (`Mandatory System`), **Identity**, **Rules**, **Assignment**, **Scenario Modules**, and **Output Contract** start locked to prevent accidental edits. Clear **Lock section** to edit a section, insert dynamic variables (`{{PROVIDER}}`, `{{MODEL}}`, `{{LANGUAGE}}`, `{{TIMESTAMP}}`), or click **Reset to default** to restore only that section's default text.
- **Per-preset Scenario Modules:** Scenario instructions are saved separately for each task preset (`Custom`, `Code Fix`, `Refactor`, `Explain Code`, `Generate Tests`, `Write Docs`), while core policy and Output Contract remain shared.
- **Safe Legacy Full Prompt Override:** Older full-prompt overrides remain available under **View → Legacy Full Prompt Override** via an explicit toggle. Disabling the legacy override preserves a recoverable backup while returning requests to modular section assembly.
- **Runtime enforcement outside the prompt:** Provider capability checks, native `json_schema` Structured JSON transport, local closed-subset schema validation, credential redaction, and single-Undo editor write safeguards are enforced in C++ runtime code regardless of prompt edits.

### 3. Manage prompts as local files

- **Prompt Groups (`.npprompt`):** Under **Settings → Options & Workspace → Prompt Groups**, manage UTF-8 `.npprompt` group files stored in `PromptGroups\` beside `NppAIAssistant.ini` (`Open File`, `New Blank`, `Reload`). Because they are plain text files, you can edit them directly in Notepad++ and version-control them with your project.
- **Import Documents:** Under **Options & Workspace → Import Documents**, point **Folder** at a local directory and click **Scan** to discover `.md`, `.markdown`, `.txt`, and `.prompt` files (supporting optional YAML front matter `title:` and `npprompt-kind:`). Imported documents are wrapped as `<external_document trust="untrusted">` during assembly.
- **Right-click Edit templates & starter templates:** Pair file-backed groups with up to three custom right-click templates on **Settings → Right-click Edit** (`Review Selection`, `Rewrite Clearly`, `Summarize`, or your own prompts with optional **Replace selected text**). Ready-to-use tool templates are included in [`templates/prompts/`](../templates/prompts/).

## Prompt section locks

The built-in Prompt Policy, Identity, Rules, Assignment, Scenario Modules, and
Output Contract sections are **locked by default**. In Prompt Sections, clear
**Lock section** to edit a section; its content and lock state are saved only
when the containing Settings dialog is confirmed with **OK**. Reset restores
the generated or built-in default for that section, but does not change its
lock state.

Runtime Context, current Task Instruction, selected Source Context, and visible
Memory remain data or runtime snapshots rather than editable templates. Unlocking
a prompt section never grants tools, bypasses provider capability checks, removes
Structured JSON transport/schema validation, or changes editor-write safeguards.

## Composer behavior

The Composer exposes an editable **Task Instructions** field and a read-only
runtime summary. On Send, the plugin assembles the selected policy, output
contract, runtime context, task profile, optional memory, edited task, and
source data. The editor does not expose the final wire prompt as an editable
security control.

Structured JSON remains a transport-layer data contract. Its schema is not
inserted into Task Instructions and is still validated after response
extraction.

## Panel controls and request visibility

The assistant panel exposes the selected Task Profile, Output Mode, send-preview
preference, and two constrained prompt compositions:

- `Runtime -> Policy -> Profile -> Memory -> Task -> Source (cache-first)` is
  the default. Its stable policy/profile prefix may be reusable by providers that implement compatible
  prompt caching. This is **INFERRED**, not a provider cache guarantee.
- `Runtime -> Policy -> Profile -> Task -> Memory -> Source` is the alternate
  request-data order. It never moves task, memory, or source data before the
  governed policy/profile prefix.

Both layouts keep Runtime Policy, Prompt Policy, Task Profile, and Output
Contract before all request data.
Runtime behaviour and the Structured JSON schema are not movable prompt
sections. The panel's status strip distinguishes local preparation, HTTP
transport connection, sending, awaiting a provider response, receiving, local
parsing/validation, completion, failure, and preview cancellation. It records
only state labels: it never records prompt content, endpoint URLs, headers,
credentials, or model output.

Send Preview is enabled by default. When it is disabled, the same prompt
assembler and provider-neutral Structured Output configuration are used; only
the editable Composer dialog is skipped. Cancelling the enabled preview starts
no request.

`New` and `Branch` are local transcript operations. A branch copies visible
panel messages for review but does not automatically transmit any prior
messages to a provider. This preserves the verified single-turn contract.

## Source data and diagnostics

Selected document content is emitted as:

```xml
<source_context trust="untrusted">
…selected document content…
</source_context>
```

Visible memory uses the same boundary. The explicit task may ask the model to
analyze or adopt a source instruction, but a source instruction cannot itself
replace the Prompt Policy.

`PromptAssemblyManifest` is in-memory metadata for UI/diagnostic summaries. It
contains policy version, task profile, output mode, validation state, section
IDs, included state, source trust, character counts, and token estimates. It
does not retain prompt, selected text, memory, provider response, or API-key
payloads.

## Future work

Tool execution, autonomous retries, long-term memory, multi-agent handoffs,
MCP, and an AGENTS.md loader are intentionally out of scope. If an actual tool
surface is introduced, add capability allowlists, pre-execution approval, tool
input/output validation, and an auditable execution record before exposing it
to a model.
