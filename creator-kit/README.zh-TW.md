# AIMonitor Creator Kit v1 · Windows x64

在精靈管理中心按「創作與分享」，或直接執行 AIMonitor-win-x64.exe --creator。勾選動作後，可按「繁體中文」或 English 切換提示詞語言。右側分別顯示 Codex、Claude 的任務輸入、輸出與總量。點標題列燈泡開始逐步導覽，按「上一步」、「下一步」或左右方向鍵移動，按「關閉說明」或 Esc 回到原本的草稿。導覽不會送出或複製內容。點「提示詞預覽」可查看完整內容，按「回到用量」收合。「複製提示詞」會自動附上 Schema、動作清單、入門範例、角色描述及製作指引，並依選取項目附上進階範例。按「回到精靈管理中心」或 Esc 可回到清單，同一視窗內會保留草稿。直接貼給 Agent 即可，不必另傳工具包。圖片、音訊及執行檔不會隨文字附上。工具不會連線或讀取使用者對話。

「進階功能」→「匯出開發範本」會將規格、動作清單、範例模組與原始素材、角色描述、格線、錨點圖及雙語提示詞另存為 ZIP。適合離線查閱或編輯範例。若只想把需求交給 Agent，按「複製提示詞」即可。若想查看已匯入角色的所有動作，請選取角色，再按「詳細資料」→「儲存動作總覽圖」。

## 第一次用 AI 製作精靈

1. 在「角色構想」填入外型、配色和個性，例如「圓滾滾的奶茶色小狐狸，戴綠色圍巾，緊張時尾巴會豎起」。選好動作、音效和提示詞語言。
2. 按「複製提示詞」，自行貼到能製圖與建立檔案的 AI 對話中並送出。AI Monitor 不會自動代送，也不會自行生成圖片。
3. 請 AI 交付可直接下載的 .aimon-pet、動作總覽圖及替代動作報告。匯入只需 .aimon-pet，請勿解壓縮。若只拿到 PNG，請 AI 繼續製作並封裝模組。若拿到已有圖檔的完整專案，也可直接將角色資料夾拖入精靈管理中心。
4. 按「回到精靈管理中心」→「匯入模組」，選取 .aimon-pet 並確認。選取新角色，在預覽下方按「套用至 Codex」或「套用至 Claude」。若角色同時支援兩者，可分別套用。想換回原本的精靈，選取原角色後再次套用即可。
5. 已出現的精靈會維持原造型。請先收起舊精靈，再送出新任務。示範模式不會保留設定，請在一般模式重新匯入並套用。

## 從一張圖開始

將工具包解壓在執行檔旁的 creator-kit 資料夾。所有輸出請放在角色來源資料夾外。從執行檔所在位置開啟 PowerShell。這是 Windows 視窗程式，下列管線會等候每個指令完成。

~~~powershell
$ai = '.\AIMonitor-win-x64.exe'
& $ai --list-actions | Out-Null
& $ai --init-pack .\creator-kit\Starter\sprites\idle.png --output .\MyPet | Out-Null
& $ai --validate-pack .\MyPet | Out-Null
& $ai --missing-actions .\MyPet | Out-Null
& $ai --contact-sheet .\MyPet | Out-Null
& $ai --pack .\MyPet --output .\MyPet.aimon-pet | Out-Null
& $ai --validate-pack .\MyPet.aimon-pet | Out-Null
& $ai --preview-pack .\MyPet.aimon-pet
& $ai --demo --pack .\MyPet.aimon-pet
~~~

第一次建檔會依 PNG 內容產生本機 ID。發表前改成自己的唯一 ID 並填上名稱、作者與授權。建立與封裝請指定全新路徑。匯入時會自動驗證，選取角色可在管理中心預覽。開發者仍可使用 --pack 打包和 --preview-pack 單獨預覽。桌面模擬請由 Demo 系統匣選單結束。

