#pragma once
#include <winver.h>
#pragma comment(lib, "version.lib")
namespace ui {
// Read the four-part build number once, independent of the release update channel.
const W &fileVersion() {
    static const W value = []() -> W {
        DWORD unused = 0;
        vector<BYTE> bytes(GetFileVersionInfoSizeW(exe.c_str(), &unused));
        if (bytes.empty() || !GetFileVersionInfoW(exe.c_str(), 0, DWORD(bytes.size()), bytes.data()))
            return {};
        void *root = nullptr;
        UINT size = 0;
        if (!VerQueryValueW(bytes.data(), L"\\", &root, &size) || size < sizeof(VS_FIXEDFILEINFO))
            return {};
        auto &v = *static_cast<const VS_FIXEDFILEINFO *>(root);
        return format(L"v{}.{}.{}.{}", HIWORD(v.dwFileVersionMS), LOWORD(v.dwFileVersionMS),
                      HIWORD(v.dwFileVersionLS), LOWORD(v.dwFileVersionLS));
    }();
    return value;
}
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
    IntegratedChat,
    OpenConversation,
    Idle,
    Confirm,
    Docs,
    CopyCmd,
    Retry,
    BarSettings,
    BarEnable,
    BarAutoHide,
    BarQuota,
    Tint,
    BarLock,
    LiveFirst,
    BarScale,
    CodexSync,
    ClaudeSync,
    RestoreHidden,
    ImportPins,
    ScopePrev, ScopeNext, ScopeApply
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
glassui::Reading reading;
bool contrast = false;
Surface screen;
float scale = 1;
vector<Target> targets;
int which = 0, dialog = 0, selected[2] = {-1, -1}, offset[2]{}, hoverRow = -1;
bool all = false, keyboard = false, saveError = false, fileDialog = false;
Action details = None; // None, Tasks or History. A setup dialog only borrows the full height.
constexpr float panelWidth = 552, expandedHeight = 566, compactHeight = 303;
constexpr BoxF taskArea{23, 236, 525, 404};
constexpr BoxF chartArea{24, 213, 528, 398};
constexpr float rowHeight = 28;
float panelHeight() {
    return details != None || dialog ? expandedHeight : compactHeight;
}
bool tasksVisible() {
    return !dialog && details == Tasks;
}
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
        return i ? tr(L"Claude sign-in expired. Select Setup help.", L"Claude 授權已到期，請查看設定說明。")
                 : tr(L"Check your Codex sign-in. Select Setup help.", L"請確認 Codex 登入狀態，或查看設定說明。");
    if (q.error == 3)
        return tr(L"Rate limited. Try again later.", L"查詢次數過多，請稍後重試。");
    if (q.error == 4)
        return tr(L"Connection failed. Will retry automatically.", L"連線失敗，稍後會自動重試。");
    if (q.error == 5)
        return tr(L"No recent limits from the Claude Code status line.",
                  L"Claude Code 狀態列近期沒有回報額度。");
    if (q.error)
        return tr(L"Quota unavailable. Select Setup help.", L"無法取得額度，請查看設定說明。");
    if (i == 1 && q.persistentMissingFive())
        return tr(L"This account hasn't reported a 5-hour quota recently.", L"此帳號目前未回報 5 小時額度");
    return tr(L"Updated ", L"更新時間 ") + date(q.at, L"%H:%M:%S");
}
W resetDuration(LL reset) {
    auto minutes = max<LL>(0, (reset - epoch() + 59) / 60);
    if (!minutes)
        return {};
    if (minutes < 60)
        return zh() ? format(L"{} 分", minutes) : format(L"{}m", minutes);
    if (minutes < 1440)
        return zh() ? format(L"{} 小時 {} 分", minutes / 60, minutes % 60)
                    : format(L"{}h {}m", minutes / 60, minutes % 60);
    return zh() ? format(L"{} 天 {} 小時", minutes / 1440, minutes / 60 % 24)
                : format(L"{}d {}h", minutes / 1440, minutes / 60 % 24);
}
W resetCountdown(LL reset) {
    auto delta = resetDuration(reset);
    if (delta.empty())
        return tr(L"Resetting…", L"重置中…");
    return zh() ? delta + L"後" : L"in " + delta;
}
// The monitor and the always-dark rail share the arc, but draw their own tracks.
void quotaArc(float x, float y, int left, Color color, float r, float stroke, bool gleam, float opacity = 1.f) {
    if (left <= 0)
        return;
    if (left >= 100) {
        rt->DrawEllipse(Ellipse({x, y}, r, r), brush(color, opacity), stroke);
        return;
    }
    double angle = 2 * pi * left / 100;
    P end{x + float(sin(angle) * r), y - float(cos(angle) * r)};
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> pen;
    verify(factory->CreatePathGeometry(&path));
    verify(path->Open(&pen));
    pen->BeginFigure({x, y - r}, D2D1_FIGURE_BEGIN_HOLLOW);
    pen->AddArc(ArcSegment(end, SizeF(r, r), 0, D2D1_SWEEP_DIRECTION_CLOCKWISE,
                           left > 50 ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
    pen->EndFigure(D2D1_FIGURE_END_OPEN);
    verify(pen->Close());
    rt->DrawGeometry(path.Get(), brush(color, opacity), stroke);
    // Rounded caps must not close the last gap on a small, almost full ring.
    if (left < 97 && 2 * pi * r * (100 - left) / 100 > stroke + 1) {
        dot(x, y - r, stroke / 2, color, opacity);
        dot(end.x, end.y, stroke / 2, color, opacity);
        if (gleam)
            dot(end.x, end.y, min(1.15f, stroke * .23f), 0xffffff, .75f);
    }
}
void quotaRing(float x, float y, int left, Color color, float r = 31, float stroke = 5) {
    rt->DrawEllipse(Ellipse({x, y}, r, r), brush(colors.ink, contrast ? .4f : .19f), stroke);
    quotaArc(x, y, left, color, r, stroke, !contrast);
}
W quotaPercent(int left) {
    return left < 0 ? L"—" : to_wstring(min(left, 100)) + L"%";
}
void target(Action id, BoxF bounds, W name) {
    targets.push_back({id, bounds, move(name)});
    if (keyboard && focus == id)
        rect(bounds.left + 1, bounds.top + 1, bounds.right - bounds.left - 2, bounds.bottom - bounds.top - 2, 4, 0,
             0, colors.accent, 1);
}
void button(Action id, float x, float y, float w, float h, W title, bool active = false) {
    auto &p = colors;
    bool hot = hover == id || down == id;
    glassui::well(x, y, w, h, h * .5f, hot || active);
    if (active)
        rect(x, y, w, h, h * .5f, 0, 0, p.accent, 1.4f);
    label(title, x + 3, y, w - 6, h, p.ink, 12, active || hot, 1);
    target(id, box(x, y, w, h), title);
}
// Layout follows the available windows, not an inferred subscription tier.
// Claude keeps both periods so a missing reading can be identified explicitly.
bool singleWeek(int who, const Quota &q) {
    return who == 0 && q.period[0].left < 0 && q.period[1].left >= 0;
}
W readingSource(const Limit &v) {
    if (v.state == LimitState::Cached)
        return tr(L"Cached · ", L"快取 · ") + date(v.at, L"%H:%M");
    if (v.source == LimitSource::Desktop)
        return tr(L"Desktop · ", L"桌面版 · ") + date(v.at, L"%H:%M");
    return {};
}
struct PeriodCaption {
    W primary, secondary;
};
PeriodCaption periodCaption(const Limit &v) {
    if (v.state == LimitState::NotReported)
        return {tr(L"Not reported", L"未提供"), {}};
    if (v.left < 0)
        return {tr(L"No data", L"暫無資料"), {}};
    auto source = readingSource(v);
    if (v.state == LimitState::Idle || v.cachedIdle)
        return {tr(L"Timer not started", L"尚未開始計時"), source};
    if (v.reset > 0) {
        auto when = date(v.reset);
        return {source.empty() ? resetCountdown(v.reset) : source,
                vformat(tr(L"Reset {}", L"{} 重置"), make_wformat_args(when))};
    }
    return {source.empty() ? tr(L"Reset unavailable", L"無法取得重置時間") : source, {}};
}
void weeklyQuota(float x, const Limit &v, Color col) {
    auto &p = colors;
    float cx = x + 65;
    quotaRing(cx, 133, v.left, col, 41, 6);
    label(quotaPercent(v.left), cx - 36, 110, 72, 28, p.ink, 22, true, 1);
    label(tr(L"Weekly", L"每週"), cx - 35, 138, 70, 18, p.muted, 12, true, 1);

    float tx = x + 128;
    rt->DrawEllipse(Ellipse({tx + 6, 107}, 5.5f, 5.5f), brush(col), 1.3f);
    line(tx + 6, 104, tx + 6, 107, col, 1.3f);
    line(tx + 6, 107, tx + 8.5f, 108.5f, col, 1.3f);
    label(tr(L"Resets in", L"重置倒數"), tx + 18, 97, 98, 20, p.muted, 12);
    if (v.reset > 0) {
        auto delta = resetDuration(v.reset);
        label(delta.empty() ? tr(L"Resetting…", L"重置中…") : delta, tx, 118, 119, 27, p.ink, 16, true);
        label(date(v.reset), tx, 148, 119, 19, p.muted, 13);
        label(readingSource(v), tx, 166, 119, 16, p.warn, 11);
    } else {
        label(tr(L"Reset unavailable", L"無法取得重置時間"), tx, 120, 119, 27, p.ink, 12);
    }
}
void quota(int i) {
    auto &p = colors;
    float x = 14 + 269.f * i;
    const Color col = glassui::provider(i);
    auto &q = quotas[i];
    auto id = i ? Claude : Codex;
    reading.paint(x, 55, 255, 138, 16);
    if (i == which || hover == id || down == id)
        rect(x, 55, 255, 138, 16, col, contrast ? 0.f : .045f, col, i == which ? 2.5f : 1.f);
    label(provider(i), x + 13, 60, 128, 23, col, 16, true);
    target(id, box(x, 55, 255, 138), provider(i));
    if (q.at && q.period[0].left < 0 && q.period[1].left < 0) {
        label(tr(L"Quota unavailable", L"無法取得額度"), x + 13, 87, 229, 20, p.ink, 13, true);
        label(status(i), x + 13, 107, 231, 36, p.muted, 11, false, 0, true);
        button(i ? HelpA : HelpC, x + 13, 150, 135, 29, tr(L"Setup help", L"設定說明"));
        return;
    }
    label(tr(L"Remaining", L"剩餘額度"), x + 145, 61, 96, 21, p.muted, 11, false, 2);
    if (singleWeek(i, q)) {
        weeklyQuota(x, q.period[1], col);
        return;
    }
    for (int j = 0; j < 2; j++) {
        auto v = q.period[j];
        float cx = x + 66 + j * 123.f;
        quotaRing(cx, 117, v.left, col);
        label(quotaPercent(v.left), cx - 28, 99, 56, 22, v.left < 0 ? p.muted : p.ink, 17, true, 1);
        label(j ? tr(L"Weekly", L"每週") : tr(L"5-hour", L"5 小時"), cx - 26, 120, 52, 15, p.muted, 11, false, 1);
        auto caption = periodCaption(v);
        if (caption.secondary.empty()) {
            label(caption.primary, cx - 60, 153, 120, 29, p.muted, 11, false, 1);
        } else {
            bool cached = v.state == LimitState::Cached;
            label(caption.primary, cx - 60, 152, 120, 17, cached && !v.cachedIdle ? p.warn : p.ink, 12, true, 1);
            label(caption.secondary, cx - 60, 169, 120, 16, cached && v.cachedIdle ? p.warn : p.muted, 11, false, 1);
        }
    }
}
// The worker publishes a new snapshot, often with a new first row. Keep
// both the selection and a scrolled viewport on their actual task IDs.
void replaceTasks(int who, vector<TaskRow> next) {
    auto &old = rows[who];
    auto match = [&](int pos) {
        if (pos < 0 || pos >= int(old.size()) || old[pos].id.empty())
            return -1;
        auto &t = old[pos];
        auto it = find_if(next.begin(), next.end(), [&](const TaskRow &row) {
            return row.id == t.id && row.session == t.session;
        });
        return it == next.end() ? -1 : int(it - next.begin());
    };
    selected[who] = match(selected[who]);
    int first = offset[who], anchor = first > 0 ? match(first) : 0;
    offset[who] = clamp(anchor >= 0 ? anchor : first, 0, max(int(next.size()) - 6, 0));
    if (who == which && hoverRow >= 0) {
        int hovered = match(hoverRow);
        hoverRow = hovered >= 0 && hovered - offset[who] == hoverRow - first ? hovered : -1;
    }
    old = move(next);
}
void clampRows() {
    int n = int(rows[which].size());
    offset[which] = clamp(offset[which], 0, max(n - 6, 0));
    selected[which] = clamp(selected[which], -1, n - 1);
}
void tasks() {
    auto &p = colors;
    auto &v = rows[which];
    clampRows();
    int n = int(v.size()), &off = offset[which], sel = selected[which];
    label(tr(L"Task", L"任務"), 29, 207, 300, 26, p.muted, 11, true);
    label(tr(L"Completed", L"完成時間"), 352, 207, 104, 26, p.muted, 11, true);
    label(tr(L"Tokens", L"Token 數"), 442, 207, 79, 26, p.muted, 11, true, 2);
    line(24, 234, 525, 234, p.ink, 1, contrast ? 1.f : .22f);
    if (!n)
        label(scanning ? tr(L"Reading tasks…", L"正在讀取任務…")
                       : tr(L"No completed tasks yet", L"尚無已完成的任務"),
              26, 272, 496, 50, p.muted, 13, false, 1);
    for (int i = off; i < min(n, off + 6); i++) {
        auto &t = v[i];
        float y = taskArea.top + rowHeight * (i - off);
        if (i == hoverRow || i == sel) {
            glassui::well(24, y, 501, 27, 8, true);
            if (i == sel)
                rect(21, y + 6, 2.5f, 15, 1.25f, glassui::provider(which));
        }
        label(logs::displayPrompt(t), 29, y, 311, 26, p.ink, 12);
        label(date(t.end), 352, y, 98, 26, p.muted, 11);
        label((t.lowerBound() ? L"≥" : L"") + num(t.measured()), 436, y, 85, 26, p.ink, 12, true, 2);
    }
    target(TaskList, taskArea, tr(L"Completed tasks", L"已完成的任務"));
    if (n > 6) {
        float h = max(22.f, 168.f * 6 / n);
        bool hot = hover == Scroll || down == Scroll;
        rect(530, taskArea.top, 3, 168, 1.5f, p.ink, contrast ? .4f : .17f);
        rect(530, taskArea.top + (168 - h) * off / (n - 6), 3, h, 1.5f, p.ink, hot || contrast ? 1.f : .72f);
        target(Scroll, box(525, taskArea.top, 12, 168), tr(L"Scroll", L"捲動"));
    }
    line(25, 407, 525, 407, p.ink, 1, contrast ? 1.f : .19f);
    int idx = hoverRow >= 0 ? hoverRow : sel;
    if (idx >= 0 && idx < n) {
        auto &t = v[idx];
        auto u = t.used + t.child;
        label(logs::displayPrompt(t), 28, 407, 495, 18, p.ink, 11, true);
        W detail;
        if (!t.known)
            detail = t.child.total ? tr(L"Only subtask usage is available", L"目前僅取得子任務用量")
                                   : tr(L"Token data unavailable", L"無法取得 Token 用量");
        else if (!u.hasBreakdown())
            detail = tr(L"Only the total was reported", L"僅提供總用量，沒有輸入與輸出明細");
        else
            detail = zh() ? format(L"輸入 {}（快取 {}） · 輸出 {}（推理 {}）", num(u.in), num(u.cache),
                                   num(u.out), num(u.reason))
                          : format(L"Input {} (cached {}) · Output {} (reasoning {})", num(u.in),
                                   num(u.cache), num(u.out), num(u.reason));
        label(detail, 28, 425, 495, 17, p.muted, 11);
        if (t.child.total || u.write)
            label(t.child.total ? tr(L"Includes helpers: ", L"包含子任務：") + num(t.child.total)
                                : tr(L"Cache write: ", L"快取寫入：") + num(u.write),
                  28, 443, 495, 17, p.muted, 11);
    } else
        label(to_wstring(n) + tr(L" completed · Hover for details · Right-click to pin",
                                 L" 筆已完成 · 移到任務上查看明細，按右鍵釘選對話"),
              28, 416, 449, 25, p.muted, 11);
    if (scanning && n && idx < 0)
        label(tr(L"Reading history…", L"正在載入歷史紀錄…"), 28, 443, 495, 17, p.muted, 11);
    else if (unread[which] && idx < 0)
        label(num(unread[which]) + tr(L" unreadable files", L" 個檔案無法讀取"), 28, 449, 485, 16, p.warn, 11);
}
void chart() {
    auto &p = colors;
    auto &v = hist[which];
    size_t from = 0;
    if (!all)
        for (size_t i = 1; i < v.size(); i++)
            if (v[i].left > v[i - 1].left)
                from = i;
    Color series = glassui::provider(which);
    glassui::well(24, chartArea.top, 504, 185, 11);
    label(provider(which) + tr(L" weekly quota", L" 每週額度"), 61, chartArea.top, 280, 16, p.muted, 10);
    for (int i = 0; i < 3; i++) {
        float y = 230 + 74.5f * i;
        line(59, y, 520, y, p.ink, 1, contrast ? 1.f : i == 2 ? .38f : .2f);
        label(to_wstring(100 - i * 50) + L"%", 26, y - 9, 27, 18, p.muted, 9, false, 2);
    }
    if (v.empty())
        label(tr(L"Waiting for quota data", L"等待額度資料"), 60, 272, 458, 50, p.muted, 12, false, 1);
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
            return {59 + 461.f * (s.at - first.at) / max<LL>(1, end - first.at), 379 - 1.49f * s.left};
        };
        // Keep sample times and resets exact. Fill only the observed area, never the forecast.
        auto now = point(last);
        ComPtr<ID2D1PathGeometry> path;
        ComPtr<ID2D1GeometrySink> pen;
        verify(factory->CreatePathGeometry(&path));
        verify(path->Open(&pen));
        pen->BeginFigure(point(first), D2D1_FIGURE_BEGIN_FILLED);
        for (size_t i = from + 1; i < v.size(); ++i)
            pen->AddLine(point(v[i]));
        pen->SetSegmentFlags(D2D1_PATH_SEGMENT_FORCE_UNSTROKED);
        pen->AddLine({now.x, 379});
        pen->AddLine({59, 379});
        pen->EndFigure(D2D1_FIGURE_END_CLOSED);
        verify(pen->Close());
        if (!contrast) {
            auto fill =
                tokenbar::gradient({0, 230}, {0, 379}, {{0, ColorF(series, .38f)}, {1, ColorF(series, .015f)}});
            rt->FillGeometry(path.Get(), fill.Get());
            rt->DrawGeometry(path.Get(), brush(p.field, .44f), 4);
        }
        line(59, now.y, 520, now.y, series, 1, .48f);
        line(now.x, 230, now.x, 379, p.ink, 1, contrast ? 1.f : .32f);
        rt->DrawGeometry(path.Get(), brush(series), 2.2f);
        dot(now.x, now.y, 4.25f, p.field);
        dot(now.x, now.y, 3, series);
        if (end > last.at && last.left)
            for (int i = 0; i < 32; i += 2)
                line(now.x + (520 - now.x) * i / 32, now.y + (379 - now.y) * i / 32,
                     now.x + (520 - now.x) * (i + 1) / 32, now.y + (379 - now.y) * (i + 1) / 32, p.muted);
        label(tr(L"Current ", L"目前 ") + to_wstring(last.left) + L"%", 315, chartArea.top, 203, 16, series, 10, true, 2);
        label(date(first.at, L"%m/%d"), 59, 379, 130, 17, p.muted, 10);
        label(date(end, L"%m/%d"), 390, 379, 129, 17, p.muted, 10, false, 2);
    }
    auto q = quotas[which].period[1];
    double d = (q.reset - epoch()) / 86400.;
    if (q.left >= 0 && d > 0 && d < 7) {
        double target = floor(d) * 100 / 7;
        int mins = int(round((d - floor(d)) * 1440));
        label(zh() ? format(L"每日：已用 {:.1f}% · 尚可使用 {:.1f}%", (100 - q.left) / (7 - d), q.left / d)
                   : format(L"Per day: {:.1f}% used · {:.1f}% left", (100 - q.left) / (7 - d), q.left / d),
              26, 399, 495, 17, p.muted, 11);
        label(zh() ? format(L"每日目標：{} 小時 {} 分鐘後剩餘 {:.1f}%", mins / 60, mins % 60, target)
                   : format(L"End of day: {:.1f}% left in {}h {}m", target, mins / 60, mins % 60),
              26, 415, 279, 17, p.muted, 11);
        label(tr(L"Left: ", L"與目標差距：") + format(L"{:.1f}%", q.left - target), 310, 415, 215, 17,
              q.left >= target ? p.accent : p.warn, 11, true);
    }
    button(All, 24, 436, 82, 26, tr(L"All data", L"所有資料"), all);
    button(Copy, 112, 436, 82, 26, tr(L"Copy PNG", L"複製 PNG"));
    button(CSV, 200, 436, 104, 26, tr(L"Download CSV", L"下載 CSV"));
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
    glassui::well(101, 306, 348, 42, 10);
    label(command(), 114, 306, 310, 42, p.ink, 15, true);
    button(Docs, 101, 365, 116, 30, tr(L"Official guide", L"官方說明"));
    button(CopyCmd, 224, 365, 118, 30, tr(L"Copy command", L"複製指令"));
    button(Retry, 349, 365, 100, 30, tr(L"Retry", L"重試"));
    if (ms() < feedbackTill)
        label(feedback, 101, 400, 330, 28, p.accent);
}
void theme() {
    HIGHCONTRASTW hc{sizeof(hc)};
    SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0);
    contrast = hc.dwFlags & HCF_HIGHCONTRASTON;
    glassui::contrast = contrast;
    colors = pref.light ? Palette{0xf4faff, 0xe6f1f7, 0x0b2033, 0x253d51, 0x89a6b8, 0x006957, 0xc2eee4, 0x964411}
                        : Palette{0x122437, 0x071322, 0xffffff, 0xe3edf6, 0x567289, 0x6effe2, 0x205059, 0xffb881};
    if (contrast) {
        auto sys = [](int k) {
            DWORD c = GetSysColor(k);
            return Color(RGB(GetBValue(c), GetGValue(c), GetRValue(c)));
        };
        colors = {sys(COLOR_WINDOW),     sys(COLOR_WINDOW),    sys(COLOR_WINDOWTEXT), sys(COLOR_WINDOWTEXT),
                  sys(COLOR_WINDOWTEXT), sys(COLOR_HIGHLIGHT), sys(COLOR_BTNFACE),    sys(COLOR_WINDOWTEXT)};
    }
}
// Both switches stay under the pointer as the panel expands upwards.
void detailSwitch(Action id, float x, float y) {
    auto &p = colors;
    bool active = details == id, hot = hover == id || down == id;
    auto accent = glassui::provider(which);
    auto ink = active && !contrast ? p.field : p.ink;
    auto glyph = active ? ink : accent;
    if (active || hot) {
        auto fill = contrast ? glassui::sys(COLOR_HIGHLIGHT) : active ? p.ink : accent;
        rect(x, y, 253, 36, 11, fill, active || contrast ? 1.f : .13f);
        if (contrast)
            glyph = ink = glassui::sys(COLOR_HIGHLIGHTTEXT);
    }
    float cy = y + 18;
    if (id == Tasks) {
        for (int j = -1; j <= 1; ++j) {
            float row = cy + 5 * j;
            dot(x + 17, row, 1.45f, glyph);
            line(x + 21, row, x + 31, row, glyph, 1.6f);
        }
    } else {
        line(x + 16, cy - 7, x + 16, cy + 7, glyph, 1.5f);
        line(x + 16, cy + 7, x + 32, cy + 7, glyph, 1.5f);
        line(x + 19, cy + 2, x + 23, cy - 2, glyph, 1.7f);
        line(x + 23, cy - 2, x + 26, cy, glyph, 1.7f);
        line(x + 26, cy, x + 32, cy - 6, glyph, 1.7f);
    }
    W title = id == Tasks ? tr(L"Tasks", L"任務") : tr(L"History", L"額度歷史");
    label(title, x + 42, y, 164, 36, ink, 13, true);
    float dy = active ? 2.5f : -2.5f;
    line(x + 224, cy - dy, x + 229, cy + dy, ink, 1.7f);
    line(x + 229, cy + dy, x + 234, cy - dy, ink, 1.7f);
    target(id, box(x, y, 253, 36), title);
}
void draw() {
    theme();
    auto &p = colors;
    targets.clear();
    float height = panelHeight();
    screen.begin(lround(panelWidth * scale), lround(height * scale), scale);
    reading.panes.clear();
    glassui::sheet(panelWidth, height, 23);
    glassui::well(15, 13, 32, 32, 10);
    rect(21, 22, 20, 5, 2.5f, glassui::provider(0));
    rect(21, 31, 14, 5, 2.5f, glassui::provider(1));
    label(L"AI Monitor", 57, 12, 160, 34, p.ink, 19, true);
    bool hot = hover == Settings || down == Settings;
    glassui::well(504, 12, 34, 34, 17, hot);
    auto gear = hot && !contrast ? p.accent : p.ink;
    for (int i = 0; i < 8; i++) {
        Transform turn(Mat::Rotation(i * 45.f, {521, 29}));
        rect(519.5f, 19.5f, 3, 3.5f, 1, gear);
    }
    rt->DrawEllipse(Ellipse({521, 29}, 6.8f, 6.8f), brush(gear), 1.8f);
    rt->DrawEllipse(Ellipse({521, 29}, 2.45f, 2.45f), brush(gear), 1.6f);
    target(Settings, box(504, 12, 34, 34), tr(L"Settings", L"設定"));
    quota(0);
    quota(1);
    float footer = height - 47, switches = footer - 48;
    reading.paint(14, 203, 524, footer - 210, 16);
    detailSwitch(Tasks, 19, switches);
    detailSwitch(History, 280, switches);
    line(276, switches + 8, 276, switches + 28, p.ink, 1, contrast ? 1.f : .22f);
    if (details == Tasks)
        tasks();
    else if (details == History)
        chart();
    reading.paint(14, footer, 524, 39, 13);
    if (!fileVersion().empty()) {
        line(437, footer + 10, 437, footer + 29, p.ink, 1, contrast ? 1.f : .22f);
        label(fileVersion(), 443, footer, 82, 39, p.muted, 12, true, 2);
    }
    for (int i = 0; i < 2; i++) {
        float y = footer + 2 + i * 17.f;
        bool notice = ms() < feedbackTill && i == 0 && !dialog;
        auto accent = notice ? p.accent : glassui::provider(i);
        rect(26, y + 4, 2.5f, 9, 1.25f, accent);
        label(notice ? feedback : provider(i) + L" · " + status(i), 35, y, 393, 17,
              quotas[i].error && !notice ? p.warn : p.muted, 11);
    }
    if (dialog) {
        targets.clear();
        rect(1, 1, panelWidth - 2, height - 2, 22, 0, .7f);
        rect(82, 69, 388, 428, 19, p.field, .94f);
        glassui::card(82, 69, 388, 428, 19);
        help();
        button(Confirm, 379, 452, 75, 30, tr(L"Done", L"完成"));
    }
    screen.finish();
    glassui::finish(screen, scale);
}
} // namespace ui
