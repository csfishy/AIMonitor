#pragma once
namespace ui {
enum Action {
    None,
    Settings,
    Codex,
    Claude,
    Tasks,
    History,
    TaskList,
    Scroll,
    All,
    Copy,
    CSV,
    HelpC,
    HelpA,
    Light,
    Dark,
    English,
    Chinese,
    Opacity,
    Companions,
    SoundSwitch,
    OpenConversation,
    Idle,
    Confirm,
    Docs,
    CopyCmd,
    Retry,
    Packs,
    ChooseC,
    ChooseA,
    ResetC,
    ResetA,
    PackBack
};
struct Target {
    Action id;
    BoxF rect;
    W title;
};
struct Palette {
    Color surface, field, ink, muted, edge, accent, selected, warn;
};
Palette colors;
bool contrast = false;
Surface screen;
float scale = 1;
vector<Target> targets;
int which = 0, dialog = 0, selected[2] = {-1, -1}, offset[2]{}, hoverRow = -1;
bool history = false, all = false, keyboard = false, saveError = false, fileDialog = false;
Action focus = Settings, hover = None, down = None;
int saved = 0;
LL feedbackTill = 0;
W feedback;
W provider(int who) {
    return who ? L"Claude" : L"Codex";
}
void flash(W text) {
    feedback = move(text);
    feedbackTill = ms() + 3000;
}
W status(int i) {
    if (busy[i])
        return tr(L"Refreshing…", L"更新中…");
    auto &q = quotas[i];
    if (!q.at)
        return tr(L"Waiting for first refresh…", L"正在讀取額度…");
    if (q.error == 2)
        return tr(L"Claude sign-in expired. Select Setup help.", L"Claude 授權已到期，請查看設定說明。");
    if (q.error == 3)
        return tr(L"Rate limited. Try again later.", L"查詢次數過多，請稍後重試。");
    if (q.error == 4)
        return tr(L"Connection failed. Will retry automatically.", L"連線失敗，稍後會自動重試。");
    if (q.error)
        return tr(L"Quota unavailable. Select Setup help.", L"無法取得額度，請查看設定說明。");
    return tr(L"Updated ", L"更新時間 ") + date(q.at, L"%H:%M:%S");
}
W remaining(LL reset) {
    if (!reset)
        return tr(L"Reset unavailable", L"無法取得重置時間");
    auto minLeft = max<LL>(0, (reset - epoch() + 59) / 60);
    W delta = minLeft >= 1440 ? format(L"{}d {}h", minLeft / 1440, minLeft / 60 % 24)
                              : format(L"{}h {}m", minLeft / 60, minLeft % 60);
    if (zh())
        delta = minLeft >= 1440 ? format(L"{} 天 {} 小時", minLeft / 1440, minLeft / 60 % 24)
                                : format(L"{} 小時 {} 分", minLeft / 60, minLeft % 60);
    return date(reset) + L" · " + delta;
}
void target(Action id, BoxF bounds, W name) {
    targets.push_back({id, bounds, move(name)});
    if (keyboard && focus == id)
        rect(bounds.left + 1, bounds.top + 1, bounds.right - bounds.left - 2, bounds.bottom - bounds.top - 2, 4, 0,
             0, colors.accent, 1);
}
void button(Action id, float x, float y, float w, float h, W title, bool active = false) {
    auto &p = colors;
    rect(x, y, w, h, 6, active || hover == id ? p.selected : p.field, 1, active ? p.accent : p.edge, 1);
    label(title, x + 3, y, w - 6, h, p.ink, 12, active, 1);
    target(id, box(x, y, w, h), title);
}
void quota(int i) {
    auto &p = colors;
    float x = 14 + 269.f * i;
    Color col = i ? p.warn : p.accent;
    auto &q = quotas[i];
    rect(x, 55, 255, 138, 9, p.field, 1, i == which ? col : p.edge, i == which ? 3 : 1);
    label(provider(i), x + 13, 61, 190, 23, col, 16, true);
    target(i ? Claude : Codex, box(x, 55, 255, 138), provider(i));
    if (q.at && q.period[0].left < 0 && q.period[1].left < 0) {
        label(tr(L"Quota unavailable", L"無法取得額度"), x + 13, 87, 229, 20, p.ink, 13, true);
        label(status(i), x + 13, 107, 231, 36, p.muted, 11, false, 0, true);
        button(i ? HelpA : HelpC, x + 13, 150, 135, 29, tr(L"Setup help", L"設定說明"));
        return;
    }
    for (int j = 0; j < 2; j++) {
        auto v = q.period[j];
        float y = 86 + 50.f * j;
        label(j ? tr(L"Weekly", L"每週") : tr(L"5-hour", L"5 小時"), x + 13, y, 118, 20, p.ink, 12, true);
        label(v.left < 0 ? tr(L"N/A", L"無資料") : to_wstring(v.left) + tr(L"% left", L"% 剩餘"), x + 129, y, 113,
              20, p.ink, 12, false, 2);
        rect(x + 11, y + 22, 233, 5, 2.5, p.edge);
        if (v.left > 0)
            rect(x + 11, y + 22, 233 * v.left / 100.f, 5, 2.5, col);
        label(remaining(v.reset), x + 13, y + 29, 232, 16, p.muted, 11);
    }
}
void clampRows() {
    int n = int(rows[which].size());
    offset[which] = clamp(offset[which], 0, max(n - 6, 0));
    selected[which] = clamp(selected[which], -1, n - 1);
}
void tasks() {
    auto &p = colors;
    auto &v = rows[which];
    int n = int(v.size()), &off = offset[which], sel = selected[which];
    clampRows();
    label(tr(L"Task", L"任務"), 29, 248, 300, 26, p.muted, 11, true);
    label(tr(L"Completed", L"完成時間"), 352, 248, 104, 26, p.muted, 11, true);
    label(tr(L"Tokens", L"Token 數"), 442, 248, 79, 26, p.muted, 11, true, 2);
    line(24, 275, 525, 275, p.edge);
    if (!n)
        label(scanning ? tr(L"Reading tasks…", L"正在讀取任務…")
                       : tr(L"No completed tasks yet", L"尚無已完成的任務"),
              26, 313, 496, 50, p.muted, 13, false, 1);
    for (int i = off; i < min(n, off + 6); i++) {
        auto &t = v[i];
        float y = 277 + 28.f * (i - off);
        if (i == hoverRow || i == sel)
            rect(25, y, 500, 27, 4, p.selected);
        label(t.prompt, 29, y, 311, 26, p.ink, 12);
        label(date(t.end), 352, y, 98, 26, p.muted, 11);
        label(t.known ? num(t.used.total + t.child.total) : L"—", 436, y, 85, 26, p.ink, 12, true, 2);
    }
    target(TaskList, box(23, 277, 502, 168), tr(L"Completed tasks", L"已完成的任務"));
    if (n > 6) {
        float h = max(22.f, 168.f * 6 / n);
        rect(528, 277, 7, 168, 3, p.edge);
        rect(528, 277 + (168 - h) * off / (n - 6), 7, h, 3, p.muted);
        target(Scroll, box(525, 277, 12, 168), tr(L"Scroll", L"捲動"));
    }
    int idx = hoverRow >= 0 ? hoverRow : sel;
    if (idx >= 0 && idx < n) {
        auto &t = v[idx];
        auto u = t.used + t.child;
        label(t.prompt, 28, 448, 495, 18, p.ink, 11, true);
        W detail = t.known ? (zh() ? format(L"輸入 {}（快取 {}） · 輸出 {}（推理 {}）", num(u.in), num(u.cache),
                                            num(u.out), num(u.reason))
                                   : format(L"Input {} (cached {}) · Output {} (reasoning {})", num(u.in),
                                            num(u.cache), num(u.out), num(u.reason)))
                           : tr(L"Token data unavailable", L"無法取得 Token 用量");
        label(detail, 28, 466, 495, 17, p.muted, 11);
        if (t.child.total || u.write)
            label(t.child.total ? tr(L"Includes helpers: ", L"包含子任務：") + num(t.child.total)
                                : tr(L"Cache write: ", L"快取寫入：") + num(u.write),
                  28, 484, 495, 17, p.muted, 11);
    } else
        label(to_wstring(n) + tr(L" completed · Hover over a task for the token breakdown",
                                 L" 筆已完成 · 移到任務上查看 Token 明細"),
              28, 457, 490, 25, p.muted, 11);
    if (scanning && n && idx < 0)
        label(tr(L"Reading history…", L"正在載入歷史紀錄…"), 28, 484, 495, 17, p.muted, 11);
    else if (unread[which])
        label(num(unread[which]) + tr(L" unreadable files", L" 個檔案無法讀取"), 28, 490, 485, 16, p.warn, 11);
}
void chart() {
    auto &p = colors;
    auto &v = hist[which];
    size_t from = 0;
    if (!all)
        for (size_t i = 1; i < v.size(); i++)
            if (v[i].left > v[i - 1].left)
                from = i;
    rect(24, 254, 504, 185, 6, p.surface, 1, p.edge, 1);
    label(provider(which) + tr(L" weekly quota", L" 每週額度"), 61, 254, 280, 16, p.muted, 10);
    for (int i = 0; i < 3; i++) {
        float y = 271 + 74.5f * i;
        line(59, y, 520, y, p.edge);
        label(to_wstring(100 - i * 50) + L"%", 26, y - 9, 27, 18, p.muted, 9, false, 2);
    }
    if (v.empty())
        label(tr(L"Waiting for quota data", L"等待額度資料"), 60, 313, 458, 50, p.muted, 12, false, 1);
    else {
        Sample first = v[from], last = v.back();
        LL end = max(first.at + 60, last.at);
        for (size_t i = from; i < v.size(); i++)
            if (v[i].left > last.left && v[i].at < last.at) {
                end = last.at + (last.at - v[i].at) * last.left / (v[i].left - last.left);
                break;
            }
        if (end <= last.at)
            end = max(last.at, first.at + 60);
        auto point = [&](Sample s) -> P {
            return {59 + 461.f * (s.at - first.at) / max<LL>(1, end - first.at), 420 - 1.49f * s.left};
        };
        auto prev = point(first);
        line(59, point(last).y, 520, point(last).y, p.accent, 1, .5f);
        for (size_t i = from; i < v.size(); i++) {
            P a = point(v[i]);
            line(prev.x, prev.y, a.x, a.y, p.accent, 2);
            prev = a;
        }
        dot(prev.x, prev.y, 2, p.accent);
        line(prev.x, 271, prev.x, 420, p.edge);
        if (end > last.at && last.left)
            for (int i = 0; i < 32; i += 2)
                line(prev.x + (520 - prev.x) * i / 32, prev.y + (420 - prev.y) * i / 32,
                     prev.x + (520 - prev.x) * (i + 1) / 32, prev.y + (420 - prev.y) * (i + 1) / 32, p.warn);
        label(tr(L"Current ", L"目前 ") + to_wstring(last.left) + L"%", 315, 254, 203, 16, p.accent, 10, false, 2);
        label(date(first.at, L"%m/%d"), 59, 420, 130, 17, p.muted, 10);
        label(date(end, L"%m/%d"), 390, 420, 129, 17, p.muted, 10, false, 2);
    }
    auto q = quotas[which].period[1];
    double d = (q.reset - epoch()) / 86400.;
    if (q.left >= 0 && d > 0 && d < 7) {
        double target = floor(d) * 100 / 7;
        int mins = int(round((d - floor(d)) * 1440));
        label(zh() ? format(L"每日：已用 {:.1f}% · 尚可使用 {:.1f}%", (100 - q.left) / (7 - d), q.left / d)
                   : format(L"Per day: {:.1f}% used · {:.1f}% left", (100 - q.left) / (7 - d), q.left / d),
              26, 440, 495, 17, p.muted, 11);
        label(zh() ? format(L"每日目標：{} 小時 {} 分鐘後剩餘 {:.1f}%", mins / 60, mins % 60, target)
                   : format(L"End of day: {:.1f}% left in {}h {}m", target, mins / 60, mins % 60),
              26, 456, 279, 17, p.muted, 11);
        label(tr(L"Left: ", L"與目標差距：") + format(L"{:.1f}%", q.left - target), 310, 456, 215, 17,
              q.left >= target ? 0x32c54a : 0xef4141, 11, true);
    }
    button(All, 24, 477, 82, 26, tr(L"All data", L"所有資料"), all);
    button(Copy, 112, 477, 82, 26, tr(L"Copy PNG", L"複製 PNG"));
    button(CSV, 200, 477, 104, 26, tr(L"Download CSV", L"下載 CSV"));
}
void slider(Action id, float y, W name, int low, int high, int v) {
    auto &p = colors;
    label(name, 98, y - 23, 344, 23, p.ink, 13, true);
    float w = 295.f * (v - low) / (high - low);
    rect(106, y + 12, 295, 4, 2, p.edge);
    rect(106, y + 12, w, 4, 2, p.accent);
    dot(106 + w, y + 14, 6, p.accent);
    label(to_wstring(v) + (id == Opacity ? L"%" : zh() ? L" 隻" : L""), 416, y, 46, 28, p.ink, 13, true);
    if (!contrast || id != Opacity)
        target(id, box(98, y, 311, 30), name);
}
void packDialog() {
    auto &p = colors;
    label(tr(L"Companion packs", L"精靈模組"), 98, 82, 350, 28, p.ink, 18, true);
    label(tr(L"Choose a pack for each provider.", L"為每個來源選擇專屬的精靈造型。"), 98, 115, 352, 20, p.muted,
          12);
    for (int i = 0; i < 2; i++) {
        float y = 147.f + 132 * i;
        rect(98, y, 356, 122, 9, p.surface, 1, p.edge, 1);
        auto &art = *packs::active[i];
        art.paint("idle", 0, 144, y + 95, 82, false, false);
        label(provider(i), 194, y + 9, 224, 22, i ? p.warn : p.accent, 14, true);
        label(clean(wide(art.name)) + L"  ·  v" + wide(art.ver), 194, y + 32, 242, 21, p.ink, 13, true);
        label(!packs::error[i].empty() ? tr(L"Load failed · using default", L"載入失敗，已套用內建造型")
              : packs::active[i] == packs::defaults[i]
                  ? tr(L"Built-in", L"內建精靈")
                  : tr(L"Local pack", L"本機模組") + L"  ·  " + clean(wide(art.author), 22),
              194, y + 53, 243, 18, p.muted, 11);
        button(i ? ChooseA : ChooseC, 194, y + 78, 118, 30, tr(L"Choose file…", L"選擇模組…"), true);
        button(i ? ResetA : ResetC, 320, y + 78, 120, 30, tr(L"Use default", L"還原內建"));
    }
    label(tr(L"Open a .aimon-pet file or a folder’s manifest.json.",
             L"選擇 .aimon-pet 或模組資料夾內的 manifest.json。"),
          98, 414, 360, 22, p.muted, 12);
    label(demo ? tr(L"Demo only. Settings won't be saved.", L"示範模式僅供試用，不會儲存。")
               : tr(L"Applies to newly created companions.", L"僅套用至新出現的精靈，現有精靈維持原造型。"),
          98, 439, 360, 21, p.muted, 12);
    button(PackBack, 356, 469, 98, 30, tr(L"Back", L"返回設定"));
}
void settings() {
    auto &p = colors;
    label(tr(L"Settings", L"設定"), 98, 81, 330, 27, p.ink, 18, true);
    button(Packs, 300, 80, 154, 29, tr(L"Companion packs", L"精靈模組"));
    label(tr(L"Theme", L"主題"), 98, 121, 160, 20, p.ink, 13, true);
    label(tr(L"Interface language", L"介面語言"), 284, 121, 160, 20, p.ink, 13, true);
    button(Light, 98, 145, 82, 29, tr(L"Light", L"淺色"), pref.light);
    button(Dark, 186, 145, 82, 29, tr(L"Dark", L"深色"), !pref.light);
    button(English, 284, 145, 82, 29, L"English", !zh());
    button(Chinese, 372, 145, 82, 29, L"繁體中文", zh());
    slider(Opacity, 205, tr(L"Panel opacity", L"面板不透明度"), 20, 100, contrast ? 100 : pref.alpha);
    for (int i = 0; i < 3; i++) {
        float y = 237 + i * 49.f;
        auto id = i == 2 ? OpenConversation : i ? SoundSwitch : Companions;
        bool on = i == 2 ? pref.navigate : i ? pref.sound : pref.pets;
        W title = i == 2 ? tr(L"Open conversation on click", L"點擊精靈開啟對話")
                  : i    ? tr(L"Companion sounds", L"精靈音效")
                         : tr(L"Desktop companions", L"啟用桌面互動");
        if (hover == id)
            rect(92, y, 368, 48, 6, p.selected);
        label(title, 98, y + 4, 304, 20, p.ink, 13, true);
        label(i == 2 ? tr(L"Click a companion or result. × only dismisses.",
                          L"點精靈或結果卡回到對話，按 × 只收起精靈。")
              : i    ? (!pref.pets && pref.sound
                            ? tr(L"Enable desktop companions to hear sounds.", L"啟用桌面互動後，精靈才會播放音效。")
                            : tr(L"Cues for arrival, work, finish and reminders.",
                                 L"飛出、工作、完工或提醒時播放音效。"))
                     : tr(L"Show a companion for each active agent.", L"AI 執行任務時，在桌面顯示互動精靈。"),
              98, y + 23, 310, 20, p.muted, 11);
        rect(416, y + 14, 38, 20, 10, on ? p.accent : p.field, 1, on ? p.accent : p.muted, 1);
        dot(on ? 444.f : 426.f, y + 24, 7, on ? p.surface : p.muted);
        target(id, box(92, y, 368, 48), title);
    }
    slider(Idle, 411, tr(L"Idle companion limit (1–30)", L"閒置主精靈上限（1 ~ 30 隻）"), 1, 30, pref.limit);
    label(tr(L"At task start or finish, close the oldest extras first.",
             L"任務開始或結束時，超過上限就先收起最早完成的精靈。"),
          98, 440, 352, 17, p.muted, 11);
    if (saveError || contrast)
        label(saveError ? tr(L"Settings could not be saved.", L"無法儲存設定。")
                        : tr(L"Windows high contrast uses an opaque panel.", L"高對比模式使用不透明面板。"),
              98, 465, 270, 17, p.warn, 11);
}
W command() {
    if (dialog == 2)
        return L"codex login";
    error_code ec;
    return fs::exists(home / L".local/bin/claude.exe", ec) ? L"& \"$HOME\\.local\\bin\\claude.exe\"" : L"claude";
}
void help() {
    auto &p = colors;
    bool c = dialog == 2;
    label(c ? tr(L"Set up Codex", L"設定 Codex") : tr(L"Set up Claude Code", L"設定 Claude Code"), 101, 84, 337,
          31, p.ink, 18, true);
    label(status(!c), 101, 120, 346, 45, p.warn, 13, true, 0, true);
    W message = c ? tr(L"1. Open Codex Desktop or install the Codex CLI.\n2. Sign in with ChatGPT. For the CLI, "
                       L"use the command below.\n3. Come back and choose Retry.",
                       L"1. 開啟 Codex 桌面版，或安裝 Codex CLI。\n2. 使用 ChatGPT 帳號登入。若使用命令列，請在 "
                       L"PowerShell 執行下方指令。\n3. 回到這裡按「重試」。")
                  : tr(L"1. Install Claude Code for Windows.\n2. Start Claude Code from PowerShell and sign in. "
                       L"Use /login to renew access.\n3. Return and choose Retry.",
                       L"1. 依官方說明安裝 Windows 版 Claude Code。\n2. 在 PowerShell "
                       L"執行下方指令並登入訂閱帳號。授權過期時可執行 /login。\n3. 回到這裡按「重試」。");
    label(message, 101, 167, 346, 134, p.ink, 14, false, 0, true);
    rect(101, 306, 348, 42, 6, p.surface, 1, p.edge, 1);
    label(command(), 114, 306, 310, 42, p.ink, 15, true);
    button(Docs, 101, 365, 116, 30, tr(L"Official guide", L"官方說明"));
    button(CopyCmd, 224, 365, 118, 30, tr(L"Copy command", L"複製指令"));
    button(Retry, 349, 365, 100, 30, tr(L"Retry", L"重試"));
    if (ms() < feedbackTill)
        label(feedback, 101, 400, 330, 28, p.accent);
}
void draw() {
    HIGHCONTRASTW hc{sizeof(hc)};
    SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0);
    contrast = hc.dwFlags & HCF_HIGHCONTRASTON;
    colors = pref.light ? Palette{0xffffff, 0xf4f9fd, 0x152533, 0x44535f, 0xbcc6ce, 0x006cbe, 0xe2f0fc, 0x784800}
                        : Palette{0x182226, 0x0e1416, 0xe8f4f8, 0xa9c2cc, 0x436269, 0x4fe3f0, 0x213d45, 0xffc56b};
    if (contrast) {
        auto sys = [](int k) {
            DWORD c = GetSysColor(k);
            return Color(RGB(GetBValue(c), GetGValue(c), GetRValue(c)));
        };
        colors = {sys(COLOR_WINDOW),     sys(COLOR_WINDOW),    sys(COLOR_WINDOWTEXT), sys(COLOR_WINDOWTEXT),
                  sys(COLOR_WINDOWTEXT), sys(COLOR_HIGHLIGHT), sys(COLOR_BTNFACE),    sys(COLOR_WINDOWTEXT)};
    }
    auto &p = colors;
    targets.clear();
    screen.begin(lround(552 * scale), lround(566 * scale), scale);
    rect(1, 1, 550, 564, 13, p.surface, contrast ? 1.f : pref.alpha * .01f, p.edge, 1);
    rect(14, 12, 176, 34, 7, p.field);
    label(L"AI Monitor", 26, 12, 160, 34, p.ink, 19, true);
    rect(504, 12, 34, 34, 6, hover == Settings ? p.selected : p.field, 1, p.edge, 1);
    for (int i = 0; i < 8; i++) {
        Transform t(Mat::Rotation(i * 45.f, {521, 29}));
        rect(519, 19, 4, 4, 1, p.ink);
    }
    dot(521, 29, 8, p.ink);
    dot(521, 29, 6.8f, p.field);
    dot(521, 29, 3, p.ink);
    dot(521, 29, 2, p.field);
    target(Settings, box(504, 12, 34, 34), tr(L"Settings", L"設定"));
    quota(0);
    quota(1);
    rect(14, 203, 524, 309, 9, p.field, 1, p.edge, 1);
    for (int i = 0; i < 2; i++) {
        float x = 24 + i * 83.f;
        W title = i ? tr(L"History", L"額度歷史") : tr(L"Tasks", L"任務");
        if (history == bool(i)) {
            rect(x, 208, 82, 33, 5, p.selected);
            rect(x + 9, 238, 64, 2, 1, p.accent);
        }
        label(title, x, 208, 82, 33, p.ink, 13, history == bool(i), 1);
        target(i ? History : Tasks, box(x, 208, 82, 33), title);
    }
    line(24, 241, 529, 241, p.edge);
    if (history)
        chart();
    else
        tasks();
    rect(14, 519, 524, 39, 7, p.field);
    for (int i = 0; i < 2; i++)
        label(ms() < feedbackTill && i == 0 && !dialog ? feedback : provider(i) + L" · " + status(i), 25,
              520 + i * 17.f, 500, 17, quotas[i].error ? p.warn : p.muted, 11);
    if (dialog) {
        targets.clear();
        rect(1, 1, 550, 564, 12, 0, .7f);
        rect(82, 69, 388, dialog == 1 || dialog == 4 ? 448 : 428, 11, p.field, 1, p.accent, 1);
        if (dialog == 4)
            packDialog();
        else if (dialog == 1)
            settings();
        else
            help();
        if (dialog != 4)
            button(Confirm, 379, dialog == 1 ? 469 : 452, 75, 30, tr(L"Done", L"完成"));
    }
    screen.finish();
}
} // namespace ui
