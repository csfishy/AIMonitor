#pragma comment(                                                                                                  \
    linker,                                                                                                       \
    "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#include "core.hpp"
#include "logs.hpp"
#include "services.hpp"
#include "check.hpp"
#include "draw.hpp"
#include "chat.hpp"
#include "navigation.hpp"
#include "sprites.hpp"
#include "updates.hpp"
#include "cloud_client.hpp"
#include "cloud_client_test.hpp"
#include "pins.hpp"
#include "glass_ui.hpp"
#include "panel.hpp"
#include "tray_tide.hpp"
namespace integrated { void close(); }
#include "input.hpp"
#include "companions.hpp"
#include "tokenbar.hpp"
#include "draft.hpp"
#include <optional>
#include "edit_rail.hpp"
#include "integrated.hpp"
#include "pet_menu.hpp"
#include "bar_menu.hpp"
#include "creator.hpp"
#include "manager.hpp"
void integrated::assist::settings(){
    manager::open(manager::Section::General);
    if(manager::window && manager::current==manager::Section::General && !manager::busy && !manager::processing && !manager::aiPage::visible)
        manager::change(manager::aiPage::enter);
    auto target=manager::window;
    if(!target || !manager::aiPage::visible)return;
    UpdateWindow(target);
    if(!IsWindowVisible(manager::aiPage::edit))return;
    if(window && !closing && IsWindowVisible(window)){
        hiddenForSettings=true;
        ShowWindow(window,SW_HIDE);
    }
    SetForegroundWindow(target);
    SetFocus(manager::aiPage::edit);
}
#include "creator_ui.hpp"
#include "test.hpp"
#include "gallery_check.hpp"
#include "community_check.hpp"
#include "submission_check.hpp"
#include "moderation_check.hpp"
#include "cloud_check.hpp"
NOTIFYICONDATAW icon{sizeof(icon)};
UINT created = RegisterWindowMessageW(L"TaskbarCreated");
bool installed = false;
bool trayEnabled = false;
bool trayPreviewOnly = false; // Exercise icon rendering without creating per-path Explorer records.
POINT anchor() {
    NOTIFYICONIDENTIFIER id{sizeof(id), host, 1};
    RECT r{};
    if (SUCCEEDED(Shell_NotifyIconGetRect(&id, &r)))
        return {(r.left + r.right) / 2, (r.top + r.bottom) / 2};
    auto area = workArea(cursor());
    return {area.right - 36, area.bottom - 1};
}
void refreshTray() {
    if (testing || !host || !trayEnabled)
        return;
    Surface img;
    tide::draw(img, tide::pixels(host), pref.trayView, quotas);
    auto tip = tide::tooltip(pref.trayView, quotas);
    auto next = tide::makeIcon(img);
    if (!next) return;
    auto previous = icon.hIcon;
    icon.hIcon = next;
    icon.hWnd = host;
    icon.uID = 1;
    icon.uCallbackMessage = TRAY;
    icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    wcsncpy_s(icon.szTip, tip.c_str(), _TRUNCATE);
    if (!trayPreviewOnly)
        installed = Shell_NotifyIconW(installed ? NIM_MODIFY : NIM_ADD, &icon) != 0;
    if (previous)
        DestroyIcon(previous);
}
void alert(W title, W body) {
    if (!installed)
        return;
    auto n = icon;
    n.uFlags = NIF_INFO;
    n.dwInfoFlags = NIIF_INFO;
    wcsncpy_s(n.szInfoTitle, title.c_str(), _TRUNCATE);
    wcsncpy_s(n.szInfo, body.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &n);
}
const wchar_t *runKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
void pollData() {
    refresh(0);
    refresh(1);
    refreshPanel();
    if ((IsWindowVisible(panel) && ui::tasksVisible()) || (pref.tokenBar && !pins::store.items.empty()))
        logs::scan();
}
LL sampleAt = 0;
int sampleStep = 0;
void sample(bool timed = true) {
    if (!pref.pets || sampleAt)
        return;
    sampleAt = ms();
    sampleStep = 0;
    activity({0, Begin, "sample-A", {}, "demo-codex"});
    if (timed)
        SetTimer(host, 5, 200, nullptr);
}
void sampleProgress(bool claude,W message) {
    Event e{claude,Work,claude?"sample-B":"sample-A",{},claude?"demo-claude":"demo-codex"};
    e.update=move(message);
    e.updateAt=epoch();
    activity(move(e));
}
void sampleTick(LL t) {
    if (!pref.pets) {
        KillTimer(host, 5);
        sampleAt = 0;
        return;
    }
    if (t > 1400 && sampleStep == 0) {
        activity({1, Begin, "sample-B", {}, "demo-claude"});
        sampleProgress(false,tr(L"I'm comparing the two builds and checking the test reports.",L"我正在比對兩個版本，檢查測試報告。"));
        sampleStep++;
    }
    if (t > 3000 && sampleStep == 1) {
        activity({0, Begin, "sample-child", "sample-A"});
        sampleProgress(true,tr(L"I've collected the results. I'll check which format you prefer.",L"已彙整測試結果，接下來會確認你偏好的報告格式。"));
        sampleProgress(false,tr(L"I found 30 additional checks. I'll verify the totals.",L"找到新增的 30 項檢查，我會再確認總數。"));
        sampleStep++;
    }
    if (t > 5000 && sampleStep == 2) {
        activity({1, Guide, "sample-B"});
        sampleStep++;
    }
    if (t > 5600 && sampleStep == 3) {
        activity({1, Wait, "sample-B", {}, "demo-claude",
                  tr(L"Which format would you like for the report?\n\n   •   Short summary\n   •   Detailed review",
                     L"希望用哪種格式整理報告？\n\n   •   重點摘要\n   •   完整分析")});
        sampleStep++;
    }
    if (t > 7500 && (sampleStep == 3 || sampleStep == 4)) {
        activity({0, Done, "sample-child", "sample-A", {}, {}, 1400});
        sampleProgress(false,tr(L"All checks passed. I'm preparing the comparison table.",L"所有檢查都已通過，正在整理比較表。"));
        sampleStep = 5;
    }
    if (t > 9400 && sampleStep == 5) {
        activity({0, Done, "sample-A", {}, {}, tr(L"Demo · Tests passed.", L"示範任務 · 已完成測試。"), 2800, t});
        sampleStep++;
    }
    if (t > 11800) {
        activity({1,
                  Done,
                  "sample-B",
                  {},
                  {},
                  tr(L"Demo · Report ready.", L"示範任務 · 報告已整理完成。"),
                  6538,
                  t - 1400});
        KillTimer(host, 5);
        sampleAt = 0;
    }
}
void setTrayView(int view) {
    pref.trayView = view;
    ui::save();
    refreshTray();
}
void menu() {
    HMENU h = CreatePopupMenu();
    auto add = [&](int id, W name, bool checked = false, bool disabled = false) {
        AppendMenuW(h, (checked ? MF_CHECKED : 0) | (disabled ? MF_GRAYED : 0), id, name.c_str());
    };
    DWORD len = 0;
    bool startup = RegGetValueW(HKEY_CURRENT_USER, runKey, L"AIMonitorNative", RRF_RT_REG_SZ, nullptr, nullptr,
                                &len) == ERROR_SUCCESS;
    add(1, tr(L"Refresh", L"立即更新額度"), false, demo);
    add(2, tr(L"Start with Windows", L"開機時自動啟動"), startup, demo);
    add(3, tr(L"Preview companions", L"預覽精靈互動"), false, !pref.pets || sampleAt);
    add(9, tr(L"Token bar", L"用量浮窗"), pref.tokenBar);
    if (auto view = CreatePopupMenu()) {
        AppendMenuW(view, MF_STRING, 10, tr(L"Both", L"兩者").c_str());
        AppendMenuW(view, MF_STRING, 11, tr(L"Codex only", L"僅 Codex").c_str());
        AppendMenuW(view, MF_STRING, 12, tr(L"Claude only", L"僅 Claude").c_str());
        CheckMenuRadioItem(view, 10, 12, 10 + pref.trayView, MF_BYCOMMAND);
        if (!AppendMenuW(h, MF_POPUP, reinterpret_cast<UINT_PTR>(view), tr(L"Tray icon", L"系統匣圖示").c_str()))
            DestroyMenu(view);
    }
    if (auto source = CreatePopupMenu()) {
        AppendMenuW(source, MF_STRING, 13, tr(L"Claude Code sign-in", L"Claude Code 登入授權").c_str());
        AppendMenuW(source, MF_STRING, 14, tr(L"Claude Code status line…", L"Claude Code 狀態列…").c_str());
        CheckMenuRadioItem(source, 13, 14, pref.claudeStatusLine ? 14 : 13, MF_BYCOMMAND);
        if (!AppendMenuW(h, MF_POPUP | (demo ? MF_GRAYED : 0), reinterpret_cast<UINT_PTR>(source),
                         tr(L"Claude quota source", L"Claude 額度來源").c_str()))
            DestroyMenu(source);
    }
    AppendMenuW(h, MF_SEPARATOR, 0, nullptr);
    add(4, tr(L"Check for updates", L"檢查更新"), false, demo || updates::busy);
    add(5, tr(L"Automatic update checks", L"自動檢查更新"), pref.autoCheck, demo);
    if (!updates::next.tag.empty())
        add(6, tr(L"Install ", L"安裝 ") + wide(updates::next.tag), false, updates::busy);
    add(7, tr(L"GitHub releases", L"GitHub 發行版本"));
    AppendMenuW(h, MF_SEPARATOR, 0, nullptr);
    add(8, tr(L"Exit", L"結束"));
    SetForegroundWindow(host);
    auto p = cursor();
    int i = TrackPopupMenu(h, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, host, nullptr);
    DestroyMenu(h);
    PostMessageW(host, WM_NULL, 0, 0);
    switch (i) {
    case 1:
        pollData();
        break;
    case 2: {
        W path = L"\"" + exe.wstring() + L"\"";
        auto err = startup ? RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, L"AIMonitorNative")
                           : RegSetKeyValueW(HKEY_CURRENT_USER, runKey, L"AIMonitorNative", REG_SZ, path.c_str(),
                                             DWORD(2 * path.size() + 2));
        if (err)
            alert(L"AI Monitor", tr(L"Startup setting failed", L"無法變更開機啟動設定"));
        break;
    }
    case 3:
        sample();
        break;
    case 4:
        updates::check(true);
        break;
    case 5:
        pref.autoCheck = !pref.autoCheck;
        ui::save();
        if (pref.autoCheck)
            updates::check(false);
        break;
    case 6:
        updates::install();
        break;
    case 7:
        openLink(L"https://github.com/csfishy/AIMonitor/releases");
        break;
    case 8:
        DestroyWindow(host);
        break;
    case 9:
        ui::act(ui::BarEnable);
        break;
    case 10:
    case 11:
    case 12:
        setTrayView(i - 10);
        break;
    case 13:
        pref.claudeStatusLine = false;
        ui::save();
        refresh(1);
        break;
    case 14:
        statusLine::setup();
        break;
    }
}
int resultCode = 0;
LRESULT CALLBACK handler(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m == created && created) {
        installed = false;
        refreshTray();
        return 0;
    }
    switch (m) {
    case TRAY:
        if (b == WM_LBUTTONUP) {
            if (manager::window) {
                manager::open(manager::current);
                return 0;
            }
            if (IsWindowVisible(panel))
                ShowWindow(panel, SW_HIDE);
            else
                ui::show();
        } else if (b == WM_RBUTTONUP)
            menu();
        return 0;
    case DISPATCH:
        dispatch();
        return 0;
    case WM_TIMER:
        if (manager::processing && (a == 6 || a == 8))
            return 0;
        if (a == 6) {
            packs::cleanup();
            try {
                creator::jobs::tick();
            } catch (...) {
                // Local creator files may be unavailable. Keep the monitor running.
            }
        }
        if (a == 8) {
            static int step = 0;
            static bool ok = true;
            ofstream log("smoke.log", step ? ios::app : ios::trunc);
            ok &= log.good();
            auto test = [&](bool value, const char *name) {
                ok &= value;
                log << name << " " << (value ? "OK" : "FAIL") << endl;
            };
            auto click = [](int x, int y) {
                auto l = MAKELPARAM(int(x * ui::scale), int(y * ui::scale));
                SendMessageW(panel, WM_LBUTTONDOWN, 0, l);
                SendMessageW(panel, WM_LBUTTONUP, 0, l);
            };
            if (step == 0) {
                test(trayPreviewOnly && !installed && icon.hIcon && IsWindowVisible(panel), "Smoke renders the panel and icon without registering a tray entry");
                for (int view : {1,2,0}) {
                    setTrayView(view);
                    W tip(icon.szTip);
                    test(!installed && icon.hIcon && (tip.find(L"Codex")!=W::npos)==(view!=2) &&
                         (tip.find(L"Claude")!=W::npos)==(view!=1), "Tide tray switches providers in place");
                }
                RECT actual{};
                auto point = anchor();
                auto work = workArea(point);
                long margin = lround(8 * dpiAt(point));
                test(GetWindowRect(panel, &actual) && work.right - actual.right == margin &&
                         work.bottom - actual.bottom == margin,
                     "Panel bottom-right margins");
                test(ui::details == ui::None && ui::screen.h == lround(ui::compactHeight * ui::scale),
                     "Tray opens compact quota overview");
                click(521, 29);
                auto center = manager::window;
                test(center && IsWindowVisible(center) && manager::current == manager::Section::General &&
                         !IsWindowVisible(panel),
                     "Panel gear opens unified settings");
                test(!manager::fallback && manager::screen.bits,
                     "Settings uses per-pixel composition");
                auto press = [&](int code, bool drag = false) {
                    if (!center || !IsWindow(center)) {
                        test(false, "Missing settings window");
                        return;
                    }
                    UpdateWindow(center);
                    auto buttons = manager::buttons;
                    for (auto &btn : buttons)
                        if (btn.code == code) {
                            auto r = btn.area;
                            auto at = MAKELPARAM(int((r.left + r.right) * manager::zoom / 2),
                                                 int((r.top + r.bottom) * manager::zoom / 2));
                            SendMessageW(center, WM_LBUTTONDOWN, MK_LBUTTON, at);
                            if (drag) {
                                SendMessageW(center, WM_MOUSEMOVE, MK_LBUTTON, at);
                                test(manager::lift.held != 0, "Preview lift");
                            }
                            SendMessageW(center, WM_LBUTTONUP, 0, at);
                            return;
                        }
                    test(false, "Missing center button");
                };
                if (center && !ui::contrast) {
                    int alpha = pref.alpha;
                    manager::focus = manager::option(ui::Opacity);
                    SendMessageW(center, WM_KEYDOWN, VK_RIGHT, 0);
                    test(pref.alpha == alpha + 1, "Keyboard changes panel opacity");
                    SendMessageW(center, WM_KEYDOWN, VK_LEFT, 0);
                    test(pref.alpha == alpha, "Keyboard restores panel opacity");
                }
                press(manager::TabBar);
                test(manager::window == center && manager::current == manager::Section::Bar,
                     "Token bar tab shares settings window");
                press(manager::option(ui::BarEnable));
                HWND bar = tokenbar::window;
                RECT railRect{};
                test(bar && IsWindowVisible(bar) && GetWindowRect(bar, &railRect) &&
                         railRect.right == work.right &&
                         railRect.right - railRect.left == lround(77 * dpiAt(point)) &&
                         (GetWindowLongPtrW(bar, GWL_EXSTYLE) & WS_EX_TOPMOST),
                     "Topmost right-hand 77 DIP rail");
                // Real window procedure and screen coordinates, without moving the system pointer.
                int count = int((work.bottom - work.top) / (tokenbar::card * tokenbar::view.dpi)) + 4;
                for (int i = 0; i < count; ++i)
                    pins::store.add(format("codex:20000000-0000-0000-0000-{:012}", i));
                tokenbar::refresh();
                auto &v = tokenbar::view;
                auto wheelPoint = MAKELPARAM(v.origin.x + lround(38 * v.dpi), v.origin.y + lround(88 * v.dpi));
                for (int i = 0; i < 4; i++)
                    SendMessageW(bar, WM_MOUSEWHEEL, MAKEWPARAM(0, -30), wheelPoint);
                test(v.offset == 1 && !v.expanded, "High-resolution wheel scrolls the collapsed token bar");
                // This synthetic wheel has no live pointer ID. Windows can discard it
                // before delivery, so exercise the bar's registered procedure directly.
                tokenbar::proc(bar, WM_POINTERWHEEL, MAKEWPARAM(0, WHEEL_DELTA), wheelPoint);
                test(v.offset == 0, "Pointer wheel scrolls back to first pin");
                float topBefore = tokenbar::Scrollbar{}.top;
                press(manager::option(ui::BarQuota));
                tokenbar::Scrollbar fixedTrack;
                test(pref.barQuota && fixedTrack.top > topBefore && GetWindowRect(bar, &railRect) &&
                         railRect.right - railRect.left == lround(77 * dpiAt(point)),
                     "Fixed quotas reserve space above pinned conversations");
                auto dialPoint = [&](int who, float dx) {
                    return MAKELPARAM(lround((v.railX + tokenbar::rail / 2 + dx * v.railScale) * v.dpi),
                                      lround((v.railY + tokenbar::quotaCenter(who) * v.railScale) * v.dpi));
                };
                // Time complete native mouse messages, including layout,
                // drawing and the layered-window update. Keep these timings
                // separate from the first hover and from single-click navigation.
                map<S, vector<double>> hoverTimes;
                auto measureMove = [&](const char *kind, LPARAM pos) {
                    auto start = chrono::steady_clock::now();
                    SendMessageW(bar, WM_MOUSEMOVE, 0, pos);
                    chrono::duration<double, milli> elapsed = chrono::steady_clock::now() - start;
                    hoverTimes[kind].push_back(elapsed.count());
                };
                auto moveDial = [&](int who, float radius) {
                    if (radius > 25)
                        SendMessageW(bar, WM_MOUSEMOVE, 0, dialPoint(who, radius));
                    else
                        measureMove(v.expanded ? "task to quota" : "quota", dialPoint(who, radius));
                };
                auto foreground = GetForegroundWindow();
                auto selectedBefore = v.selected;
                moveDial(0, 24.f);
                auto tip = tokenbar::quotaTip::handle;
                auto &frame = tokenbar::quotaTip::displayed;
                constexpr DWORD tipFlags = WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT;
                RECT tipBounds{};
                test(tip && IsWindowVisible(tip) && GetWindow(tip, GW_OWNER) == bar &&
                         (GetWindowLongPtrW(tip, GWL_EXSTYLE) & tipFlags) == tipFlags &&
                         GetWindowRect(tip, &tipBounds) && tipBounds.right <= railRect.left &&
                         frame.hit.who == 0 && frame.hit.period == 0 && frame.rows[0].percent == L"73%" && frame.rows[1].percent == L"54%" &&
                         frame.rows[1].primary == date(quotas[0].period[1].reset),
                     "Five-hour hover shows an owned, transparent Codex tip beside the rail");
                moveDial(0, tokenbar::quotaRadius);
                test(frame.hit.who == 0 && frame.hit.period == 1, "Moving inward selects the weekly ring");
                auto savedReset = quotas[0].period[1].reset;
                quotas[0].period[1].reset += 3600;
                tokenbar::historyChanged();
                test(frame.rows[1].primary == date(savedReset + 3600), "Reset updates even with the same percentage");
                quotas[0].period[1].reset = savedReset;
                moveDial(1, 0.f);
                test(IsWindowVisible(tip) && frame.hit.who == 1 && frame.hit.period == 1 &&
                         frame.rows[0].percent == L"61%" && frame.rows[0].primary == date(quotas[1].period[0].reset) &&
                         !v.expanded && v.selected == selectedBefore && GetForegroundWindow() == foreground,
                     "Claude dial center switches provider without taking focus or changing conversation");
                moveDial(1, 24.f);
                test(frame.hit.who == 1 && frame.hit.period == 0, "Moving outward selects the five-hour ring");
                moveDial(1, 31);
                test(!IsWindowVisible(tip), "Leaving the circle inside the rail immediately hides its tip");
                moveDial(0, 0);
                SendMessageW(bar, WM_MOUSELEAVE, 0, 0);
                test(!IsWindowVisible(tip), "Leaving the rail dismisses the quota tip");
                auto moveRow = [&](int slot) {
                    float y = v.railY + (v.listTop() + (slot + .5f) * tokenbar::card) * v.railScale;
                    measureMove(v.expanded ? "switch" : "entry",
                                MAKELPARAM(lround((v.railX + 38) * v.dpi), lround(y * v.dpi)));
                };
                moveRow(0);
                RECT initial{};
                test(v.expanded && v.selected == pins::store.items.front().key &&
                         GetWindowRect(bar, &initial) && initial.left < railRect.left &&
                         initial.right == railRect.right && !IsWindowVisible(tip),
                     "Initial hover presents the full sheet in the first mouse message");
                moveDial(0, tokenbar::quotaRadius);
                test(!v.expanded && IsWindowVisible(tip),
                     "Entering quotas immediately replaces task details");
                int lastSlot = min(2, v.capacity - 1);
                moveRow(lastSlot);
                test(v.expanded && v.selected == pins::store.items[lastSlot].key && !IsWindowVisible(tip),
                     "Initial hover opens the latest row and dismisses the quota tip");
                if (lastSlot > 0) {
                    bool correct = true;
                    for (int i = 0; i < 12; ++i) {
                        int slot = i % (lastSlot + 1);
                        moveRow(slot);
                        correct &= v.expanded && v.selected == pins::store.items[slot].key;
                    }
                    test(correct, "Every expanded row switches on mouse move without waiting for a timer");
                    // Both reads are already in flight. No file is opened by this fixture.
                    auto waiting = [&](int slot) {
                        TaskRow t{};
                        t.id = "mock-prompt-" + to_string(slot);
                        t.deferred = make_shared<PromptRef>();
                        t.deferred->source = make_shared<PromptSource>();
                        t.deferred->requested = true;
                        auto &usage = pins::store.items[slot].usage;
                        usage.rows.push_back(t);
                        ++usage.count;
                        return t.deferred;
                    };
                    auto previous = waiting(0), current = waiting(lastSlot);
                    moveRow(0);
                    moveRow(lastSlot);
                    previous->text = L"Previous task";
                    test(!tokenbar::refreshPrompt() && v.waitingPrompt.lock() == current,
                         "Late text from a previous card cannot redraw the selected card");
                    current->text = L"Current task";
                    test(tokenbar::refreshPrompt() && !tokenbar::refreshPrompt() && v.waitingPrompt.expired(),
                         "Visible prompt completion refreshes the sheet exactly once");
                    for (int slot : {0, lastSlot}) {
                        auto &usage = pins::store.items[slot].usage;
                        usage.rows.pop_back();
                        --usage.count;
                    }
                }
                moveDial(0, 0.f);
                RECT collapsed{};
                test(!v.expanded && GetWindowRect(bar, &collapsed) &&
                         collapsed.left == railRect.left && IsWindowVisible(tip) && frame.hit.who == 0 &&
                         GetWindowRect(tip, &tipBounds) && collapsed.left - tipBounds.right == lround(8 * v.dpi),
                     "Moving to a ring collapses details before positioning its tip");
                moveRow(0);
                moveDial(1, 31);
                test(!v.expanded && !IsWindowVisible(tip), "Empty quota space hides both details and tip");
                for (int i = 0; i < 4; ++i) {
                    moveRow(i % v.capacity);
                    moveDial(i % 2, 0.f);
                    moveDial(1 - i % 2, tokenbar::quotaRadius);
                }
                moveRow(0);
                SendMessageW(bar, WM_MOUSELEAVE, 0, 0);
                test(!v.expanded && GetWindowRect(bar, &collapsed) && collapsed.left == railRect.left,
                     "Unpinned hover closes on mouse leave without a delayed redraw");
                for (auto &[kind, times] : hoverTimes) {
                    sort(times.begin(), times.end());
                    double sum = 0;
                    for (double time : times)
                        sum += time;
                    log << "Hover " << kind << " mean (ms): " << sum / times.size() << " p95 "
                        << times[size_t(ceil(.95 * times.size())) - 1] << " max " << times.back()
                        << " n " << times.size() << endl;
                }
                // Dispatch the native DOWN/UP/DBLCLK/UP sequence on a real
                // layered rail. Compute each point after any window resize.
                {
                    const auto key = pins::store.items.front().key;
                    POINT target{};
                    test((GetClassLongPtrW(bar, GCL_STYLE) & CS_DBLCLKS) && tokenbar::cardCenter(key, target),
                         "Companion recall enabled on visible cards");
                    auto pick = [&](UINT message) {
                        auto pos = MAKELPARAM(target.x - v.origin.x, target.y - v.origin.y);
                        SendMessageW(bar, message, MK_LBUTTON, pos);
                        SendMessageW(bar, WM_LBUTTONUP, 0, pos);
                    };
                    moveRow(0);
                    {
                        namespace menu=tokenbar::railMenu;
                        auto pos=MAKELPARAM(target.x-v.origin.x,target.y-v.origin.y);
                        auto openMenu=[&]{
                            SendMessageW(bar,WM_RBUTTONDOWN,MK_RBUTTON,pos);
                            SendMessageW(bar,WM_RBUTTONUP,0,pos);
                        };
                        openMenu();
                        test(menu::window && IsWindowVisible(menu::window) && v.popup && menu::state.pin==key &&
                             (GetWindowLongPtrW(menu::window,GWL_EXSTYLE)&WS_EX_LAYERED),"Rail glass menu opens on right click");
                        SendMessageW(menu::window,WM_KEYDOWN,VK_DOWN,0);
                        test(menu::state.keyboard && menu::state.hot==0,"Rail glass menu receives keyboard focus");
                        SendMessageW(menu::window,WM_KEYDOWN,VK_ESCAPE,0);
                        test(!menu::window && !v.popup && tokenbar::indexOf(key)>=0,"Rail glass menu Escape preserves pin");
                        bool contrast=pins::store.contrast;
                        for(int j=0;j<2;++j) {
                            openMenu();
                            auto &s=menu::state;
                            auto xy=MAKELPARAM(int(42*s.scale),int((s.top(s.split)+18)*s.scale));
                            SendMessageW(menu::window,WM_LBUTTONDOWN,MK_LBUTTON,xy);
                            SendMessageW(menu::window,WM_LBUTTONUP,0,xy);
                            test(!menu::window && pins::store.contrast==(j?contrast:!contrast),"Rail glass menu toggles tint");
                        }
                        menu::show({},target);
                        SendMessageW(menu::window,WM_KEYDOWN,VK_HOME,0);
                        SendMessageW(menu::window,WM_KEYDOWN,VK_RIGHT,0);
                        test(menu::window && menu::state.page==0,"Rail glass menu opens recent conversations");
                        SendMessageW(menu::window,WM_KEYDOWN,VK_LEFT,0);
                        test(menu::state.page==-1 && menu::state.hot==0,"Rail glass menu returns to provider list");
                        SendMessageW(menu::window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(-3,-3));
                        test(!menu::window && !v.popup,"Rail glass menu closes on outside click");
                        moveRow(0);
                    }
                    if (v.capacity > 1) {
                        pick(WM_LBUTTONDOWN);
                        auto &items = pins::store.items;
                        swap(items[0], items[1]);
                        tokenbar::refresh();
                        pick(WM_LBUTTONDBLCLK);
                        test(!v.openPending && pets::pool.empty() && v.selected == key,
                             "A reordered double click cannot target another pin");
                        swap(items[0], items[1]);
                        tokenbar::refresh();
                    }
                    {
                        namespace r=integrated;
                        auto &s=pins::store;
                        auto id=key.substr(6);
                        auto clickCard=[&] {
                            tokenbar::cardCenter(key,target);
                            tokenbar::select(key);
                            tokenbar::act({{},tokenbar::Open});
                        };
                        pref.pets=false;
                        tokenbar::cardCenter(key,target);
                        pick(WM_LBUTTONDOWN);pick(WM_LBUTTONDBLCLK);
                        SendMessageW(bar,WM_TIMER,tokenbar::OpenClick,0);
                        test(!r::window && !v.openPending && v.opening.empty() && pets::pool.empty() &&
                             v.notice==tr(L"Enable desktop companions in Settings",L"請先到設定開啟桌面互動"),
                             "Disabled companions preserve double click hint without opening a reader");
                        pick(WM_LBUTTONDOWN);
                        SendMessageW(bar,WM_TIMER,tokenbar::OpenClick,0);
                        auto reader=r::window;
                        test(reader && r::fromCard && r::key==key && r::turn=="rest:"+key &&
                             !r::live && !v.openPending && pets::pool.empty() && s.live.empty() &&
                             r::origin.x==target.x && r::origin.y==target.y,
                             "Card reader opens idle result without pets or synthetic turns");
                        auto pos=r::center;
                        auto w=r::width,h=r::height;
                        auto pinned=pref.resultPinned;
                        if(v.capacity>1) {
                            auto other=s.items[1].key;
                            tokenbar::cardCenter(other,target);
                            tokenbar::select(other);
                            tokenbar::act({{},tokenbar::Open});
                            test(r::window==reader && r::key==other && r::center.x==pos.x && r::center.y==pos.y &&
                                 r::width==w && r::height==h && pref.resultPinned==pinned,
                                 "Card reader reuses window geometry and pin state");
                            clickCard();
                        }
                        r::close();
                        Event event{0,Begin,"cx:reader",{},id};
                        event.task=L"Audit";
                        activity(event);
                        auto update=event;update.phase=Work;update.update=L"Checking";update.updateAt=123;
                        activity(update);
                        clickCard();
                        test(r::window && r::live && !r::waiting && r::turn==event.id &&
                             r::reply.trail.rows.size()==1 && r::reply.prompt==event.task &&
                             r::liveStart==s.live.at(key).started && pets::pool.empty(),
                             "Card reader restores earlier progress and task clock");
                        reader=r::window;
                        r::pages.push_back({"cx:earlier",id,L"Previous task",L"20s"});
                        SendMessageW(reader,WM_KEYDOWN,VK_LEFT,0);
                        auto prior=r::reply.body;
                        auto background=update;background.update=L"Background progress";background.updateAt=124;
                        activity(background);
                        SendMessageW(reader,WM_TIMER,5,0);
                        test(r::live && r::indexNow==1 && !prior.empty() && r::reply.body==prior && r::subtitle==L"20s" &&
                             r::reply.trail.rows.empty() && r::parkedTrail.rows.size()==2,"Live history ignores foreground clock and progress");
                        SendMessageW(reader,WM_KEYDOWN,VK_RIGHT,0);
                        test(r::livePage() && r::reply.trail.rows.size()==2 && r::reply.trail.rows.back().text==background.update,
                             "Live history returns to the latest progress with the right arrow");
                        update.update=L"Ready";activity(update);activity(update);
                        auto foreign=update;foreign.conversation=s.items[1].key.substr(6);
                        foreign.update=L"Unrelated";activity(foreign);
                        test(r::reply.trail.rows.size()==3,"Card reader deduplicates and isolates progress");
                        event.phase=Wait;event.summary=L"Which build?";activity(event);
                        test(r::waiting && r::reply.body==event.summary,"Card reader displays the original question");
                        event.phase=Work;event.summary.clear();activity(event);
                        test(r::live && !r::waiting && r::reply.trail.rows.size()==3,"Card reader resumes after a question");
                        event.phase=Done;event.tokens=1234;event.duration=512000;activity(event);
                        test(!r::live && r::turn==event.id && r::subtitle==r::stats(512000,1234) &&
                             !r::reply.body.empty() && pets::pool.empty(),"Card reader switches from live to finished");
                        r::close();
                        event.id="cx:another";event.phase=Begin;activity(event);
                        event.phase=Done;activity(event);
                        test(s.pendingTurn(key)==event.id,"Card reader leaves unopened result unread");
                        clickCard();
                        test(r::window && r::turn==event.id && s.pendingTurn(key).empty() && pets::pool.empty(),
                             "Card reader acknowledges the opened turn without a companion");
                        r::fold();
                        test(r::closing && r::origin.x==target.x && r::origin.y==target.y,"Card reader folds to the pin");
                        r::close();
                        bool navigate=pref.navigate;
                        pref.integratedChat=false;pref.navigate=false;
                        clickCard();
                        test(!r::window && v.opening.empty(), "Card reader respects disabled navigation");
                        pref.navigate=navigate;pref.integratedChat=true;pref.pets=true;
                        s.live.erase(key);tokenbar::refresh();moveRow(0);
                        tokenbar::cardCenter(key,target);
                    }
                    pick(WM_LBUTTONDOWN);
                    test(v.openPending && pets::pool.empty(), "Card click waits for possible double click");
                    pick(WM_LBUTTONDBLCLK);
                    SendMessageW(bar, WM_TIMER, tokenbar::OpenClick, 0);
                    auto p = pets::findId("rest:" + key);
                    test(p && p->sleeping() && !v.openPending && v.opening.empty() && pins::store.live.empty() &&
                             p->origin.x == target.x && p->origin.y == target.y + p->px(53),
                         "Double click recalls a sleeping companion from its own card without navigation");
                    pick(WM_LBUTTONDOWN);
                    pick(WM_LBUTTONDBLCLK);
                    test(pets::pool.size()==1 && !integrated::window,"Repeat recall keeps the companion without opening the reader");
                    tokenbar::act({{},tokenbar::Open});
                    test(pets::pool.size()==1 && integrated::window && integrated::fromCard &&
                         integrated::key==key, "Card reader opens from Open chat with an existing companion");
                    integrated::close();
                    if (p) {
                        p->born -= 3100;
                        pets::frame(*p, ms());
                        test(IsWindowVisible(p->body) && !p->card && !p->nextAlarm, "Sleep needs no result card");
                        SendMessageW(p->body, WM_LBUTTONDOWN, MK_LBUTTON, 0);
                        SendMessageW(p->body, WM_LBUTTONUP, 0, 0);
                        SendMessageW(p->body, WM_TIMER, 1, 0);
                        test(p->sleeping() && !p->exitAt && !p->request, "Single click leaves sleeper in place");
                        SendMessageW(p->body, WM_LBUTTONDOWN, MK_LBUTTON, 0);
                        SendMessageW(p->body, WM_LBUTTONUP, 0, 0);
                        SendMessageW(p->body, WM_LBUTTONDBLCLK, MK_LBUTTON, 0);
                        SendMessageW(p->body, WM_LBUTTONUP, 0, 0);
                        test(integrated::window && !p->exitAt, "Double click opens integrated chat for sleeper");
                        if(auto reader=integrated::window) {
                            integrated::animation=ms()-500;integrated::paint();
                            namespace inlineAI=integrated::flow;
                            integrated::navigator::show(true);
                            for(int expected:{1,0}){
                                auto point=MAKELPARAM(int((inlineAI::Footer{}.modelX+42)*integrated::dpi),int((integrated::height-32)*integrated::dpi));
                                SendMessageW(reader,WM_LBUTTONDOWN,MK_LBUTTON,point);
                                SendMessageW(reader,WM_LBUTTONUP,0,point);
                                test(inlineAI::choice==expected && !inlineAI::book.run && integrated::navigator::state.open,
                                     "Navigator footer switches model without sending");
                            }
                            auto sampleRun=make_shared<inlineAI::Run>();
                            inlineAI::book.run=sampleRun;
                            sampleRun->batches.push_back({1,{},L"TURN 1\r\nUSER\r\nReview the release."});
                            inlineAI::preview();
                            test(inlineAI::sheet.edit && GetParent(inlineAI::sheet.edit)==reader &&
                                 GetParent(inlineAI::sheet.secret)==reader && IsWindowVisible(inlineAI::sheet.edit), "Review embeds preview and key in reader");
                            auto edit=inlineAI::sheet.edit;
                            auto layout=[&]{return editRail::measure(edit,integrated::dpi);};
                            test(!(GetWindowLongPtrW(edit,GWL_STYLE)&WS_VSCROLL) && !layout().limit,"Short review hides native and glass tracks");
                            inlineAI::leave();
                            auto checkRail=[&](const wchar_t *file){
                                RECT box{},area{},outer{};
                                if(!GetWindowRect(edit,&outer)){test(false,"Review field exists");return;}
                                SendMessageW(edit,EM_GETRECT,0,LPARAM(&box));
                                GetClientRect(edit,&area);
                                auto track=layout();
                                // Include the non-client strip so a Windows scrollbar cannot hide outside the capture.
                                Surface shot;
                                shot.resize(outer.right-outer.left,outer.bottom-outer.top);
                                test(track.limit && box.right<=track.x && area.right==shot.w &&
                                     !(GetWindowLongPtrW(edit,GWL_STYLE)&WS_VSCROLL),"Review text wraps before the glass track");
                                test(PrintWindow(edit,shot.dc,0)!=FALSE,"Print full review field");
                                GdiFlush();
                                int accentPixels=0;
                                bool white=false;
                                auto accent=tokenbar::accent(integrated::who);
                                for(int row=0;row<shot.h;++row)for(int col=0;col<shot.w;++col){
                                    auto &pixel=shot.row(row)[col];
                                    pixel|=0xff000000;
                                    if(col<track.x)continue;
                                    if((pixel&0xffffff)==accent)++accentPixels;
                                    if((pixel&0xe0e0e0)==0xe0e0e0)white=true;
                                }
                                saveFile(file,shot.png());
                                test(!white && accentPixels>track.thumb,"Review rail paints provider thumb without a white strip");
                            };
                            // The offline smoke runner stops before scanning. Supply completed batches at that boundary.
                            namespace health=integrated::healthUI;
                            auto &configured=integrated::assist::prefs.configured;
                            bool savedKeyState=exchange(configured,true);
                            health::toggle();
                            health::activate(health::handoffAction);
                            configured=savedKeyState;
                            test(!health::open() && !inlineAI::book.run && !inlineAI::book.notice.empty(),
                                 "Generate handoff requests an offline preview");
                            inlineAI::book.notice.clear();
                            sampleRun=make_shared<inlineAI::Run>();
                            sampleRun->handoff=true;
                            for(int n=1;n<=26;++n)
                                sampleRun->batches.push_back({n,{},L"TURN "+to_wstring(n)+L"\r\nUSER\r\n"+
                                    tr(L"Check the market guide on mobile.",L"請核對市集導覽的手機版。")+L"\r\nASSISTANT\r\n"+
                                    tr(L"Keep the single column layout and preserve form entries.",L"採用單欄排版，返回修改時保留表單資料。")});
                            sampleRun->done=true;
                            inlineAI::book.run=sampleRun;
                            inlineAI::tick();
                            if(!inlineAI::sheet.tab && !inlineAI::showReviewResult()){
                                test(sampleRun->stage==inlineAI::Stage::Confirm && !sampleRun->sent,
                                     "Background review waits for preview without sending");
                                inlineAI::preview();
                            }
                            edit=inlineAI::sheet.edit;
                            test(edit && inlineAI::sheet.tab==inlineAI::inputTab && !sampleRun->online &&
                                 inlineAI::value(edit).find(L"TURN 26\r\n")!=W::npos,"Handoff preview contains all batches without sending");
                            checkRail(L"preview-scroll.png");
                            W sample;
                            for(int line=0;line<120;++line) sample+=L"Review line\r\n";
                            auto rail=layout();
                            SendMessageW(edit,WM_MOUSEWHEEL,MAKEWPARAM(0,-WHEEL_DELTA),0);
                            test(rail.limit>0 && layout().first==3 && layout().top>rail.top,"Preview wheel moves the glass thumb");
                            int down=layout().top+2;
                            SendMessageW(edit,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(rail.x+2,down));
                            SendMessageW(edit,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(rail.x+2,rail.height));
                            SendMessageW(edit,WM_LBUTTONUP,0,MAKELPARAM(rail.x+2,rail.height));
                            test(layout().first==rail.limit && GetCapture()!=edit,"Preview thumb drags to end and releases");
                            inlineAI::sheetAction(inlineAI::changeModel);
                            test(inlineAI::choice==1 && sampleRun->modelIndex==1 && inlineAI::sheet.bytes>0,"Preview switches to mini without sending");
                            inlineAI::sheetAction(inlineAI::changeModel);
                            inlineAI::leave();
                            test(!inlineAI::sheet.edit && !inlineAI::book.run && !inlineAI::choice,"Review back restores navigator without sending");
                            for(int tab:{inlineAI::handoffTab,inlineAI::decisionTab}){
                                if(!inlineAI::beginSheet(tab)){test(false,"Open multiline review field");break;}
                                edit=inlineAI::sheet.edit;
                                inlineAI::sheetText(L"冬日小巷市集｜活動網站\r\n\r\n"
                                    L"已定案\r\n手機版採單欄排版，返回修改時保留資料。\r\n\r\n"
                                    L"下一步\r\n核對報名確認信與集合路線。\r\n\r\n"+sample);
                                checkRail(tab==inlineAI::handoffTab?L"handoff-scroll.png":L"decision-scroll.png");
                                SendMessageW(reader,WM_MOUSEWHEEL,MAKEWPARAM(0,-WHEEL_DELTA),0);
                                test(layout().first==3,"Reader forwards wheel to review field");
                                inlineAI::leave();
                            }
                            integrated::navigator::show(false);
                            auto &find=integrated::search::state;
                            SendMessageW(reader,WM_KEYDOWN,VK_F3,0);
                            test(find.open && find.edit && IsWindowVisible(find.edit),"Find opens a native text field");
                            if(find.edit) {
                                SetWindowTextW(find.edit,L"report");
                                test(find.matches.size()>=2 && find.current==0,"Find receives typed changes");
                                SendMessageW(find.edit,WM_KEYDOWN,VK_RETURN,0);
                                test(find.current==1,"Enter selects next match");
                                SendMessageW(find.edit,WM_IME_STARTCOMPOSITION,0,0);
                                SendMessageW(find.edit,WM_KEYDOWN,VK_RETURN,0);
                                test(find.current==1,"IME composition does not advance the search");
                                SendMessageW(find.edit,WM_IME_ENDCOMPOSITION,0,0);
                                namespace directory=integrated::navigator;
                                directory::show(true);
                                test(directory::state.open && !IsWindowVisible(find.edit),"Navigator hides search editor");
                                SendMessageW(reader,WM_KEYDOWN,VK_HOME,0);
                                SendMessageW(reader,WM_KEYDOWN,VK_RETURN,0);
                                test(directory::canReturn() && !find.open,"Navigator opens an earlier prompt");
                                directory::goBack();
                                test(find.open && find.query==L"report" && find.current==1 && IsWindowVisible(find.edit),
                                     "Navigator restores search query and selected match");
                                SetWindowTextW(find.edit,L"找不到這個字串");
                                test(find.matches.empty() && !find.query.empty(),"Find clears stale matches on Unicode input");
                            }
                            SendMessageW(reader,WM_KEYDOWN,VK_ESCAPE,0);
                            test(!find.open && !find.edit && find.query.empty() && !integrated::closing,
                                 "Escape dismisses search before the reader");
                        }
                        integrated::close();
                        SendMessageW(p->body,WM_RBUTTONUP,0,0);
                        test(petMenu::window && IsWindowVisible(petMenu::window) && tokenbar::view.popup,
                             "Right click opens glass menu");
                        SendMessageW(petMenu::window,WM_KEYDOWN,VK_DOWN,0);
                        test(petMenu::state.keyboard && petMenu::state.hot==0,"Keyboard focuses put away");
                        SendMessageW(petMenu::window,WM_KEYDOWN,VK_ESCAPE,0);
                        test(!petMenu::window && !tokenbar::view.popup && !p->exitAt,"Escape keeps companion");
                        SendMessageW(p->body,WM_RBUTTONUP,0,0);
                        SendMessageW(petMenu::window,WM_LBUTTONDOWN,0,MAKELPARAM(-4,-4));
                        test(!petMenu::window && !p->exitAt,"Outside click cancels menu");
                        SendMessageW(p->body,WM_RBUTTONUP,0,0);
                        auto menuPoint=MAKELPARAM(int(34*petMenu::state.scale),int(23*petMenu::state.scale));
                        SendMessageW(petMenu::window,WM_MOUSEMOVE,0,menuPoint);
                        test(petMenu::state.hot==0,"Pointer highlights put away");
                        SendMessageW(petMenu::window,WM_LBUTTONDOWN,MK_LBUTTON,menuPoint);
                        SendMessageW(petMenu::window,WM_LBUTTONUP,0,menuPoint);
                        test(!petMenu::window && !tokenbar::view.popup,"Menu closes on selection");
                        test(p->exitAt && (GetClassLongPtrW(p->body, GCL_STYLE) & CS_DBLCLKS),
                             "Put away recalls sleeper without navigation");
                        moveDial(0, 0.f);
                        pets::frame(*p, p->exitAt + 1370);
                        RECT landed{};
                        test(p->returnKey == key && !v.expanded && GetWindowRect(p->body, &landed) &&
                                 abs(landed.left + p->px(122) - target.x) <= 1 &&
                                 abs(landed.top + p->px(246) - p->px(53) - target.y) <= 1,
                             "Return spark lands on the card even after the detail pane collapses");
                        pets::frame(*p, p->exitAt + 1660);
                        test(p->expired, "Return sparkle retires the pet");
                    }
                    pets::pool.clear();
                    moveDial(1, 31);
                }
                auto lowerWheel = MAKELPARAM(v.origin.x + lround(38 * v.dpi),
                                            v.origin.y + lround((v.railY + (fixedTrack.top + 24) * v.railScale) * v.dpi));
                const auto returnId = pins::store.items.front().key.substr(6);
                activity({0, Begin, "return-test", {}, returnId});
                activity({0, Done, "return-test", {}, returnId, L"OK", 200, 300});
                pets::notes();
                auto returning = pets::findId("return-test");
                if (returning && returning->card) {
                    SendMessageW(returning->card, WM_MOUSEMOVE, 0, MAKELPARAM(returning->px(219), returning->px(21)));
                    pets::notes();
                    test(returning->readingCard && returning->overClose && !returning->dirty,
                         "Glass result hover updates the close affordance");
                    SendMessageW(returning->card, WM_MOUSELEAVE, 0, 0);
                    pets::notes();
                    test(!returning->readingCard && !returning->overClose && !returning->exitAt,
                         "Leaving restores the glass without dismissing the pet");
                    auto completedKey = pins::store.items.front().key;
                    moveRow(0);
                    test(v.dwell.turn == "return-test" && v.pulseMs, "Completed card arms read timer");
                    moveDial(0, 0.f);
                    test(v.dwell.turn.empty() && pins::store.pendingTurn(completedKey) == "return-test",
                         "Moving to quota cancels dwell without acknowledging");
                    moveRow(0);
                    auto detail = MAKELPARAM(lround(95 * v.zoom * v.dpi),
                                             lround((v.detailY + 106 * v.zoom) * v.dpi));
                    const LL since = v.dwell.since;
                    SendMessageW(bar, WM_MOUSEMOVE, 0, detail);
                    tokenbar::readAt(detail, since + 1999);
                    test(pins::store.pendingTurn(completedKey) == "return-test", "Quick preview is still unread");
                    tokenbar::readAt(detail, since + 2000);
                    tokenbar::refresh();
                    test(pins::store.pendingTurn(completedKey).empty() && !v.pulseMs &&
                             !returning->exitAt && returning->sleeping() && !IsWindowVisible(returning->card),
                         "Reading details sleeps the same pet and stops pulse");
                    moveDial(1, 31);
                    auto close = MAKELPARAM(returning->px(219), returning->px(21));
                    SendMessageW(returning->card, WM_LBUTTONDOWN, MK_LBUTTON, close);
                    activity({0, Begin, "return-next", {}, returnId});
                    SendMessageW(returning->card, WM_LBUTTONUP, 0, close);
                    test(pets::findId("return-next") == returning && !returning->exitAt && !returning->finished &&
                             returning->guide && !returning->hello && !returning->sleeping(),
                         "Reading then prompting wakes the same pet and ignores a stale close gesture");
                    activity({0, Done, "return-next", {}, returnId, L"OK", 210, 320});
                    pets::notes();
                    test(pins::store.pendingTurn(completedKey) == "return-next", "Next turn has its own reminder");
                    SendMessageW(returning->card, WM_LBUTTONDOWN, MK_LBUTTON, close);
                    SendMessageW(returning->card, WM_LBUTTONUP, 0, close);
                    test(pins::store.pendingTurn(completedKey).empty() && !returning->exitAt &&
                             returning->sleeping() && !IsWindowVisible(returning->card) && !returning->nextAlarm,
                         "X acknowledges the result and sleeps without a return flight");
                    for (auto msg : {WM_LBUTTONDOWN, WM_LBUTTONUP, WM_LBUTTONDBLCLK, WM_LBUTTONUP})
                        SendMessageW(returning->body, msg, 0, 0);
                    integrated::close();
                    integrated::dismiss(returning->e.id, returning->generation);
                    pets::frame(*returning, returning->exitAt + 900);
                }
                test(returning && returning->exitAt && returning->returnKey == pins::store.items.front().key,
                     "Dismissed pet targets its visible card");
                SendMessageW(bar, WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA), lowerWheel);
                if (returning)
                    pets::frame(*returning, returning->exitAt + 1000);
                test(returning && returning->returnKey.empty() && returning->redirected > 0,
                     "Scrolling the receiving card out of view redirects flight to the tray");
                pets::pool.clear();
                test(v.offset == 1 && tokenbar::Scrollbar{}.top == fixedTrack.top, "Quotas stay fixed while scrolling");
                POINT hiddenCard{};
                test(!tokenbar::cardCenter(pins::store.items[0].key, hiddenCard),
                     "Off-screen pin cannot receive a companion");
                SendMessageW(bar, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), lowerWheel);
                moveDial(0, 0.f);
                press(manager::option(ui::BarQuota));
                test(!pref.barQuota && tokenbar::Scrollbar{}.top == topBefore && !IsWindowVisible(tip),
                     "Hiding quotas restores rail space and dismisses its tip");
                tokenbar::Scrollbar track;
                auto scrollPoint = [&](float y) { return MAKELPARAM(lround(73 * v.dpi), lround(y * v.dpi)); };
                SendMessageW(bar, WM_LBUTTONDOWN, MK_LBUTTON, scrollPoint(track.position + 6));
                auto bottom = scrollPoint(track.top + track.height - track.thumb + 6);
                SendMessageW(bar, WM_MOUSEMOVE, MK_LBUTTON, bottom);
                SendMessageW(bar, WM_LBUTTONUP, 0, bottom);
                test(v.offset == track.limit, "Dragging the glass scrollbar reaches the last row");
                pins::store = {};
                const S mock = "codex:10000000-0000-0000-0000-000000000001";
                pins::store.add(mock);
                tokenbar::refresh();
                auto barPoint = [](int x, int y) {
                    return MAKELPARAM(lround(x * tokenbar::view.dpi), lround(y * tokenbar::view.dpi));
                };
                SendMessageW(bar, WM_MOUSEMOVE, 0, barPoint(38, 88));
                RECT details{};
                test(tokenbar::view.expanded && GetWindowRect(bar, &details) && details.right == railRect.right &&
                         details.left < railRect.left && tokenbar::view.selected == mock,
                     "Hover expands left");
                auto lockAt = barPoint(lround(257 * tokenbar::view.zoom),
                                       lround(tokenbar::view.detailY + 35 * tokenbar::view.zoom));
                SendMessageW(bar, WM_LBUTTONDOWN, 0, lockAt);
                SendMessageW(bar, WM_LBUTTONUP, 0, lockAt);
                SendMessageW(bar, WM_TIMER, tokenbar::Leave, 0);
                test(pins::store.locked && tokenbar::view.expanded, "Lock keeps details visible");
                press(manager::option(ui::BarQuota));
                moveDial(1, tokenbar::quotaRadius);
                test(IsWindowVisible(tip) && v.expanded && pins::store.locked && v.selected == mock,
                     "Quota hover preserves locked details");
                SendMessageW(bar, WM_MOUSELEAVE, 0, 0);
                test(!IsWindowVisible(tip) && v.expanded && v.selected == mock, "Leaving tip preserves locked details");
                press(manager::option(ui::BarQuota));
                press(manager::TabGeneral);
                press(manager::aiPage::enter);
                UpdateWindow(center);
                test(manager::aiPage::visible && IsWindowVisible(manager::aiPage::edit) && (GetWindowLongW(manager::aiPage::edit,GWL_STYLE)&ES_PASSWORD),"General has masked API key field");
                press(manager::aiPage::automatic);
                press(manager::aiPage::saveKey);
                test(!manager::aiPage::message.empty() && !integrated::assist::prefs.automatic,"Auto review requires key");
                press(manager::aiPage::back);
                ui::act(ui::BarSettings);
                test(manager::window == center && manager::current == manager::Section::Bar &&
                         !IsWindowVisible(panel),
                     "Direct token bar shortcut uses the same settings window");
                press(manager::option(ui::LiveFirst));
                test(pins::store.liveFirst, "Promote new live cards from pinned conversation settings");
                press(manager::option(ui::LiveFirst));
                test(!pins::store.liveFirst && pins::store.promoted.empty(), "Restore source pin order");
                press(manager::option(ui::Tint));
                test(pins::store.contrast, "Glass tint control");
                press(manager::option(ui::Tint));
                press(manager::option(ui::BarLock));
                test(!pins::store.locked && !tokenbar::view.expanded, "Unlock in settings");
                {
                    RECT initial{}, taller{}, resized{}, tab{}, restored{};
                    GetWindowRect(bar, &initial);
                    SendMessageW(bar, WM_LBUTTONDOWN, MK_LBUTTON, barPoint(38, 168));
                    SendMessageW(bar, WM_MOUSEMOVE, MK_LBUTTON, barPoint(38, 208));
                    SendMessageW(bar, WM_LBUTTONUP, 0, barPoint(38, 208));
                    test(GetWindowRect(bar, &taller) && abs(taller.top - initial.top) <= 1 &&
                             taller.bottom > initial.bottom && pins::store.height == 212,
                         "Bottom edge extends a single-pin rail without moving its top");
                    SendMessageW(bar, WM_LBUTTONDOWN, MK_LBUTTON, barPoint(38, 3));
                    SendMessageW(bar, WM_MOUSEMOVE, MK_LBUTTON, barPoint(38, -21));
                    SendMessageW(bar, WM_LBUTTONUP, 0, barPoint(38, 3));
                    test(GetWindowRect(bar, &resized) && resized.bottom == taller.bottom && resized.top < taller.top &&
                             pins::store.height == 236 && pins::store.detailScale == 100,
                         "Top edge resizes upward independently of detail scale");
                    press(manager::option(ui::BarLock));
                    press(manager::option(ui::BarAutoHide));
                    test(pref.barAutoHide && v.hidden() && GetWindowRect(bar, &tab) && tab.right == work.right &&
                             tab.right - tab.left == lround(10 * v.dpi) && tab.bottom - tab.top == lround(200 * v.dpi) &&
                             abs((tab.top - resized.top) - (resized.bottom - tab.bottom)) <= 1 &&
                             !tokenbar::cardCenter(mock, hiddenCard),
                         "Auto-hide centers the glass tab on the resized rail independently of locked details");
                    SendMessageW(bar, WM_MOUSEMOVE, 0, barPoint(5, 100));
                    test(!v.hidden() && v.expanded && v.selected == mock && v.railHeight() == 236 &&
                             tokenbar::cardCenter(mock, hiddenCard),
                         "Tab hover restores the custom rail and locked detail");
                    auto grip = barPoint(lround(v.railX + 38), lround(v.railY + 3));
                    SendMessageW(bar, WM_LBUTTONDOWN, MK_LBUTTON, grip);
                    tokenbar::leaveTimer(bar, {work.left, work.top});
                    test(GetCapture() == bar && v.down.action == tokenbar::ResizeTop && !v.hidden(),
                         "Auto-hide waits for the resize grip to be released");
                    SendMessageW(bar, WM_LBUTTONUP, 0, grip);
                    SendMessageW(bar, WM_MOUSELEAVE, 0, 0);
                    test(!v.hidden(), "Moving off the rail allows a brief return");
                    tokenbar::leaveTimer(bar, {work.left, work.top});
                    test(v.hidden() && !v.expanded && pins::store.locked, "Auto-hide preserves the detail lock");
                    press(manager::option(ui::BarLock));
                    press(manager::option(ui::BarAutoHide));
                    test(!pref.barAutoHide && GetWindowRect(bar, &restored) && EqualRect(&restored, &resized),
                         "Disabling auto-hide restores the resized window");
                    SendMessageW(bar, WM_LBUTTONDBLCLK, MK_LBUTTON, barPoint(38, 232));
                    SendMessageW(bar, WM_LBUTTONUP, 0, barPoint(38, 232));
                    test(!pins::store.height && v.railHeight() == 172, "Double-clicking an edge restores automatic height");
                }
                press(manager::option(ui::BarEnable));
                test(!pref.tokenBar && !IsWindow(bar) && !IsWindow(tip) && !tokenbar::quotaTip::handle,
                     "Token bar teardown also destroys its owned tip");
                pins::store = {};
                press(manager::TabModules);
                UpdateWindow(center);
                test(center && manager::window == center && manager::current == manager::Section::Modules,
                     "Companion manager shares settings window");
                test(center && IsWindowVisible(center), "Companion center visible");
                if (center) {
                    saveFile(L"center.png", manager::screen.png());
                    if (manager::selected && !packs::library.entries.at(manager::id).builtin()) {
                        // Send a real shell drop payload for an already installed demo file.
                        auto &v = packs::library.entries.at(manager::id).versions.front();
                        auto path = fs::absolute(L"drop.aimon-pet");
                        auto data = packs::library.files(v);
                        test(saveFile(path, packs::zip(data)), "Export installed demo");
                        W file = path.wstring();
                        auto memory = GlobalAlloc(GHND, sizeof(DROPFILES) + (file.size() + 2) * sizeof(wchar_t));
                        auto drop = (DROPFILES *)GlobalLock(memory);
                        if (drop) {
                            drop->pFiles = sizeof(DROPFILES);
                            drop->fWide = TRUE;
                            memcpy(drop + 1, file.data(), file.size() * sizeof(wchar_t));
                            GlobalUnlock(memory);
                            auto key = manager::id;
                            manager::selectId(packs::defaults[0]->id);
                            SendMessageW(center, WM_DROPFILES, (WPARAM)memory, 0);
                            test(manager::id == key && packs::library.entries.at(key).versions.size() == 1,
                                 "Drop selects existing pack without duplication");
                        } else
                            test(false, "Shell drop memory");
                    }
                    press(manager::Star);
                    press(manager::Favorites);
                    test(manager::favorites && manager::listing.size() == 1, "Favorite filter");
                    press(manager::All);
                    if (manager::selected && manager::selected->mirror) {
                        press(manager::Flip);
                        test(manager::left, "Mirror preview");
                    } else {
                        test(manager::selected &&
                                 none_of(manager::buttons.begin(), manager::buttons.end(),
                                         [](const auto &btn) { return btn.code == manager::Flip; }),
                             "Non-mirrorable pack disables mirror preview");
                    }
                    press(manager::Next);
                    test(manager::action == 2, "Change preview action");
                    auto selectedId = manager::id;
                    auto hitFrame = [&](int x, int y) {
                        POINT at{x, y};
                        ClientToScreen(center, &at);
                        return SendMessageW(center, WM_NCHITTEST, 0, MAKELPARAM(at.x, at.y));
                    };
                    RECT client{}, outer{};
                    GetClientRect(center, &client);
                    GetWindowRect(center, &outer);
                    test(!(GetWindowLongPtrW(center, GWL_STYLE) & WS_CAPTION) &&
                             client.right == outer.right - outer.left && client.bottom == outer.bottom - outer.top,
                         "Settings has a single custom frame");
                    auto shape = CreateRectRgn(0, 0, 0, 0);
                    bool corners = shape && GetWindowRgn(center, shape) == COMPLEXREGION;
                    int inset = lround(10 * manager::zoom);
                    for (int x : {inset, int(client.right) - inset})
                        for (int y : {inset, int(client.bottom) - inset}) {
                            auto expected = y == inset ? (x == inset ? HTTOPLEFT : HTTOPRIGHT)
                                                       : (x == inset ? HTBOTTOMLEFT : HTBOTTOMRIGHT);
                            corners &= PtInRegion(shape, x, y) && hitFrame(x, y) == expected;
                        }
                    if (shape)
                        DeleteObject(shape);
                    test(corners, "All four resize grips are inside the rounded window");
                    int closeX = client.right - lround(37 * manager::zoom), rowY = lround(32 * manager::zoom);
                    test(hitFrame(lround(30 * manager::zoom), rowY) == HTCAPTION &&
                             hitFrame(closeX, rowY) == HTCLIENT,
                         "Draggable mark and clickable X");
                    int resets = 0;
                    auto monitorFrame = +[](HWND w, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR data) -> LRESULT {
                        if (m == WM_STYLECHANGED && int(wp) == GWL_EXSTYLE) {
                            auto *style = reinterpret_cast<STYLESTRUCT *>(lp);
                            if ((style->styleNew ^ style->styleOld) & WS_EX_LAYERED)
                                ++*reinterpret_cast<int *>(data);
                        }
                        return DefSubclassProc(w, m, wp, lp);
                    };
                    bool watching = SetWindowSubclass(center, monitorFrame, 1, DWORD_PTR(&resets));
                    press(manager::TabCreate);
                    auto page = creator::page;
                    test(page && creator::active() && GetParent(page) == center &&
                             GetAncestor(page, GA_ROOT) == center && manager::current == manager::Section::Create,
                         "Creator shares the same frame");
                    if (page) {
                        BYTE a = 0;
                        DWORD flags = 0;
                        test(!manager::fallback && !GetLayeredWindowAttributes(center, nullptr, &a, &flags) &&
                                 GetLayeredWindowAttributes(page, nullptr, &a, &flags) && (flags & LWA_ALPHA) &&
                                 a == manager::editorOpacity(),
                             "Native editor keeps readable text and live IME controls");
                        SetDlgItemTextW(page, 320, L"Draft pet");
                        test(hitFrame(closeX, rowY) == HTCLIENT &&
                                 manager::target(closeX / manager::zoom, 32) == manager::CloseSettings,
                             "Creator keeps the close button in place");
                        SendMessageW(center, WM_KEYDOWN, VK_F6, 0);
                        test(GetFocus() == center && manager::focus == manager::TabCreate,
                             "F6 focuses shared navigation");
                        SendMessageW(center, WM_KEYDOWN, VK_RETURN, 0);
                        test(GetFocus() == GetDlgItem(page, 320), "Enter focuses creator editor");
                        press(manager::Guide);
                        test(creator::guiding(), "Open guide in the shared frame");
                        press(manager::TabModules);
                        test(!creator::active() && manager::id == selectedId && manager::action == 2,
                             "Return preserves selection");
                        UpdateWindow(center);
                        SendMessageW(center, WM_TIMER, manager::animate, 0);
                        test(!manager::fallback && !GetUpdateRect(center, nullptr, FALSE),
                             "Module animation updates per pixel after leaving creator");
                        press(manager::TabCreate);
                        test(creator::active() && !creator::guiding() &&
                                 creator::compose(page).find(L"Draft pet") != W::npos &&
                                 IsWindowVisible(GetDlgItem(page, 320)),
                             "Reopen preserves draft and leaves guide");
                        SendMessageW(page, WM_COMMAND, IDCANCEL, 0);
                    }
                    RemoveWindowSubclass(center, monitorFrame, 1);
                    test(watching && !resets, "Opening, leaving and reopening creator never reset the glass frame");
                    press(manager::Stage, true);
                    test(!manager::lift.held && manager::lift.dropped, "Preview release");
                    press(manager::Candidate0);
                    press(manager::Mode0);
                    test(packs::library.shuffle[0] && packs::forTask(0)->id == manager::id, "Random favorites");
                    press(manager::Mode0);
                    press(manager::Star);
                }
                press(manager::TabGeneral);
                press(manager::option(ui::English));
                test(!zh(), "Language");
                test(pref.integratedChat, "Integrated chat enabled by default");
                press(manager::option(ui::IntegratedChat));
                test(!pref.integratedChat, "Integrated chat can be disabled");
                press(manager::option(ui::IntegratedChat));
                test(pref.integratedChat, "Integrated chat can be re-enabled");
                bool oldNavigation = pref.navigate;
                press(manager::option(ui::OpenConversation));
                test(pref.navigate != oldNavigation, "Navigation toggle");
                press(manager::option(ui::OpenConversation));
                press(manager::TabCreate);
                if (creator::active()) {
                    wchar_t title[64]{};
                    GetDlgItemTextW(creator::page, 311, title, 64);
                    test(W(title) == L"Copy prompt" &&
                             creator::compose(creator::page).find(L"Draft pet") != W::npos,
                         "Language switch localizes creator and retains draft");
                    press(manager::TabBar);
                    test(!creator::active() && manager::current == manager::Section::Bar,
                         "Switch directly from creator to token bar");
                    UpdateWindow(center);
                    test(!manager::fallback, "Return to glass after editing");
                    press(manager::TabCreate);
                }
                press(manager::CloseSettings);
                test(!manager::window && IsWindowVisible(panel) && !ui::dialog,
                     "X from creator returns to originating panel");
                click(425, 95);
                test(ui::which == 1, "Claude");
                auto checkAnchor = [&](float h) {
                    RECT frame{};
                    return GetWindowRect(panel, &frame) && frame.bottom == actual.bottom && frame.right == actual.right &&
                           frame.bottom - frame.top == lround(h * ui::scale);
                };
                auto detailsClick = [&](int x) {
                    // This is the same position on the desktop in either mode.
                    click(x, int(ui::panelHeight()) - 77);
                };
                test(checkAnchor(ui::compactHeight), "Settings returns to compact view");
                detailsClick(395);
                test(ui::details == ui::History && checkAnchor(ui::expandedHeight), "Open history above switches");
                detailsClick(135);
                test(ui::tasksVisible() && checkAnchor(ui::expandedHeight), "Switch directly to tasks");
                int oldOffset = ui::offset[ui::which];
                SendMessageW(panel, WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA), 0);
                test(ui::offset[ui::which] > oldOffset, "Scroll expanded tasks");
                detailsClick(135);
                test(ui::details == ui::None && checkAnchor(ui::compactHeight), "Second click folds tasks");
                auto savedOffset = ui::offset[ui::which];
                SendMessageW(panel, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), 0);
                test(ui::offset[ui::which] == savedOffset, "Compact view ignores wheel");
                SendMessageW(panel, WM_KEYDOWN, VK_RETURN, 0);
                test(ui::tasksVisible(), "Enter reopens focused tasks");
                SendMessageW(panel, WM_KEYDOWN, VK_RIGHT, 0);
                SendMessageW(panel, WM_KEYDOWN, VK_RIGHT, 0);
                test(ui::details == ui::History, "Arrow switches without folding");
                SendMessageW(panel, WM_KEYDOWN, VK_ESCAPE, 0);
                test(ui::details == ui::None && checkAnchor(ui::compactHeight), "Escape folds history");
                auto original = quotas[0];
                quotas[0] = {{}, epoch(), 1};
                ui::redraw();
                click(78, 166);
                test(ui::dialog == 2 && checkAnchor(ui::expandedHeight), "Setup help has room when compact");
                click(416, 466);
                test(!ui::dialog && checkAnchor(ui::compactHeight), "Return from setup to compact mode");
                quotas[0] = original;
                detailsClick(395);
                ShowWindow(panel, SW_HIDE);
                ui::show();
                test(ui::details == ui::None && checkAnchor(ui::compactHeight), "New tray visit folds details");
                ShowWindow(panel, SW_HIDE);
                ui::act(ui::BarSettings);
                auto shortcut = manager::window;
                test(shortcut && IsWindowVisible(shortcut) && manager::current == manager::Section::Bar &&
                         !IsWindowVisible(panel),
                     "Floating shortcut opens settings without a panel");
                if (shortcut) {
                    SendMessageW(shortcut, WM_KEYDOWN, VK_TAB, 0);
                    SendMessageW(shortcut, WM_KEYDOWN, VK_RIGHT, 0);
                    test(manager::focus == manager::TabBar && manager::current == manager::Section::Bar,
                         "Keyboard can select settings tabs");
                    SendMessageW(shortcut, WM_KEYDOWN, VK_ESCAPE, 0);
                    test(!manager::window && !IsWindowVisible(panel), "Close shortcut without reopening panel");
                }
            }
            // Start only after the settings checks. The smoke fixture advances
            // its demo by test steps so a slow paint cannot spawn a helper
            // in the middle of the two-window movement assertions.
            if (!step)
                sample(false);
            if (step <= 8)
                sampleTick((step + 1) * 400LL);
            auto companionWindows = [] {
                int count = 0;
                EnumThreadWindows(
                    GetCurrentThreadId(),
                    [](HWND w, LPARAM data) -> BOOL {
                        wchar_t name[64]{};
                        GetClassNameW(w, name, 64);
                        if (W(name) == pets::klass)
                            ++*reinterpret_cast<int *>(data);
                        return TRUE;
                    },
                    reinterpret_cast<LPARAM>(&count));
                return count;
            };
            if (step == 5) {
                auto p = pets::findId("sample-A");
                test(p && IsWindowVisible(p->body), "Body");
                if (p) {
                    SendMessageW(p->body, WM_MOUSEMOVE, 0, 0);
                    test(p->closed, "Eyes");
                    SendMessageW(p->body, WM_MOUSELEAVE, 0, 0);
                    test(!p->closed, "Leave");
                    HWND initial = p->body;
                    const int count = companionWindows();
                    const POINT target = p->at;
                    p->walk = ms();
                    p->origin = {target.x - p->px(80), target.y - p->px(12)};
                    bool stable = count == 2 && GetWindow(initial, GW_OWNER) == host &&
                                  (GetWindowLongPtrW(initial, GWL_EXSTYLE) & WS_EX_TOOLWINDOW);
                    for (int t = 0; t <= 820; t += 20) {
                        pets::frame(*p, p->walk + t);
                        RECT r{};
                        auto q = pets::between(p->origin, target, t / 820.f);
                        stable &= p->body == initial && !p->card && companionWindows() == count &&
                                  GetWindowRect(initial, &r) && r.left == q.x - p->px(122) &&
                                  r.top == q.y - p->px(246);
                    }
                    p->walk = p->last = 0;
                    test(stable, "42 movement frames reuse one owned window without cards");
                    const int job = p->job;
                    const int initialTone = audio.nextPickup;
                    SendMessageW(p->body, WM_LBUTTONDOWN, 0, 0);
                    int afterPickup = audio.nextPickup;
                    test(initialTone != afterPickup, "Tone on mouse down");
                    test(p->lift.pressed && !p->lift.held, "Press alone keeps normal click");
                    p->press.x -= 12;
                    SendMessageW(p->body, WM_MOUSEMOVE, MK_LBUTTON, 0);
                    pets::frame(*p, ms());
                    SendMessageW(p->body, WM_MOUSEMOVE, MK_LBUTTON, 0);
                    test(initialTone != afterPickup && afterPickup == audio.nextPickup, "One tone per drag");
                    test(p->lift.held && p->body == initial && companionWindows() == count, "Lift reuses body");
                    SendMessageW(p->body, WM_LBUTTONUP, 0, 0);
                    test(!p->lift.held && p->lift.landing(ms()) && p->job == job, "Release resumes same job");
                    LL impactAt = p->lift.dropped + pets::Lift::impact;
                    pets::frame(*p, impactAt - 1);
                    test(audio.nextPickup == afterPickup, "Silent until touchdown");
                    pets::frame(*p, impactAt);
                    int afterLanding = audio.nextPickup;
                    pets::frame(*p, impactAt + 32);
                    test(afterLanding != afterPickup && audio.nextPickup == afterLanding, "One tone at touchdown");
                    test(p->moved && !p->request && !p->hello && !p->exitAt, "Drag does not open a conversation");
                    SendMessageW(p->body, WM_LBUTTONDOWN, 0, 0);
                    int pressTone = audio.nextPickup;
                    p->lift.pressed -= 300;
                    pets::tick(ms());
                    test(pressTone != afterLanding && audio.nextPickup == pressTone,
                         "No extra tone on long press");
                    test(p->lift.held && !p->moved, "Long press lifts in place");
                    SendMessageW(p->body, WM_LBUTTONUP, 0, 0);
                    test(!p->lift.held && !p->request && !p->hello, "Long press suppresses click");
                    SendMessageW(p->body, WM_LBUTTONDOWN, 0, 0);
                    p->press.x -= 12;
                    SendMessageW(p->body, WM_MOUSEMOVE, MK_LBUTTON, 0);
                    ReleaseCapture();
                    test(!p->drag && !p->lift.held && !p->lift.pressed && !p->request,
                         "Capture loss releases pet");
                }
            }
            // Demo navigation is blocked in nav::open. Exercise actual click dispatch and
            // the asynchronous failure path without launching any external application.
            if (step == 8) {
                auto root = pets::findId("sample-A");
                auto mini = pets::findId("sample-child");
                test(root && mini, "Live parent and helper");
                test(root && mini && root->art == mini->art, "Shared pack for parent and mini");
                if (root && mini) {
                    integrated::open(*root);
                    test(!GetWindow(integrated::window,GW_CHILD),"Results window has no composer");
                    sampleProgress(false,L"Checking");
                    sampleProgress(false,L"Checking");
                    auto count=integrated::reply.trail.rows.size();
                    test(count && count==root->timeline.rows.size() && integrated::document.text.ends_with(L"Checking\n"),"Live narration and open-mid-task replay");
                    sampleProgress(false,W(1500,L'字'));
                    SendMessageW(integrated::window,WM_KEYDOWN,VK_HOME,0);
                    sampleProgress(false,L"Another update");
                    test(integrated::unread && integrated::offset==0 && integrated::reply.trail.rows.size()==count+2,"Manual scroll pauses auto follow");
                    integrated::animation=ms()-500; integrated::paint();
                    SendMessageW(integrated::window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(int((integrated::width-110)*integrated::dpi),int(115*integrated::dpi)));
                    for(int n=0;n<30;++n) SendMessageW(integrated::window,WM_TIMER,4,0);
                    test(!integrated::unread && integrated::following && integrated::limit>0 && integrated::offset==integrated::limit,"Jump to latest");
                    activity({0, Wait, "sample-A", {}, "demo-codex", L"Which format?"});
                    test(integrated::waiting && integrated::reply.body == L"Which format?", "Show live question");
                    activity({0, Work, "sample-A", {}, "demo-codex"});
                    test(!integrated::waiting && integrated::live && integrated::document.text.ends_with(L"Another update\n"),"Return to live status after question");
                    integrated::close();
                    root->e.target.kind = nav::Kind::Codex;
                    SendMessageW(mini->body, WM_LBUTTONDOWN, 0, 0);
                    test(!mini->lift.pressed, "Helper stays attached");
                    SendMessageW(mini->body, WM_LBUTTONUP, 0, 0);
                    test(!root->request && root->hello && mini->request == 0 && !root->exitAt,
                         "Helper routes to working parent");
                }
            }
            if (step == 9) {
                test(pets::pool.size() == 3, "Helper");
                KillTimer(host, 5);
                if(auto pet=pets::findId("sample-A")) {
                    integrated::open(*pet);
                    activity({0,Done,"sample-A",{},"demo-codex",L"OK",100,1200});
                    test(!integrated::live && !integrated::showTrail && integrated::document.text.find(L"Another update")==W::npos,"Completion collapses narration");
                    integrated::animation=ms()-500; integrated::paint();
                    SendMessageW(integrated::window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(int((integrated::width-110)*integrated::dpi),int(115*integrated::dpi)));
                    test(integrated::showTrail && integrated::document.text.find(L"Another update")!=W::npos,"Expand completed timeline");
                    integrated::close();
                }
                activity({1, Done, "sample-B", {}, {}, L"OK", 100, 1200});
            }
            if (step == 11) {
                pref.integratedChat = false;
                RECT r[2]{};
                for (int i = 0; i < 2; i++) {
                    auto p = pets::findId(i ? "sample-B" : "sample-A");
                    test(p && p->card && IsWindowVisible(p->card) && GetWindowRect(p->card, &r[i]), "Result");
                    if (p && p->card) {
                        auto area=tokenbar::reserve(workArea(p->at));
                        test(r[i].left>=area.left && r[i].top>=area.top && r[i].right<=area.right && r[i].bottom<=area.bottom,"Note stays within work area");
                        auto other=pets::findId(i?"sample-A":"sample-B");
                        if(other && other->card){
                            SendMessageW(p->card,WM_MOUSELEAVE,0,0);
                            SendMessageW(p->card,WM_MOUSEMOVE,0,MAKELPARAM(60,58));
                            bool above=true;
                            for(HWND z=GetWindow(p->card,GW_HWNDPREV);z;z=GetWindow(z,GW_HWNDPREV))if(z==other->card){above=false;break;}
                            test(above && p->readingCard,"Hover raises note over its sibling");
                        }
                        auto hit = i ? MAKELPARAM(p->px(219), p->px(21)) : MAKELPARAM(p->px(60), p->px(58));
                        SendMessageW(p->card, WM_LBUTTONDOWN, 0, hit);
                        test(!p->lift.pressed && !p->lift.held, "Card and close button cannot lift");
                        test(p->pressedClose == bool(i), "Close hit region");
                        SendMessageW(p->card, WM_LBUTTONUP, 0, hit);
                        if (i)
                            test(!p->exitAt && p->sleeping() && !p->request, "X sleeps without navigation");
                        else {
                            SendMessageW(p->card, WM_LBUTTONDOWN, 0, hit);
                            SendMessageW(p->card, WM_LBUTTONUP, 0, hit);
                            test(p->request == 1 && !p->exitAt, "Result dispatches only once on double click");
                        }
                    }
                }
            }
            if (step == 13) {
                pref.integratedChat = true;
                auto p = pets::findId("sample-A");
                test(p && !p->navigating && !p->exitAt && !p->notice.empty(), "Failed open keeps card");
                if (p) {
                    pets::receive(*p, nav::Result::Requested, true);
                    test(!p->exitAt && p->sleeping() && !IsWindowVisible(p->card) && IsWindowVisible(p->body),
                         "Accepted retry hides result and leaves sleeping body");
                }
                for (auto id : {"sample-A", "sample-B"}) {
                    auto pet = pets::findId(id);
                    if (!pet) continue;
                    auto requests = pet->request;
                    for (auto msg : {WM_LBUTTONDOWN, WM_LBUTTONUP, WM_LBUTTONDBLCLK, WM_LBUTTONUP})
                        SendMessageW(pet->body, msg, 0, 0);
                    SendMessageW(pet->body, WM_TIMER, 1, 0);
                    test(integrated::window && !pet->exitAt && integrated::turn == id, "Double click opens the right turn");
                    integrated::animation = ms()-500;
                    integrated::paint();
                    if (pet->e.who) {
                        test(!integrated::expanded,"Prompt hidden on conversation switch");
                        integrated::open(*p);
                        test(integrated::indexNow==0,"Reopen newest page");
                        integrated::close();
                    } else {
                        integrated::reply.body = W(2100, L'文');
                        integrated::prepare();
                        SendMessageW(integrated::window, WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA), 0);
                        test(integrated::offset > 0, "Integrated reply wheel scroll");
                        integrated::selectPage(1);
                        test(integrated::indexNow==1 && integrated::offset==0,"Open older task and reset scroll");
                        SendMessageW(integrated::window,WM_KEYDOWN,VK_RIGHT,0);
                        test(integrated::indexNow==0 && !integrated::expanded,"Keyboard returns to latest task");
                        auto promptPoint=MAKELPARAM(int(90*integrated::dpi),int(117*integrated::dpi));
                        SendMessageW(integrated::window,WM_LBUTTONDOWN,MK_LBUTTON,promptPoint);
                        test(integrated::expanded && integrated::document.text.starts_with(integrated::reply.prompt),"Reveal prompt on demand");
                        if(integrated::document.images.size()==2) {
                            integrated::scroll(integrated::photos[0].y);
                            float oldOffset=integrated::offset;
                            auto at=MAKELPARAM(int(140*integrated::dpi),int(202*integrated::dpi));
                            auto send=[&](UINT m,WPARAM a,LPARAM b){SendMessageW(integrated::window,m,a,b);};
                            send(WM_LBUTTONDOWN,MK_LBUTTON,at);send(WM_LBUTTONUP,0,at);
                            test(integrated::viewer.active(),"Image click opens viewer");
                            send(WM_KEYDOWN,VK_ADD,0);
                            test(integrated::viewer.zoom>1,"Image zoom shortcut");
                            send(WM_LBUTTONDOWN,MK_LBUTTON,at);
                            send(WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(int(190*integrated::dpi),int(202*integrated::dpi)));
                            send(WM_LBUTTONUP,0,at);
                            test(integrated::viewer.x>0,"Pan enlarged image");
                            send(WM_KEYDOWN,VK_RIGHT,0);
                            test(integrated::viewer.index==1 && integrated::viewer.zoom==1,"Next photo resets zoom");
                            send(WM_KEYDOWN,VK_ESCAPE,0);
                            test(!integrated::viewer.active() && integrated::offset==oldOffset && !integrated::closing,"Escape restores reading position");
                        } else test(false,"Demo images available");
                        {
                            auto w=integrated::window;
                            auto point=[](float x,float y){return MAKELPARAM(int(x*integrated::dpi),int(y*integrated::dpi));};
                            auto pin=point(integrated::pinX()+18,29);
                            auto topmost=[&]{return bool(GetWindowLongPtrW(w,GWL_EXSTYLE)&WS_EX_TOPMOST);};
                            bool initial=topmost();
                            test(initial==pref.resultPinned,"Result pin matches actual topmost style");
                            SendMessageW(w,WM_LBUTTONDOWN,0,pin);
                            test(topmost()!=initial && topmost()==pref.resultPinned,"Result pin switches window layer");
                            SendMessageW(w,WM_LBUTTONDOWN,0,pin);
                            test(topmost()==initial,"Result pin restored");
                            auto handle=point(integrated::width-14,integrated::height-14);
                            auto sizeBefore=integrated::surface.w;
                            SendMessageW(w,WM_LBUTTONDOWN,MK_LBUTTON,handle);
                            test(integrated::sizing.edges==10 && GetCapture()==w,"Grip starts diagonal resize");
                            integrated::sizing.latest.x-=88;
                            integrated::sizing.latest.y-=40;
                            integrated::sizing.dirty=true;
                            SendMessageW(w,WM_TIMER,3,0);
                            SendMessageW(w,WM_LBUTTONUP,0,handle);
                            RECT rectAfter{};GetWindowRect(w,&rectAfter);
                            test(rectAfter.right-rectAfter.left==sizeBefore-88 && !integrated::sizing.edges &&
                                 pref.resultWidth==int(round(integrated::width)),"Resize updates real bounds and preference");
                            test(integrated::expanded && integrated::document.images.size()==2,"Resize preserves expanded task and photos");
                            SendMessageW(w,WM_LBUTTONDBLCLK,MK_LBUTTON,point(82,30));
                            test(integrated::surface.w==sizeBefore,"Double-click header restores default size");
                        }
                        auto headerPoint=MAKELPARAM(52,21);
                        SendMessageW(integrated::window,WM_LBUTTONDOWN,MK_LBUTTON,headerPoint);
                        auto before=integrated::center;
                        integrated::dragStart.x-=30;
                        SendMessageW(integrated::window,WM_MOUSEMOVE,MK_LBUTTON,headerPoint);
                        SendMessageW(integrated::window,WM_LBUTTONUP,0,headerPoint);
                        test(!integrated::moving && integrated::center.x!=before.x,"Drag title bar moves the dialog");
                        test(!integrated::external,"Demo has no external navigation");
                        auto reader=integrated::window;
                        bool pinned=bool(GetWindowLongPtrW(reader,GWL_EXSTYLE)&WS_EX_TOPMOST);
                        auto oldIndex=integrated::indexNow;
                        auto scrollBefore=integrated::offset;
                        for(bool top:{true,false}){
                            SetWindowPos(reader,top?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
                            integrated::healthUI::toggle();
                            integrated::healthUI::activate(integrated::healthUI::handoffAction);
                            integrated::paint();
                            test(manager::window && IsWindowVisible(manager::aiPage::edit) && GetFocus()==manager::aiPage::edit &&
                                !IsWindowVisible(reader),"Set opens unobstructed focused key field across reader repaints");
                            if(manager::window)SendMessageW(manager::window,WM_CLOSE,0,0);
                            test(reader==integrated::window && IsWindowVisible(reader) && GetFocus()==reader &&
                                integrated::healthUI::open() && oldIndex==integrated::indexNow && scrollBefore==integrated::offset &&
                                bool(GetWindowLongPtrW(reader,GWL_EXSTYLE)&WS_EX_TOPMOST)==top,"Settings restores reader position, suggestions and pin state");
                            if(integrated::healthUI::open())integrated::healthUI::toggle();
                        }
                        SetWindowPos(reader,pinned?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
                    }
                    if (pet->e.who) integrated::dismiss(id, pet->generation);
                    test(!pet->pendingClick && pet->request == requests, "No delayed navigation");
                }
                if (p) integrated::dismiss(p->e.id, p->generation);
            }
            // Replay the Desktop thread_spawn shape, including copied parent
            // history, through the live parser and real layered pet windows.
            static logs::Reader rootLog, childLog;
            if (step == 18) {
                for (auto reader : {&rootLog, &childLog}) {
                    reader->live = true;
                    reader->emit = [](Event e) { activity(move(e)); };
                }
                S header =
                    R"({"type":"session_meta","payload":{"originator":"Codex Desktop","id":"parent","source":"desktop"}})";
                S start =
                    R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"root","root_turn_id":"root"}})";
                rootLog.line(header);
                rootLog.line(start);
                childLog.line(
                    R"({"type":"session_meta","payload":{"originator":"Codex Desktop","id":"helper","source":{"subagent":{"thread_spawn":{"parent_thread_id":"parent","depth":1}}}}})");
                childLog.line(header);
                childLog.line(start);
                childLog.line(
                    R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"agent","root_turn_id":"root","turn_attribution":{"parent_turn_id":"root","turn_trigger":"composer"}}})");
            }
            if (step == 22) {
                auto root = pets::findId("cx:root"), child = pets::findId("cx:agent");
                test(root && child && pets::pool.size() == 2 && !root->mini && child->mini &&
                         child->e.parent == root->e.id && child->art == root->art &&
                         IsWindowVisible(child->body) && IsWindowVisible(root->body),
                     "Codex thread_spawn shows one parent and one mini");
                childLog.line(
                    R"({"type":"event_msg","payload":{"type":"task_complete","turn_id":"agent","root_turn_id":"root"}})");
                test(root && !root->finished && child && child->exitAt && !child->card,
                     "Child completion retires only mini");
            }
            if (step == 26) {
                auto root = pets::findId("cx:root");
                test(root && pets::pool.size() == 1 && IsWindowVisible(root->body),
                     "Parent remains after mini exits");
                auto oldBar=pref.tokenBar;
                pref.tokenBar=true;
                const S session="01234567-0123-4567-8123-0123456789ab";
                const S key=pins::rawKey(0,session);
                pins::Item receiver{};
                receiver.key=key;
                receiver.sessions.insert(session);
                logs::Reader inbox;
                inbox.live=true;
                inbox.emit=[](Event e){activity(move(e));};
                inbox.line(R"({"type":"session_meta","payload":{"originator":"Codex Desktop","id":"01234567-0123-4567-8123-0123456789ab","source":"desktop"}})");
                inbox.line(R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"receive","root_turn_id":"root","turn_attribution":{"turn_trigger":"app_tool_send_message","parent_turn_id":"root","root_turn_id":"root"}}})");
                auto receiverPet=pets::findId("cx:receive");
                Event active{};
                test(receiverPet && !receiverPet->mini && receiverPet->pinKey()==key &&
                     pins::store.running(receiver,active) && active.id=="cx:receive",
                     "Handoff gives the receiving thread a main companion and Live state");
                rootLog.line(R"({"type":"event_msg","payload":{"type":"task_complete","turn_id":"root"}})");
                test(receiverPet && !receiverPet->exitAt && pins::store.running(receiver,active),
                     "Receiver stays live after sending thread finishes");
                inbox.line(R"({"type":"event_msg","payload":{"type":"task_complete","turn_id":"receive","root_turn_id":"root","last_agent_message":"OK"}})");
                test(receiverPet && receiverPet->finished && !pins::store.running(receiver,active),
                     "Receiver stops independently");
                if (receiverPet) receiverPet->leave();
                pref.tokenBar=oldBar;
                if (root)
                    root->leave();
            }
            if (step++ == 31) {
                test(pets::pool.empty() && companionWindows() == 0, "No leftover companion windows");
                log << (ok ? "PASS" : "FAIL") << endl;
                resultCode = ok && log.good() ? 0 : 1;
                DestroyWindow(host);
            }
            return 0;
        }
        if(a==12) {
            KillTimer(w,12);
            if(!demo && !testing) {
                ++logs::resumeGeneration;
                for(auto &retry:quotaRetry) retry={};
                pollData();
                if(pref.tokenBar){pins::fetch(0);pins::fetch(1);}
                PostMessageW(w,WM_DISPLAYCHANGE,0,0);
            }
            return 0;
        }
        if(a==13) {
            LL now=ms();
            for(int i=0;i<2;++i) if(quotaRetry[i].ready(now)) refresh(i);
            if(!quotaRetry[0].due && !quotaRetry[1].due) KillTimer(w,13);
            return 0;
        }
        if(a==11){manager::portal::checkUpdates();return 0;}
        if (a == 9) {
            pins::tick();
            tokenbar::tick();
            return 0;
        }
        if (a == 3 && pref.claudeStatusLine && statusLine::changed())
            refresh(1);
        if (a == 1)
            pollData();
        else if (a == 2)
            pets::tick(ms());
        else if (a == 3 && IsWindowVisible(panel)) {
            if (ui::tasksVisible())
                logs::scan();
            refreshPanel();
        } else if (a == 4 || a == 7) {
            KillTimer(host, 7);
            if (pref.autoCheck)
                updates::check(false);
        } else if (a == 5)
            sampleTick(ms() - sampleAt);
        else if (a == 6 && !installed)
            refreshTray();
        return 0;
    case WM_POWERBROADCAST:
        if(!demo && !testing && (a==PBT_APMRESUMEAUTOMATIC || a==PBT_APMRESUMESUSPEND))
            SetTimer(w,12,2000,nullptr);
        return TRUE;
    case WM_DPICHANGED:
    case WM_SETTINGCHANGE:
    case WM_DISPLAYCHANGE:
        if (installed)
            refreshTray();
        tokenbar::refresh();
        if(integrated::window) PostMessageW(integrated::window,WM_APP+98,0,0);
        pets::nextLayout=pets::nextCheck=0;
        if (panel && IsWindowVisible(panel)) {
            auto p = anchor();
            ui::layout(workArea(p), dpiAt(p));
            refreshPanel();
        }
        for (auto &o : pets::pool) {
            pets::bound(*o, o->at);
            o->dirty = true;
        }
        return 0;
    case WM_DESTROY:
        running = false;
        audio.stop();
        if (trayEnabled && !trayPreviewOnly) Shell_NotifyIconW(NIM_DELETE, &icon);
        trayEnabled = installed = false;
        if (icon.hIcon) DestroyIcon(icon.hIcon);
        icon.hIcon = nullptr;
        PostQuitMessage(resultCode);
        return 0;
    }
    return DefWindowProcW(w, m, a, b);
}
// GUI subsystem binaries need explicit output for both pipes and an
// interactive console. Command discovery must never start the tray host.
int usageHelp(int code) {
    static constexpr char help[] = "Usage: AIMonitor-win-x64.exe [command]\r\n"
                                   "  (no arguments)             Start or show the monitor\r\n"
                                   "  --help, -h, /?             Show this help and exit\r\n"
                                   "  --creator                  Open the companion creator\r\n"
                                   "  --preview-pack FILE        Preview a companion\r\n"
                                   "  --list-actions             List supported actions\r\n"
                                   "  --review-center           Open the private reviewer workspace\r\n"
                                   "  --demo-review             Practice with a temporary inbox\r\n"
                                   "  --demo-cloud              Practice private submission and review offline\r\n"
                                   "  --moderation-check        Exercise review decisions offline\r\n"
                                   "  --validate-revision DIR   Verify a local revision and print JSON\r\n"
                                   "  --demo-submission         Practice submitting with a temporary pack\r\n"
                                   "  --submission-check        Test private review ZIPs offline\r\n"
                                   "  --validate-submission ZIP  Inspect a pending ZIP and print JSON\r\n"
                                   "  --validate-pack PATH       Validate a folder or .aimon-pet\r\n"
                                   "  --missing-actions PATH     Report missing actions\r\n"
                                   "  --contact-sheet PATH       Render the contact sheet\r\n"
                                   "  --init-pack PNG --output FOLDER\r\n"
                                   "  --pack FOLDER --output FILE.aimon-pet\r\n"
                                   "  --demo | --demo-center     Optional: --pack FILE\r\n"
                                   "  --demo-gallery      Open Explore in a temporary session\r\n"
                                   "  --demo-community    Try sample community packs in memory\r\n"
                                   "  --demo-gallery-update     Try updating a temporary companion\r\n"
                                   "  --community-check  Test community browsing with offline fixtures\r\n"
                                   "  --gallery-check     Test public downloads in a temporary library\r\n"
                                   "  --self-test | --scan-check | --smoke-test [--pack FILE]\r\n";
    auto id = code ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE;
    HANDLE h = GetStdHandle(id);
    if (!h || h == INVALID_HANDLE_VALUE || GetFileType(h) == FILE_TYPE_UNKNOWN) {
        if (AttachConsole(ATTACH_PARENT_PROCESS))
            h = GetStdHandle(id);
    }
    DWORD written{};
    if (h && h != INVALID_HANDLE_VALUE) {
        if (code) {
            static constexpr char error[] = "Invalid command or arguments.\r\n";
            WriteFile(h, error, sizeof(error) - 1, &written, nullptr);
        }
        WriteFile(h, help, sizeof(help) - 1, &written, nullptr);
    }
    return code;
}
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argc = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv || argc < 1)
        return 2;
    unique_ptr<LPWSTR, decltype(&LocalFree)> release(argv, LocalFree);
    W op = argc > 1 ? argv[1] : L"";
    if (op == L"--help" || op == L"-h" || op == L"/?")
        return usageHelp(argc == 2 ? 0 : 2);
    DWORD restart = 0;
    if (op == L"--restart") {
        if (argc != 3)
            return usageHelp(2);
        W pid = argv[2];
        if (pid.empty() || pid.size() > 10 || pid.find_first_not_of(L"0123456789") != W::npos)
            return usageHelp(2);
        auto number = wcstoull(pid.c_str(), nullptr, 10);
        if (!number || number > MAXDWORD || number == GetCurrentProcessId())
            return usageHelp(2);
        restart = DWORD(number);
    }
    bool validate = op == L"--validate-revision" || op == L"--validate-submission" || op == L"--validate-pack" || op == L"--missing-actions" || op == L"--contact-sheet" ||
                    op == L"--list-actions" || op == L"--pack" || op == L"--init-pack";
    bool viewer = op == L"--preview-pack";
    bool creatorOnly = op == L"--creator";
    bool smoke = op == L"--smoke-test";
    bool submissionDemo = op == L"--demo-submission";
    bool reviewMode = op == L"--review-center" || op == L"--demo-review";
    bool cloudDemo = op == L"--demo-cloud";
    bool galleryDemo = cloudDemo || reviewMode || submissionDemo || op == L"--demo-gallery" || op == L"--demo-gallery-update" || op == L"--demo-community";
    if (galleryDemo && argc != 2)
        return usageHelp(2);
    bool centerDemo = op == L"--demo-center" || viewer || creatorOnly || galleryDemo;
    bool preview =
        viewer || (argv && argc == 4 && (op == L"--demo" || centerDemo || smoke) && W(argv[2]) == L"--pack");
    fs::path selectedPack, output;
    if (validate || viewer) {
        if (op == L"--pack" || op == L"--init-pack") {
            if (argc != 5 || W(argv[3]) != L"--output")
                return 2;
            output = argv[4];
        } else if (op == L"--validate-revision" && argc == 5 && W(argv[3]) == L"--against") {
            output = fs::absolute(argv[4]);
        } else if (argc != (op == L"--list-actions" ? 2 : 3))
            return 2;
        if (argc > 2)
            selectedPack = argv[2];
    } else if (preview)
        selectedPack = argv[3];
    if ((op == L"--demo" || op == L"--demo-center" || smoke) && argc != 2 && !preview)
        return 2;
    bool liveGallery = op == L"--gallery-check";
    bool checkCloud = op == L"--cloud-check" || op == L"--cloud-loopback-check";
    bool reviewCheck = op == L"--moderation-check";
    bool submissionCheck = op == L"--submission-check";
    bool communityCheck = op == L"--community-check";
    bool scan = op == L"--scan-check", self = op == L"--self-test" || liveGallery || communityCheck || submissionCheck || reviewCheck || checkCloud;
    if ((creatorOnly || scan || self) && argc != 2)
        return usageHelp(2);
    if (argc != 1 && !validate && !centerDemo && !smoke && op != L"--demo" && !scan && !self && !restart)
        return usageHelp(2);
    demo = centerDemo || op == L"--demo" || smoke;
    testing = validate || scan || self;
    // Review modes use the offline renderer, but never share activation.
    // Redirect a second launch only to the same kind of review desk.
    const wchar_t *hostName = op == L"--review-center" ? L"ReviewCenter" :
                              cloudDemo ? L"CloudPractice" : op == L"--demo-review" ? L"ReviewPractice" : demo ? L"Demo" : L"Native";
    const W mutexName = W(L"Local\\AiMonitorNative") + (demo ? hostName : L"");
    try {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        bool updateHandoff = false;
        if (restart) {
            Handle old(OpenProcess(SYNCHRONIZE, FALSE, restart));
            updateHandoff = updates::updaterParent(restart);
            if (old.h && WaitForSingleObject(old.h, 30000) != WAIT_OBJECT_0)
                return 2;
        }
        Handle lock;
        if (!testing && !viewer && !creatorOnly) {
            // Refuse to monitor if the mutex is inaccessible. A sandbox may
            // also have a private kernel namespace but share the desktop.
            lock.h = CreateMutexW(nullptr, FALSE, mutexName.c_str());
            DWORD err = GetLastError();
            HWND existing = FindWindowW(L"AiNative.Host", hostName);
            if (existing || (lock.h && err == ERROR_ALREADY_EXISTS)) {
                if (smoke)
                    return 4;
                if (existing)
                    PostMessageW(existing, TRAY, 1, WM_LBUTTONUP);
                return 0;
            }
            if (!lock.h)
                return 4;
        }
        verify(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
        initData(galleryDemo);
        if (scan)
            return checkScan();
        graphics();
        if (creatorOnly || viewer || op == L"--review-center") {
            auto appearance = loadJson(storage / L"panel-appearance.json");
            pref.light = flag(appearance, "Light", false);
            pref.alpha = clamp(int(val(appearance, "Opacity", 100)), 20, 100);
            pref.lang = clamp(int(val(appearance, "Language", 2)), 0, 2);
        }
        if (demo)
            packs::restore({});
        if (op == L"--validate-revision")
            return validateRevisionCli(selectedPack,output);
        if (checkCloud)
            return testCloud(op==L"--cloud-loopback-check");
        if (reviewCheck)
            return testModeration();
        if (op == L"--validate-submission")
            return validateSubmission(selectedPack);
        if (submissionCheck)
            return testSubmissions();
        if (validate)
            return creator::cli(op, selectedPack, output);
        if (preview)
            packs::preview(fs::absolute(selectedPack));
        if (communityCheck)
            return testCommunityGallery();
        if (liveGallery)
            return galleryCheck();
        if (testing)
            return selfTest();
        if (!demo)
            packs::restore();
        auto reg = [](const wchar_t *name, WNDPROC proc, UINT style = 0) {
            WNDCLASSW wc{};
            wc.style = style;
            wc.hInstance = inst;
            wc.lpfnWndProc = proc;
            wc.lpszClassName = name;
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.hIcon = LoadIconW(inst, MAKEINTRESOURCE(1));
            if (!RegisterClassW(&wc))
                throw runtime_error("RegisterClass");
        };
        reg(L"AiNative.Host", handler);
        reg(L"AiNative.Panel", ui::proc);
        reg(integrated::klass, integrated::proc,CS_DBLCLKS);
        reg(petMenu::klass, petMenu::proc);
        reg(tokenbar::railMenu::klass, tokenbar::railMenu::proc);
        reg(pets::klass, pets::proc, CS_DBLCLKS);
        reg(tokenbar::klass, tokenbar::proc, CS_DBLCLKS);
        reg(tokenbar::quotaTip::klass, tokenbar::quotaTip::proc);
        reg(manager::klass, manager::proc);
        host = CreateWindowExW(WS_EX_TOOLWINDOW, L"AiNative.Host", hostName, WS_POPUP, 0, 0, 0,
                               0, nullptr, nullptr, inst, nullptr);
        panel = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"AiNative.Panel", L"AI Monitor",
                                WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
        if (!host || !panel)
            return 3;
        if (demo)
            demoData();
        if (!galleryDemo) {
            trayPreviewOnly = smoke;
            trayEnabled = true;
            refreshTray();
            if (!trayPreviewOnly) SetTimer(host, 6, 5000, nullptr);
        }
        if (demo) {
            if (smoke) {
                resultCode = 1;
                pref.sound = false;
            }
            if (centerDemo) {
                ui::theme();
                ui::layout(workArea(cursor()), dpiAt(cursor()));
                manager::viewerOnly = viewer || creatorOnly || galleryDemo;
                if (reviewMode)
                    manager::review::start(op == L"--demo-review");
                else if (cloudDemo)
                    manager::portal::startDemo();
                else if (galleryDemo && !submissionDemo) {
                    gallery::browser.demoUpdate = op == L"--demo-gallery-update";
                    gallery::browser.demoCommunity = true;
                    gallery::browser.enter({}, gallery::browser.demoUpdate ? "org.aimonitor.luna" : "",
                                           false, op == L"--demo-community");
                }
                manager::open(creatorOnly ? manager::Section::Create : manager::Section::Modules);
                if (galleryDemo && !manager::window) {
                    manager::review::stop();
                    return 3;
                }
                if (reviewMode)
                    manager::review::update();
                if (cloudDemo && manager::window)
                    SetWindowTextW(manager::window,tr(L"AI Monitor · Offline practice",L"AI Monitor · 離線演練").c_str());
                if (submissionDemo)
                    manager::submit::example();
                if (viewer && manager::window) {
                    manager::reveal(packs::library.selected(packs::installed[0].empty() ? 1 : 0));
                    InvalidateRect(manager::window, nullptr, FALSE);
                }
            } else {
                ui::show();
                if (!smoke)
                    sample();
            }
            if (smoke)
                SetTimer(host, 8, 400, nullptr);
        } else {
            pins::store.restore();
            if (pref.tokenBar)
                tokenbar::configure();
            thread(logs::monitor).detach();
            thread(chat::monitor).detach();
            if (pref.claudeStatusLine)
                statusLine::install(); // An update may have changed the script.
            pollData();
            manager::portal::startup();
            SetTimer(host, 11, 60000, nullptr);
            SetTimer(host, 1, 300000, nullptr);
            SetTimer(host, 3, 15000, nullptr);
            SetTimer(host, 7, 18000, nullptr);
            SetTimer(host, 4, 86400000, nullptr);
            if (updateHandoff)
                updates::finishRestart();
        }
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (msg.message == WM_MOUSEWHEEL && integrated::window && !GetCapture() &&
                WindowFromPoint({GET_X_LPARAM(msg.lParam), GET_Y_LPARAM(msg.lParam)}) == integrated::window)
                msg.hwnd = integrated::window;
            // A non-activating bar may share a message queue with the focused panel.
            if (msg.message == WM_MOUSEWHEEL && tokenbar::window && msg.hwnd != tokenbar::window &&
                !GetCapture() &&
                WindowFromPoint({GET_X_LPARAM(msg.lParam), GET_Y_LPARAM(msg.lParam)}) == tokenbar::window)
                msg.hwnd = tokenbar::window;
            if (creator::active() && (msg.hwnd == creator::page || IsChild(creator::page, msg.hwnd))) {
                // Route navigation before the child dialog handles Tab inside the form.
                if (msg.message == WM_KEYDOWN &&
                    (msg.wParam == VK_F6 || (msg.wParam == VK_TAB && GetKeyState(VK_CONTROL) < 0))) {
                    SendMessageW(manager::window, msg.message, msg.wParam, msg.lParam);
                    continue;
                }
                if (IsDialogMessageW(creator::page, &msg))
                    continue;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        manager::review::stop();
        ExitProcess(int(msg.wParam));
    } catch (const exception &e) {
        manager::review::stop();
        if (validate)
            saveFile(L"pack-report.json",
                     J{{"valid", false}, {"error", e.what()}}.dump(2, 32, false, J::error_handler_t::replace));
        else if (testing || smoke)
            saveFile(L"error.log", e.what());
        else
            MessageBoxW(nullptr, wide(e.what()).c_str(), L"AI Monitor", MB_ICONERROR);
        return 1;
    }
}
