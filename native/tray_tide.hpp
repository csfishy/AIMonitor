#pragma once

// One independent tank per provider. A lost reading never changes the layout.
namespace tide {
struct Gauge {
    int week = -1, five = -1;
    bool operator==(const Gauge &) const = default;
};
Gauge gauge(const Quota &q) {
    auto value = [](const Limit &v) {
        return v.roundedToZero && v.left == 0 ? 1 : clamp(v.left, -1, 100);
    };
    return {value(q.period[1]), q.weeklyExhausted() ? -1 : value(q.period[0])};
}

int pixelsForScale(float scale) {
    return clamp(int(lround(16 * scale)), 16, 128);
}
int pixels(HWND owner) {
    NOTIFYICONIDENTIFIER id{sizeof(id), owner, 1};
    RECT r{};
    if (FAILED(Shell_NotifyIconGetRect(&id, &r)) || IsRectEmpty(&r)) {
        auto bar = FindWindowW(L"Shell_TrayWnd", nullptr);
        if (!bar || !GetWindowRect(bar, &r)) return pixelsForScale(dpiAt({0, 0}));
    }
    return pixelsForScale(dpiAt({(r.left + r.right) / 2, (r.top + r.bottom) / 2}));
}

void tank(float x, float width, int n, int who, Gauge g) {
    const float s = n / 16.f, unit = round(s), rim = max(1.f, round(.85f * s));
    constexpr Color dark = 0x0c192a, alert = 0xff6f69;
    const float r = min(width / 2, 2.9f * s);
    if (g.week == 0) {
        rect(x, 0, width, float(n), r, alert);
        float w = min(width - 2 * unit, round(9 * s)), h = round(1.75f * s);
        rect(x + floor((width - w) / 2), floor((n - h) / 2), w, h, 0, dark);
        return;
    }
    rect(x, 0, width, float(n), r, dark);
    if (g.week < 0 && g.five < 0) {
        for (int i = -1; i <= 1; ++i)
            rect(x + floor(width / 2) - unit, floor(n / 2.f) + i * round(4 * s) - unit,
                 2 * unit, 2 * unit, 0, 0x98a7bd);
        return;
    }
    float w = width - 2 * rim, h = n - 2 * rim;
    float radius = min(1.9f * s, w / 2);
    const bool low = g.week > 0 && g.week < 20;
    rect(x + rim, rim, w, h, radius, low ? 0x793140 : who ? 0x594039 : 0x284654);
    if (g.week > 0) {
        Color top = low ? 0xff817b : who ? 0xffd699 : 0x96ffea;
        Color fill = low ? alert : who ? 0xffae66 : 0x48e3ca;
        Color bottom = low ? 0xdf605b : who ? 0xde9759 : 0x3fc5b0;
        float depth = max(1.f, round(h * g.week / 100.f)), y = rim + h - depth;
        auto shape = RoundedRect(box(x + rim, rim, w, h), radius, radius);
        if (depth > unit) {
            Clip clip(box(x, y + unit, width, depth - unit));
            auto water = tokenbar::gradient({x,y}, {x,y+h}, {{0,ColorF(fill)}, {1,ColorF(bottom)}});
            rt->FillRoundedRectangle(shape, water.Get());
        }
        Clip crest(box(x, y, width, min(depth, unit)));
        rt->FillRoundedRectangle(shape, brush(top));
    }
    if (g.five >= 0) {
        // Keep even a 0% / 100% tick inside the tank. The dark surround
        // separates it from a coincident waterline on small taskbars.
        float pos = clamp(rim + round((h - unit) * (100 - g.five) / 100.f), unit, n - 2 * unit);
        float len = max(3.f, floor(width * .40f));
        float inset = min(pos, n - pos - unit) < r ? round(1.55f * s) : unit;
        float start = who ? x + inset : x + width - len - inset;
        // Keep the outline rounded at either end, and leave low water visible behind the tick.
        {
            Clip halo(box(start - unit, pos - unit, len + 2 * unit, 3 * unit));
            rect(x, 0, width, float(n), r, dark, low ? .50f : .86f);
        }
        rect(start, pos, len, unit, 0, 0xffffff);
    }
}
void draw(Surface &img, int n, int view, const Quota (&data)[2]) {
    img.begin(n, n);
    for (int j = 0; j < 2; ++j) {
        if (view && view != j + 1) continue;
        int left = view ? 0 : j * n / 2;
        int right = view ? n : (j + 1) * n / 2;
        tank(float(left), float(right - left), n, j, gauge(data[j]));
    }
    img.finish();
}

HICON makeIcon(Surface &img) {
    // A monochrome mask has WORD-aligned rows, including at 125% and 150%.
    vector<BYTE> zeros(size_t((img.w + 15) / 16) * 2 * img.h);
    HBITMAP mask = CreateBitmap(img.w, img.h, 1, 1, zeros.data());
    if (!mask) return nullptr;
    ICONINFO info{TRUE, 0, 0, mask, img.bmp};
    SelectObject(img.dc, img.old);
    HICON result = CreateIconIndirect(&info);
    SelectObject(img.dc, img.bmp);
    DeleteObject(mask);
    return result;
}

W tooltip(int view, const Quota (&data)[2]) {
    W text = demo ? L"AI Monitor · Demo" : L"AI Monitor";
    for (int j = 0; j < 2; ++j) {
        if (view && view != j + 1) continue;
        const auto &q = data[j];
        text += L"\n" + ui::provider(j);
        if (gauge(q) == Gauge{}) {
            text += tr(L"  No data", L"  暫無資料");
            continue;
        }
        for (int k : {1, 0}) {
            const auto &l = q.period[k];
            if (l.left < 0 || (!k && q.weeklyExhausted())) continue;
            text += k ? tr(L"  W ", L"  週 ") : L"  5h ";
            text += l.roundedToZero ? L"<1%" : ui::quotaPercent(l.left);
            if (l.state == LimitState::Cached || l.source == LimitSource::Desktop)
                text += L" " + ui::readingSource(l);
            else if (l.state == LimitState::Idle)
                text += L" " + ui::periodCaption(l).primary;
            else if (l.reset > 0)
                text += L" " + date(l.reset, k ? L"%m/%d %H:%M" : L"%H:%M");
        }
    }
    return text;
}
} // namespace tide