- --list-actions 輸出 actions.json。驗證、動作檢查、初始化、總覽圖、封裝皆覆寫工作目錄的 pack-report.json 並向重新導向的 stdout 輸出 JSON。每次執行後先檢查 $LASTEXITCODE。0 成功、1 驗證或產出失敗、2 參數或報告寫入失敗。warnings 可繼續，errors 需先修正。
- --validate-pack 額外輸出 pack-preview.png。--contact-sheet 輸出 contact-sheet.png，綠色為專用幀數，橘色箭頭為實際替代動作。總覽只抽取代表格，動作時間及聲音請以試演確認。
- Starter 是只有 idle 的範例。Luma 是包含眨眼、圖格、工作、粒子、音效、授權及角色參考的進階範例，仍有部分動作沿用替代姿勢。兩者都有資料夾、單檔及總覽圖。兩者沿用露瑪素材，授權見 LICENSE。自製素材請自行確認權利。
- manifest-v1.schema.json 用於編輯器的結構檢查。PNG 透明度、圖格範圍、音效、檔案大小與替代循環請用程式再次驗證。grid.svg 為 3 × 3 格線，anchors.svg 示意單格正規化座標。請勿將 SVG 放入模組內。
- 只把準備分享的檔案放入模組。character 參考資料會一併封裝，可移除該資料夾再打包。禁止腳本與外部路徑。使用 24 kHz 單聲道 16 位元 PCM WAV，最長 5 秒。透明 PNG 每邊最多 4096 像素。所有 PNG（含參考圖）的寬 × 高合計最多 25,165,824 像素。最多 128 個動作、1024 幀。ZIP 上限 32 MiB。
- 新增動作與改版請參考 PROMPTS.md 和 Luma/manifest.json。舊角色保留 ID 並增加版本號。

## For agents

Copy prompt automatically includes JSON references and relevant examples. Select the title bar light bulb for a walkthrough. Choose Previous or Next or use the arrow keys. Close guide or Esc restores your draft. View prompt displays the full prompt and Back to usage returns to the token breakdown. Binary assets are not embedded in the text. Use the commands above from a writable output folder outside the source. Read PROMPTS.md, actions.json and manifest-v1.schema.json first. Use Starter for a single transparent PNG or Luma for multi-frame poses and audio. Keep the ID stable across updates. Only idle is required. All PNGs combined must fit 25,165,824 pixels, up to 4096 per side. Inspect pack-report.json for missing, fallback, warnings and errors. Exit codes 0, 1 and 2 mean success, failure and usage/report error. Validate the finished archive again. Only include files approved for distribution.

## 參考圖片創作 / Reference images

在「創作與分享」切換至「參考圖片」，選擇或貼上圖片，選擇造型還原程度並視需要補充描述。先複製完整提示詞並貼到能看圖、繪圖及打包檔案的 AI 對話，暫時不要送出。再按「複製圖片」貼到同一則訊息，或直接附上原圖。確認文字和圖片都在後再送出。收到 .aimon-pet 後回精靈管理中心匯入。

Choose Reference image, open or paste a picture, select a style and add optional notes. Paste the full prompt into an AI chat that can interpret images, draw and package files. Then copy and paste the image or attach the original before sending both together. Import the resulting .aimon-pet in the center.

PNG / JPEG / WebP (requires Windows WebP decoder). File limit 32 MiB, 64 MP, 32768 px per edge. The working copy scales to fit 4096 px per edge. Preview is in memory. Drafting in Codex or Claude saves a PNG copy in the creation folder. Anything copied may remain in Windows clipboard history.

## 桌面草稿與創作紀錄 / Desktop drafts

選擇輕量（4 項）、標準（16 項）、完整（37 項）或自訂方案。按「交給 Codex」或「交給 Claude」會在 %LOCALAPPDATA%\AiMonitorNative\Creations 下建立獨立資料夾。內含 request.md、draft.txt、JSON 規格、範例、output 資料夾及選用的 reference.png。移除預覽、取消送出或關閉程式不會刪除這些檔案。請從「創作紀錄」開啟資料夾，自行管理檔案。

支援 Windows 的 OpenAI.Codex 與 Claude 封裝桌面程式，請登入並選用本機 Code 工作模式。程式只嘗試在空白的新對話中填入指令和路徑，不附加二進位圖片，也不代送。桌面程式可能同步草稿。請先確認工作資料夾與權限。遇到多視窗、已有草稿、介面版本差異或焦點切換，請檢查輸入框，再從「創作紀錄」複製含路徑的草稿。若 Agent 無法存取本機檔案，可改用完整提示詞和複製圖片。

### 創作追蹤（r10）

