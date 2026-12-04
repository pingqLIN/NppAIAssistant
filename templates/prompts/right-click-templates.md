# Right-click Edit Starter Templates / 右鍵編輯建議樣板

Configure these in **Settings → Right-click Edit** (up to 3 custom slots). Trigger them in Notepad++ by selecting text and using your configured **Context-menu modifier + right-click** (default **Ctrl + right-click**).

---

## Slot 1 — PR Risk Review (panel output)

- **Name:** `PR Risk Review`
- **Enable this template:** Checked
- **Replace selected text:** Unchecked *(keep review notes in the Workbench panel)*
- **Prompt:**

```text
Review this selected code for correctness, edge cases, concurrency/security risks, and maintainability. List only evidence-backed findings ordered by severity, each with the smallest concrete fix:
```

---

## Slot 2 — Minimal Code Fix (direct replacement)

- **Name:** `Minimal Code Fix`
- **Enable this template:** Checked
- **Replace selected text:** Checked *(writes verified result back as a single Undoable edit)*
- **Prompt:**

```text
Fix the bug or issue in this selected code using the smallest safe change. Preserve existing style, names, and interfaces. Return ONLY the final replacement code with no Markdown fences or explanation:
```

---

## Slot 3 — Actionable Technical Summary (panel output)

- **Name:** `Technical Summary`
- **Enable this template:** Checked
- **Replace selected text:** Unchecked
- **Prompt:**

```text
Summarize this selected text or code into 3 to 5 concise, actionable bullet points covering purpose, key constraints, and open questions:
```
