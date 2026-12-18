# AIMonitor Creator Kit v1 · Windows x64

在精靈管理中心按「創作與分享」，或直接執行 AIMonitor-win-x64.exe --creator。勾選動作後，可按「繁體中文」或 English 切換提示詞語言。右側僅預覽創作需求。「複製完整提示詞」會自動附上 Schema、動作清單、入門範例、角色描述及製作指引，並依選取項目附上進階範例。按「回到精靈管理中心」或 Esc 可回到清單，同一視窗內會保留草稿。直接貼給 Agent 即可，不必另傳工具包。圖片、音訊及執行檔不會隨文字附上。工具不會連線或讀取使用者對話。

「進階功能」→「匯出開發範本」會將規格、動作清單、範例模組與原始素材、角色描述、格線、錨點圖及雙語提示詞另存為 ZIP。適合離線查閱或編輯範例。若只想把需求交給 Agent，按「複製完整提示詞」即可。若想查看已匯入角色的所有動作，請選取角色，再按「詳細資料」→「儲存動作總覽圖」。

## 第一次用 AI 製作精靈

1. 在「角色構想」填入外型、配色和個性，例如「圓滾滾的奶茶色小狐狸，戴綠色圍巾，緊張時尾巴會豎起」。選好動作、音效和提示詞語言。
2. 按「複製完整提示詞」，自行貼到能製圖與建立檔案的 AI 對話中並送出。AI Monitor 不會自動代送，也不會自行生成圖片。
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
- 只把準備分享的檔案放入模組。character 參考資料會一併封裝，可移除該資料夾再打包。禁止腳本與外部路徑。使用 24 kHz 單聲道 16 位元 PCM WAV，最長 5 秒。透明 PNG 每邊最多 4096 像素。最多 128 個動作、1024 幀。ZIP 上限 32 MiB。
- 新增動作與改版請參考 PROMPTS.md 和 Luma/manifest.json。舊角色保留 ID 並增加版本號。

## For agents

Copy full prompt automatically includes JSON references and relevant examples. The preview shows the creative brief only. Binary assets are not embedded in the text. Use the commands above from a writable output folder outside the source. Read PROMPTS.md, actions.json and manifest-v1.schema.json first. Use Starter for a single transparent PNG or Luma for multi-frame poses and audio. Keep the ID stable across updates. Only idle is required. Inspect pack-report.json for missing, fallback, warnings and errors. Exit codes 0, 1 and 2 mean success, failure and usage/report error. Validate the finished archive again. Only include files approved for distribution.

## 參考圖片創作 / Reference images

在「創作與分享」切換至「參考圖片」，選擇或貼上圖片，選擇造型還原程度並視需要補充描述。先複製完整提示詞並貼到能看圖、繪圖及打包檔案的 AI 對話，暫時不要送出。再按「複製圖片」貼到同一則訊息，或直接附上原圖。確認文字和圖片都在後再送出。收到 .aimon-pet 後回精靈管理中心匯入。

Choose Reference image, open or paste a picture, select a style and add optional notes. Paste the full prompt into an AI chat that can interpret images, draw and package files. Then copy and paste the image or attach the original before sending both together. Import the resulting .aimon-pet in the center.

PNG / JPEG / WebP (requires Windows WebP decoder). File limit 32 MiB, 64 MP, 32768 px per edge. The working copy scales to fit 4096 px per edge. The app keeps the reference in memory only until removed or the center closes. Anything copied may remain in Windows clipboard history.
