#pragma once
#include "tokenbar_glass.hpp"

// Reuse the bar's optics on premultiplied surfaces. Only the material responds
// to the opacity slider. Keep text and interaction targets at full strength.
namespace glassui {
inline bool contrast = false;
Color sys(int index) {
    DWORD c = GetSysColor(index);
    return Color(RGB(GetBValue(c), GetGValue(c), GetRValue(c)));
}
Color provider(int i) {
    if (contrast)
        return sys(COLOR_WINDOWTEXT);
    return pref.light ? (i ? 0x954006 : 0x006957) : tokenbar::accent(i);
}
Color base() {
    return contrast ? sys(COLOR_WINDOW) : pref.light ? 0xf2f9ff : tokenbar::night;
}
void sheet(float w, float h, float radius) {
    if (contrast) {
        rect(0, 0, w, h, radius, base(), 1, sys(COLOR_WINDOWTEXT), 2);
        return;
    }
    // Background density is deliberately nonlinear. The lower range retains
    // the bar's clear material while 100% remains an opaque reading mode.
    float t = clamp((pref.alpha - 20) / 80.f, 0.f, 1.f);
    float density = t * (.12f + .88f * t * t * t);
    rect(.65f, .65f, w - 1.3f, h - 1.3f, max(0.f, radius - .65f), base(), density);
    tokenbar::glass(w, h, radius, false, false, pref.light);
}
void card(float x, float y, float w, float h, float radius, float density = 1.f) {
    if (contrast) {
        rect(x, y, w, h, radius, base(), 1, sys(COLOR_WINDOWTEXT), 1);
        return;
    }
    bool light = pref.light;
    auto shape = RoundedRect(box(x, y, w, h), radius, radius);
    auto tint = tokenbar::gradient({x, y}, {x + w * .24f, y + h},
                                   {{0, ColorF(light ? 0xffffff : 0x132c43, min(1.f, density * .23f))},
                                    {.42f, ColorF(light ? 0xeffaff : 0x071626, min(1.f, density * .19f))},
                                    {1, ColorF(light ? 0xe3f1ff : 0x0a1c32, min(1.f, density * .30f))}});
    rt->FillRoundedRectangle(shape, tint.Get());
    auto rim = tokenbar::gradient(
        {x, y}, {x + w * .3f, y + h},
        {{0, ColorF(0xffffff, .74f)}, {.42f, ColorF(0xd5f4ff, .15f)}, {1, ColorF(0xe5faff, .43f)}});
    if (light)
        rt->DrawRoundedRectangle(shape, brush(0x193b54, .26f), 2.5f);
    rt->DrawRoundedRectangle(shape, rim.Get(), 1);
}
// A pointer deepens only the current pane. Motion inside the same pane
// does not trigger another redraw. No polling, screen capture or blur timer.
struct Reading {
    P point{-1, -1};
    vector<BoxF> panes;
    bool move(float x = -1, float y = -1) {
        P before = point;
        point = {x, y};
        return any_of(panes.begin(), panes.end(),
                      [&](BoxF b) { return hit(b, x, y) != hit(b, before.x, before.y); });
    }
    void paint(float x, float y, float w, float h, float radius, bool record = true) {
        auto b = box(x, y, w, h);
        if (record)
            panes.push_back(b);
        card(x, y, w, h, radius, hit(b, point.x, point.y) ? 2.9f : 1.f);
    }
};
void well(float x, float y, float w, float h, float radius, bool active = false) {
    if (contrast) {
        rect(x, y, w, h, radius, base(), 1, sys(active ? COLOR_HIGHLIGHT : COLOR_WINDOWTEXT), active ? 2.f : 1.f);
        return;
    }
    bool light = pref.light;
    Color c = active ? (light ? 0xc3ffef : 0x196059) : (light ? 0xffffff : 0x061427);
    tokenbar::lens(x, y, w, h, radius, c, active ? .61f : light ? .32f : .28f);
    if (active || light)
        rect(x, y, w, h, radius, 0, 0, active ? provider(0) : 0x8ba9b4, active ? 1.3f : .75f);
}
void finish(Surface &s, float scale) {
    if (contrast || pref.alpha >= 100)
        return;
    // Share the main UI thread's temporary buffers. Only high-opacity glyphs,
    // icons and strokes should contribute to the feathered reading glow.
    tokenbar::shadow.apply(s, scale, 0, 174, pref.light);
}

// Flatten only our own pixels for consumers without per-pixel alpha: clipboard
// DIBs and the redirected dialog used by native IME and accessibility controls.
DWORD opaque(DWORD pixel, Color bg) {
    const unsigned a = 255 - (pixel >> 24);
    auto mix = [&](int bit) { return ((((bg >> bit) & 255) * a + 127) / 255) << bit; };
    return (pixel | 0xff000000) + mix(16) + mix(8) + mix(0);
}
void flatten(Surface &s, Color bg) {
    for (size_t i = 0; i < size_t(s.w) * s.h; ++i)
        s.bits[i] = opaque(s.bits[i], bg);
}
} // namespace glassui
