# AIMonitor v0.9.0 Preview 6.1｜Claude 實機驗收與修正交接

2026-12-21 · Windows x64 原生 C++ · [csfishy/AIMonitor](https://github.com/csfishy/AIMonitor)

請修正 Claude 任務提早結束、成果漏字或空白、一般聊天未顯示完成，以及中途啟動可能漏接的問題。先用合成資料重現，再修改、建置並回歸。請以台灣繁體中文回報。本文可獨立使用。

**本交接已完成。** [PR #15](https://github.com/csfishy/AIMonitor/pull/15) 與 [PR #14](https://github.com/csfishy/AIMonitor/pull/14) 已依序合併。以下保留當時的問題、分支與驗收需求，後續以[整合與驗收紀錄](claude-preview6-pr14-acceptance.zh-TW.md)為準。Preview 6.1 是修正代號，版本資源維持 Preview 6。

## 1. 文件與程式碼分屬兩個分支

| 用途 | 位置 |
|---|---|
| 讀取本文 | `feat/cloud-review-v080` 的 `docs/research/claude-preview6-1-handoff.zh-TW.md` |
| PR #14 原基準 | `8fdc65dca31e782f6983b9899ccccc05bba8773b`，已包含 PR #13 |
| 本輪程式起點 | `origin/fix/claude-preview6`，驗收時為 [eca1d234a3b3c21a7ef4de4a4827a001740dd231](https://github.com/csfishy/AIMonitor/commit/eca1d234a3b3c21a7ef4de4a4827a001740dd231) |
| 新工作分支 | `fix/claude-preview6-1`，從上列 PR head 分出，另開 PR 指向 `fix/claude-preview6`，讓差異只包含新修正 |
| Codex 本機整合 | `integration/pr14-preview6` 的 `e071ecfd9c21393bfe713ead923dccdbcf5eb7d9`，尚未推送，無需取得。由 Codex 後續整合 |

原始交接 [Preview 6](claude-preview6-handoff.zh-TW.md) 只供背景參考。分支、驗收狀態和交付方式以本文為準。請勿以開發分支直接開始修程式、覆寫 PR #14 或重套 PR #13。

在既有 clone 使用 PowerShell。先人工確認 origin 是 csfishy/AIMonitor，再執行後續指令。既有工作區的未提交與未追蹤檔案全部保留。

~~~powershell
git remote get-url origin
git status --short --branch
git fetch origin feat/cloud-review-v080 fix/claude-preview6
if ($LASTEXITCODE) { throw 'Fetch failed' }
git show origin/feat/cloud-review-v080:docs/research/claude-preview6-1-handoff.zh-TW.md
$base = 'eca1d234a3b3c21a7ef4de4a4827a001740dd231'
if ((git rev-parse origin/fix/claude-preview6) -ne $base) { throw 'Review upstream changes first' }
$work = Join-Path $HOME 'AIMonitor-claude-preview6-1'
git worktree add -b fix/claude-preview6-1 $work $base
if ($LASTEXITCODE) { throw 'Check existing worktrees and branches' }
Set-Location -LiteralPath $work
git status --short --branch
~~~

如果分支已存在，先核對其歸屬和差異。若遠端有新提交、分支消失或 PR 狀態改變，先回報變動及可行的整合方式。不得 reset、stash、強推或切換既有工作區。

## 2. 驗收證據及限制

本輪使用日常帳號中的獨立新測試對話。日常版仍在執行。另以本機整合碼建立獨立程序及資料目錄的診斷版，停用 API 額度查詢、限定 Claude，計數器每秒觀察精靈及額度週期。即時事件經過測試紀錄轉接，可能受寫入時序影響。成果以抽出的同版 `Reply::read` 逐行重播，歷史則用未加診斷碼的整合版 `--scan-check` 核對。未完成端到端 UI 點擊的部分必須另驗。

| 項目 | 已觀察到 | 仍未驗證 |
|---|---|---|
| 1. Chat、Code、子代理 | 兩個 Code 任務先後執行。A 出現一主一迷你，沒有多出聊天精靈。一般 Chat 開始時出現一隻，結束後未留下完成卡 | 三路同時執行、切換分頁期間的歸屬 |
| 2. 多帳戶 | 僅有單一日常帳戶 | 第二帳戶／組織、自動選擇與手動備援 |
| 3. Desktop 額度 | 五小時圓環出現，停止收到新讀值後閒置超過 300 秒可自動隱藏 | 週額度、週期切換、提示與面板一致性。自動重畫在本機整合版 |
| 4. 導回 | 兩套置頂精靈無法安全辨識，未點擊 | 前景、正確對話、Desktop 導回失敗 |
| 5. 引導與成果 | 兩筆歷史加總正確。指定回合的兩筆成果都缺少最後答案。中途啟動的簡化重播未觀察到精靈 | 真正工具迴圈中追加使用者引導、實際中途重新啟動、完整成果視窗 |
| 6. CLI | Claude CLI 2.1.341。獨立程序探針辨識存活、證據不足及退出，存活時拒絕恢復。確認退出後以 CLI 恢復一次，保有測試上下文 | 由精靈或浮窗觸發的完整路徑及失敗時是否拒絕另開 CLI |

### 歷史計數基準

| 測試 | 按訊息去重的主回合用量 | 子代理 | 歷史實測 |
|---|---:|---:|---:|
| A | 67,214 + 66,792 + 68,012 | 45,452 | 247,470 |
| B | 67,113 | 0 | 67,113 |
| 合計 | 269,131 | 45,452 | 314,583 |

包含快取等用量，不能據此推算費用或剩餘額度。A 的早期結果卡顯示至少 134,006，與前兩筆相符。最終歷史正確，仍須核對即時卡、成果與歷史是否收斂。原始測試副本已清除。請依下列結構自行建構合成資料，不需要私人檔案。

## 3. 優先修正項目與驗收條件

### P1-A　同一訊息的多筆終止紀錄使成果空白

**已重現。** B 的同一個 message.id 有兩筆不同 uuid，第一筆為 thinking、第二筆為 text，兩者 stop_reason 都是 end_turn。指定原提示回合時，閱讀器回報 match=true，正文長度 0。實際最後一筆有公開答案。

檢查 `native/integrated.hpp` 的 `Reply::collect/read`、`claudeRelevant`、`fetch`、`applyPage` 與 `native/logs.hpp` 的即時及歷史路徑。第一筆 end_turn 就清除 active 或 finish(Done) 可能使同一訊息後續區塊失去歸屬。請讓同一回合、同一訊息的後續區塊能更新同一份結果，包含分兩次檔案通知抵達的情況。不可只略過 thinking 或只靠固定延遲。

- 同時測試 end_turn、stop_sequence、多個文字區塊、同 uuid 重播、累積前綴、純文字單筆、缺 message.id 及只有 requestId 的情形。無可靠鍵時保守處理。
- 僅呈現公開文字和既有支援的成果。禁止顯示或記錄隱藏推理、工具內容、注入訊息。真正無公開答案時顯示安全的空狀態或該回合摘要。
- 指定回合與休眠精靈的最新回覆分開驗證。兩個連續提示、同名對話、錯誤、拒答、取消、截斷都不可借用別輪答案。

### P1-B　非同步子代理回傳後，主結果停在中間回覆

**已重現。** A 的主代理呼叫 Agent 後先送出一段 end_turn 進度文字。後續出現 isMeta 使用者事件及另一個訊息的終止區塊，最後才有真正答案。閱讀器只取得中間文字 118 字元，沒有最終標記。事件先後順序不能單獨證明歸屬，需驗證關聯鍵。

- 檢查 `logs.hpp` 的 Reader、父子關聯、`SubagentHandback`、finish 與用量歸屬，連同 `integrated.hpp`、`companions.hpp`、`pins.hpp`、`tokenbar.hpp` 的消費端核對。
- 有明確待回傳子工作時，不要提早顯示 Done。可追溯的後續回覆要歸回原提示，更新同一隻主精靈及同一筆成果。無關背景任務不得無限阻塞。說明關聯不足、逾時、退出、子代理失敗或取消時的處理。
- 驗證多個子代理亂序結束、重複通知、舊子代理在新提示後才回傳。不可把 isMeta 一律當作新提示、僅依標題或時間串接，也不可讓舊回覆覆蓋新回合。
- 一個主工作只有一隻主精靈、一次有效完成通知、一次完成音效、一筆歷史。迷你精靈維持父子關係。真正的中間進度可保留，最終正文前段不應重複出現在作業過程。

### P1-C　一般聊天完成後被當作離場

**已觀察到狀態錯誤。** Claude Desktop 出現 Stop response 時產生精靈。答案已顯示後，空白輸入框提供 Dictate，未觀察到 Send message，稍後精靈消失，完成數未增加。現行 `native/chat.hpp` 的 `State::observe` 在缺少 send 和 stop 超過 15 秒時會 Detach。這是符合觀察的可能原因，未直接記錄每次狀態轉移。

- 在可確認的一般 Chat 及同一視窗中，已看過生成狀態後，連續穩定觀察到停止按鈕消失、對話編輯器恢復且有可辨識的閒置控制項時，送出單次 ChatEnd。檢查 Dictate 等按鈕的可用性、可見性與編輯器關係。單獨出現麥克風不足以判定成功。
- 測試空白新對話、短暫缺控制項、仍有 stop、切到 Code/Cowork、視窗消失、無法判斷及中斷。不得誤判完成。保留 PR #14 連續兩次 Code 訊號才離場的規則及原有 ChatGPT 行為。
- 完成後正常呈現耗時。無法取得 Chat 用量或文字時不得虛構。

### P1-D　中途啟動可能漏接工作

**待重現。** 簡化重播保留 user/assistant、重設測試時間，於工具呼叫後啟動診斷版，再追加結果。取樣沒有看到精靈。事件裁切、監測器初始化時間及每秒取樣都可能影響結果，尚不能認定為產品缺陷。

- 檢查 `Watch::tail`、`primeClaude`、`resumeSeeded` 和歷史索引。測試既有檔案、跨寫入分段、尾端不完整行、超過 4 MB、監測器就緒後第一筆是工具結果、引導、最終文字或錯誤。
- 驗證啟動前已完成的任務不重新冒出。進行中任務有新事件後，沿用可證實的原提示 UUID 及先前用量。工具迴圈內引導維持一個回合，真正的新提示必須另開。
- 同時檢查事件序列和視窗結果。無法重現就交付測試、排除過的原因與實機觀測方案，避免猜測式修改。

## 4. 合成測試最小規格

在 `native/test.hpp` 的 `testClaudeTurns`、聊天狀態測試及 `native/test_history.py` 增加回歸案例。每列使用不同 uuid，帶入 sessionId、parentUuid、timestamp、message.role、content、stop_reason 及必要的 usage。以下為示意序列，請轉成實際格式。thinking 使用空測試區塊，禁止取用真實推理。

~~~text
B  user uB
   assistant b1  msgB  thinking  end_turn    usage 67113
   assistant b2  msgB  text FINAL-B end_turn usage 67113
   expect wanted=cl:<sessionB>:uB, body=FINAL-B, total=67113

A  user uA
   assistant a1  msg1  text PROGRESS + tool_use Agent  tool_use  usage 67214
   user tool_result linked to the Agent call
   assistant a2  msg2  text WAITING  end_turn  usage 66792
   linked child transcript with SubagentHandback  usage 45452
   user isMeta=true linked completion notification
   assistant a3  msg3  thinking  end_turn  usage 68012
   assistant a4  msg3  text FINAL-A  end_turn  usage 68012
   expect wanted=cl:<sessionA>:uA, body=FINAL-A, total=247470

C  Chat idle → Stop response → brief unknown → editor + Dictate → stable idle
   expect Begin once, ChatEnd once, same id, no Detach before completion
~~~

A 的子工作連結是合成測試前提，另建缺乏關聯及跨回合反例。B 需在 b1/b2 之間分開餵資料，並測試閱讀器已開啟後收到 b2。逐項回報修正前是否能重現及修正後結果。用量按訊息去重，同一訊息後到的修訂值應取代舊值。原本工具迴圈 11 + 21 = 32 案例也要保留。

## 5. 相容性、隱私與範圍

- PR #14 的單一工作區、存活證據優先、歧義暫停、Desktop 週期新鮮度、一般 Chat 僅喚回原視窗、CLI 安全檢查、斜線指令辨識都要保留。不要擴大導回、登入或草稿自動化權限。
- Codex 本機另有工作區選擇與快取隔離、圓環過期重畫、前景權限檢查、Timeline 訊息 ID 去重及避免空進度回填。請勿重做上述設定介面。若須修改共用檔案，保持差異集中，列出與這些修改的整合注意事項，尤其是 `Reply::read`、`Timeline`、`applyPage` 和 `test.hpp`。
- 只在新工作區使用合成資料。先前的實機授權限於已完成的驗收。不要操作 Claude Desktop、呼叫 Claude CLI、觸發 URI、讀取真實對話、工作階段目錄或憑證。不得提交私人路徑、日誌、截圖、模型內部內容、執行檔或測試輸出。
- 不變更 Codex 功能、UI 樣式、用量計算口徑或歷史格式，除非能證明必要性並先說明相容性影響。禁止以略過舊測試、延長固定等待或移除安全檢查來消除失敗。

## 6. 建置、測試及交付

PR #14 基準為 808 OK、0 FAIL，本機整合版為 829 OK、0 FAIL，兩者的隔離歷史掃描均通過。新分支以 PR #14 為基準，請列出新增案例及實際數量，無需湊到本機整合版的數量。

在新工作區根目錄另開 PowerShell 工作階段執行以下步驟。測試完成後結束該工作階段，回到正常 Git 環境。

~~~powershell
$ErrorActionPreference = 'Stop'
$py = Join-Path $HOME '.cache\codex-runtimes\codex-primary-runtime\dependencies\python\python.exe'
if (!(Test-Path -LiteralPath $py)) { $py = (Get-Command python -ErrorAction Stop).Source }
$qa = (New-Item -ItemType Directory -Path (Join-Path $env:TEMP ('aim-p61-' + [guid]::NewGuid().ToString('N')))).FullName
foreach ($key in 'USERPROFILE','HOME','LOCALAPPDATA','APPDATA','CODEX_HOME','CLAUDE_CONFIG_DIR','TEMP','TMP') {
    $path = (New-Item -ItemType Directory -Path (Join-Path $qa $key)).FullName
    [Environment]::SetEnvironmentVariable($key, $path, 'Process')
}
& .\native\build.ps1
if ($LASTEXITCODE) { throw 'Build failed' }
$exe = (Resolve-Path .\native\bin\AIMonitor-win-x64.exe).Path
$history = (Resolve-Path .\native\test_history.py).Path
$p = Start-Process -FilePath $exe -ArgumentList '--self-test' -WorkingDirectory $qa -WindowStyle Hidden -Wait -PassThru
$report = Get-Content -LiteralPath (Join-Path $qa 'selftest.txt')
($report -match ' OK$').Count
if ($p.ExitCode -ne 0 -or $report[-1] -ne 'PASS' -or ($report -match ' FAIL$')) { throw 'Self-test failed' }
& $py -I -B -X utf8 $history
if ($LASTEXITCODE) { throw 'History regression failed' }
~~~

1. 核對 `git status -sb`、`git diff --check` 和相對原基準的變更。只提交相關原始碼、測試及必要文件。
2. 僅推送 `fix/claude-preview6-1`，建立指向 `fix/claude-preview6` 的獨立 PR。用 Refs 提及相關 Issue。不得合併任何 PR、關閉 Issue 或直接推送開發分支。
3. PR 及回報列出基準與最終 SHA、分支、逐項根因與證據、修正前後測試、已知限制、跨檔衝突及未執行項目。明確區分合成通過與待實機驗收。
4. 交回 Codex 整合後，另行取得授權再複驗第 2 節六項。優先重測 A/B 最終答案、Chat 完成、引導及中途啟動。若沒有第二個測試範圍，保留多帳戶未驗證標記。由使用者決定合併與發布。
