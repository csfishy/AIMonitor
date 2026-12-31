#pragma once
namespace tokenbar::quotaTip {
// A separate, click-through surface keeps the rail and locked details in place.
constexpr wchar_t klass[] = L"AiNative.QuotaTip";
constexpr float width = 260, header = 34, rowHeight = 45;
struct Hit {
    int who = -1, period = -1;
    bool operator==(const Hit &) const = default;
};
Hit locate(POINT pt) {
    if (!pref.barQuota || view.hidden() || view.popup || view.down.action != None)
        return {};
    float x = ((pt.x - view.origin.x) / view.dpi - view.railX - rail * .5f) / view.railScale;
    float y = view.railLocalY((pt.y - view.origin.y) / view.dpi);
    for (int who = 0; who < 2; ++who) {
        auto dial = quotaDial(who);
        if (dial.period < 0) continue;
        float dy = y - quotaCenter(who);
        float d2 = x * x + dy * dy;
        if (d2 <= 25 * 25)
            return {who, dial.five >= 0 && d2 >= 22.8f * 22.8f ? 0 : dial.period};
    }
    return {};
}
struct Row {
    W percent, primary, note;
    bool operator==(const Row &) const = default;
};
struct Frame {
    Hit hit;
    Row rows[2];
    bool chinese = false, single = false;
    W connection;
    float scale = 1;
    int x = 0, y = 0;
    float height() const { return header + (single ? 1 : 2) * rowHeight + (connection.empty() ? 7 : 33); }
    bool operator==(const Frame &) const = default;
};
Frame describe(Hit hit) {
    Frame f;
    f.hit = hit;
    f.chinese = zh();
    const auto &q = quotas[hit.who];
    const auto dial = quotaDial(hit.who);
    if (dial.cached || dial.fiveCached)
        f.connection = tr(L"Offline · Last update ", L"連線暫時中斷 · 最後更新 ") +
                       date(q.period[dial.cached ? dial.period : 0].at, L"%H:%M");
    f.single = dial.softRim || ui::singleWeek(hit.who, q);
    for (int i = f.single ? 1 : 0; i < 2; ++i) {
        const auto &v = q.period[i];
        auto caption = ui::periodCaption(v);
        auto &row = f.rows[i];
        if (v.left >= 0 && (i ? dial.period != 1 : dial.five < 0)) {
            row.percent = L"—";
            row.primary = tr(L"No data", L"暫無資料");
            continue;
        }
        row.percent = ui::quotaPercent(v.left);
        if (v.left >= 0 && v.reset > 0) {
            row.primary = date(v.reset);
            row.note = caption.primary; // Countdown, or the source and original observation time.
        } else {
            row.primary = caption.primary;
            row.note = caption.secondary;
        }
    }
    const auto &work = view.work;
    int railLeft = view.origin.x + lround(view.railX * view.dpi);
    int cy = view.origin.y + lround((view.railY + quotaCenter(hit.who) * view.railScale) * view.dpi);
    int gap = lround(8 * view.dpi);
    f.scale = min({view.dpi, (railLeft - work.left - gap) / width, (work.bottom - work.top) / f.height()});
    if (f.scale <= 0)
        return f;
    int w = lround(width * f.scale), h = lround(f.height() * f.scale);
    f.x = railLeft - gap - w;
    f.y = clamp<int>(cy - h / 2, work.top, work.bottom - h);
    if (view.expanded && view.origin.x - gap - w >= work.left) {
        int top = view.origin.y + lround(view.detailY * view.dpi);
        if (f.y + h > top && f.y < top + lround(detailH * view.zoom * view.dpi))
            f.x = view.origin.x - gap - w;
    }
    return f;
}
void draw(Surface &out, const Frame &f) {
    out.begin(lround(width * f.scale), lround(f.height() * f.scale), f.scale);
    glass(width, f.height(), 15, false, true);
    auto color = accent(f.hit.who);
    label(ui::provider(f.hit.who), 17, 3, 66, 30, color, 14, true);
    label(tr(L"Left", L"剩餘"), 83, 4, 50, 29, mist, 11, true, 2);
    label(tr(L"Reset time", L"重置時間"), 139, 4, 104, 29, mist, 11, true, 2);
    line(15, 33, width - 15, 33, white, 1, .22f);
    for (int i = 1; i >= (f.single ? 1 : 0); --i) {
        float y = header + (1 - i) * rowHeight;
        bool active = f.hit.period == i;
        if (active) {
            rect(7, y + 2, width - 14, rowHeight - 3, 10, color, .13f);
            rect(8, y + 13, 2.5f, 20, 1.25f, color);
        }
        const auto &row = f.rows[i];
        label(i ? tr(L"Weekly", L"每週") : tr(L"5-hour", L"5 小時"), 17, y, 65, rowHeight, white, 13, true);
        label(row.percent, 80, y, 53, rowHeight, active ? color : white, 17, true, 2);
        if (row.note.empty())
            label(row.primary, 136, y, 107, rowHeight, mist, 12, false, 2);
        else {
            label(row.primary, 136, y + 4, 107, 20, white, 13, true, 2);
            label(row.note, 136, y + 23, 107, 17, mist, 11, false, 2);
        }
    }
    if (!f.connection.empty()) {
        line(15, f.height() - 30, width - 15, f.height() - 30, white, 1, .18f);
        label(f.connection, 10, f.height() - 30, width - 20, 27, mist, 12, true, 1);
    }
    out.finish();
}

HWND handle{};
Surface image;
Frame displayed;
POINT pointer{};
void hide() {
    if (displayed.hit.who < 0)
        return;
    displayed = {};
    if (handle)
        ShowWindow(handle, SW_HIDE);
}
LRESULT CALLBACK proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST)
        return HTTRANSPARENT;
    if (msg == WM_NCDESTROY && w == handle) {
        handle = nullptr;
        displayed = {};
    }
    return DefWindowProcW(w, msg, wp, lp);
}
void update(POINT pt, bool recheck = false) {
    auto hit = locate(pt);
    if (hit.who < 0 || !window || !IsWindowVisible(window) || GetCapture() == window) {
        hide();
        return;
    }
    pointer = pt;
    if (!recheck && displayed.hit == hit)
        return;
    Frame next = describe(hit);
    if (next.scale <= 0) {
        hide();
        return;
    }
    if (displayed == next)
        return;
    if (!handle) {
        handle = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT |
                                     WS_EX_TOPMOST,
                                 klass, L"", WS_POPUP, 0, 0, 0, 0, window, nullptr, inst, nullptr);
        if (!handle)
            return;
    }
    draw(image, next);
    image.present(handle, next.x, next.y);
    displayed = move(next);
}
void recheck() {
    if (displayed.hit.who >= 0)
        update(pointer, true);
}
} // namespace tokenbar::quotaTip
