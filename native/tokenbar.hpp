#pragma once
#include "tokenbar_glass.hpp"
#include <array>
#include <optional>
namespace tokenbar {
using pins::Item;
using pins::store;
const wchar_t klass[] = L"AiNative.TokenBar";
HWND window{};
constexpr float rail = 77, card = 104, detailW = 346, detailH = 482;
constexpr float railCap = 34, quotaPitch = 55;
constexpr float tabWidth = 10, tabHeight = 200;
constexpr float quotaRadius = 20.5f;
struct Dial {
    int period = -1, left = -1;
    bool operator==(const Dial &) const = default;
};
// Prefer the current five-hour window, including idle and exhausted readings,
// then the weekly one. A fresh Desktop reading counts even while the API query
// fails: the panel shows the same value with its source. Cached values do not.
Dial quotaDial(int who) {
    const auto &q = quotas[who];
    const LL now = epoch();
    for (int i : {0, 1}) {
        const auto &v = q.period[i];
        if (freshPeriod(v, now) && (!q.error || v.source == LimitSource::Desktop))
            return {i, min(v.left, 100)};
    }
    return {};
}
bool liveQuota(int who) { return quotaDial(who).period >= 0; }
float quotaHeight() {
    if (!pref.barQuota) return 0;
    int count = int(liveQuota(0)) + int(liveQuota(1));
    return count ? count * quotaPitch + 6 : 0;
}
float quotaCenter(int who) {
    return railCap + 26 + (who && liveQuota(0) ? quotaPitch : 0);
}
constexpr int Leave = 2, Notice = 3, OpenClick = 4, Completion = 5;
constexpr UINT hideDelay = 480;
enum Action {
    None,
    MoveBar,
    ResizeTop,
    ResizeBottom,
    Pick,
    Scroll,
    Add,
    Lock,
    Collapse,
    Prev,
    Next,
    Each,
    Cumulative,
    Point,
    Open,
    More,
    Resize
};
bool heightGrip(Action action) {
    return action == ResizeTop || action == ResizeBottom;
}
struct Button {
    BoxF rect;
    Action action;
    int index;
    S key;
    bool railSide;
};
vector<Button> areas;
bool railSide = false;
// Only invalidate the rail for a change visible in its fixed quota strip.
using RailQuotas = array<Dial, 2>;
RailQuotas railQuotas() { return {quotaDial(0), quotaDial(1)}; }
struct ReadDwell {
    S key, turn;
    LL since = 0;
    bool elapsed(const S &pin, const S &id, LL now) {
        if (id.empty()) {
            *this = {};
            return false;
        }
        if (key != pin || turn != id) {
            key = pin;
            turn = id;
            since = now;
        }
        return now - since >= 2000;
    }
};
struct View {
    float dpi = 1, zoom = 1, railX = 0, railY = 0, detailY = 0;
    int capacity = 1, offset = 0;
    RailQuotas displayed{};
    float railScale = 1, rowHeight = card;
    float listTop() const { return railCap + quotaHeight(); }
    float minHeight() const { return listTop() + card + railCap; }
    float railHeight() const { return listTop() + capacity * rowHeight + railCap; }
    float railLocalY(float y) const { return (y - railY) / railScale; }
    int wheelDelta = 0;
    bool wheelOnRail = false, holdHover = false;
    POINT wheelPoint{};
    S wheelItem;
    float thumbGrab = 0;
    RECT work{}, tab{};
    POINT origin{};
    bool expanded = false, reading = false, neutralRail = false;
    bool revealed = false; // A temporary reveal never changes the saved detail lock.
    bool hidden() const { return pref.barAutoHide && !revealed; }
    S selected, chosen, opening, preview, hoverKey;
    S detailTurn, clickTurn;
    ReadDwell dwell;
    UINT pulseMs = 0, nextPulse = 0;
    weak_ptr<PromptRef> waitingPrompt;
    Action hot = None;
    Button down{};
    S firstPick, pressedDetail;
    bool doublePick = false, openPending = false;
    POINT press{};
    int startScale = 100, startTop = 0, startHeight = 0;
    bool dragged = false, popup = false;
    W notice;
};
View view;
void region(Action a, float x, float y, float w, float h, int index = 0, S key = {}) {
    areas.push_back({box(x, y, w, h), a, index, move(key), railSide});
}
int indexOf(const S &key) {
    for (int i = 0; i < int(store.items.size()); ++i)
        if (store.items[i].key == key)
            return i;
    return -1;
}
bool rowCenter(const S &key, POINT &center) {
    int row = indexOf(key) - view.offset;
    if (view.hidden() || key.empty() || row < 0 || row >= view.capacity)
        return false;
    float y = view.railY + (view.listTop() + (row + .5f) * view.rowHeight) * view.railScale;
    center = {view.origin.x + lround((view.railX + rail / 2) * view.dpi),
              view.origin.y + lround(y * view.dpi)};
    return true;
}
bool cardCenter(const S &key, POINT &center) {
    return pref.tokenBar && window && IsWindowVisible(window) && rowCenter(key, center);
}
void select(S key) {
    if (view.selected != key) {
        view.chosen.clear();
        view.preview.clear();
    }
    view.selected = move(key);
}
W compact(LL n, bool axis = false) {
    if (n < 0)
        return L"—";
    if (n >= 1000000000)
        return format(L"{:.1f}B", n / 1e9);
    if (n >= 1000000)
        return format(L"{:.2f}M", n / 1e6);
    if (n >= 100000 || (axis && n >= 1000))
        return format(L"{:.0f}k", n / 1e3);
    return num(n);
}
struct Series {
    vector<TaskRow> rows;
    int start = 1, selected = 0;
    LL previous = 0;
    bool provisional = false;
    const pins::Live *live = nullptr;
    Series(const Item &item) : rows(item.usage.rows) {
        start = item.usage.count - int(rows.size()) + 1;
        previous = item.usage.total;
        for (auto &row : rows)
            previous -= max(0LL, row.measured());
        live = store.provisional(item);
        if (live) {
            TaskRow t{};
            t.id = live->id;
            t.prompt = live->ended ? tr(L"Updating task history…", L"正在更新作業紀錄…")
                                   : tr(L"Waiting for the next usage report", L"等待下一筆用量回報");
            if (!live->task.empty())
                t.prompt = live->task;
            t.known = live->tokens >= 0;
            t.used = live->reported;
            t.used.total = max(0LL, live->tokens);
            t.failed = live->phase == Fail || live->phase == Abort;
            rows.push_back(move(t));
            provisional = true;
        }
        selected = max(0, int(rows.size()) - 1);
        inspect(view.chosen);
    }
    void inspect(const S &id) {
        if (id.empty())
            return;
        for (int i = 0; i < int(rows.size()); ++i)
            if (rows[i].id == id) {
                selected = i;
                return;
            }
    }
    bool pending(int i) const { return provisional && i == int(rows.size()) - 1; }
    static LL amount(const TaskRow &r) { return r.measured(); }
};
// Smooth the line only between actual samples. Horizontal tangents at extrema
// and a bounded slope between them keep every segment inside its data range.
void trace(const vector<P> &points, float floorY, Color color, bool mini) {
    if (points.empty())
        return;
    if (points.size() == 1) {
        auto p = points.front();
        rect(p.x - 2, p.y - 1.5f, 4, 3, 1, color);
        return;
    }
    auto slope = [&](size_t i) {
        if (i == 0)
            return points[1].y - points[0].y;
        if (i + 1 == points.size())
            return points[i].y - points[i - 1].y;
        float a = points[i].y - points[i - 1].y, b = points[i + 1].y - points[i].y;
        return a * b > 0 ? 2 * a * b / (a + b) : 0.f;
    };
    auto path = [&](bool area) {
        ComPtr<ID2D1PathGeometry> g;
        ComPtr<ID2D1GeometrySink> pen;
        verify(factory->CreatePathGeometry(&g));
        verify(g->Open(&pen));
        pen->BeginFigure(points.front(), area ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
        for (size_t i = 1; i < points.size(); i++) {
            auto a = points[i - 1], b = points[i];
            float dx = (b.x - a.x) / 3;
            pen->AddBezier(BezierSegment({a.x + dx, a.y + slope(i - 1) / 3}, {b.x - dx, b.y - slope(i) / 3}, b));
        }
        if (area) {
            pen->AddLine({points.back().x, floorY});
            pen->AddLine({points.front().x, floorY});
        }
        pen->EndFigure(area ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
        verify(pen->Close());
        return g;
    };
    auto fill = gradient({0, floorY - (mini ? 20.f : 86.f)}, {0, floorY},
                         {{0, ColorF(color, .40f)}, {.72f, ColorF(color, .11f)}, {1, ColorF(color, 0.f)}});
    rt->FillGeometry(path(true).Get(), fill.Get());
    auto linePath = path(false);
    rt->DrawGeometry(linePath.Get(), brush(night, .20f), mini ? 2.8f : 4.6f);
    rt->DrawGeometry(linePath.Get(), brush(color), mini ? 1.65f : 2.4f);
}
void chart(const Series &s, float x, float y, float w, float h, Color color, bool mini) {
    int n = int(s.rows.size()), start = mini ? max(0, n - 8) : 0;
    vector<LL> values;
    LL top = 1, sum = s.previous;
    for (auto &row : s.rows) {
        LL v = Series::amount(row);
        if (v >= 0) {
            sum += v;
            if (!mini && store.cumulative)
                v = sum;
            if (int(values.size()) >= start)
                top = max(top, v);
        }
        values.push_back(v);
    }
    if (!mini) {
        top += top / 10;
        for (int j = 0; j <= 2; j++) {
            float yy = y + j * h * .5f;
            line(x, yy, x + w, yy, white, 1, j == 2 ? .35f : .19f);
            label(compact(top * (2 - j) / 2, true), 9, yy - 9, x - 18, 18, mist, 10, false, 2);
        }
    }
    float dx = w / max(1, n - start - 1), first = n - start == 1 ? x + w * .5f : x;
    vector<P> run;
    P marker{};
    for (int i = start; i < n; ++i) {
        float xx = first + (i - start) * dx;
        if (!mini) {
            // Partition the plot by nearest sample so sparse charts have no dead zones.
            float left = i == 0 ? x - 12 : xx - dx * .5f;
            float right = i + 1 == n ? x + w + 12 : xx + dx * .5f;
            region(Point, left, y - 8, right - left, h + 30, i, s.rows[i].id);
            int stride = max(1, int(ceil((s.start + n > 99 ? 38.f : 27.f) / dx)));
            if (i == n - 1 || (i % stride == 0 && n - 1 - i >= stride))
                label(to_wstring(s.start + i), xx - 19, y + h + 4, 38, 18, i == s.selected ? white : mist, 10,
                      i == s.selected, 1);
        }
        if (values[i] < 0) {
            trace(run, y + h, color, mini);
            run.clear();
            continue;
        }
        P p{xx, y + h - float(values[i] / double(top)) * h};
        if (s.pending(i)) {
            if (!run.empty()) {
                auto a = run.back();
                for (int k = 0; k < 7; k += 2)
                    line(a.x + (xx - a.x) * k / 7, a.y + (p.y - a.y) * k / 7, a.x + (xx - a.x) * (k + 1) / 7,
                         a.y + (p.y - a.y) * (k + 1) / 7, color, mini ? 1.6f : 2.2f);
            }
            float r = mini ? 1.6f : 3.2f;
            rect(xx - r, p.y - r, 2 * r, 2 * r, 1, night, .7f, color, 1);
        } else
            run.push_back(p);
        if (i == s.selected && !s.pending(i))
            marker = p;
    }
    trace(run, y + h, color, mini);
    if (!mini && marker.x > 0) {
        auto [mx, my] = marker;
        line(mx, y, mx, y + h, white, 1, .48f);
        poly({{mx, my - 6}, {mx + 6, my}, {mx, my + 6}, {mx - 6, my}}, night, .9f);
        poly({{mx, my - 4}, {mx + 4, my}, {mx, my + 4}, {mx - 4, my}}, white);
    }
}
struct Scrollbar {
    float top = view.listTop() + 2, height = view.capacity * view.rowHeight - 4;
    int limit = max(0, int(store.items.size()) - view.capacity);
    float thumb = max(24.f, height *view.capacity / (view.capacity + limit));
    float position = top + (limit ? (height - thumb) * view.offset / limit : 0);
    int offsetAt(float y, float grab) const {
        if (!limit)
            return 0;
        return clamp(int(lround((y - top - grab) * limit / (height - thumb))), 0, limit);
    }
};
bool hot(Action action) {
    return view.hot == action || view.down.action == action;
}
// Only the inner reflection changes with quota. The arc identifies the provider.
Color quotaTint(int left) {
    static constexpr pair<int, Color> stops[] = {
        {0, 0xff4e77}, {18, 0xff775e}, {35, 0xffc563}, {60, 0x65ddc3}, {100, 0x4bffe0}
    };
    left = clamp(left, 0, 100);
    for (size_t i = 1; i < size(stops); ++i) {
        auto [lo, a] = stops[i - 1];
        auto [hi, b] = stops[i];
        if (left > hi) continue;
        Color tint = 0;
        for (int shift : {0, 8, 16}) {
            int start = (a >> shift) & 255, end = (b >> shift) & 255;
            tint |= Color((start * (hi - left) + end * (left - lo)) / (hi - lo)) << shift;
        }
        return tint;
    }
    return stops[0].second;
}
void quotaStrip() {
    view.displayed = railQuotas();
    if (!quotaHeight()) return;
    for (int who = 0; who < 2; ++who) {
        const auto dial = view.displayed[who];
        if (dial.period < 0) continue;
        Transform local(Mat::Scale(view.railScale, 1.f) * Mat::Translation(rail / 2, quotaCenter(who)));
        constexpr float stroke = 4.25f;
        quotaLens(quotaRadius - stroke / 2, quotaTint(dial.left));
        const auto track = Ellipse({0, 0}, quotaRadius, quotaRadius);
        rt->DrawEllipse(track, brush(night, .25f), stroke + 1.f);
        rt->DrawEllipse(track, brush(accent(who), .20f), stroke);
        ui::quotaArc(0, 0, dial.left, accent(who), quotaRadius, stroke, true);
        label(to_wstring(dial.left), -18, -10, 36, 20, white, 13.f, true, 1);
    }
    line(15, view.listTop() - 4, rail - 15, view.listTop() - 4, white, .9f, .27f);
}
constexpr Color doneBlue = 0x9adeff;
void completionLight(float y, LL age) {
    const float glow = .5f - .5f * cosf(float(ms() % 3000) * .002094395f);
    if (age >= 0 && age < 760) view.nextPulse = 40;
    else if (!view.nextPulse) view.nextPulse = 125;
    const auto shape = RoundedRect(box(5, y + 2, 65, card - 4), 15, 15);
    rt->DrawRoundedRectangle(shape, brush(doneBlue, .18f + .28f * glow), 1.f);
    rect(3, y + 27, 2.5f, 50, 1.25f, doneBlue, .62f + .36f * glow);
    if (age >= 0 && age < 760) {
        const float x = -50 + age * .22f;
        auto sheen = gradient({x, y + 40}, {x + 35, y + 53},
                              {{0, ColorF(white, 0.f)}, {.5f, ColorF(doneBlue, .24f)}, {1, ColorF(white, 0.f)}});
        rt->FillRoundedRectangle(shape, sheen.Get());
    }
    const P center{37, y + 85};
    D2D1_GRADIENT_STOP stops[] = {{0, ColorF(doneBlue, .12f + .25f * glow)}, {1, ColorF(doneBlue, 0.f)}};
    ComPtr<ID2D1GradientStopCollection> colors;
    verify(rt->CreateGradientStopCollection(stops, UINT(size(stops)), &colors));
    ComPtr<ID2D1RadialGradientBrush> halo;
    verify(rt->CreateRadialGradientBrush(RadialGradientBrushProperties(center, {0, 0}, 32, 13), colors.Get(), &halo));
    rt->FillEllipse(Ellipse(center, 32, 13), halo.Get());
    line(15, y + 85, 18, y + 88, doneBlue, 1.5f);
    line(18, y + 88, 23, y + 82, doneBlue, 1.5f);
    label(tr(L"Done", L"已完成"), 24, y + 76, 39, 18, doneBlue, 10.5f, true, 1);
}
void railView() {
    int n = int(store.items.size());
    float h = view.railHeight();
    glass(rail + 24, h, 23, true, store.contrast);
    rect(26, 7, 24, 2.5f, 1.25f, white, hot(MoveBar) ? .98f : .62f);
    label(tr(L"Pins ", L"釘選 ") + to_wstring(n), 4, 12, 68, 18, mist, 10, true, 1);
    region(MoveBar, 0, 0, rail, railCap);
    if (pref.barQuota)
        quotaStrip();
    if (!n) {
        label(tr(L"No pins", L"尚未釘選"), 5, view.listTop() + 26, 67, 24, white, 12, true, 1);
        label(tr(L"Click +", L"按下方 ＋"), 5, view.listTop() + 51, 67, 20, mist, 10, false, 1);
    }
    for (int k = 0; k < view.capacity && k + view.offset < n; k++) {
        int i = k + view.offset;
        auto &item = store.items[i];
        float row = view.listTop() + k * view.rowHeight;
        float y = row + (view.rowHeight - card) / 2;
        auto color = accent(item.who);
        Series s(item);
        bool active = view.expanded && item.key == view.selected;
        bool working = s.live && !s.live->ended;
        if (active || (view.dragged && item.key == view.down.key)) {
            lens(5, y + 2, 65, card - 4, 15, night, view.hoverKey == item.key ? .36f : .21f);
            rect(3, y + 28, 2.8f, card - 56, 1.4f, color);
        } else if (view.hoverKey == item.key)
            lens(5, y + 2, 65, card - 4, 15, night, .35f);
        else if (k)
            line(14, row, 61, row, white, .8f, .29f);

        W title = item.title;
        if (title == pins::fallback(item.key))
            title = wide(item.key.substr(item.key.size() - 6));
        else if (!item.who && title == L"Codex · " + wide(item.key.substr(6, 8)))
            title = wide(item.key.substr(6, 8));
        label(title, 6, y + 9, 63, 16, white, 11, true, 1);
        W value = s.rows.empty() ? L"—"
                                 : (s.rows.back().lowerBound() ? L"≥" : L"") +
                                       compact(Series::amount(s.rows.back()));
        label(value, 5, y + 24, 65, 26, white, value.size() > 6 ? 13.f : value.size() > 5 ? 15.f : 18.f, true, 1);
        if (s.rows.empty())
            line(19, y + 63, 56, y + 63, color, 1.5f, .8f);
        else
            chart(s, 11, y + 54, 53, 17, color, true);
        const S turn = working ? S{} : store.pendingTurn(item.key);
        if (!turn.empty()) {
            const auto *v = store.latest(item);
            completionLight(y, v && v->id == turn && v->ended ? ms() - v->ended : -1);
        } else {
            W status = tr(L"Idle", L"閒置");
            if (working)
                status = s.live->phase == Wait ? tr(L"Waiting", L"等待回覆") : tr(L"Live", L"執行中");
            else if (item.fromCache)
                status = tr(L"Last scan", L"上次統計");
            else if (s.rows.empty() && !logs::revision[item.who] && scanning)
                status = tr(L"Loading…", L"讀取中…");
            label(status, 4, y + 76, 67, 18, working ? color : 0xc9d5e2, 10.5f, working, 1);
        }
        region(Pick, 0, row, rail, view.rowHeight, i, item.key);
    }
    Scrollbar scroll;
    if (scroll.limit) {
        rect(72, scroll.top, 3, scroll.height, 1.5f, night, .28f);
        rect(72, scroll.position, 3, scroll.thumb, 1.5f, white, hot(Scroll) ? 1.f : .68f);
        region(Scroll, 68, view.listTop(), 9, view.capacity * view.rowHeight);
    }
    if (hot(Add))
        lens(18, h - 32, 40, 26, 13, white, .18f);
    line(32, h - 19, 44, h - 19, white, 1.8f);
    line(38, h - 25, 38, h - 13, white, 1.8f);
    region(Add, 0, h - railCap, rail, railCap);
    // The thin edges take precedence over the move grip and the add button.
    if (hot(ResizeTop))
        rect(24, 2, 28, 2, 1, white, .92f);
    rect(26, h - 6, 24, 2, 1, white, hot(ResizeBottom) ? .98f : .46f);
    region(ResizeTop, 0, 0, rail, 6);
    region(ResizeBottom, 0, h - 8, rail, 8);
}
W pinHeading(const Item &item) {
    // Provider-wide sync counts belong in Settings, never in a single row.
    return ui::provider(item.who) + L"  /  " +
           (item.manual ? tr(L"Local pin", L"本機釘選")
            : pins::state[item.who] != pins::State::Ready ? tr(L"Cached", L"快取")
                                                         : tr(L"Following", L"跟隨釘選"));
}
void toolbar(const Item &item) {
    rect(156, 7, 34, 2.5f, 1.25f, white, hot(MoveBar) ? .86f : .40f);
    label(pinHeading(item), 21, 14, 211, 17, accent(item.who), 11, true);
    label(item.title, 20, 32, 216, 26, white, 17, true);
    region(MoveBar, 0, 0, 238, 63);
    for (int i = 0; i < 3; i++) {
        Action action = i == 0 ? Lock : i == 1 ? Collapse : More;
        float x = 257 + 32.f * i;
        if (hot(action) || (action == Lock && store.locked))
            lens(x - 14, 21, 28, 28, 10, white, .15f);
        if (action == Lock) {
            auto c = store.locked ? accent(item.who) : white;
            rect(x - 5.5f, 34, 11, 8, 2, c, 0, c, 1.5f);
            line(x - 3.5f, 34, x - 3.5f, 29, c, 1.5f);
            line(x - 4, 29, x + 4, 29, c, 1.5f);
            line(x + 3.5f, 29, x + 3.5f, store.locked ? 34.f : 31.f, c, 1.5f);
            line(x, 36.5f, x, 39.5f, c, 1.5f);
        } else if (action == Collapse) {
            line(x - 3, 30, x + 2, 35, white, 1.6f);
            line(x + 2, 35, x - 3, 40, white, 1.6f);
        } else
            for (int j = -1; j <= 1; ++j)
                rect(x + 5 * j - 1.2f, 34, 2.4f, 2.4f, .8f, white);
        region(action, x - 15, 18, 30, 35);
    }
}
// At high DPI a full sheet can be several million pixels. Direct2D and
// UpdateLayeredWindow share one process-local, page-file-backed DIB. Keep
// the mapping alive until both WIC and GDI have released their views.
struct SheetBuffer {
    int w, h;
    Handle mapping;
    Surface pixels;
    ComPtr<IWICBitmap> image;
    ComPtr<ID2D1RenderTarget> target;
    ComPtr<ID2D1SolidColorBrush> color;

    SheetBuffer(int width, int height) : w(width), h(height) {
        // Give the software renderer whole 4x4 blocks. The visible size
        // stays exact, including on monitors with fractional scaling.
        if (w <= 0 || h <= 0 || max(w, h) > INT_MAX - 3)
            return;
        int pitch = (w + 3) & ~3, rows = (h + 3) & ~3;
        if (uint64_t(pitch) * rows > MAXDWORD / 4)
            return;
        DWORD bytes = DWORD(pitch) * rows * 4;
        mapping.h = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, bytes, nullptr);
        if (!mapping.h || !pixels.allocate(w, h, mapping.h, pitch, rows))
            return;
        auto props = RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, rt->GetPixelFormat(), 96, 96);
        if (FAILED(WICCreateBitmapFromSectionEx(pitch, rows, GUID_WICPixelFormat32bppPBGRA, mapping.h, pitch * 4, 0,
                                                 WICSectionAccessLevelReadWrite, &image)) ||
            FAILED(factory->CreateWicBitmapRenderTarget(image.Get(), props, &target)) ||
            FAILED(target->CreateSolidColorBrush(ColorF(0u), &color))) {
            target.Reset();
            return;
        }
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        // Prepare the full-size buffer and scratch storage before the
        // first mouse move. All subsequent frames reuse this allocation.
        if (size_t(w) * h >= InkShadow::largeFrame) {
            target->BeginDraw();
            target->Clear(ColorF(0, 0.f));
            if (FAILED(target->EndDraw())) {
                target.Reset();
                return;
            }
            if (!store.contrast)
                shadow.prepare(size_t(w) * h);
        }
    }
    void swapTarget() {
        swap(target, rt);
        swap(color, ink);
    }
};
optional<SheetBuffer> sheetBuffer;
Surface railSurface;
Surface &barFrame() {
    return view.expanded && sheetBuffer && sheetBuffer->target ? sheetBuffer->pixels : railSurface;
}

// Scope the target and its brush to the UI thread's current drawing call.
// The rail, resizing and unavailable WIC surfaces use the original DC path.
struct BarDrawing {
    SheetBuffer *sheet;
    BarDrawing(int width, int height, float dpi)
        : sheet(view.expanded && sheetBuffer && sheetBuffer->target ? &*sheetBuffer : nullptr) {
        if (!sheet) {
            railSurface.begin(width, height, dpi);
            return;
        }
        sheet->swapTarget();
        rt->BeginDraw();
        rt->SetTransform(Mat::Scale(dpi, dpi));
        rt->Clear(ColorF(0, 0.f));
    }
    ~BarDrawing() {
        if (sheet)
            sheet->swapTarget();
    }
};

// Only the glass is static. Rasterize it once at the actual display scale
// while the rail is being laid out. Text, trends and hit regions stay live.
struct DetailGlass {
    ComPtr<ID2D1Bitmap> bitmap;
    float scale = 0;
    bool contrast = false;

