#pragma once
namespace manager {
// The four pages share a window and keep navigation in the parent.
Section current = Section::Modules;
glassui::Reading reading;
bool returnToPanel = false;
constexpr UINT clearFeedback = 18;
constexpr int option(ui::Action id) {
    return Option + int(id);
}
static_assert(option(ui::ScopeApply) < GalleryPlay);
optional<S> scopeDraft;
W scopeLabel(const S &tag) {
    if(tag.empty()) return tr(L"Automatic",L"自動判斷");
    for(auto &item:pins::store.scopeOptions)
        if(item.tag==tag) return item.label;
    return tr(L"Unavailable",L"範圍已失效");
}
void scopeAction(ui::Action action) {
    auto &s=pins::store;
    if(!pref.tokenBar || !pref.syncClaudeCodePins) return;
    if(action==ui::ScopeApply) {
        if(scopeDraft && s.knownScope(*scopeDraft)) pins::chooseClaudeScope(*scopeDraft);
        scopeDraft.reset();
        return;
    }
    auto currentTag=scopeDraft.value_or(s.claudeScope);
    int total=int(s.scopeOptions.size())+1, index=-1;
    if(currentTag.empty()) index=0;
    for(int i=1;i<total;++i) if(s.scopeOptions[i-1].tag==currentTag) index=i;
    index=index<0 ? 0 : (index+total+(action==ui::ScopeNext?1:-1))%total;
    scopeDraft=index?s.scopeOptions[index-1].tag:S{};
}
int tab(Section s) {
    return TabGeneral + int(s);
}
void refreshBarSettings() {
    if (window && current == Section::Bar && !creator::active())
        InvalidateRect(window, nullptr, FALSE);
}
// The frame stays on the same per-pixel surface across every tab. Only the
// child dialog needs redirected painting for its native caret and IME.
bool fallback = false;
BYTE editorOpacity() {
    return ui::contrast ? 255 : BYTE(lround(255 * (.62f + .38f * powf(pref.alpha * .01f, 2.f))));
}
void upload(HWND w, RECT *dirty = nullptr) {
    if (fallback || IsIconic(w) || !screen.bits)
        return;
    POINT src{};
    SIZE size{screen.w, screen.h};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UPDATELAYEREDWINDOWINFO info{sizeof(info)};
    info.psize = &size;
    info.hdcSrc = screen.dc;
    info.pptSrc = &src;
    info.pblend = &blend;
    info.dwFlags = ULW_ALPHA | ULW_EX_NORESIZE;
    info.prcDirty = dirty;
    if (UpdateLayeredWindowIndirect(w, &info))
        return;
    RECT client{};
    GetClientRect(w, &client);
    if (dirty || client.right != screen.w || client.bottom != screen.h) {
        InvalidateRect(w, nullptr, FALSE);
        return;
    }
    // Keep the window usable if this desktop rejects per-pixel uploads.
    fallback = true;
    SetLayeredWindowAttributes(w, 0, editorOpacity(), LWA_ALPHA);
    InvalidateRect(w, nullptr, FALSE);
}
void appearance() {
    ui::theme();
    if (!window)
        return;
    if (fallback)
        SetLayeredWindowAttributes(window, 0, editorOpacity(), LWA_ALPHA);
    if (!viewerOnly && !processing)
        SetWindowTextW(window, tr(L"AI Monitor  ·  Settings", L"AI Monitor  ·  設定").c_str());
    if (creator::page)
        SendMessageW(creator::page, WM_SETTINGCHANGE, 0, 0);
    InvalidateRect(window, nullptr, FALSE);
}
// The editor only owns the body. The same header stays clickable on every page.
constexpr int creatorInset = 16, creatorTop = 57, creatorBottom = 8;
RECT editorRect(int width, int height, float scale) {
    LONG margin = lround(creatorInset * scale);
    return {margin, lround(creatorTop * scale), width - margin, height - lround(creatorBottom * scale)};
}
#include "review_settings.hpp"
void navigate(Section next) {
    aiPage::leave();
    scopeDraft.reset();
    if (viewerOnly && next < Section::Modules)
        next = Section::Modules;
    if (window) {
        if (GetCapture() == window)
            ReleaseCapture(); // WM_CAPTURECHANGED commits any pending slider edit.
        if (next == Section::Create && !creator::active())
            creator::open(window);
    }
    if (next != Section::Modules)
        gallery::browser.leave();
    current = next;
    if (current == Section::Modules)
        gallery::browser.checkInstalled();
    reading.move();
    down = hover = focus = 0;
    buttons.clear();
    lift = {};
    ui::feedbackTill = 0;
    if (window) {
        if (current == Section::Modules)
            SetTimer(window, animate, 50, nullptr);
        else
            KillTimer(window, animate);
        // Present the destination behind the outgoing editor before hiding it.
        RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_NOCHILDREN);
        if (current != Section::Create && creator::active())
            creator::suspend();
    }
}
BoxF closeSlot(float w) {
    return box(w - 55, 14, 36, 36);
}
BoxF toolSlot(float w) {
    return box(w - 198, 14, 120, 36);
}
BoxF guideSlot(float w) {
    return box(w - 244, 14, 36, 36);
}
void tabIcon(int code, float x, float y, Color c, Color bg) {
    Transform center(Mat::Translation(x, y));
    if (code == TabGeneral) {
        for (int i : {-1, 1}) {
            float a = i * 3.f;
            line(-8, a * 1.4f, 8, a * 1.4f, c, 1.65f);
            dot(a, a * 1.4f, 3.3f, c);
            dot(a, a * 1.4f, 1.6f, bg);
        }
    } else if (code == TabBar) {
        rect(-8, -7, 16, 14, 3, c, 0, c, 1.55f);
        for (int i = 0; i < 3; ++i)
            rect(-5 + i * 4.f, 1 - i * 2.5f, 2, 3 + i * 2.5f, 1, c);
    } else if (code == TabModules) {
        dot(-6.7f, -1.5f, 1.85f, c, 1, 2.35f);
        dot(6.7f, -1.5f, 1.85f, c, 1, 2.35f);
        for (float i : {-1.f, 1.f}) {
            dot(i * 2.6f, -5.5f, 2.f, c, 1, 2.65f);
            dot(i * 2.55f, 4.2f, 3.4f, c, 1, 2.95f);
        }
        dot(0, 2.7f, 4.2f, c);
    } else {
        auto star = [&](float x, float y, float r) {
            float a = r * .32f;
            poly({{x, y - r},
                  {x + a, y - a},
                  {x + r, y},
                  {x + a, y + a},
                  {x, y + r},
                  {x - a, y + a},
                  {x - r, y},
                  {x - a, y - a}},
                 c);
        };
        star(-2, 1, 8);
        star(5, -5.5f, 4);
        star(6, 5, 2.75f);
    }
}
void navigation(float w) {
    auto &p = ui::colors;
    // The mark and the gap after the switcher double as drag handles.
    glassui::well(22, 16, 32, 32, 11);
    rect(28, 25, 20, 5, 2.5f, p.accent);
    rect(28, 34, 14, 5, 2.5f, ui::contrast ? p.ink : pref.light ? 0xcd601d : 0xffac70);
    label(viewerOnly ? tr(L"Companions", L"精靈中心") : tr(L"Settings", L"設定"), 64, 11,
          viewerOnly ? 155.f : 94.f, 41, p.ink, 20, true);

    const int first = viewerOnly ? TabModules : TabGeneral;
    float start = viewerOnly ? 234.f : zh() ? 146.f : 164.f;
    float step = min(zh() ? 137.f : 148.f, (w - start - (current==Section::Modules && !viewerOnly ? 356 : 262)) / (TabCreate - first + 1));
    glassui::well(start - 3, 10, step * (TabCreate - first + 1) + 6, 44, 22);
    for (int code = first; code <= TabCreate; ++code) {
        float x = start + (code - first) * step;
        bool on = code == tab(current), hot = hover == code || down == code;
        auto title = code == TabGeneral   ? tr(L"General", L"一般設定")
                     : code == TabBar     ? tr(L"Token bar", L"用量浮窗")
                     : code == TabModules ? tr(L"Companions", L"精靈模組")
                                          : tr(L"Create & share", L"創作與分享");
        buttons.push_back({code, box(x, 13, step, 38)});
        Color bg = on && !ui::contrast ? (pref.light ? 0x103447 : 0xf1fbff) : p.field;
        Color fg = on && !ui::contrast ? (pref.light ? 0xffffff : 0x092438) : p.ink;
        if (on)
            rect(x + 1, 14, step - 2, 36, 18, bg, 1, p.accent, ui::contrast ? 2.f : 0.f);
        else if (hot)
            glassui::well(x + 1, 14, step - 2, 36, 18);
        if (focus == code)
            rect(x, 13, step, 38, 19, 0, 0, p.accent, 2);
        float textWidth = zh()                 ? (code == TabCreate ? 72.f : 58.f)
                          : code == TabGeneral ? 52.f
                          : code == TabBar     ? 62.f
                          : code == TabModules ? 87.f
                                               : 94.f;
        float left = x + (step - textWidth - 24) / 2;
        tabIcon(code, left + 8, 32, fg, bg);
        label(title, left + 22, 13, textWidth + 4, 38, fg, zh() ? 14.f : 13.f, on, 1);
    }
    auto tool = toolSlot(w);
    if (current == Section::Modules) {
        bool local = submit::localSelection();
        if (!viewerOnly) {
            bool enabled=!gallery::browser.reviewing && !gallery::browser.download.active();
            button(portal::Open,w-346,14,88,36,tr(L"    Cloud",L"    雲端投稿"),portal::unread,enabled);
            auto c=enabled ? p.accent : p.muted;
            float x=w-332.f;
            rect(x-11,30,22,9,4.5f,c);
            rect(x-7,25,12,12,6,c);
            rect(x+1,28,8,8,4,c);
            if(portal::unread)rect(w-266,13,10,10,5,p.warn,1,p.field,1);
            else if (cloud::signedIn()) rect(x+5,37,7,7,3.5f,p.ink,1,p.field,1);
        }
        button(local ? SubmitLocal : SubmitFile, w - 250, 14, 78, 36, tr(L"Submit", L"投稿"), false,
               !gallery::browser.reviewing && !gallery::browser.download.active());
        button(Import, w - 164, 14, 89, 36, tr(L"＋ Import", L"＋ 匯入"), false, true, true);
    } else if (current == Section::Create) {
        bool guide = creator::guiding();
        auto bulb = guideSlot(w);
        buttons.push_back({Guide, bulb});
        {
            Transform place(Mat::Translation(bulb.left, bulb.top));
            creator::bulb(36, 36, hover == Guide || down == Guide, guide, focus == Guide);
        }
        if (guide || processing)
            label(processing ? message : tr(L"How to use", L"操作指南"), tool.left, tool.top, 120, 36, p.ink, 13,
                  true, 1);
        else
            button(Advanced, tool.left, tool.top, 120, 36, tr(L"Advanced  ▾", L"進階功能  ▾"));
    } else {
        W status;
        bool error = ui::saveError || (current == Section::Bar && pins::store.error);
        if (error)
            status = tr(L"Could not save changes", L"無法儲存設定");
        else if (ms() < ui::feedbackTill)
            status = ui::feedback;
        else if (demo)
            status = tr(L"Demo · Session only", L"示範模式 · 設定不會儲存");
        else
            status = aiPage::visible?tr(L"Save to apply",L"按儲存設定後生效"):tr(L"Saved automatically", L"自動儲存變更");
        label(status, w - 250, 15, 172, 34, error ? p.warn : p.muted, 12, false, 2);
    }
    line(w - 67, 22, w - 67, 42, p.edge);
    auto close = closeSlot(w);
    buttons.push_back({CloseSettings, close});
    bool hot = hover == CloseSettings || down == CloseSettings;
    Color mark = hot && !ui::contrast ? (pref.light ? 0xb02e44 : 0xff9bac) : p.ink;
    float cx = close.left + 18;
    glassui::well(close.left, close.top, 36, 36, 18);
    if (hot || focus == CloseSettings)
        rect(close.left, close.top, 36, 36, 18, mark, hot ? .16f : 0.f, focus == CloseSettings ? p.accent : mark,
             focus == CloseSettings ? 2.f : 1.f);
    line(cx - 5, 27, cx + 5, 37, mark, 1.8f);
    line(cx - 5, 37, cx + 5, 27, mark, 1.8f);
}
struct Range {
    int low, high;
    int &value;
};
Range range(int code) {
    if (code == option(ui::Idle))
        return {1, 30, pref.limit};
    if (code == option(ui::BarScale))
        return {85, 150, pins::store.detailScale};
    return {20, 100, pref.alpha};
}
bool slider(int code) {
    return code == option(ui::Idle) || code == option(ui::Opacity) || code == option(ui::BarScale);
}
void setRange(int code, int value) {
    auto r = range(code);
    if ((code == option(ui::Opacity) && ui::contrast) || value == r.value)
        return;
    r.value = clamp(value, r.low, r.high);
    if (code == option(ui::Opacity) && fallback && window)
        SetLayeredWindowAttributes(window, 0, editorOpacity(), LWA_ALPHA);
    if (code == option(ui::BarScale))
        tokenbar::refresh();
    if (window)
        InvalidateRect(window, nullptr, FALSE);
}
void commitRange(int code) {
    if (code == option(ui::BarScale))
        pins::store.saveLocal();
    else
        ui::save();
}
void dragRange(int code, float x) {
    for (auto &btn : buttons)
        if (btn.code == code) {
            auto r = range(code);
            auto f = clamp((x - btn.area.left - 9) / (btn.area.right - btn.area.left - 18), 0.f, 1.f);
            setRange(code, r.low + int(round(f * (r.high - r.low))));
            return;
        }
}
void switchRow(ui::Action action, float x, float y, float w, float h, const W &title, const W &hint, bool on,
               bool compact = false) {
    auto &p = ui::colors;
    int code = option(action);
    buttons.push_back({code, box(x - 10, y + 3, w + 20, h - 6)});
    if (focus == code || hover == code || down == code)
        rect(x - 10, y + 3, w + 20, h - 6, 12, p.selected, .42f, p.accent, focus == code ? 1.5f : 0.f);
    float cy = y + h / 2;
    label(title, x, cy - (compact ? 22 : 27), w - 60, 23, p.ink, 15, true);
    label(hint, x, cy + (compact ? 2 : -3), w - 60, compact ? 20.f : 40.f, p.muted, 12, false, 0, !compact);
    if (on)
        rect(x + w - 42, cy - 11, 42, 22, 11, p.accent);
    else
        glassui::well(x + w - 42, cy - 11, 42, 22, 11);
    dot(x + w - (on ? 11.f : 31.f), cy, 8, on ? p.surface : p.muted);
}
void rangeRow(ui::Action action, float x, float y, float w, const W &title, const W &hint) {
    auto &p = ui::colors;
    int code = option(action);
    auto r = range(code);
    bool disabled = ui::contrast && action == ui::Opacity;
    int value = disabled ? 100 : r.value;
    auto color = disabled ? p.muted : p.accent;
    label(title, x, y, w - 90, 24, p.ink, 15, true);
    label(to_wstring(value) + (action == ui::Idle ? (zh() ? L" 隻" : L"") : L"%"), x + w - 90, y, 90, 24, color,
          16, true, 2);
    float fill = (w - 18) * (value - r.low) / (r.high - r.low);
    rect(x + 9, y + 43, w - 18, 4, 2, p.muted, .35f);
    if (fill > 0)
        rect(x + 9, y + 43, fill, 4, 2, color);
    float grip = hover == code || down == code ? 9.f : 7.f;
    dot(x + 9 + fill, y + 45, grip + 4, color, .18f);
    dot(x + 9 + fill, y + 45, grip, color);
    dot(x + 9 + fill, y + 45, 2.5f, p.field);
    if (!disabled) {
        buttons.push_back({code, box(x, y + 27, w, 36)});
        if (focus == code)
            rect(x, y + 27, w, 36, 6, 0, 0, p.accent, 1.5f);
    }
    label(hint, x, y + 64, w, 42, p.muted, 12, false, 0, true);
}
void themeChoice(ui::Action action, float x, float y, float w) {
    auto &p = ui::colors;
    bool light = action == ui::Light, on = light == pref.light;
    int code = option(action);
    buttons.push_back({code, box(x, y, w, 100)});
    bool active = on || hover == code || focus == code;
    glassui::well(x, y, w, 100, 14, active);
    if (focus == code)
        rect(x, y, w, 100, 14, 0, 0, p.accent, 2.5f);
    // The theme swatches are illustrations. Keep all labels and selection states in the active palette.
    if (!ui::contrast) {
        float inner = w - 28;
        Color ink = light ? 0x13547e : 0xbadce4;
        rect(x + 14, y + 13, inner, 49, 9, light ? 0xeefaff : 0x0b2138, .93f);
        {
            Transform pane(Mat::Translation(x + 14, y + 13));
            tokenbar::glass(inner, 49, 9, false, false, light);
        }
        rect(x + 25, y + 24, inner * .39f, 5, 2, ink);
        for (int i : {0, 1}) {
            float bx = x + 25 + i * (inner - 14) / 2;
            rect(bx, y + 38, (inner - 30) / 2, 12, 3, ink, .13f);
            rect(bx, y + 42, (inner - 30) * .31f, 4, 2, i ? 0xfaa667 : light ? 0x087f70 : 0x6effe2);
        }
    }
    label(light ? tr(L"Light", L"淺色") : tr(L"Dark", L"深色"), x + 14, y + (ui::contrast ? 32 : 61), w - 52, 36,
          p.ink, 14, on);
    float cy = y + (ui::contrast ? 50 : 79);
    dot(x + w - 23, cy, 7, on ? p.accent : p.muted);
    dot(x + w - 23, cy, 5, active ? p.selected : p.field);
    if (on)
        dot(x + w - 23, cy, 3, p.accent);
}
void renderSettings(float width, float height) {
    auto &p = ui::colors;
    auto b = pageBounds(width, height);
    if(aiPage::visible){aiPage::draw(b);return;}
    float col = (b.right - b.left - 16) / 2;
    float w = col - 48, left = b.left + 24, right = left + col + 16;
    bool bar = current == Section::Bar;
    float bottom = b.bottom;
    float start = b.top + 74;
    float step = (min(bottom, start + 560.f) - start - 145) / 3;
    auto div = [&](float x, int i) { line(x, start + i * step, x + w, start + i * step, p.muted, 1, .32f); };
    for (int k = 0; k < 2; k++) {
        float x = k ? right : left;
        reading.paint(x - 24, b.top, col, bottom - b.top, 18);
        W title = bar ? (k ? tr(L"Pinned conversations", L"釘選對話") : tr(L"Display", L"浮窗顯示"))
                      : (k ? tr(L"Desktop companions", L"桌面精靈") : tr(L"Appearance", L"介面外觀"));
        rect(x, b.top + 26, 4, 21, 2, p.accent);
        label(title, x + 15, b.top + 17, w - 15, 39, p.ink, 18, true);
        div(x, 0);
    }
    if (!bar) {
        button(aiPage::enter,left+w-176,b.top+18,176,37,tr(L"AI assistance  ›",L"AI 輔助與金鑰  ›"));
        float middle = start + 1.5f * step;
        float theme = (start + middle - 136) / 2;
        label(tr(L"Theme", L"主題"), left, theme, w, 25, p.ink, 15, true);
        float half = (w - 12) / 2;
        themeChoice(ui::Light, left, theme + 36, half);
        themeChoice(ui::Dark, left + half + 12, theme + 36, half);
        line(left, middle, left + w, middle, p.muted, 1, .32f);
        float lang = middle + (middle - start - 78) / 2;
        label(tr(L"Interface language", L"介面語言"), left, lang, w, 24, p.ink, 15, true);
        button(option(ui::English), left, lang + 38, half, 40, L"English", !zh());
        button(option(ui::Chinese), left + half + 12, lang + 38, half, 40, L"繁體中文", zh());
        div(left, 3);
        rangeRow(ui::Opacity, left, start + step * 3 + 20, w, tr(L"Glass opacity", L"玻璃不透明度"),
                 ui::contrast ? tr(L"Windows high contrast keeps panels opaque.",
                                   L"Windows 高對比模式會固定使用不透明面板。")
                              : tr(L"Adjust the monitor and settings. Use 100% for an opaque background.",
                                   L"調整用量面板與設定視窗的玻璃底色。設為 100% 可完全遮住背景。"));
        float compact = step * .75f;
        auto companionRow = [&](int i, ui::Action action, W title, W hint, bool on) {
            float y = start + i * compact;
            if (i) line(right, y, right+w, y, p.ink, 1, .12f);
            switchRow(action, right, y, w, compact, title, hint, on, true);
        };
        companionRow(0, ui::Companions, tr(L"Show companions", L"啟用桌面互動"),
                     tr(L"Right-click a companion to put it away.", L"在精靈身上按右鍵即可收起。"), pref.pets);
        companionRow(1, ui::SoundSwitch, tr(L"Companion sounds", L"精靈音效"),
                     tr(L"Play sounds for work and interactions.", L"工作及互動時播放音效。"), pref.sound);
        companionRow(2, ui::IntegratedChat, tr(L"Task results", L"任務成果"),
                     pref.pets ? tr(L"Double-click a pet or click its reply.", L"雙擊精靈或點一下回覆即可展開。")
                               : tr(L"Use Open chat on the token bar.",L"點浮窗的「開啟對話」即可展開。"), pref.integratedChat);
        companionRow(3, ui::OpenConversation, tr(L"Open original chat", L"開啟原始對話"),
                     tr(L"Allow opening the source app.", L"允許從精靈開啟原始應用程式。"), pref.navigate);
        div(right, 3);
        rangeRow(ui::Idle, right, start + step * 3 + 20, w,
                 tr(L"Idle companion limit (1–30)", L"閒置主精靈上限（1～30 隻）"),
                 tr(L"When a task starts or ends, dismiss the oldest extras first.",
                    L"任務開始或結束時，超過上限就先收起最早完成的精靈。"));
    } else {
        auto &s = pins::store;
        // Keep both columns aligned above the bottom controls.
        float row = step * 3 / 5;
        auto displaySwitch = [&](ui::Action action, int i, const W &title, const W &hint, bool on) {
            float y = start + i * row;
            if (i)
                line(left, y, left + w, y, p.muted, 1, .32f);
            switchRow(action, left, y, w, row, title, hint, on, true);
        };
        displaySwitch(ui::BarEnable, 0, tr(L"Show token bar", L"顯示用量浮窗"),
                      tr(L"Drag the top or bottom edge to resize the bar.", L"拖曳浮窗上緣或下緣即可調整高度。"),
                      pref.tokenBar);
        displaySwitch(ui::BarAutoHide, 1, tr(L"Auto-hide token bar", L"自動隱藏浮窗"),
                      tr(L"Hover over the tab on the right edge to show the bar.", L"滑鼠移到螢幕右側的玻璃短條即可展開。"),
                      pref.barAutoHide);
        displaySwitch(ui::BarQuota, 2, tr(L"Show remaining quota", L"顯示剩餘額度"),
                      tr(L"Show the 5-hour quota if available, otherwise weekly.",
                         L"優先顯示 5 小時剩餘額度，若無資料則顯示每週額度。"),
                      pref.barQuota);
        displaySwitch(ui::Tint, 3, tr(L"Deepen glass tint", L"加深浮窗底色"),
                      tr(L"Keep both panes dark when the pointer moves away.", L"滑鼠移開後，直欄與明細仍保留較深底色。"),
                      s.contrast);
        displaySwitch(ui::BarLock, 4, tr(L"Keep details open", L"固定展開明細"),
                      tr(L"Click another pinned conversation to switch details.", L"保留目前明細，點選其他對話即可切換。"),
                      s.locked);
        div(left, 3);
        rangeRow(ui::BarScale, left, start + step * 3 + 20, w, tr(L"Detail scale", L"明細縮放比例"),
                 tr(L"You can also drag the lower left corner of the expanded pane.",
                    L"也可以拖曳明細左下角來縮放，直欄寬度會維持不變。"));
        float pinRow = step * 2 / 3;
        switchRow(ui::CodexSync, right, start, w, pinRow, tr(L"Follow Codex pins", L"跟隨 Codex 釘選"),
                  pins::status(0), pref.syncCodexPins);
        line(right, start + pinRow, right+w, start + pinRow, p.muted, 1, .32f);
        switchRow(ui::ClaudeSync, right, start + pinRow, w, pinRow,
                  tr(L"Follow Claude pins · Beta", L"跟隨 Claude 釘選（實驗性）"), pins::status(1),
                  pref.syncClaudeCodePins);
        line(right, start + 2*pinRow, right+w, start + 2*pinRow, p.muted, 1, .32f);
        switchRow(ui::LiveFirst, right, start + 2*pinRow, w, pinRow,
                  tr(L"Move live cards to the top", L"執行中的卡片自動置頂"),
                  tr(L"New tasks move up and stay in place when done.", L"任務開始時移到最上方，完成後保留位置。"), s.liveFirst);
        div(right, 2);
        float y = start + 2 * step;
        if(pref.tokenBar && pref.syncClaudeCodePins && (s.scopeOptions.size()>1 || !s.claudeScope.empty())) {
            if(scopeDraft && !s.knownScope(*scopeDraft)) scopeDraft.reset();
            auto tag=scopeDraft.value_or(s.claudeScope);
            float cy=y+step*.5f;
            label(tr(L"Claude fallback workspace",L"Claude 備援工作區"),right,cy-42,w,21,p.ink,14,true);
            button(option(ui::ScopePrev),right,cy-16,32,32,L"‹");
            label(scopeLabel(tag),right+34,cy-16,w-144,32,p.ink,13,true,1);
            button(option(ui::ScopeNext),right+w-108,cy-16,32,32,L"›");
            button(option(ui::ScopeApply),right+w-68,cy-16,68,32,tr(L"Apply",L"套用"),false,
                   tag!=s.claudeScope && s.knownScope(tag),true);
            W hint=s.selectedScope.empty()?tr(L"An active Code session takes priority.",L"優先使用已確認的 Code 工作階段。"):
                tr(L"Detected · ",L"目前偵測到 · ")+scopeLabel(s.selectedScope);
            label(hint,right,cy+18,w,22,p.muted,12);
        } else {
        label(tr(L"Local pins", L"本機釘選"), right, y + step / 2 - 32, w, 24, p.ink, 15, true);
        label(
            tr(L"Right-click a task or companion to pin it. Drag Claude Code pins to reorder them in AI Monitor.",
               L"在任務或精靈上按右鍵即可釘選。拖曳 Claude Code 釘選調整順序，只會影響 AI Monitor。"),
            right, y + step / 2 - 6, w, 51, p.muted, 13, false, 0, true);
        }
        div(right, 3);
        y += step;
        button(option(ui::RestoreHidden), right, y + 20, w, 42,
               tr(L"Restore hidden pins", L"還原已隱藏的對話") + L" (" + to_wstring(s.hidden.size()) + L")", false,
               !s.hidden.empty());
        button(option(ui::ImportPins), right, y + 73, w, 42,
               tr(L"Keep Claude pins locally", L"保留 Claude 釘選到本機"), false, !s.scopePending && !s.cached[1].empty());
    }
}
} // namespace manager
