# NppAIAssistant 0.3.0.0（Windows x64）

NppAIAssistant 在 Notepad++ 內提供 AI 工作台。你可以選擇 AI 服務、組裝提示詞，並先檢查回覆，再決定是否寫入編輯器。

## 安裝或升級

1. 使用 x64 版 Notepad++。先儲存手邊文件，再關閉所有 Notepad++ 視窗。
2. 若是升級，請先將舊版 DLL 與外掛設定備份到 `plugins` 目錄之外。預設設定檔位於 `%AppData%\Notepad++\plugins\config\NppAIAssistant.ini`。
3. 從 ZIP 解出 DLL，放入 Notepad++ 目錄下的 `plugins/NppAIAssistant/NppAIAssistant.dll`。啟動 Notepad++ 後，在**外掛（Plugins）**選單中找到 **NppAIAssistant**。

升級後，先開啟外掛設定，確認所選服務、模型與提示詞偏好，再送出請求。

## 設定與操作工作台

1. 在外掛設定中選擇 AI 服務與模型。視所選服務填寫基底網址及必要的 API 金鑰。
2. 開啟工作台並輸入指令，也可以選取 Notepad++ 裡的文字，再執行 AI 動作。開啟「送出前預覽」，即可檢查組裝後的提示詞及納入本次請求的內容。
3. 先檢查回覆。若要將回覆寫入編輯器，也請確認寫入位置與結果。

可在**設定**中調整提示詞區塊，控制提示詞如何組裝。**套用（Apply）**會儲存變更，設定視窗保持開啟。**取消（Cancel）**會捨棄上次成功儲存之後尚未套用的變更。預覽顯示的是預估輸入 token 數，不是服務商統計的用量或帳單數字。

## 資料與隱私

送出請求時，外掛會將組裝後的提示詞及其中帶入的內容（例如選取文字）傳給你設定的 AI 服務。該服務如何處理、保留資料或收費，由服務商決定。請使用信任的端點。若使用 HTTP，請求內容和憑證可能不經加密就送出。

已儲存的 API 金鑰由 Windows DPAPI 保護。API 金鑰只應填入專用欄位。請勿把其他機密放入提示詞偏好或已儲存的提示詞。

## 疑難排解

- **找不到外掛** — 確認 Notepad++ 是 x64 版，且 DLL 放在正確位置，再重新啟動。
- **請求失敗** — 檢查服務網址、所需的 API 金鑰及模型是否可用。可從工作台選單開啟「連線終端監看（Connection Log）」，查看在哪個階段出錯。分享診斷資訊前，請先移除憑證、提示詞及文件內容。

授權條款見套件內的 `LICENSE`。[回報問題](https://github.com/pingqLIN/NppAIAssistant/issues)。
