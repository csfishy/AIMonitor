# AIMonitor Preview 6｜Claude 平台開發與驗收交接

> 本交接已完成，以下保留原始需求。後續請參閱 [Preview 6.1 整合與驗收紀錄](claude-preview6-pr14-acceptance.zh-TW.md)，不必重新建立修正分支或提出 PR。

本文件可獨立使用，不需要先前對話或舊交接檔。請在獨立工作區審查、修正、建置並以合成資料驗證 Claude 專屬功能。完成後推送修正分支，向開發分支提出 PR，由 Codex 複審整合。請用台灣繁體中文回報。

## 1. 建立工作區

| 項目 | 內容 |
|---|---|
| Repository | [csfishy/AIMonitor](https://github.com/csfishy/AIMonitor) |
| 目標分支 | `feat/cloud-review-v080` |
| 程式碼基準 | [471435b92351b85401188e65f3eb639a27dabd74](https://github.com/csfishy/AIMonitor/commit/471435b92351b85401188e65f3eb639a27dabd74) |
| 產品版本 | Windows x64 原生 C++，v0.9.0 Preview 6，FileVersion 0.9.0.11 |
| 新分支 | `fix/claude-preview6` |
| 建議新目錄 | `$HOME\AIMonitor-claude-preview6` |
| 既有驗證基準 | 787 項原生自我測試通過，Python 隔離歷史掃描通過。真實 Claude Desktop 行為仍待授權驗證。 |

以包含本文件的遠端分支最新提交為起點。文件提交會使 HEAD 與程式碼基準不同。請確認基準是其祖先，再檢查後續差異。若只有文件變動可直接繼續。若有程式變動，先確認相容性，保留其他人的修改。基準不在歷史中或有無法安全解決的衝突時，先回報。

在既有 AIMonitor 儲存庫使用 PowerShell 執行。先核對 origin 指向上表專案。不要切換現有工作區的分支。

~~~powershell
git remote get-url origin
git status --short --branch
git worktree list
git fetch origin
if ($LASTEXITCODE) { throw 'Fetch failed' }
$base = '471435b92351b85401188e65f3eb639a27dabd74'
$target = 'origin/feat/cloud-review-v080'
git merge-base --is-ancestor $base $target
if ($LASTEXITCODE) { throw 'Unexpected baseline' }
git diff --stat $base $target
git log -1 --oneline $target
git branch -a --list '*fix/claude-preview6'
~~~

確認分支及目錄尚未使用後再建立。若已存在，先查明歸屬與進度，勿覆蓋、刪除或強制重建。

~~~powershell
$dir = Join-Path $HOME 'AIMonitor-claude-preview6'
git worktree add -b fix/claude-preview6 $dir $target
if ($LASTEXITCODE) { throw 'Cannot create worktree' }
Set-Location -LiteralPath $dir
git status --short --branch
git rev-parse HEAD
~~~

[PR #13](https://github.com/csfishy/AIMonitor/pull/13) 的 `dae1410` 修正已整合到此基準，包含回覆歸屬、引導切分、歷史快取 v3、中途接續及恢復保護。另有 Codex 補強的中途首筆即完成、引導或拒答，以及 #4 初步修正。**不要重新套用 PR #13，也不要從 Preview 5 的 1908b0d 或舊修正工作區開始。**

## 2. 作業界線

- 只在新工作區修改。保留其他工作區、分支、未提交和未追蹤檔案。不得 reset、stash、強制推送或清除他人資料。
- 允許讀取公開專案與 Issue、執行離線合成測試、提交新分支及建立 PR。不得修改 main、直接推送目標分支、合併 PR、關閉 Issue、變更版本號、發布 Release 或部署服務。
- 只使用合成資料。不得讀取真實對話、帳戶資料、Cookie、權杖、OAuth 憑證、`.credentials.json`、IndexedDB 或使用者剪貼簿。不得上傳私人內容、使用未公開的 Claude 網路 API、新增遙測或呼叫其他 AI 服務。即使另獲實機測試許可，也不可改寫 Claude 的本機資料。JSON 使用 UTF-8。
- 實際操作 Desktop、CLI、登入、觸發深層連結、開啟真實工作階段或發送訊息之前，先明確說明範圍並另取得使用者授權。不得代答權限詢問。不要為了驗證而直接啟動日常監測模式。
- 以最小修改處理 Claude 邏輯。保留 Codex、ChatGPT 行為、精靈動畫與音效、模組格式、玻璃介面、雲端服務及發布流程。共用程式有必要變更時，說明原因並補跨平台回歸測試。大型設定介面改版交由 Codex，先交付資料模型及必要介面契約。

## 3. 依優先順序處理 Issue

先閱讀連結中的最新描述及討論，對照目前程式碼。既有修正若已符合要求，以驗證和補測為主。將程式證據、設計選擇與待實測假設分開記錄。

### [#4](https://github.com/csfishy/AIMonitor/issues/4)　Desktop Code 重複生成精靈

檢查 `native/chat.hpp` 的 ClaudePage、State::observe、monitor，以及 `logs.hpp`、`companions.hpp` 的事件歸屬。

- 一般聊天用 Windows UI Automation（UIA）觀察視窗，Code 用本機 transcript。現有修正依文件路徑、已選分頁及 Code 控制項判斷。Code 或 Cowork 訊號優先，無法確認時暫緩觸發聊天。檢查這個策略是否漏掉正常聊天，勿僅憑停止按鈕、標題、時間相近或相同 PID 合併任務。
- 測試 UIA 與紀錄先後抵達、重複事件、暫時缺少路徑、舊分頁訊號殘留、切換分頁、最小化、視窗關閉及不同語系。切換分頁不應誤發成功通知。
- 一個 Code 主任務僅一隻主精靈。兩個獨立 Code 任務仍有兩隻。不同視窗的一般聊天與 Code 可並行。子代理對應正確主體並呈現迷你精靈。一般聊天缺少可靠 ID 或用量時，只顯示可觀察的耗時與完成時間。保留 ChatGPT 行為。

### [#9](https://github.com/csfishy/AIMonitor/issues/9)　多帳號與組織的釘選同步

檢查 `pins_claude.hpp` 的 Cache::scan、Validation、watch，及 `pins.hpp`、`pins_usage.hpp`、`tokenbar.hpp`。

- 既有 Desktop 19.39161.4 研究顯示 Code 釘選來自 `claude-code-sessions/{account}/{workspace}/local_{uuid}.json`。考慮 Claude-Data 等資料根目錄。只納入 isStarred 為 true 且 isArchived 不為 true 的項目。正常流程只監看工作階段目錄，不解析 LevelDB 或依賴 pinnedOrder。
- 每次只選一個帳戶與工作區範圍。評估經驗證的存活 Desktop 工作階段 hostSessionId 能否唯一對應目錄。不得單靠資料夾更新時間、名稱或標題推定。出現多個目錄時，有唯一證據就繼續同步。無法判定時明示原因並提供安全的選擇或恢復途徑，避免無限暫停或顯示其他帳號資料。
- 切換帳戶時隔離別名、釘選、標題、用量、排序及快取，避免舊非同步結果回寫。單檔損壞僅略過該檔。相同來源必須連續兩次讀到有效空集合且相隔至少 10 秒才清空。讀取失敗不能當作空集合。切換來源後重新計時。
- `pins-cache.json` 保存 AIMonitor 本機排序。保留既有相對順序與拖曳結果，新增置尾、取消移除。介面不可宣稱同步 Claude 排序。測試單一範圍、多範圍、歧義、登出殘留、切換、損毀、離線後恢復及重新啟動。

### [#11](https://github.com/csfishy/AIMonitor/issues/11)　Desktop 備援額度與浮窗一致

本次採用的顯示規則為 **Desktop 有新鮮有效讀值時，面板與浮窗都應顯示**。保留 OAuth 錯誤與來源標記供診斷，不可僅因整體 q.error 非零就隱藏有效週期。追查 `services.hpp` 的 claudeQuota、mergeQuota、onQuota，`chat.hpp` 的 desktopUsage，及 `panel.hpp`、`tokenbar.hpp` 的 quotaDial、`quota_tip.hpp`。

| 狀態 | 規則 |
|---|---|
| Value | 有效數值。保留利用率 47.1 對應剩餘 52 的既有測試。 |
| Idle | 利用率 0 且 resets_at 為空，顯示 100 與「尚未開始計時」。 |
| NotReported | 成功回應的 five_hour 缺欄、null 或利用率非數字，顯示「—／未提供」。不得推論方案不適用。 |
| Cached | 只在錯誤時採用仍有效的舊值，保留原始取得時間及來源。無重置時間的 Idle 快取最長五小時，重試不得延長。 |
| Unknown | 無法判定時不虛構百分比或重置時間。 |

- 分開處理完整 API 回應與 Desktop 單一週期更新。成功未回報不得沿用舊 API 值。Desktop 兩個週期分次抵達、順序顛倒或只取得一個時，不得抹除另一個仍有效的週期，也不能回復過期資料。
- 浮窗優先採用有效五小時額度，否則使用有效週額度。兩者皆無可用資料才隱藏該提供者。保留單一大圓環、中央純數字、玻璃底色與懸停資訊，標明來源、快取時間與可得的重置時間。中英文使用 tr()，同步更新必要說明。測試過期邊界、服務恢復和 Codex 不受影響。

### [#12](https://github.com/csfishy/AIMonitor/issues/12)　六項顯示與維護性審查

逐項交付修正或有依據的保留理由。需實測或涉及高風險變更時，列出驗收步驟與建議，勿直接擴大權限。

1. 檢查 `nav::allowedUri` 的一般聊天 URI 是否為未驗證且無使用者的分支。若移除，同步處理呼叫端及測試，保留原視窗喚回。
2. 檢查 Desktop 在背景時只閃工作列的可能原因。優先針對已驗證程序處理，不要無條件授予 ASFW_ANY。未經授權不得實機觸發。
3. 區分成功但兩週期都未提供、無效回應及傳輸錯誤。前者不應被誤判為錯誤並顯示舊快取。
4. 同一 message.id 的公開文字可能分散多行。保留順序、去除重播或累積前綴，避免只留下 end_turn 最後一行，亦不可把工具迴圈的進度混進最終答案。
5. 將斜線指令的 command-name 等標記轉為可讀提示詞，不讓系統注入紀錄開啟新回合。
6. 審查創作草稿使用 UIA Invoke 開啟 New session 的語系限制。優先採用可靠的控制項身分，無法確認時停止並保留草稿。不得覆寫既有輸入或自動送出。

## 4. 跨功能驗收

### 即時時間軸、成果與詢問

檢查 `logs.hpp` 的 Reader、narration、Timeline 和 `integrated.hpp` 的 Reply::read、fetch、buildPages、selectPage、applyPage、change。建立同名對話 A、B，A 的兩個回合與一個子代理。讓 B 的檔案較新，交錯寫入紀錄。

- 逐筆比對 sessionId、hostSessionId、parentUuid、提示 UUID 及 `cl:<sessionId>:<uuid>`。指定回合找不到回覆時只顯示自己的摘要或缺少回覆提示。只有休眠召回的 rest: 情境可選該對話最新成果。
- 覆蓋 text、多段 content、tool_use、tool_result、pause_turn、end_turn、stop_sequence、max_tokens、refusal、error、中斷、壓縮摘要與引導。辨識 isSidechain、isMeta、來源及 API 錯誤。測試中途啟動、尾端 4 MB 內外是否有原始提示，以及首筆新事件是引導、完成或拒答。
- 僅呈現給使用者看的公開進度。排除 thinking、redacted_thinking、內部推理、隱藏提示、工具參數、原始輸出及敏感資料。一般文字不自動開啟連結或遠端圖片。
- 工作中依時間排序，去除重複，最新訊息保持高亮與呼吸光點。手動上捲暫停跟隨，按「新訊息」返回。等待使用者回覆時，進度事件不可蓋掉問題。答案和核准只在原始應用處理。
- 完成後自動顯示完整成果，預設收合「作業過程」。歷史重播與即時歸屬一致。驗證快速翻頁、關閉重開、切換對話、圖片載入競態、釘選、縮放、原始提示詞、表格、程式碼和圖片放大。複製回覆只包含最終內容。
- 保留有界記憶體和增量監看。現行每回合上限為 512 則、合計 262,144 個 UTF-16 碼元、單則 32,768 個碼元。長任務不應因每次更新重新掃描全部紀錄。

### 用量與歷史

- 檢查 `logs.hpp`、`history_index.hpp`、`history_billing.hpp`、`pins_usage.hpp` 與創作實耗配對。核對 message.id、requestId、entrypoint、toolUseResult、主子代理與別名。分別核算 input_tokens、cache_creation_input_tokens、cache_read_input_tokens、output_tokens。不能將重播、增量與最終累計重複相加。
- 同一工具迴圈的引導要留在原回合。保留 11 + 21 = 32 的合成案例，下一個獨立提示另計。測試子代理重複記錄、相同訊息分段、不同請求、重啟、半行 JSON、檔案截短、快取重建與增量更新。即時、歷史、浮窗趨勢和創作實耗在相同範圍下應一致。缺值不得誤報為零。
- 歷史索引 v3 首次可能重新掃描。若再更動快取格式，說明相容性及重建成本。

### 導回原對話與創作草稿

- 檢查 `navigation_target.hpp`、`navigation.hpp`、`navigation_claude.hpp`。Desktop Code 使用驗證過的 hostSessionId 請求 continue。失敗不可自動啟動 CLI。Windows 接受 URI 只代表送出請求，未必完成導航。
- CLI 存活時只能定位可確認的終端機。無法確認生命週期、PID 重用、映像路徑無法讀取、程序列舉不完整、工作階段登記遺失或損毀時，禁止冒險恢復。核對 resumeClear、cliIdle、同一工作階段的競爭及連點保護。不可產生第二個寫入者。
- 一般聊天無可靠 ID 時只喚回已驗證的原視窗。檢查 `draft.hpp`、`creator_ui.hpp` 和 `creator.hpp` 的草稿填入、參考圖、焦點轉移、取消、失敗復原及創作識別碼。成果視窗唯讀，創作草稿由使用者自行送出。

## 5. 建置與驗證

優先修改上述 `native/` 檔案及 `pins_claude_test.hpp`、`test.hpp`、`test_pins.hpp`、`test_history.py`。其他檔案有必要才改。保留既有測試與驗收強度，每項修正加入可重現的合成案例。不要刪除、跳過或放寬舊測試來取得通過結果。

從新工作區根目錄執行。使用可用的 Python 3，以下先尋找本機 Codex 隨附的 Python。只執行隔離模式，將測試輸出留在儲存庫外。測試使用獨立 PowerShell 工作階段，結束後關閉該工作階段，以免測試用環境變數影響 Git 操作。

~~~powershell
$ErrorActionPreference = 'Stop'
$py = Join-Path $HOME '.cache\codex-runtimes\codex-primary-runtime\dependencies\python\python.exe'
if (!(Test-Path -LiteralPath $py)) { $py = (Get-Command python -ErrorAction Stop).Source }
& .\native\build.ps1
if ($LASTEXITCODE) { throw 'Build failed' }
$exe = (Resolve-Path .\native\bin\AIMonitor-win-x64.exe).Path
$history = (Resolve-Path .\native\test_history.py).Path
$qa = (New-Item -ItemType Directory -Path (Join-Path $env:TEMP ('aim-qa-' + [guid]::NewGuid().ToString('N').Substring(0,8)))).FullName
foreach ($key in 'USERPROFILE','HOME','LOCALAPPDATA','APPDATA','CODEX_HOME','CLAUDE_CONFIG_DIR','TEMP','TMP') {
    $path = (New-Item -ItemType Directory -Path (Join-Path $qa $key)).FullName
    [Environment]::SetEnvironmentVariable($key, $path, 'Process')
}
$p = Start-Process -FilePath $exe -ArgumentList '--self-test' -WorkingDirectory $qa -WindowStyle Hidden -Wait -PassThru
$report = Get-Content -LiteralPath (Join-Path $qa 'selftest.txt')
($report -match ' OK$').Count
if ($p.ExitCode -ne 0 -or $report[-1] -ne 'PASS' -or ($report -match ' FAIL$')) { throw 'Self-test failed' }
& $py -I -B -X utf8 $history
if ($LASTEXITCODE) { throw 'History regression failed' }
~~~

執行其他適用的隔離回歸測試前，先確認不會使用真實資料、網路服務或日常工作階段。報告實際命令、通過數、失敗原因、未跑項目和限制。合成測試通過不能代替實機驗收。

## 6. 交付與後續驗收

1. 在新工作區確認分支及 `git diff --check`。只提交有關的原始碼、文件和測試，不加入個人路徑、私有素材、日誌、執行檔、測試輸出或憑證。
2. 推送 `fix/claude-preview6`，向 `feat/cloud-review-v080` 建立 PR。使用 Refs 引用 Issue，避免自動關閉。不得直接合併。附修改摘要、Issue 對應表、檔案與函式、行為前後差異、測試結果、資安隱私考量、限制及待驗收項目。
3. 提供可轉交 Codex 的繁體中文報告。列出 PR 連結、來源與目標分支、基準及最終 commit hash、各問題處理結果、未解決原因、共用檔案衝突風險、需要 Codex 接手的部分，以及是否建議進入下一個 Preview。區分「已驗證」、「程式碼推論」、「待實機確認」。
4. 實機驗收計畫至少涵蓋 Chat 與 Code 並行、兩個 Code 任務與子代理、多帳戶切換、Desktop 備援額度、工具迴圈中引導及中途啟動、Desktop 導回失敗與 CLI 存活／退出。每項附操作、預期、可能副作用和所需授權。未授權的項目只列計畫。

由 Codex 負責最終跨功能審查、整合、Windows 封裝及後續發布安排。
