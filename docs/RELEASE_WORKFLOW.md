# NppAIAssistant Release Workflow

適用專案：`pingqLIN/NppAIAssistant` · 正式發佈架構：`Windows x64`

> 本文件聚焦 **NppAIAssistant 專屬的發佈邊界、套件供應鏈一致性與 Notepad++ Plugins Admin 審核門檻**。個別版本的實際 Commit SHA、驗收紀錄與阻塞項目應記錄於 `docs/releases/<version>-release-plan.md`。

---

## 1. 供應鏈可追溯性原則（核心契約）

本專案正式發佈必須滿足以下 **單一雜湊鏈完全一致**；任何一環不符即判定為 `NO-GO`：

```text
reviewed source commit
  -> DLL FileVersion / ProductVersion (src/NppAIAssistantVersion.h)
  -> canonical x64 ZIP bytes (scripts/package-npp-ai-plugin.ps1)
  -> canonical ZIP SHA-256
  -> immutable Git tag (vX.Y.Z.W)
  -> GitHub Release asset
  -> post-download Release asset SHA-256
  -> notepad-plus-plus/nppPluginList (src/pl.x64.json) entry id
```

### 不可違反的專案紅線
1. **單一正式封裝來源（Package Once, Promote Same Bytes）**：同一版本與架構僅由 `scripts/package-npp-ai-plugin.ps1`（於 `.github/workflows/release.yml`）產生唯一一份正式 ZIP，不得另建獨立壓縮流程或事後替換資產位元組。
2. **公開 Tag 不可變**：已公開的 `vX.Y.Z.W` tag 不得移動或重寫；若發布後發現問題，一律遞增版號重新走完整發佈流程。
3. **不以本機 ZIP 推測遠端 Hash**：提交 Plugins Admin 前，必須從公開的 GitHub Release URL 重新下載並驗證 SHA-256。
4. **上游 PR 明確核准**：未經維護者明確核准，不得自動向 `notepad-plus-plus/nppPluginList` 送出正式 PR。
5. **高風險語意衝突需人工核對**：整合分支時，對 resource ID（`NppAIAssistantResources.h`/`.rc`）、provider enum、Notepad++ hooks 與 Settings UI 的衝突不得機械式套用 `ours`/`theirs`。

---

## 2. 專案專屬發佈關卡

### 2.1 版本凍結（Version Freeze）
- 單一版本來源：`src/NppAIAssistantVersion.h`（確認 `NPPAI_VERSION_*` 與目標 tag、ZIP 檔名、release notes 一致）。

### 2.2 x64 建置、測試與安全回歸
1. 確認使用靜態執行期（`MultiThreaded` CRT，避免可攜版 Notepad++ 缺少 VC++ 轉散發套件）：
   ```powershell
   cmake -S . -B build/x64/Release -A x64
   cmake --build build/x64/Release --config Release
   ctest --test-dir build/x64/Release -C Release --output-on-failure
   ```
2. 執行安全與回歸檢核，並記錄產出 DLL 版本與 SHA-256：
   ```powershell
   .\scripts\verify-security-regressions.ps1
   $dll = 'build\x64\Release\plugins\NppAIAssistant\NppAIAssistant.dll'
   (Get-Item $dll).VersionInfo | Format-List FileVersion,ProductVersion
   Get-FileHash $dll -Algorithm SHA256
   ```

### 2.3 隔離版 Notepad++ x64 實機驗收
請在隔離的可攜版 Notepad++（搭配 `NPPAI_CONFIG_DIR` 獨立測試目錄，勿覆寫日常安裝與既有設定）驗證以下本專案核心行為：

| 驗收項目 | 預期結果 |
| --- | --- |
| 外掛載入／卸載 | 無 crash、無卡死，工具列圖示正常顯示 |
| 四分頁 Settings 與交易儲存 | `AI Services`、`Prompt & Behavior`、`Options & Workspace`、`Right-click Edit` 排版無錯位；`Apply`／`OK`／`Cancel` 行為正確 |
| 右鍵修飾鍵與原生選單保護 | 一般右鍵、`Shift+F10` 與鍵盤 `Menu` 鍵維持原生選單；選取文字＋設定修飾鍵（預設 `Ctrl`）才開啟 AI 選單 |
| 服務端點與模型驗證 | LM Studio 本機迴路與 OpenAI 相容端點可探索／驗證；切換服務或模型移除時會失效舊模型選擇，不靜默回退 |
| 單步 Undo 與寫入保護 | 支援的插入／取代可單步復原；唯讀或已變動文件受保護 |

