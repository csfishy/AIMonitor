# AI Monitor v0.4.0 精靈模組引擎測試版

Windows x64，原生單檔，無須安裝 .NET。本包供本機測試，未發布至 GitHub。

## 快速體驗

1. 完整解壓縮，執行 Demo-Luma.cmd。這會啟動 AIMonitor-win-x64.exe --demo --pack Luma.aimon-pet，可與原版並行。
2. 示範模式使用模擬任務，約 12 秒內依序出現主精靈、另一個來源、子精靈、引導及完成卡。移開面板後，把滑鼠停在露瑪身上，按住拖曳，放開聽落地聲。工作中的綠色小圓點表示 Codex，橘色表示 Claude。
3. 將滑鼠停在系統匣圖示，辨認 AI Monitor · Demo。右鍵可再選「預覽精靈互動」或「結束」。示範模式不保存設定，不開啟真實對話。重新示範前請先收起原有示範精靈，或結束示範程式再啟動。
4. 若要確認兩個來源可分開指定，在設定內開啟「精靈模組」，將其中一方還原為內建。現有精靈保留造型，新建精靈才套用變更。示範模式的設定只在當次執行有效。

## 使用真實任務測試

一般模式與舊版共用單一執行個體。請先從舊版系統匣選單結束，再啟動解壓縮後的 AIMonitor-win-x64.exe。直接執行新版而未關閉舊版時，Windows 可能只喚回舊面板。開啟設定 → 精靈模組 → Codex 或 Claude → 選擇模組，選取 Luma.aimon-pet 或 Luma 資料夾內的 manifest.json，確認作者和授權後套用。請用新對話或先關閉原精靈後測試。

一般模式會讀寫既有的本機監測設定與歷史。新模組另存於 %LOCALAPPDATA%\AiMonitorNative\Packs，PackSettings.json 保存兩個來源的選擇。原始檔案移動不影響已套用的模組。相同內容會共用一份本機副本。還原內建後，已匯入的副本仍會保留。需要回到舊版時，結束本程式，再啟動原有執行檔即可。

## 模組 v1

- 可直接參考 Luma/manifest.json。自行打包時，將 manifest.json 及 sprites、sounds 等放在 ZIP 根目錄，不要再包一層資料夾。將 .zip 改成 .aimon-pet。修改後請重新選取檔案。
- 使用 UTF-8 JSON。必要欄位為 schemaVersion（1）、id、name、version、actions.idle.frames。role 為 any、codex 或 claude。版本與 minAppVersion 使用 x.y.z。作者與授權填 author 及 license。
- 透明 PNG 放在 sprites/。frame 必填 file。圖集以 rect 指定像素 [x,y,w,h]，支援 offset、durationMs、closedFile、eyes、upright、anchor、pickup。closedFile 指向相同尺寸的瞇眼圖，保留工作姿勢。eyes 為兩個 0–1 座標。upright 指定鏡像時維持正向的區塊。腳底中心 canvas.anchor 與抓取點 anchors.pickup 均使用 0–1 座標。
- 每個動作可設 frameDurationMs、loop、fallback、sound、markers。逐格 durationMs 優先。支援 idle、typing、tap、blink、mini、carry、paper、wave、carried、landing、guidance、wait、fail、abort、success、worried、work.*、party.*、reminder.*、meeting.0 至 meeting.6。每隻主精靈從實際提供的 work.* 選一次。內建工作粒子預設可在 particles 填 desktop、machine、sweep、write、water 或 bake。
- 無專用動作時使用同角色的替代姿勢，例如缺少工作時依序使用 typing、idle。只有一張透明待機圖也能運作。需要特定肢體動作仍須補畫專用圖。
- sounds 將名稱對應到 sounds/ 下的 WAV 或 mute。可替換 flight、return、guidance、helper、completed、hop、sway、shuffle、pickup、landing 等事件。動作標記可指定內建音效，例如 builtin.write。採標準 44 位元組 WAV 標頭、24 kHz、16 位元、單聲道 PCM、每段最多 5 秒。音效遵循全域開關、播放優先序和冷卻時間。
- 上限為 32 MiB ZIP、48 MiB 解壓總量、256 個檔案、128 個動作、1,024 個幀項目。單張 PNG 每邊最多 4096 像素，總量 16,777,216 像素。包內路徑使用英數字、底線、連字號、句點和正斜線。角色顯示名稱可用中文。不接受腳本、程式或包外路徑。
- 可使用 AIMonitor-win-x64.exe --validate-pack Luma.aimon-pet，執行結果寫至目前工作目錄 pack-report.json，驗證成功時另有 pack-preview.png。請在可寫且無同名重要檔案的位置執行。

## 測試範圍與限制

本階段為 v0.4.0 本機引擎，包含基本選角與還原功能。完整管理視窗、拖放管理、收藏、版本還原、圖形化打包及雲端目錄不在本版。大型模組目前在本機同步驗證及載入，選取時可能短暫停頓。驗證失敗保留原造型，啟動時發現已儲存副本損壞則回到該來源內建角色。

已測試原生自我測試、內建及外部模組視窗互動、19 項載入與拒絕案例。自動化測試不播放聲音，請用示範模式試聽。未切換使用者的正式程式，也未以真實帳號送出任務。

## 開發者

從專案根目錄執行 native/build.ps1。建置使用 MSVC 與 Windows SDK，ZIP 讀取採 miniz 3.0.2 的記憶體讀取與解壓縮子集，授權見 native/vendor/miniz-LICENSE。原始碼來自 https://github.com/richgel999/miniz/tree/3.0.2 ，miniz_export.h 為靜態連結設定。native/test_packs.py 使用 Python 3 標準函式庫檢查封裝。assets/examples/build_luma.py 可透過 Pillow 重建範例。測試版執行檔不需要 Python。