    void prepare(float next) {
        if (bitmap && scale == next && contrast == store.contrast)
            return;
        bitmap.Reset();
        scale = next;
        contrast = store.contrast;
        if (scale <= 0)
            return;
        Surface paper;
        paper.begin(int(ceil(detailW * scale)), int(ceil(detailH * scale)), scale);
        glass(detailW, detailH, 27, false, contrast);
        paper.finish();
        auto props = BitmapProperties(rt->GetPixelFormat(), 96, 96);
        // If caching fails, details() can still draw the material directly.
        rt->CreateBitmap(SizeU(paper.w, paper.h), paper.bits, paper.w * 4, props, &bitmap);
    }

    void draw(int top) const {
        if (!bitmap)
            return;
        rt->SetTransform(Mat::Translation(0, float(top)));
        rt->DrawBitmap(bitmap.Get(), nullptr, 1.f, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
        rt->SetTransform(Mat::Scale(view.dpi, view.dpi));
    }
} detailGlass;

void details(const Item &item) {
    const auto color = accent(item.who);
    if (!detailGlass.bitmap)
        glass(detailW, detailH, 27, false, store.contrast);
    toolbar(item);
    Series s(item);
    s.inspect(view.preview);
    int i = s.selected;
    TaskRow empty;
    const auto &t = s.rows.empty() ? empty : s.rows[i];
    // Reading a previous history point must not acknowledge a newer result.
    const auto turn = store.pendingTurn(item.key);
    if (!turn.empty() && !t.id.empty() && (turn == t.id || turn.ends_with(":" + t.id)))
        view.detailTurn = turn;
    bool pending = s.pending(i), active = pending && !s.live->ended;

    // Task navigation and duration share one line. The number below is the
    // charge for this task alone, even in cumulative chart mode.
    for (int k : {-1, 1}) {
        float x = k < 0 ? 29.f : 128.f;
        Action a = k < 0 ? Prev : Next;
        bool ok = i + k >= 0 && i + k < int(s.rows.size());
        if (ok && hot(a))
            lens(x - 12, 64, 24, 24, 9, white, .18f);
        for (int d : {-1, 1})
            line(x - k * 2, 76.f + 4 * d, x + 2 * k, 76, white, 1.5f, ok ? 1.f : .37f);
        if (ok)
            region(a, x - 14, 62, 28, 28);
    }
    W task = s.rows.empty() ? L"—" : tr(L"Task ", L"第 ") + to_wstring(s.start + i) + tr(L"", L" 次作業");
    label(task, 41, 65, 75, 22, white, task.size() > 9 ? 10.f : 12.f, true, 1);
    bool loading = !logs::revision[item.who] && scanning && s.rows.empty();
    W status = loading          ? tr(L"Reading history", L"讀取紀錄中")
               : s.rows.empty() ? tr(L"No records", L"等待紀錄")
               : pending        ? (s.live->phase == Wait    ? tr(L"Waiting", L"等待回覆")
                                   : s.live->phase == Abort ? tr(L"Stopped", L"已停止")
                                   : t.failed               ? tr(L"Failed", L"失敗")
                                   : active                 ? tr(L"Live estimate", L"執行中 · 暫計")
                                                            : tr(L"Finalizing", L"結算中"))
               : t.failed       ? tr(L"Failed", L"失敗")
               : t.lowerBound() ? tr(L"Partial", L"部分紀錄")
                                : tr(L"Done", L"已完成");
    if (active)
        status += L"  ·  " + pets::elapsed(ms() - s.live->started);
    else if (t.end && t.began > 0 && t.end >= t.began)
        status += L"  ·  " + pets::elapsed((t.end - t.began) * 1000);
    label(status, 144, 65, 181, 22, t.failed ? 0xffbfac : active ? color : mist, 12, true, 2);
    W amount = (t.lowerBound() ? L"≥" : L"") + num(Series::amount(t));
    float size = amount.size() <= 10 ? 40.f : amount.size() <= 13 ? 31.f : amount.size() <= 17 ? 23.f : 16.f;
    label(amount, 18, 88, 248, 55, white, size, true);
    label(L"tokens", 261, 109, 63, 24, mist, 14, false, 2);
    W summary;
    if (loading)
        summary = tr(L"Building the first trend from local history…", L"正在從本機紀錄建立用量趨勢…");
    else if (item.fromCache && !pending)
        summary = tr(L"Last scan · Checking local history…", L"上次統計 · 正在核對最新紀錄…");
    else if (s.rows.empty())
        summary = tr(L"Usage appears after the first task.", L"第一筆作業結束後會在這裡顯示用量。");
    else {
        summary = logs::displayPrompt(t);
        if (t.prompt.empty() && t.deferred && t.deferred->requested && t.deferred->text.empty())
            view.waitingPrompt = t.deferred;
    }
    label(summary, 21, 143, 304, 21, white, 13, false);

    auto usage = t.used + t.child;
    line(21, 175, 325, 175, white, .8f, .32f);
    for (int k = 0; k < 3; k++) {
        float x = 21 + k * 105.f;
        if (k)
            line(x - 10, 189, x - 10, 219, white, .8f, .28f);
        label(k == 0   ? tr(L"Input + cache", L"輸入含快取")
              : k == 1 ? tr(L"Output", L"輸出")
                       : tr(L"Subtasks incl.", L"其中子任務"),
              x, 184, 94, 17, mist, 11, false);
        LL value = k == 0 ? usage.in : k == 1 ? usage.out : t.child.total;
        bool missing = k == 2 ? pending || (!t.known && !t.child.total) : !t.known || !usage.hasBreakdown();
        W v = missing ? L"—" : num(value);
        label(v, x, 199, 94, 25, white, v.size() > 10 ? 11.f : v.size() > 8 ? 13.f : 16.f, true);
    }
    label(tr(L"Token trend", L"用量趨勢"), 20, 238, 166, 29, white, 14, true);
    lens(207, 238, 118, 29, 14.5f, night, .30f);
    for (int k = 0; k < 2; k++) {
        float x = 209 + k * 57.f;
        bool chosen = bool(k) == store.cumulative;
        Action action = k ? Cumulative : Each;
        if (chosen)
            rect(x, 240, 57, 25, 12.5f, white, .94f);
        else if (hot(action))
            rect(x, 240, 57, 25, 12.5f, white, .15f);
        label(k ? tr(L"Total", L"累計") : tr(L"Each", L"每次"), x, 240, 57, 25, chosen ? night : white, 11, true,
              1);
        region(action, x, 236, 57, 33);
    }
    if (any_of(s.rows.begin(), s.rows.end(), [](const auto &v) { return v.measured() >= 0; }))
        chart(s, 62, 288, 255, 84, color, false);
    else
        label(tr(L"No usage reported yet", L"尚未收到 Token 用量"), 18, 302, 310, 55, mist, 13, false, 1);
    W hint = pending              ? tr(L"Live amounts are provisional", L"暫計用量，完成後依紀錄結算")
             : item.usage.partial ? tr(L"Partial data · total is a lower bound", L"部分用量未知，累計僅列已知用量")
             : t.end              ? date(t.end, L"%Y/%m/%d   %H:%M")
                                  : L"";
    if (pins::state[item.who] == pins::State::Paused || pins::state[item.who] == pins::State::Offline)
        hint = pins::status(item.who);
    if (!view.notice.empty())
        hint = view.notice;
    label(hint, 20, 396, 306, 19, mist, 11, false, 2);
    line(21, 421, 325, 421, white, .8f, .32f);
    label((item.fromCache ? tr(L"Last total  /  ", L"上次累計  /  ") : tr(L"Total  /  ", L"累計  /  ")) +
              to_wstring(item.usage.count) + tr(L" tasks", L" 次作業"),
          25, 427, 186, 17, mist, 11);
    W total = item.usage.known ? (item.usage.partial ? L"≥" : L"") + num(item.usage.total) : L"—";
    label(total, 24, 442, 192, 26, white, total.size() > 14 ? 14.f : 19.f, true);
    rect(219, 432, 106, 34, 17, hot(Open) ? white : color, .96f);
    label(tr(L"Open chat", L"開啟對話"), 225, 432, 75, 34, night, 12, true, 1);
    line(300, 453, 308, 445, night, 1.5f);
    line(301, 445, 308, 445, night, 1.5f);
    line(308, 444.5f, 308, 452, night, 1.5f);
    region(Open, 216, 428, 112, 42);
    for (int k = 0; k < 2; k++)
        line(10, 457 + k * 5.f, 20 - k * 5.f, 467, white, 1.4f, .64f);
    region(Resize, 0, 449, 23, 33);
}
void composeTab() {
    auto &v = view;
    v.expanded = v.reading = v.neutralRail = v.holdHover = false;
    v.hot = None;
    v.hoverKey.clear();
    v.preview.clear();
    v.wheelDelta = 0;
    v.railX = v.railY = v.detailY = 0;
    areas.clear();
    const auto &r = v.tab;
    v.origin = {r.left, r.top};
    railSurface.begin(r.right - r.left, r.bottom - r.top, v.dpi);
    // Clip the right corners beyond the desktop so the last pixel also receives hover.
    glass(tabWidth + 9, railSurface.h / v.dpi, 8, false, store.contrast);
    railSurface.finish();
}
void compose(RECT area, float dpi, bool pointerOnly = false) {
    auto &v = view;
    v.nextPulse = 0;
    v.detailTurn.clear();
    // Only a continuous sequence of hover events may reuse a neutral rail.
    // Data, scrolling, settings and geometry changes always start a new frame.
    if (!pointerOnly || store.dirty || v.dragged || v.dpi != dpi || !EqualRect(&area, &v.work))
        v.neutralRail = false;
    auto n = int(store.items.size());
    v.work = area;
    v.dpi = dpi;
    const float available = (area.bottom - area.top) / dpi;
    const int previous = v.capacity;
    // Count empty slots too for a user-sized rail. This keeps the height and
    // detail placement stable as pins arrive, disappear or move off screen.
    float heightLimit = store.height ? max(v.minHeight(), min(float(store.height), available)) : available;
    float listHeight = heightLimit - v.listTop() - railCap;
    v.capacity = max(1, int(listHeight / card));
    if (!store.height)
        v.capacity = min(v.capacity, max(1, n));
    v.rowHeight = store.height ? listHeight / v.capacity : card;
    // On unusually short work areas, preserve one whole row and the add button.
    v.railScale = min(1.f, available / v.railHeight());
    // An alias discovered in the background must not move locked details
    // to the first visible conversation or discard a selected history point.
    if (v.selected.starts_with("claude-cli:"))
        v.selected = store.canonical(v.selected);
    if ((v.expanded || store.locked) && v.capacity < previous) {
        int selected = indexOf(v.selected);
        if (selected >= v.offset + v.capacity && selected < v.offset + previous)
            v.offset = selected - v.capacity + 1;
    }
    v.offset = clamp(v.offset, 0, max(0, n - v.capacity));
    if (indexOf(v.selected) < 0)
        select(n ? store.items[v.offset].key : S{});
    v.waitingPrompt.reset();
    int railW = lround(rail * dpi), railH = lround(v.railHeight() * v.railScale * dpi);
    int top = store.top < 0 ? (area.bottom - area.top - railH) / 2 : lround(store.top * dpi);
    top = clamp(top, 0, max(0, int(area.bottom - area.top) - railH));
    int left = area.right - railW, y = area.top + top;
    if (!pref.barAutoHide) {
        v.revealed = false;
    } else {
        // Use the actual rail center even when a taller detail pane shifts the window origin.
        LONG w = min(area.right - area.left, lround(tabWidth * dpi));
        LONG h = min(area.bottom - area.top, lround(tabHeight * dpi));
        LONG tabY = clamp(y + (railH - h) / 2, area.top, area.bottom - h);
        v.tab = {area.right - w, tabY, area.right, tabY + h};
        if (v.hidden()) {
            composeTab();
            return;
        }
    }
    if (!n)
        v.expanded = false;
    else if (store.locked)
        v.expanded = true; // The initial snapshot may have arrived after an empty rail.
    v.zoom = min({store.detailScale * .01f, (area.right - area.left - railW - 10 * dpi) / (detailW * dpi),
                  (area.bottom - area.top) / (detailH * dpi)});
    int detailWidth = lround((detailW * v.zoom + 10) * dpi);
    int detailHeight = lround(detailH * v.zoom * dpi);
    int width = v.expanded ? detailWidth : 0;
    int height = v.expanded ? detailHeight : 0;
    int row = clamp(indexOf(v.selected) - v.offset, 0, v.capacity - 1);
    int offset = max(0, railH - height);
    int detailTop =
        clamp<LONG>(y + (v.capacity > 1 ? offset * row / (v.capacity - 1) : 0), area.top, area.bottom - height);
    v.origin = {left - width, min<LONG>(y, detailTop)};
    v.railX = width / dpi;
    v.railY = (y - v.origin.y) / dpi;
    v.detailY = (detailTop - v.origin.y) / dpi;
    if (!v.expanded && v.neutralRail && v.hot == None) {
        // The standalone rail still contains the original unhighlighted
        // pixels. Rail buttons use local coordinates even on the wide sheet.
        erase_if(areas, [](const Button &b) { return !b.railSide; });
        v.reading = false;
        return;
    }
    areas.clear();
    // Prepare just one full-size sheet on layout changes, before the first
    // hover. Its height is independent of which row is selected.
    int fullWidth = railW + detailWidth, fullHeight = max(railH, detailHeight);
    if (!n || (v.dragged && (v.down.action == Resize || heightGrip(v.down.action)))) {
        detailGlass.bitmap.Reset();
        sheetBuffer.reset();
    } else {
        detailGlass.prepare(dpi * v.zoom);
        if (!sheetBuffer || sheetBuffer->w != fullWidth || sheetBuffer->h != fullHeight)
            sheetBuffer.emplace(fullWidth, fullHeight);
    }
    BarDrawing drawing(railW + width, max(railH, height), dpi);
    auto &surface = barFrame();
    railSide = false;
    if (v.expanded) {
        // Only the bridge captures the pointer. Transparent desktop above/below still receives clicks.
        rect(v.railX - 12, max(v.detailY, v.railY) + 9, 14, min(railH / dpi, detailH * v.zoom) - 18, 0, night,
             .015f);
        detailGlass.draw(detailTop - v.origin.y);
        Transform m(Mat::Scale(v.zoom, v.zoom) * Mat::Translation(0, v.detailY));
        details(store.items[indexOf(v.selected)]);
    }
    {
        Transform m(Mat::Scale(1, v.railScale) * Mat::Translation(v.railX, v.railY));
        railSide = true;
        railView();
    }
    surface.finish();
    if (!v.expanded)
        v.reading = false;
    if (!store.contrast)
        shadow.apply(surface, dpi, v.reading ? width : 0);
    if (&surface == &railSurface)
        v.neutralRail = !v.expanded && v.hot == None && !v.dragged && !v.nextPulse;
}
MONITORINFOEXW display(POINT pt) {
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &info);
    return info;
}
POINT location() {
    POINT pt = anchor();
    if (store.monitor.empty())
        return pt;
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR, HDC, LPRECT r, LPARAM ptr) -> BOOL {
            POINT point{r->left, r->top};
            if (display(point).szDevice != store.monitor)
                return TRUE;
            *reinterpret_cast<POINT *>(ptr) = point;
            return FALSE;
        },
        reinterpret_cast<LPARAM>(&pt));
    return pt;
}
RECT reserve(RECT r) {
    if (pref.tokenBar && window && r.right == view.work.right && r.top == view.work.top &&
        r.right - r.left > 440 * view.dpi)
        r.right -= lround((rail + 4) * view.dpi);
    return r;
}
} // namespace tokenbar
#include "quota_tip.hpp"
namespace tokenbar {
// Pointer feedback uses the data and geometry already on screen. Only a
// data/layout refresh needs to reconcile pins and locate the monitor again.
void presentBar(RECT work, float dpi, bool pointerOnly = false) {
    compose(work, dpi, pointerOnly);
    if (view.hidden())
        quotaTip::hide();
    barFrame().present(window, view.origin.x, view.origin.y);
    auto &v = view;
    if (v.expanded && !v.detailTurn.empty() && !v.nextPulse)
        v.nextPulse = 125;
    if (v.pulseMs != v.nextPulse) {
        if (v.pulseMs) KillTimer(window, Completion);
        v.pulseMs = v.nextPulse && SetTimer(window, Completion, v.nextPulse, nullptr) ? v.nextPulse : 0;
    }
    if (!v.expanded || v.popup || v.dragged || v.down.action != None || v.holdHover ||
        (!v.reading && v.hoverKey != v.selected) || v.detailTurn.empty())
        v.dwell = {};
    else
        v.dwell.elapsed(v.selected, v.detailTurn, ms());
}
// A rapid sweep may leave several transcript reads in flight. Repaint only
// for the text still visible in this sheet, never for a previous selection.
bool refreshPrompt() {
    auto ref = view.waitingPrompt.lock();
    if (!ref || ref->text.empty() || !view.expanded || !window || !pref.tokenBar)
        return false;
    presentBar(view.work, view.dpi);
    return true;
}
void refresh() {
    if (!window || !pref.tokenBar)
        return;
    bool changedPins = store.dirty;
    store.update();
    if (changedPins)
        pets::reconcileSleepers();
    auto pt = location();
    presentBar(workArea(pt), dpiAt(pt));
    quotaTip::recheck();
}
void historyChanged() {
    static unsigned last[2]{};
    if (!window || !pref.tokenBar)
        return;
    if (last[0] != logs::revision[0] || last[1] != logs::revision[1] ||
        (pref.barQuota && !view.hidden() && view.displayed != railQuotas())) {
        copy_n(logs::revision, 2, last);
        refresh();
    } else
        quotaTip::recheck(); // Same percentage, different reset, source or cache time.
}
bool needsQuotaRefresh() {
    return pref.barQuota && !view.hidden() && view.displayed!=railQuotas();
}
void tick() {
    // Reuse the one-second host tick, including while the detail pane is closed.
    if(window && pref.tokenBar && needsQuotaRefresh()) { refresh(); return; }
    if (window && quotaTip::displayed.hit.who >= 0) {
        auto pt = cursor();
        if (WindowFromPoint(pt) == window)
            quotaTip::update(pt, true);
        else
            quotaTip::hide();
    }
    if (!window || !view.expanded)
        return;
    int i = indexOf(view.selected);
    if (i < 0)
        return;
    auto v = store.provisional(store.items[i]);
    if (v && !v->ended)
        refresh();
}
void configure() {
    pins::configure();
    if (!pref.tokenBar) {
        KillTimer(host, 9);
        if (window)
            DestroyWindow(window);
        window = nullptr;
        detailGlass.bitmap.Reset();
        sheetBuffer.reset();
        view = {};
        return;
    }
    if (!window) {
        window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TOPMOST, klass,
                                 L"AI Monitor · Tokens", WS_POPUP, 0, 0, 0, 0, host, nullptr, inst, nullptr);
        if (!window) {
            alert(L"AI Monitor", tr(L"Cannot open the token bar", L"無法開啟用量浮窗"));
            return;
        }
        view.expanded = store.locked;
        // Picking an already working pet must not wait for the next conversation.
        for (auto &p : pets::pool) {
            if (p->exitAt || p->mini || p->idleSince())
                continue;
            auto key = pins::rawKey(p->e.who, p->e.conversation);
            if (key.empty())
                continue;
            pins::event(p->e);
            if (store.live.contains(key))
                store.live[key].started = p->taskStarted;
            pins::capture(p->e.target, p->e.id);
        }
    }
    SetTimer(host, 9, 1000, nullptr);
    refresh();
    for (auto &p : pets::pool) {
        if (!p->drag)
            pets::bound(*p, p->at);
        p->dirty = true;
    }
}