### 2.4 唯一正式封裝與就緒檢查
```powershell
.\scripts\package-npp-ai-plugin.ps1 -Platform x64 -Configuration Release -Version <X.Y.Z.W>
.\scripts\smoke-package-install.ps1
.\scripts\verify-release-readiness.ps1 -Platform x64 -Configuration Release -Version <X.Y.Z.W>
Get-FileHash .\dist\NppAIAssistant-<X.Y.Z.W>-x64.zip -Algorithm SHA256
```

**ZIP 內容必備條件**：
- 壓縮檔根目錄直接包含 `NppAIAssistant.dll`，且**不含 `.pdb`**。
- DLL `FileVersion` / `ProductVersion` 與套件版號完全相符。
- 隨附 `.zip.sha256` 校驗檔，且雜湊值與正式 ZIP 一致。

### 2.5 CI 職責分工
- `.github/workflows/CI_build.yml`：日常建置與測試驗證，不建立 GitHub Release。
- `.github/workflows/release.yml`：唯一正式發行產線，呼叫 `scripts/package-npp-ai-plugin.ps1` 建立 canonical x64 ZIP，推送 tag 後上傳同一份位元組並重新下載核對 SHA-256。

### 2.6 上架後雜湊核對與官方 `nppPluginList` 驗證
1. Tag 推送並完成 GitHub Release 上架後，從公開直連 URL 重新下載 ZIP 並驗證 `SHA-256` 與封裝前完全一致：
   ```powershell
   $asset = 'https://github.com/pingqLIN/NppAIAssistant/releases/download/v<X.Y.Z.W>/NppAIAssistant-<X.Y.Z.W>-x64.zip'
   $out = Join-Path $env:TEMP 'NppAIAssistant-release-x64.zip'
   Invoke-WebRequest -Uri $asset -OutFile $out
   Get-FileHash $out -Algorithm SHA256
   ```
2. 依官方 [notepad-plus-plus/nppPluginList](https://github.com/notepad-plus-plus/nppPluginList) 最新 `pl.schema` 與 `validator.py` 僅更新 `src/pl.x64.json` 對應項目：
   - 以 `scripts/validate-npp-plugin-entry.ps1` 與官方 `python validator.py x64` 驗證 schema、直連 HTTPS 下載、SHA-256、根目錄 DLL 與版號唯一性。
   - 在隔離可攜版 Notepad++ 完成 Plugins Admin 本機安裝／更新實測。
   - 經維護者明確核准後再提交上游 PR。

---

## 3. 回滾與異常處理

- **Tag 推送前失敗**：不打 tag；修正後重跑受影響關卡。
- **已公開 Tag 或 Release 異常**：不移動 tag、不原地覆蓋資產；改發新修補版號（如 `0.3.0.1`）重跑完整流程。
- **下載後 Hash 不一致**：視為供應鏈異常，立即中止 Plugins Admin 提交並追查來源；絕不修改 JSON `id` 去迎合不明檔案。

---

## 4. 發佈前確認清單

- [ ] `src/NppAIAssistantVersion.h` 版本已凍結且與目標版號一致
- [ ] x64 Release 建置、`ctest` 與 `verify-security-regressions.ps1` 全數通過
- [ ] 隔離版 Notepad++ x64 實機驗收矩陣通過
- [ ] `package-npp-ai-plugin.ps1`、`smoke-package-install.ps1` 與 `verify-release-readiness.ps1` 通過
- [ ] Git tag 與 GitHub Release 上架完成，公開資產下載重驗 SHA-256 一致
- [ ] `nppPluginList` `validator.py x64` 與 Plugins Admin 本機安裝／更新實測通過
- [ ] 取得維護者明確核准後提交上游 PR
