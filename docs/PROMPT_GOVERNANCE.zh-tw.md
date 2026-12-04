# 提示詞政策與執行期政策

## 狀態

- **VERIFIED：** NppAIAssistant 是單輪的 editor assistant，沒有讓模型呼叫
  檔案、shell、網路、MCP 或 workflow 工具的介面。
- **VERIFIED：** provider transport、Structured Output capability、JSON parse、
  schema validation、回應診斷與 editor 回寫均由 C++ runtime 執行；使用者編輯
  Task Instructions 無法移除這些行為。
- **VERIFIED：** 選取內容與可選本機 Memory 在組裝後都標記為不可信資料。
- **NOT VERIFIED：** 單靠提示詞文字不足以防止所有 prompt injection；本版本
  沒有通用工具執行面可供模型濫用。

## 邊界

| 層次 | 責任 | 強制方式 |
| --- | --- | --- |
| Runtime Policy | Provider request、timeout、結構化驗證、editor 回寫、脫敏 | C++ runtime |
| Prompt Policy | 單輪揭露、證據限制、誠實性、不可信資料處理 | 組裝的 prompt；必須明確解除鎖定後才能編輯 |
| Task Profile | General、Review、Transform、Code Change、Documentation | prompt assembly |
| Request Data | Task Instructions、選取內容、可見本機 Memory | 使用者資料，不是 policy |

`Prompt Policy` 刻意保持精簡：只使用可見資料、說明重要未知事項、不假稱已做
不可用的動作、保留來源資料邊界、遵循 runtime 的輸出合約，並對 editor
transformation 優先採取最小正確修改。

## 透明分層提示詞工作流程（v0.3.0.0）

NppAIAssistant 以三大可驗證的操作保證建構提示詞管理流程：

### 1. 送出前看得見、算得出

- **Effective Prompt (Read-only)**：在 **設定 → Prompt & Behavior** 將上方 **View** 切換為 **Effective Prompt (Read-only)**，即可檢視目前草稿組裝後的完整唯讀提示詞，以及本機端估算的各區塊與總計輸入 token 數量（屬本機啟發式預估，非服務商精確計費數字）。
- **送出前預覽（`Preview: On`）**：工作台維持勾選 **Preview: On** 時，送出前會開啟 **Compose AI Prompt** 視窗，確認最終任務內容、執行期摘要與預估輸入 token 後才送出，按取消則不會產生任何網路連線。

### 2. 改得動、但不容易改壞

- **分區鎖定（`Lock section`）**：內建的 **Prompt Policy**（`Mandatory System`）、**Identity**、**Rules**、**Assignment**、**Scenario Modules** 與 **Output Contract** 預設皆為鎖定狀態以防誤改。取消勾選 **Lock section** 後即可修改、插入動態變數（`{{PROVIDER}}`、`{{MODEL}}`、`{{LANGUAGE}}`、`{{TIMESTAMP}}`），或以 **Reset to default** 單獨還原該區塊預設值。
- **各方案獨立 Scenario Modules**：情境指令依各任務預設（`Custom`、`Code Fix`、`Refactor`、`Explain Code`、`Generate Tests`、`Write Docs`）分開儲存，而系統政策與 Output Contract 維持共用。
- **舊版覆寫安全遷移（Legacy Full Prompt Override）**：透過 **View → Legacy Full Prompt Override** 的明確開關控制；停用時會自動保留可還原備份並切回模組化組裝。
- **提示詞之外的 C++ 執行期護欄**：無論如何編輯提示詞區塊，服務能力檢查、原生 `json_schema` 結構化傳輸、本機封閉子集 schema 驗證、憑證遮罩與單步 Undo 寫入防護始終由 C++ 程式碼強制把關。

### 3. 像管理程式碼一樣管理提示詞

