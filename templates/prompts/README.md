# Starter Prompt Templates / 內建提示詞工具樣板

Ready-to-use prompt templates formatted for **NppAIAssistant v0.3.0.0**. Edit any of these plain UTF-8 files directly in Notepad++ and adapt them to your workflow.

## Files included

| File | Target feature in Settings | How to use |
| --- | --- | --- |
| [`engineering-workflow.npprompt`](engineering-workflow.npprompt) | **Options & Workspace → Prompt Groups** (`NPP-PROMPT-GROUP/2` task templates) | Copy to `%AppData%\Notepad++\plugins\config\PromptGroups\` (or `<NPPAI_CONFIG_DIR>\PromptGroups\`), then click **Reload** and select **Engineering Workflow Templates**. |
| [`team-shared-group.npprompt`](team-shared-group.npprompt) | **Options & Workspace → Prompt Groups** (`NPP-PROMPT-GROUP/1` modular group) | Copy into `PromptGroups\` and click **Reload** to share consistent system, identity, rules, scenario, and output layers across a team. |
| [`cross-project-scenario.md`](cross-project-scenario.md) | **Options & Workspace → Import Documents** | Point **Import Documents → Folder** at a folder containing this file and click **Scan**. Uses YAML front matter (`title:` and `npprompt-kind: scenario`) plus `{{LANGUAGE}}`, `{{PROVIDER}}`, and `{{MODEL}}` variables. |
| [`right-click-templates.md`](right-click-templates.md) | **Right-click Edit** (3 custom right-click slots) | Copy any slot's **Name**, **Replace selected text** toggle, and **Prompt** directly into Settings → **Right-click Edit**. |

> **中文快速使用**：將 `.npprompt` 檔案複製到 `%AppData%\Notepad++\plugins\config\PromptGroups\`（或自訂 `NPPAI_CONFIG_DIR` 下的 `PromptGroups\`）後，在 **Settings → Options & Workspace → Prompt Groups** 點擊 **Reload** 即可選用；外部參考樣板 `.md` 則透過 **Import Documents → Folder → Scan** 載入。
