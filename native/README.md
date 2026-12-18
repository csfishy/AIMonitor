# AI Monitor 原生 C++ 版 v0.4.2

[下載 Windows x64 單檔](https://github.com/csfishy/AIMonitor/releases/latest/download/AIMonitor-win-x64.exe) · [發行說明](https://github.com/csfishy/AIMonitor/releases/latest)

## 自己做一隻桌面精靈

從「設定 → 精靈模組」進入[精靈管理中心](CENTER.zh-TW.md)。可先匯入 [露瑪 Luma](../creator-kit/Luma.aimon-pet)，預覽動作、試聽音效，再為 Codex 和 Claude 分別指定固定造型或隨機名單。變更會套用到新出現的精靈。

![管理中心預覽露瑪](../docs/screenshots/v042-center.png)

1. 按「創作與分享」，選擇文字創作或參考圖片。點標題列的燈泡可開始 11 步導覽。
2. 選擇創作方案。右側列出含快取的輸入、輸出與總用量。圖片完整方案各有一筆實測，其他方案依動作數與各模型的實測比例推估。[查看估算方式](../creator-kit/README.md)
3. 選「交給 Codex」或「交給 Claude」。請使用桌面版的本機程式開發模式，確認草稿、資料夾及圖片路徑後自行送出。若無法填入，先檢查輸入框，再用「複製提示詞」和「複製圖片」手動貼上。
4. 指令會要求 AI 完工時列出檔案完整路徑。從「創作紀錄」查看驗證結果，或將 `.aimon-pet` 拖入管理中心，匯入並預覽後再套用。

![參考圖片與模型用量](../docs/screenshots/v042-reference-dark.png)

![操作指南示範創作方案](../docs/screenshots/v042-tour-plan.png)

建立草稿或複製提示詞會將規格、草稿和參考圖副本保留在 `%LOCALAPPDATA%\AiMonitorNative\Creations`。送出前請確認所選 AI 可以讀取這些檔案。一般模式會依創作識別碼配對本機任務紀錄。可匯出模組檔分享，請先檢查內含素材及授權。此版尚未開放雲端投稿。[模組規格](PACKS.zh-TW.md)

手動更新前請先結束所有舊版系統匣程序。`--help`、`-h`、`/?` 只顯示說明，未知參數不再啟動監測。

## 桌面互動

點一下完工精靈或結果卡，就能請求開啟對話。系統接受請求或喚回視窗後，精靈會揮手飛回系統匣。若開啟失敗，結果卡會留下來讓你重試。只想收起精靈，請按 ×。一般聊天只能切回原視窗，未必能切回指定對話。[查看各模式的支援範圍](NAVIGATION.zh-TW.md)

啟用「精靈音效」後，按下主精靈就會聽到一聲「啵」，拎起再放手，落地時還會響一聲。五種音高輪流播放，短按只響一次。

長按或拖曳主精靈，牠會縮起小手，兩腳交替輕踢，放開後輕輕彈回原本的動作。

![拎起精靈的動畫預覽](../docs/screenshots/companion-lift.gif)

首次從 v0.2.8 或更舊版本升級時，請先在舊版關閉「開機時自動啟動」並結束程式。啟動新版後，可從系統匣右鍵選單重新啟用。供早期測試版更新的 `AIMonitor-native.exe` 與正式單檔內容相同，擇一執行即可。

面板會在系統匣所在螢幕的工作區右下角開啟，與右側及底部各保留 8 像素的間距，並依 Windows 顯示比例調整。

程式使用 Win32、Direct2D、DirectWrite、WIC 和 WinMM，以 MSVC 靜態連結 C/C++ 執行階段。適用於 Windows 10/11 x64。

## 快速上手

- 直接執行 `AIMonitor-win-x64.exe`。系統匣上方綠色是 Codex，下方橘色是 Claude。優先顯示每週剩餘額度，沒有週額度時顯示 5 小時額度。滑鼠停留可查看重置時間。
- 左鍵開啟面板。點選 Codex 或 Claude，切換「任務」與「額度歷史」。第一次掃描若有大量紀錄，請等候載入提示消失再核對總數。載入期間的近期清單可能尚未彙整完所有子任務。
- 齒輪內可以調整主題、語言、不透明度、桌面互動、音效、點擊精靈開啟對話與閒置主精靈上限。右鍵選單有「預覽精靈互動」、手動更新額度、開機啟動、程式更新及結束。
- 若舊版仍在執行，請先從舊版的系統匣選單結束，以免同時看到兩組精靈或重複查詢額度。
- 只想看效果，可在執行檔所在資料夾開啟 PowerShell，執行 `.\AIMonitor-win-x64.exe --demo`。使用模擬資料，不讀取帳號或任務紀錄、不寫入使用者設定、不檢查更新。預設會播放音效。約 12 秒後可點擊結果卡收起精靈。

若 Codex 或 Claude 卡片顯示「無法取得額度」，請按該卡片的「設定說明」。可以開啟「官方說明」或使用「複製指令」；Codex 請用 ChatGPT 帳號登入 Codex 桌面版或 CLI，Claude 請在 Windows 版 Claude Code 登入訂閱帳號。完成後回到設定說明按「重試」，重新查詢該服務的額度。

## 體驗精靈互動

1. 先用示範模式觀察兩隻主精靈、迷你精靈、引導紙飛機、完工及音效。把兩隻拖近，確認結果卡可以各自關閉。移入、移出精靈確認瞇眼。保留結果約 45 秒與 2 分鐘觀察提醒。
2. 用一般模式在 Codex Desktop 及 Claude Code 各送出一個短任務。等待精靈完工，再在同一對話繼續，確認沿用精靈。將結果與「任務」的時間及 Token 明細比對。
3. 在 ChatGPT 或 Claude 桌面程式的一般聊天畫面送出訊息。這類回覆透過 Windows 協助工具介面觀察按鈕，只顯示偵測到的耗時與完成時間。介面改版、最小化或回覆太快可能漏判。
4. 測試不同 DPI、雙螢幕、淺色與深色、剪貼簿 PNG、匯出 CSV 和登出後的額度指引。請避免於分享畫面時顯示私人任務摘要。

## 資料與更新

一般模式首次啟動會從 `%LOCALAPPDATA%\AiMonitor` 複製已有的面板偏好、額度歷史、通知與更新設定至 `%LOCALAPPDATA%\AiMonitorNative`，缺少的檔案才會複製。開機啟動分開使用目前使用者的 Run 項目 `AIMonitorNative`。程式使用原有 Codex / Claude 登入環境，與原版共用供應商的登入狀態。Claude 到期時會嘗試透過已安裝的 CLI 更新授權。任務內容不會上傳到 GitHub。

保留自動及手動檢查 GitHub 發行版本的功能。只接受版本較新的 `AIMonitor-win-x64.exe`，須有相符的大小與 SHA-256，並由使用者選擇安裝。更新需使用可寫入的資料夾，成功替換時舊檔保留為 .previous 備份。尚未以實際的新原生發行版驗證線上替換與重啟。

## 從原始碼建置與驗證

需要 Visual Studio 的「使用 C++ 的桌面開發」及 Windows SDK。進入儲存庫的 `native` 目錄。

```powershell
.\build.ps1
Start-Process .\bin\AIMonitor-win-x64.exe -ArgumentList '--self-test' -Wait
Start-Process .\bin\AIMonitor-win-x64.exe -ArgumentList '--smoke-test' -Wait
```

- `--self-test` 使用模擬資料，在目前目錄產生測試報告、面板與精靈預覽 PNG，並測量 1、10、30 隻精靈的離屏繪製時間。數值不代表實際常駐 CPU 使用率。
- `--smoke-test` 會短暫開啟靜音示範視窗並自行關閉。確認 `smoke.log` 與 `selftest.txt` 最後一行均為 PASS。
- `--scan-check` 讀取本機真實紀錄，輸出 `scan.txt` 及兩份僅含完成時間與 Token 數的清單。請只在私人測試目錄執行，避免散布這些紀錄。

## 授權

AIMonitor 沿用儲存庫的 MIT 授權。內嵌 nlohmann/json 3.12.0 、miniz 和 Zstandard 1.5.7 解碼器，授權見 [vendor](vendor)。音效由原版 CompanionFoley 合成後保存為 21 份 WAV。精靈沿用原始圖集，以原生程式實作動畫、位置、瞇眼與互動。字型排版、動作曲線和視窗避讓可能與原版有差異。