void notice(W text) {
    view.notice = move(text);
    if (window)
        SetTimer(window, Notice, 2900, nullptr);
}
int popup(HMENU h) {
    auto pt = cursor();
    quotaTip::hide();
    view.popup = true;
    if (window)
        KillTimer(window, Leave);
    HWND owner = IsWindowVisible(panel) ? panel : host;
    SetForegroundWindow(owner);
    auto id = TrackPopupMenu(h, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_RIGHTALIGN, pt.x, pt.y, 0, owner, nullptr);
    DestroyMenu(h);
    PostMessageW(owner, WM_NULL, 0, 0);
    view.popup = false;
    if (window)
        SetTimer(window, Leave, hideDelay, nullptr);
    return id;
}
void pin(const S &key) {
    if (!pins::validKey(key))
        return;
    store.add(key);
    if (!pref.tokenBar) {
        pref.tokenBar = true;
        ui::save();
        configure();
    }
    store.update();
    select(store.canonical(key));
    view.offset = max(0, indexOf(view.selected) - view.capacity + 1);
    view.revealed = pref.barAutoHide;
    view.expanded = true;
    if ((!store.locked || pref.barAutoHide) && window)
        SetTimer(window, Leave, 2200, nullptr);
    manager::refreshBarSettings();
    refresh();
}
struct PinChoice {int id;W text;};
vector<PinChoice> pinChoices(const S &key) {
    vector<PinChoice> actions;
    if (!key.empty() && !store.local(key))
        actions.push_back({1,tr(L"Pin conversation in AI Monitor", L"在 AI Monitor 釘選這個對話")});
    if (!key.empty() && store.visible(key))
        actions.push_back({2,store.synced(key) ? tr(L"Hide in AI Monitor", L"僅在 AI Monitor 隱藏")
                                           : tr(L"Unpin conversation", L"取消釘選對話")});
    return actions;
}
void applyPinChoice(int action,const S &key,nav::Target target) {
    if (action == 1) {
        pin(key);
        pins::capture(target);
    }
    if (action == 2) {
        store.remove(key);
        manager::refreshBarSettings();
        refresh();
    }
}
void menu(int who, const S &session) {
    auto raw=pins::rawKey(who,session);
    if(raw.empty()) return;
    auto key=store.canonical(raw);
    HMENU h=CreatePopupMenu();
    if(!h) return;
    for(auto &a:pinChoices(key)) AppendMenuW(h,MF_STRING,a.id,a.text.c_str());
    applyPinChoice(popup(h),key,{});
}
void quotaOption(HMENU menu, int id) {
    AppendMenuW(menu, MF_STRING | (pref.barQuota ? MF_CHECKED : 0), id,
                tr(L"Show remaining quota", L"顯示剩餘額度").c_str());
}
void options(S key) {
    int i = indexOf(key);
    if (i < 0)
        return;
    HMENU h = CreatePopupMenu();
    bool synced = store.synced(key);
    if (!store.local(key))
        AppendMenuW(h, MF_STRING, 1, tr(L"Keep a local pin", L"加入本機釘選").c_str());
    AppendMenuW(h, MF_STRING, 2,
                synced ? tr(L"Hide in AI Monitor only", L"僅在 AI Monitor 隱藏").c_str()
                       : tr(L"Unpin", L"取消釘選").c_str());
    if (synced && store.local(key))
        AppendMenuW(h, MF_STRING, 3,
                    key.starts_with("claude-code:") ? tr(L"Return to Claude pins", L"移回 Claude 釘選區").c_str()
                                                    : tr(L"Follow Codex order", L"依 Codex 順序排列").c_str());
    AppendMenuW(h, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(h, MF_STRING | (store.contrast ? MF_CHECKED : 0), 5,
                tr(L"Deepen glass tint", L"加深浮窗底色").c_str());
    quotaOption(h, 6);
    AppendMenuW(h, MF_STRING, 4, tr(L"Token bar settings", L"用量浮窗設定").c_str());
    int action = popup(h);
    if (action == 1)
        pin(key);
    if (action == 2)
        store.remove(key);
    if (action == 3) {
        erase(store.manual, key);
        store.saveLocal();
        store.dirty = true;
    }
    if (action == 5) {
        store.contrast = !store.contrast;
        store.saveLocal();
    }
    manager::refreshBarSettings();
    if (action == 4)
        ui::act(ui::BarSettings);
    if (action == 6)
        ui::act(ui::BarQuota);
}
void chooseRecent() {
    HMENU menu = CreatePopupMenu();
    vector<S> keys;
    set<S> seen;
    for (int w : {0, 1}) {
        int added = 0;
        HMENU list = CreatePopupMenu();
        auto add = [&](S key, W name) {
            if (!pins::validKey(key) || !seen.insert(key).second)
                return;
            if (store.titles.contains(key) && !store.titles.at(key).empty())
                name = store.titles.at(key);
            if (name.empty())
                name = pins::fallback(key);
            name = clean(name, 48);
            replace(name.begin(), name.end(), L'&', L'＆');
            name += L"  ·  " + wide(key.substr(key.size() - 5));
            keys.push_back(key);
            AppendMenuW(list, MF_STRING | (store.local(key) ? MF_CHECKED : 0), keys.size(), name.c_str());
            ++added;
        };
        for (auto &t : rows[w]) {
            add(store.canonical(pins::rawKey(w, t.session)), logs::displayPrompt(t));
            if (added >= 20)
                break;
        }
        if (w)
            for (auto &[id, l] : store.links) {
                if (added >= 20)
                    break;
                if (!store.conflict.contains(id))
                    add("claude-code:" + id, {});
            }
        if (!added)
            AppendMenuW(list, MF_DISABLED | MF_GRAYED, 0,
                        scanning ? tr(L"Loading…", L"讀取中…").c_str()
                                 : tr(L"No conversations yet", L"尚無對話紀錄").c_str());
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(list), ui::provider(w).c_str());
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    quotaOption(menu, 102);
    AppendMenuW(menu, MF_STRING, 101, tr(L"Token bar settings", L"用量浮窗設定").c_str());
    int picked = popup(menu);
    if (picked > 0 && picked <= int(keys.size()))
        pin(keys[picked - 1]);
    if (picked == 101)
        ui::act(ui::BarSettings);
    if (picked == 102)
        ui::act(ui::BarQuota);
}
void openChat(const Item &item, S turn) {
    if (!view.opening.empty() || demo || testing)
        return;
    auto t = pins::target(item);
    auto v = store.provisional(item);
    bool finished = !v || v->ended;
    view.opening = item.key;
    notice(tr(L"Opening conversation…", L"正在開啟對話…"));
    thread([t = move(t), finished, key = item.key, turn = move(turn)]() mutable {
        auto result = nav::Result::Failed;
        try {
            if (t.kind == nav::Kind::ClaudeCode && t.hostSession.empty() && !t.cliPid) {
                nav::captureClaude(t);
                if (!t.cliPid && t.hostSession.empty() && t.entry == "cli" && finished && nav::uuid(t.session) &&
                    nav::cl::fixedDrive(t.cwd)) {
                    // A historical CLI task has no live PID. resume() requires every running
                    // CLI to have its own registry entry for another session, and fails
                    // closed when any of them is missing, stale or unreadable.
                    result = nav::cl::resume(t);
                } else
                    result = nav::open(t, finished);
            } else
                result = nav::open(t, finished);
        } catch (...) {
        }
        post([result, t, key, turn] {
            view.opening.clear();
            pins::capture(t);
            if (result != nav::Result::Failed)
                pets::readFromBar(key, turn);
            if (!window)
                return;
            notice(result == nav::Result::Failed
                       ? tr(L"Can't confirm the original chat", L"無法確認原始對話，請檢查來源程式")
                   : result == nav::Result::Requested ? tr(L"Open request sent", L"已送出開啟要求")
                                                      : tr(L"Opened", L"已開啟對話"));
            refresh();
        });
    }).detach();
}
void cancelClick() {
    if (view.openPending && window)
        KillTimer(window, OpenClick);
    view.firstPick.clear();
    view.openPending = false;
}
void act(const Button &btn, bool doublePick = false) {
    int i = indexOf(view.selected);
    switch (btn.action) {
    case Add:
        chooseRecent();
        break;
    case Pick: {
        int row = indexOf(btn.key);
        if (row < 0)
            break;
        bool open = view.selected == btn.key && view.expanded && !store.locked;
        select(btn.key);
        view.expanded = true;
        if (doublePick) {
            POINT center{};
            if (!pref.pets)
                notice(tr(L"Enable desktop companions in Settings", L"請先到設定開啟桌面互動"));
            else if (cardCenter(btn.key, center) && !pets::recall(store.items[row], center))
                notice(tr(L"Companion unavailable", L"暫時無法叫出精靈"));
        } else {
            // Highlight immediately. Only navigation waits for Windows to
            // distinguish a single click from a recall on the same card.
            view.firstPick = btn.key;
            view.clickTurn = store.pendingTurn(btn.key);
            if (open)
                view.openPending = SetTimer(window, OpenClick, GetDoubleClickTime(), nullptr) != 0;
        }
        break;
    }
    case Lock:
        store.locked = !store.locked;
        store.saveLocal();
        manager::refreshBarSettings();
        break;
    case Collapse:
        store.locked = false;
        store.saveLocal();
        manager::refreshBarSettings();
        view.expanded = false;
        break;
    case More:
        options(view.selected);
        break;
    case Open:
        if (i >= 0)
            openChat(store.items[i], store.pendingTurn(store.items[i].key));
        break;
    case Each:
    case Cumulative:
        store.cumulative = btn.action == Cumulative;
        store.saveLocal();
        break;
    case Prev:
    case Next:
    case Point:
        if (i >= 0) {
            Series s(store.items[i]);
            int index = btn.action == Point ? btn.index : s.selected + (btn.action == Prev ? -1 : 1);
            if (index >= 0 && index < int(s.rows.size()))
                view.chosen = index + 1 == int(s.rows.size()) ? "" : s.rows[index].id;
        }
        break;
    default:
        break;
    }
}
Button at(LPARAM b) {
    float x = GET_X_LPARAM(b) / view.dpi, y = GET_Y_LPARAM(b) / view.dpi;
    bool right = x >= view.railX;
    x = right ? x - view.railX : x / view.zoom;
    y = right ? view.railLocalY(y) : (y - view.detailY) / view.zoom;
    for (auto it = areas.rbegin(); it != areas.rend(); ++it) {
        if (right == it->railSide && hit(it->rect, x, y))
            return *it;
    }
    return {};
}
// Hovering the graph is reversible. Only an explicit click changes the saved
// selection, and leaving the plot restores it. No timer or redraw per pixel.
bool inDetail(LPARAM client) {
    return view.expanded && hit(box(0, view.detailY, detailW * view.zoom, detailH * view.zoom),
                                GET_X_LPARAM(client) / view.dpi, GET_Y_LPARAM(client) / view.dpi);
}
bool hoverChanged(const Button &button, bool reading = false) {
    Action action = button.action;
    S preview = action == Point ? button.key : S{};
    S row = action == Pick ? button.key : S{};
    if (view.hot == action && view.preview == preview && view.hoverKey == row && view.reading == reading)
        return false;
    view.reading = reading;
    view.hot = action;
    view.preview = move(preview);
    view.hoverKey = move(row);
    return true;
}
void scrollTo(int offset, int row = -1) {
    auto &v = view;
    const Scrollbar scroll;
    int slot = row < 0 ? clamp(indexOf(v.selected) - v.offset, 0, v.capacity - 1) : row;
    v.offset = clamp(offset, 0, scroll.limit);
    if (v.expanded && !store.locked && v.offset + slot < int(store.items.size()))
        select(store.items[v.offset + slot].key);
}
float railY(LPARAM client) {
    return view.railLocalY(GET_Y_LPARAM(client) / view.dpi);
}
bool inQuotaStrip(float x, float localY) {
    return x >= view.railX && x < view.railX + rail && localY >= railCap && localY < view.listTop();
}
void moveHover(const Button &btn, LPARAM client) {
    auto &v = view;
    // Collapsing the detail changes the client origin, but the dial stays at
    // the same screen coordinates. Position the tip only after the resize.
    POINT pt{GET_X_LPARAM(client) + v.origin.x, GET_Y_LPARAM(client) + v.origin.y};
    if (inQuotaStrip(GET_X_LPARAM(client) / v.dpi, railY(client))) {
        v.holdHover = false;
        bool changed = hoverChanged({});
        if (v.expanded && !store.locked) {
            v.expanded = false;
            changed = true;
        }
        if (changed)
            presentBar(v.work, v.dpi, true);
        quotaTip::update(pt);
        return;
    }
    quotaTip::hide();
    if (v.holdHover) {
        // A resize can send a synthetic move at the same screen point. A real
        // one-pixel crossing into another card must still switch immediately.
        if (pt.x == v.wheelPoint.x && pt.y == v.wheelPoint.y)
            return;
        v.holdHover = false;
    }

    bool changed = hoverChanged(btn, inDetail(client));
    // Show the first card in the same mouse message as a row switch.
    // Select before painting so there is no intermediate rail-only frame.
    if (btn.action == Pick && !store.locked && (!v.expanded || btn.key != v.selected)) {
        select(btn.key);
        v.expanded = true;
        changed = true;
    }
    if (changed)
        presentBar(v.work, v.dpi, true);
}
void beginScroll(float y) {
    const Scrollbar scroll;
    if (y >= scroll.position && y < scroll.position + scroll.thumb) {
        view.thumbGrab = y - scroll.position;
    } else {
        scrollTo(view.offset + (y < scroll.position ? -view.capacity : view.capacity));
        view.thumbGrab = -1; // A track click pages just once, even if repaint sends a mouse move.
    }
}
// Wheel coordinates are in screen pixels, including negative monitor origins.
// Keep fractional detents, but never spend a rail delta on another task.
void wheel(POINT pt, int delta) {
    auto &v = view;
    if (v.hidden() || v.popup || v.down.action != None || store.items.empty() || !delta)
        return;
    float x = (pt.x - v.origin.x) / v.dpi, y = (pt.y - v.origin.y) / v.dpi;
    bool onRail = hit(box(v.railX, v.railY, rail, v.railHeight() * v.railScale), x, y);
    float localY = v.railLocalY(y);
    if (inQuotaStrip(x, localY))
        return;
    if (!onRail && !(v.expanded && hit(box(0, v.detailY, detailW * v.zoom, detailH * v.zoom), x, y)))
        return;
    if (v.wheelOnRail != onRail || (!onRail && v.wheelItem != v.selected))
        v.wheelDelta = 0;
    v.wheelOnRail = onRail;
    v.wheelItem = v.selected;
    v.wheelDelta += delta;
    int steps = -v.wheelDelta / WHEEL_DELTA;
    v.wheelDelta %= WHEEL_DELTA;
    if (!steps)
        return;
    S preview = v.preview;
    hoverChanged({}, !onRail);
    if (onRail) {
        int row = clamp(int((localY - v.listTop()) / v.rowHeight), 0, min(v.capacity, int(store.items.size())) - 1);
        if (int(store.items.size()) > v.capacity) {
            scrollTo(v.offset + steps, row);
        } else if (!store.locked) {
            // All rows fit. Wheel through the conversations instead of scrolling empty space.
            int start = v.expanded ? indexOf(v.selected) : row;
            int i = clamp(start + steps, 0, int(store.items.size()) - 1);
            select(store.items[i].key);
            v.expanded = true;
            v.holdHover = true;
            v.wheelPoint = pt;
        }
    } else {
        int i = indexOf(v.selected);
        if (i < 0)
            return;
        Series s(store.items[i]);
        if (s.rows.empty())
            return;
        // Scroll from the task visible under the pointer, even if it was only previewed.
        s.inspect(preview);
        int last = int(s.rows.size()) - 1;
        int j = clamp(s.selected + steps, 0, last);
        v.chosen = j == last ? S{} : s.rows[j].id;
        v.holdHover = true;
        v.wheelPoint = pt;
    }
    refresh();
}
void resizeRail(int dy) {
    auto &v = view;
    int available = lround((v.work.bottom - v.work.top) / v.dpi);
    int minimum = min(available, int(v.minHeight()));
    int top = clamp(v.startTop, 0, available - minimum);
    int bottom = clamp(v.startTop + v.startHeight, top + minimum, available);
    int delta = lround(dy / v.dpi);
    if (v.down.action == ResizeTop)
        top = clamp(top + delta, 0, bottom - minimum);
    else
        bottom = clamp(bottom + delta, top + minimum, available);
    store.top = top;
    store.height = bottom - top;
}
void revealBar(HWND w) {
    view.revealed = true;
    presentBar(view.work, view.dpi);
    // A one-row rail can be shorter than its tab.
    SetTimer(w, Leave, hideDelay, nullptr);
}
void leaveTimer(HWND w, POINT pt) {
    auto &v = view;
    if (v.hidden() || v.popup || GetCapture() == w || WindowFromPoint(pt) == w)
        return;
    if (v.revealed) {
        if (PtInRect(&v.tab, pt)) {
            SetTimer(w, Leave, hideDelay, nullptr);
            return;
        }
        v.revealed = false;
    } else if (store.locked)
        return;
    v.expanded = false;
    presentBar(v.work, v.dpi);
}
// A pinned sheet can stay open when the pointer leaves. Check the actual
// pointer target before acknowledging, even without a mouse-leave message.
void readAt(LPARAM pos, LL now) {
    auto &v = view;
    auto hit = at(pos);
    if (!v.expanded || v.popup || v.down.action != None || v.dragged ||
        !(inDetail(pos) || (hit.action == Pick && hit.key == v.selected))) {
        v.dwell = {};
        return;
    }
    if (v.dwell.elapsed(v.selected, v.detailTurn, now))
        pets::readFromBar(v.selected, v.detailTurn);
}
LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    auto &v = view;
    switch (m) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_CLOSE:
        pref.tokenBar = false;
        ui::save();
        configure();
        manager::refreshBarSettings();
        return 0;
    case WM_CANCELMODE:
    case WM_RBUTTONDOWN:
        cancelClick();
        quotaTip::hide();
        return DefWindowProcW(w, m, a, b);
    case WM_SHOWWINDOW:
        if (m != WM_SHOWWINDOW || !a)
            quotaTip::hide();
        return DefWindowProcW(w, m, a, b);
    case WM_MOUSELEAVE: {
        v.dwell = {};
        quotaTip::hide();
        v.wheelDelta = 0;
        v.holdHover = false;
        bool changed = hoverChanged({});
        if (!v.popup && GetCapture() != w) {
            if (v.revealed)
                SetTimer(w, Leave, hideDelay, nullptr);
            else if (v.expanded && !store.locked) {
                v.expanded = false;
                changed = true;
            }
        }
        if (changed)
            presentBar(v.work, v.dpi, true);
        return 0;
    }
    case WM_TIMER:
        if (a == Completion) {
            if (!v.pulseMs) return 0;
            if (!v.dwell.turn.empty()) {
                POINT pt = cursor();
                LPARAM pos = MAKELPARAM(pt.x - v.origin.x, pt.y - v.origin.y);
                if (WindowFromPoint(pt) != w || GetCapture() == w)
                    v.dwell = {};
                else
                    readAt(pos, ms());
            }
            presentBar(v.work, v.dpi);
            return 0;
        }
        KillTimer(w, a);
        if (a == OpenClick) {
            int row = v.openPending ? indexOf(v.firstPick) : -1;
            cancelClick();
            if (row >= 0 && !store.locked && !v.popup && GetCapture() != w) {
                openChat(store.items[row], v.clickTurn);
                refresh();
            }
            return 0;
        }
        if (a == Leave)
            leaveTimer(w, cursor());
        else if (a == Notice) {
            v.notice.clear();
            presentBar(v.work, v.dpi);
        }
        return 0;
    case WM_MOUSEWHEEL:
    case WM_POINTERWHEEL:
        cancelClick();
        wheel({GET_X_LPARAM(b), GET_Y_LPARAM(b)}, GET_WHEEL_DELTA_WPARAM(a));
        return 0;
    case WM_RBUTTONUP: {
        auto btn = at(b);
        if (btn.action == Pick)
            options(btn.key);
        else if (v.expanded)
            options(v.selected);
        else
            chooseRecent();
        refresh();
        return 0;
    }
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, w};
        TrackMouseEvent(&track);
        KillTimer(w, Leave);
        if (v.hidden()) {
            if (!v.popup)
                revealBar(w);
            return 0; // The tab's client coordinates do not belong to the rail.
        }
        auto btn = at(b);
        bool captured = GetCapture() == w;
        Action action = captured ? v.down.action : btn.action;
        SetCursor(LoadCursorW(nullptr, action == None                           ? IDC_ARROW
                                       : action == Scroll || heightGrip(action) ? IDC_SIZENS
                                       : action == Resize                       ? IDC_SIZENESW
                                       : action == MoveBar                      ? IDC_SIZEALL
                                                                                : IDC_HAND));
        if (captured) {
            if (v.down.action == Scroll) {
                if (v.thumbGrab < 0)
                    return 0;
                int next = Scrollbar{}.offsetAt(railY(b), v.thumbGrab);
                if (next != v.offset) {
                    v.dragged = true;
                    scrollTo(next);
                    refresh();
                }
                return 0;
            }
            POINT pt{v.origin.x + GET_X_LPARAM(b), v.origin.y + GET_Y_LPARAM(b)};
            int dx = pt.x - v.press.x, dy = pt.y - v.press.y;
            if (!v.dragged && (heightGrip(v.down.action) ? abs(dy) : abs(dx) + abs(dy)) < 5)
                return 0;
            v.dragged = true;
            if (v.down.action == MoveBar) {
                auto mon = display(pt);
                store.top = max(0L, lround((pt.y - mon.rcWork.top) / dpiAt(pt) - railCap * .5f * v.railScale));
                store.monitor = mon.szDevice;
                refresh();
            } else if (heightGrip(v.down.action)) {
                resizeRail(dy);
                presentBar(v.work, v.dpi);
            } else if (v.down.action == Resize) {
                store.detailScale =
                    clamp(v.startScale + int(100 * (dy - dx) / (v.dpi * (detailW + detailH))), 85, 150);
                refresh();
            }
        } else if (!v.popup)
            moveHover(btn, b);
        return 0;
    }
    case WM_LBUTTONDBLCLK:
    case WM_LBUTTONDOWN:
        v.dwell = {};
        if (v.hidden()) {
            revealBar(w);
            return 0;
        }
        quotaTip::hide();
        v.holdHover = false;
        v.wheelDelta = 0;
        v.down = at(b);
        // The pinned list can change underneath the second press. Never
        // reinterpret a double-click on A as a single click on its replacement B.
        if (m == WM_LBUTTONDBLCLK && !v.firstPick.empty() &&
            (v.down.action != Pick || v.down.key != v.firstPick)) {
            cancelClick();
            v.down = {};
            return 0;
        }
        v.doublePick = m == WM_LBUTTONDBLCLK && v.down.action == Pick && v.down.key == v.firstPick;
        v.pressedDetail = v.down.railSide ? S{} : v.selected;
        cancelClick();
        if (heightGrip(v.down.action)) {
            if (m == WM_LBUTTONDBLCLK) {
                store.height = 0;
                store.saveLocal();
                manager::refreshBarSettings();
                v.down = {};
                hoverChanged({});
                refresh();
                return 0;
            }
            v.startTop = lround((v.origin.y - v.work.top) / v.dpi + v.railY);
            v.startHeight = lround(v.railHeight() * v.railScale);
        }
        hoverChanged(v.down, inDetail(b));
        v.press = {v.origin.x + GET_X_LPARAM(b), v.origin.y + GET_Y_LPARAM(b)};
        v.startScale = store.detailScale;
        v.dragged = false;
        SetCapture(w);
        if (v.down.action == Scroll) {
            beginScroll(railY(b));
            refresh();
        }
        return 0;
    case WM_LBUTTONUP: {
        auto btn = at(b), down = v.down;
        bool dragged = v.dragged, doublePick = v.doublePick;
        bool sameCard = down.railSide || v.pressedDetail == v.selected;
        v.down = {};
        v.dragged = false;
        ReleaseCapture();
        if (dragged) {
            if (down.action == Pick && btn.action == Pick)
                store.reorder(down.key, btn.key);
            if (heightGrip(down.action) || down.action == Resize || down.action == MoveBar) {
                store.saveLocal();
                manager::refreshBarSettings();
            }
        } else if (sameCard && down.action == btn.action && down.key == btn.key && down.index == btn.index)
            act(btn, doublePick);
        refresh();
        if (window && (v.revealed || !store.locked) && WindowFromPoint(cursor()) != window)
            SetTimer(w, Leave, hideDelay, nullptr);
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (v.dragged && heightGrip(v.down.action))
            store.saveLocal();
        v.pressedDetail.clear();
        v.down = {};
        v.dragged = false;
        if (v.revealed && !v.popup)
            SetTimer(w, Leave, hideDelay, nullptr);
        return 0;
    default:
        return DefWindowProcW(w, m, a, b);
    }
}
} // namespace tokenbar