- 交給桌面程式前，請先開啟本機 Code 模式並選好工作資料夾。準備草稿時可移動滑鼠，請暫停點擊、捲動及鍵盤操作。程式檢查前景視窗、頁面、附件、輸入焦點與空白狀態。偵測到按鍵、點擊、捲動或無法確認時會停止。請先檢查輸入框，確認未填入後再由「創作紀錄」重試，沿用原資料夾及識別碼。沒有任何自動送出步驟。
- 按「複製提示詞」也會建立本機紀錄。同一頁重複複製相同且尚未配對的草稿可沿用識別碼。手動貼上時請保留開頭 [AIMonitor-…]。若從遠端下載作品，請由「創作紀錄」開啟資料夾，將作品放到 output/companion.aimon-pet。
- 一般模式依本機任務紀錄首次配對來源及對話，累計該對話中後續各輪的已知 Token，包含可識別的子任務及失敗、中止成本。切換至無關話題前請先「結算至目前為止」。另一筆創作識別碼或首次驗證成功的成品會自動劃定截止點。截止前開始的工作仍可補登用量。沒有 24 小時期限。
- 從「創作紀錄」檢查處理狀態、總額及失敗或中止用量。「取消追蹤」只停止本機記帳，不會中止 AI、移除草稿或刪檔。未送出的紀錄可手動取消。一般模式及示範模式各保留 60 筆索引，滿額時優先淘汰已結束紀錄。已儲存的檔案不會隨索引移除。
- 同來源、相同方案、動作和圖片模式下，第一筆顯示實際用量，兩筆以上顯示最小至最大值，括號為樣本數。只採用已結算、已驗證且無失敗與缺漏的正用量紀錄。模型參考值與本機紀錄分開顯示。本機紀錄可能包含不同模型。參考圖片完整方案以同一張圖各實測一次，Codex GPT-6.3 Astra medium 使用 873,528 tokens（輸入 863,998、輸出 9,530），Claude Opus 5.5 medium 使用 2,117,665 tokens（輸入 2,063,039、輸出 54,626）。輸入包含快取，Codex 已含配對的子任務。其他方案先假設固定成本占 25%，其餘 75% 按動作數除以 37 換算，四捨五入至千位。預估輸出按各模型該次輸出占比換算至百位，剩餘為預估輸入。文字與圖片暫採相同權重，音效不另計。模型標示取自測試者回報，交接不會切換模型。完整提示詞是字元估算，未含圖片或回覆。沒有日誌、來源不明的子任務、缺少用量或一般網頁聊天都可能造成統計不足。示範模式不讀取任務紀錄。

將模組存至 output/companion.aimon-pet。程式會偵測及驗證檔案。從「創作紀錄」選擇匯入並預覽，仍須確認匯入及套用。

Choose a plan and a packaged Windows desktop app in local Code mode. The app writes a persistent local workspace under %LOCALAPPDATA%\AiMonitorNative\Creations and attempts to prefill a blank new conversation with a short instruction and file paths. It never submits, changes permissions or attaches image bytes. Review paths, folder and permissions before sending. Use Creations to copy the draft if automation is unavailable. Keep the leading ID, including when copying the full prompt. Pointer motion is fine. Avoid clicks, scrolling or typing during handoff. Check the editor before retrying from Creations. Normal mode tracks subsequent turns in the matched thread until a new creation, the verified output file or manual settlement. End tracking before changing topics. Cancellation leaves files and agent processes intact. Known failed and stopped costs are listed separately and included in totals. Incomplete or failed runs do not train the historical range. Save output/companion.aimon-pet for automatic checks and confirm import yourself. Prompt counts are approximate and exclude images and model responses. One verified matched job shows its actual total. Two or more show the observed range. Local history can mix models. Separate full image benchmarks use one reported run each on the same image (GPT-6.3 Astra medium 873,528 tokens and Opus 5.5 medium 2,117,665 tokens). Other plans assume 25% fixed work plus 75% scaled by pose count / 37, rounded to thousands, without text or audio adjustments. Output is estimated from each reference run’s output share (9,530 Codex or 54,626 Claude) rounded to hundreds. Input includes cache and is the remainder. The prompt estimate is separate from task usage. Handoff does not change model settings. Demo does not read task logs.