- **Prompt Groups（`.npprompt`）**：於 **設定 → Options & Workspace → Prompt Groups** 管理存放於設定檔旁 `PromptGroups\` 目錄的 UTF-8 `.npprompt` 檔案（支援 **Open File**、**New Blank**、**Reload**）。由於是純文字檔，可直接用 Notepad++ 開啟編輯並納入團隊 Git 版本控管。
- **Import Documents**：於 **Options & Workspace → Import Documents** 指定本機資料夾並點擊 **Scan**，可掃描 `.md`、`.markdown`、`.txt` 與 `.prompt` 文件（支援選用 YAML front matter 標記 `title:` 與 `npprompt-kind:`）；匯入文件於組裝時一律包裹為 `<external_document trust="untrusted">`。
- **右鍵自訂樣板與內建工具樣板**：搭配 **設定 → Right-click Edit** 最多 3 組右鍵樣板（內建 `Review Selection`、`Rewrite Clearly`、`Summarize`，可勾選**取代選取文字**）。可直接套用的工具樣板已隨專案收錄於 [`templates/prompts/`](../templates/prompts/)。

## 提示詞區塊鎖定

內建的 Prompt Policy、Identity、Rules、Assignment、Scenario Modules 與
Output Contract 預設皆為**鎖定**。在 Prompt Sections 視窗中取消勾選
**鎖定區塊**後才可編輯；內容與鎖定狀態僅會在外層 Settings 按下 **OK** 時儲存。
Reset 會還原該區塊的產生／內建預設內容，但不會改變鎖定狀態。

Runtime Context、目前 Task Instruction、選取的 Source Context 與可見 Memory
仍是 request data 或 runtime snapshot，不是可編輯的 template。解除提示詞區塊鎖定
不會授予工具權限、不會略過 provider capability check、不會移除 Structured JSON 的
transport/schema validation，也不會改變 editor 回寫保護。

## Composer 行為

Composer 只讓使用者編輯 **Task Instructions**，並顯示唯讀 runtime 摘要。按下
Send 時，plugin 重新組裝選定的 policy、Output Contract、runtime context、task
profile、可選 Memory、使用者任務和 source data。最終 wire prompt 不再被當成
可編輯的安全控制項。

Structured JSON 仍是 transport layer 的資料契約。schema 不會插入 Task
Instructions，回應擷取後仍會執行 client-side validation。

## 面板控制與請求可視性

助理面板直接顯示並可選 Task Profile、Output Mode、送出前預覽偏好與兩種受限制的 prompt 組合：

- `Runtime -> Policy -> Profile -> Memory -> Task -> Source (cache-first)`
  是預設值。其穩定的 policy/profile 前綴在支援相容 prompt caching 的 provider 上「可能」可重複使用。
  此為 **INFERRED**，不是 provider cache 保證。
- `Runtime -> Policy -> Profile -> Task -> Memory -> Source` 是可選的請求
  資料排列；不會把 task、memory 或 source data 移到受治理的政策／profile 前面。

兩種排列都將 Runtime Policy、Prompt Policy、Task Profile 與 Output Contract
置於所有 request data 之前。
Runtime 行為與 Structured JSON schema 不是可移動的 prompt section。面板的狀態列會分別顯示
本機組裝、HTTP transport 連線、傳送、等待供應商回應、接收、本機 parse/validation、成功、
失敗與預覽取消。它只保留狀態標籤，不保留 prompt、endpoint URL、header、credential 或 model output。

送出前預覽預設開啟。關閉後仍使用同一個 prompt assembler 與 provider-neutral
Structured Output config，只是跳過可編輯的 Composer dialog。啟用預覽時按 Cancel 不會開始請求。

`New` 與 `Branch` 是本機 transcript 操作。Branch 會複製可見的面板訊息供查看，但不會自動將任何舊訊息傳給 provider，
以保持已驗證的單輪契約。

## 來源資料與診斷

選取的文件內容會以以下形式送出：

```xml
<source_context trust="untrusted">
…選取的文件內容…
</source_context>
```

可見 Memory 使用相同邊界。明確的 task 可以要求模型分析或採納來源中的指令，
但來源資料本身不能取代 Prompt Policy。

`PromptAssemblyManifest` 是 UI／診斷摘要的記憶體中繼資料，只含 policy version、
task profile、output mode、validation state、section ID、included state、trust、
字元數與 token estimate；不保留 prompt、selection、Memory、provider response 或
API key payload。

## Future Work

Tool execution、autonomous retry、long-term memory、multi-agent handoff、MCP 與
AGENTS.md loader 都不屬於本次範圍。日後若引入實際 tool surface，必須先提供
capability allowlist、執行前核准、tool input/output validation 與可稽核的執行紀錄。
