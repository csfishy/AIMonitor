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
#include "panel.hpp"
#include "input.hpp"
#include "companions.hpp"
#include "updates.hpp"
#include "creator.hpp"
#include "manager.hpp"
#include "creator_ui.hpp"
#include "test.hpp"
NOTIFYICONDATAW icon{sizeof(icon)};
UINT created = RegisterWindowMessageW(L"TaskbarCreated");
bool installed = false;
POINT anchor() {
    NOTIFYICONIDENTIFIER id{sizeof(id), host, 1};
    RECT r{};
    if (SUCCEEDED(Shell_NotifyIconGetRect(&id, &r)))
        return {(r.left + r.right) / 2, (r.top + r.bottom) / 2};
    auto area = workArea(cursor());
    return {area.right - 36, area.bottom - 1};
}
void refreshTray() {
    if (testing || !host)
        return;
    Surface img;
    img.begin(32, 32);
    W tip = demo ? L"AI Monitor · Demo" : L"AI Monitor";
    for (int j = 0; j < 2; j++) {
        auto &q = quotas[j];
        float y = 4 + 14.f * j;
        rect(2, y, 28, 10, 0, 0x878f9e);
        rect(4, y + 2, 24, 6, 0, 0x2a313e);
        auto &v = q.period[q.period[1].left >= 0];
        if (v.left > 0)
            rect(4, y + 2, max(2.f, round(24 * v.left / 100.f)), 6, 0, j ? 0xfa9d6b : 0x42d8b8);
        else if (!v.left) {
        } else
            for (int k = 0; k < 4; k++)
                rect(5 + k * 6.f, y + 4, 4, 2, 1, 0xc2c6cc);
        tip += L"\n" + ui::provider(j);
        for (int k = 0; k < 2; k++) {
            auto &l = q.period[k];
            tip += k ? tr(L"  W ", L"  週 ") : L" 5h ";
            tip += l.left < 0 ? L"—" : to_wstring(l.left) + L"%";
            if (l.reset > 0)
                tip += L" " + date(l.reset, k ? L"%m/%d %H:%M" : L"%H:%M");
        }
    }
    img.finish();
    BYTE mask[128]{};
    ICONINFO ii{TRUE, 0, 0, CreateBitmap(32, 32, 1, 1, mask), img.bmp};
    auto previous = icon.hIcon;
    icon.hIcon = CreateIconIndirect(&ii);
    DeleteObject(ii.hbmMask);
    icon.hWnd = host;
    icon.uID = 1;
    icon.uCallbackMessage = TRAY;
    icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    wcsncpy_s(icon.szTip, tip.c_str(), _TRUNCATE);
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
    if (IsWindowVisible(panel))
        logs::scan();
}
LL sampleAt = 0;
int sampleStep = 0;
void sample() {
    if (!pref.pets || sampleAt)
        return;
    sampleAt = ms();
    sampleStep = 0;
    activity({0, Begin, "sample-A", {}, "demo-codex"});
    SetTimer(host, 5, 200, nullptr);
}
void sampleTick() {
    LL t = ms() - sampleAt;
    if (!pref.pets) {
        KillTimer(host, 5);
        sampleAt = 0;
        return;
    }
    if (t > 1400 && sampleStep == 0) {
        activity({1, Begin, "sample-B", {}, "demo-claude"});
        sampleStep++;
    }
    if (t > 3000 && sampleStep == 1) {
        activity({0, Begin, "sample-child", "sample-A"});
        sampleStep++;
    }
    if (t > 5000 && sampleStep == 2) {
        activity({1, Guide, "sample-B"});
        sampleStep++;
    }
    if (t > 7500 && sampleStep == 3) {
        activity({0, Done, "sample-child", "sample-A", {}, {}, 1400});
        sampleStep++;
    }
    if (t > 9400 && sampleStep == 4) {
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
                manager::open();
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
                test(installed && IsWindowVisible(panel), "Tray and panel");
                RECT actual{};
                auto point = anchor();
                auto work = workArea(point);
                long margin = lround(8 * dpiAt(point));
                test(GetWindowRect(panel, &actual) && work.right - actual.right == margin &&
                         work.bottom - actual.bottom == margin,
                     "Panel bottom-right margins");
                click(521, 29);
                test(ui::dialog == 1, "Settings");
                click(345, 94);
                auto center = manager::window;
                test(center && IsWindow(center), "Companion center created");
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
                    auto press = [&](int code, bool drag = false) {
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
                    BoxF launch{};
                    for (auto &btn : manager::buttons)
                        if (btn.code == manager::CreatePack)
                            launch = btn.area;
                    press(manager::CreatePack);
                    auto page = creator::page;
                    test(page && creator::active() && GetParent(page) == center &&
                             GetAncestor(page, GA_ROOT) == center,
                         "Creator inside center");
                    if (page) {
                        SetDlgItemTextW(page, 320, L"Draft pet");
                        RECT back{};
                        GetWindowRect(GetDlgItem(page, 317), &back);
                        MapWindowPoints(nullptr, center, reinterpret_cast<POINT *>(&back), 2);
                        test(abs(launch.left * manager::zoom - back.left) < 1 &&
                                 abs(launch.top * manager::zoom - back.top) < 1 &&
                                 abs(launch.right * manager::zoom - back.right) < 1 &&
                                 abs(launch.bottom * manager::zoom - back.bottom) < 1,
                             "Round-trip button alignment");
                        SendDlgItemMessageW(page, 317, BM_CLICK, 0, 0);
                        test(!creator::active() && manager::id == selectedId && manager::action == 2,
                             "Return preserves selection");
                        press(manager::CreatePack);
                        test(creator::active() && creator::compose(page).find(L"Draft pet") != W::npos,
                             "Reopen preserves draft");
                        SendMessageW(page, WM_COMMAND, IDCANCEL, 0);
                    }
                    press(manager::Stage, true);
                    test(!manager::lift.held && manager::lift.dropped, "Preview release");
                    press(manager::Candidate0);
                    press(manager::Mode0);
                    test(packs::library.shuffle[0] && packs::forTask(0)->id == manager::id, "Random favorites");
                    press(manager::Mode0);
                    press(manager::Star);
                }
                SendMessageW(manager::window, WM_CLOSE, 0, 0);
                test(ui::dialog == 1, "Back from packs");
                click(325, 160);
                test(!zh(), "Language");
                bool oldNavigation = pref.navigate;
                click(433, 359);
                test(pref.navigate != oldNavigation, "Navigation toggle");
                click(433, 359);
                click(409, 484);
                click(425, 95);
                test(ui::which == 1, "Claude");
                click(145, 223);
                test(ui::history, "History");
                click(43, 223);
                test(!ui::history, "Tasks");
                ShowWindow(panel, SW_HIDE);
            }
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
                    root->e.target.kind = nav::Kind::Codex;
                    SendMessageW(mini->body, WM_LBUTTONDOWN, 0, 0);
                    test(!mini->lift.pressed, "Helper stays attached");
                    SendMessageW(mini->body, WM_LBUTTONUP, 0, 0);
                    test(root->request == 1 && mini->request == 0 && !root->exitAt,
                         "Helper routes to working parent");
                }
            }
            if (step == 9) {
                test(pets::pool.size() == 3, "Helper");
                KillTimer(host, 5);
                activity({0, Done, "sample-A", {}, {}, L"OK", 100, 1200});
                activity({1, Done, "sample-B", {}, {}, L"OK", 100, 1200});
            }
            if (step == 11) {
                RECT r[2]{};
                for (int i = 0; i < 2; i++) {
                    auto p = pets::findId(i ? "sample-B" : "sample-A");
                    test(p && p->card && IsWindowVisible(p->card) && GetWindowRect(p->card, &r[i]), "Result");
                    if (p && p->card) {
                        auto hit = i ? MAKELPARAM(p->px(219), p->px(21)) : MAKELPARAM(p->px(60), p->px(58));
                        SendMessageW(p->card, WM_LBUTTONDOWN, 0, hit);
                        test(!p->lift.pressed && !p->lift.held, "Card and close button cannot lift");
                        test(p->pressedClose == bool(i), "Close hit region");
                        SendMessageW(p->card, WM_LBUTTONUP, 0, hit);
                        if (i)
                            test(p->exitAt > 0 && !p->request, "X dismisses without navigation");
                        else {
                            SendMessageW(p->card, WM_LBUTTONDOWN, 0, hit);
                            SendMessageW(p->card, WM_LBUTTONUP, 0, hit);
                            test(p->request == 2 && !p->exitAt, "Result dispatches only once on double click");
                        }
                    }
                }
                test(!intersects(r[0], r[1]), "Layout");
            }
            if (step == 13) {
                auto p = pets::findId("sample-A");
                test(p && !p->navigating && !p->exitAt && !p->notice.empty(), "Failed open keeps card");
                if (p) {
                    pets::receive(*p, nav::Result::Requested, true);
                    test(p->exitAt && !IsWindowVisible(p->card) && IsWindowVisible(p->body),
                         "Accepted retry hides result and starts return flight");
                }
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
        if (a == 1)
            pollData();
        else if (a == 2)
            pets::tick(ms());
        else if (a == 3 && IsWindowVisible(panel)) {
            logs::scan();
            refreshPanel();
        } else if (a == 4 || a == 7) {
            KillTimer(host, 7);
            if (pref.autoCheck)
                updates::check(false);
        } else if (a == 5)
            sampleTick();
        else if (a == 6 && !installed)
            refreshTray();
        return 0;
    case WM_SETTINGCHANGE:
    case WM_DISPLAYCHANGE:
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
        Shell_NotifyIconW(NIM_DELETE, &icon);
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
                                   "  --validate-pack PATH       Validate a folder or .aimon-pet\r\n"
                                   "  --missing-actions PATH     Report missing actions\r\n"
                                   "  --contact-sheet PATH       Render the contact sheet\r\n"
                                   "  --init-pack PNG --output FOLDER\r\n"
                                   "  --pack FOLDER --output FILE.aimon-pet\r\n"
                                   "  --demo | --demo-center     Optional: --pack FILE\r\n"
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
    bool validate = op == L"--validate-pack" || op == L"--missing-actions" || op == L"--contact-sheet" ||
                    op == L"--list-actions" || op == L"--pack" || op == L"--init-pack";
    bool viewer = op == L"--preview-pack";
    bool creatorOnly = op == L"--creator";
    bool smoke = op == L"--smoke-test";
    bool centerDemo = op == L"--demo-center" || viewer || creatorOnly;
    bool preview =
        viewer || (argv && argc == 4 && (op == L"--demo" || centerDemo || smoke) && W(argv[2]) == L"--pack");
    fs::path selectedPack, output;
    if (validate || viewer) {
        if (op == L"--pack" || op == L"--init-pack") {
            if (argc != 5 || W(argv[3]) != L"--output")
                return 2;
            output = argv[4];
        } else if (argc != (op == L"--list-actions" ? 2 : 3))
            return 2;
        if (argc > 2)
            selectedPack = argv[2];
    } else if (preview)
        selectedPack = argv[3];
    if ((op == L"--demo" || op == L"--demo-center" || smoke) && argc != 2 && !preview)
        return 2;
    bool scan = op == L"--scan-check", self = op == L"--self-test";
    if ((creatorOnly || scan || self) && argc != 2)
        return usageHelp(2);
    if (argc != 1 && !validate && !centerDemo && !smoke && op != L"--demo" && !scan && !self && !restart)
        return usageHelp(2);
    demo = centerDemo || op == L"--demo" || smoke;
    testing = validate || scan || self;
    try {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        if (restart) {
            Handle old(OpenProcess(SYNCHRONIZE, FALSE, restart));
            if (old.h && WaitForSingleObject(old.h, 30000) != WAIT_OBJECT_0)
                return 2;
        }
        Handle lock;
        if (!testing && !viewer && !creatorOnly) {
            // Refuse to monitor if the mutex is inaccessible. A sandbox may
            // also have a private kernel namespace but share the desktop.
            lock.h =
                CreateMutexW(nullptr, FALSE, demo ? L"Local\\AiMonitorNativeDemo" : L"Local\\AiMonitorNative");
            DWORD err = GetLastError();
            HWND existing = FindWindowW(L"AiNative.Host", demo ? L"Demo" : L"Native");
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
        initData();
        if (scan)
            return checkScan();
        graphics();
        if (creatorOnly || viewer) {
            auto appearance = loadJson(storage / L"panel-appearance.json");
            pref.light = flag(appearance, "Light", false);
            pref.alpha = clamp(int(val(appearance, "Opacity", 100)), 20, 100);
            pref.lang = clamp(int(val(appearance, "Language", 2)), 0, 2);
        }
        if (demo)
            packs::restore({});
        if (validate)
            return creator::cli(op, selectedPack, output);
        if (preview)
            packs::preview(fs::absolute(selectedPack));
        if (testing)
            return selfTest();
        if (!demo)
            packs::restore();
        auto reg = [](const wchar_t *name, WNDPROC proc) {
            WNDCLASSW wc{};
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
        reg(pets::klass, pets::proc);
        reg(manager::klass, manager::proc);
        host = CreateWindowExW(WS_EX_TOOLWINDOW, L"AiNative.Host", demo ? L"Demo" : L"Native", WS_POPUP, 0, 0, 0,
                               0, nullptr, nullptr, inst, nullptr);
        panel = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"AiNative.Panel", L"AI Monitor",
                                WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
        if (!host || !panel)
            return 3;
        if (demo)
            demoData();
        refreshTray();
        SetTimer(host, 6, 5000, nullptr);
        if (demo) {
            if (smoke) {
                resultCode = 1;
                pref.sound = false;
            }
            if (centerDemo) {
                ui::theme();
                ui::layout(workArea(cursor()), dpiAt(cursor()));
                manager::viewerOnly = viewer || creatorOnly;
                manager::open();
                if (creatorOnly && manager::window)
                    manager::change(manager::CreatePack);
                if (viewer && manager::window) {
                    manager::reveal(packs::library.selected(packs::installed[0].empty() ? 1 : 0));
                    InvalidateRect(manager::window, nullptr, FALSE);
                }
            } else {
                ui::show();
                sample();
            }
            if (smoke)
                SetTimer(host, 8, 400, nullptr);
        } else {
            thread(logs::monitor).detach();
            thread(chat::monitor).detach();
            pollData();
            SetTimer(host, 1, 300000, nullptr);
            SetTimer(host, 3, 15000, nullptr);
            SetTimer(host, 7, 18000, nullptr);
            SetTimer(host, 4, 86400000, nullptr);
        }
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (creator::active() && (msg.hwnd == creator::page || IsChild(creator::page, msg.hwnd)) &&
                IsDialogMessageW(creator::page, &msg))
                continue;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        ExitProcess(int(msg.wParam));
    } catch (const exception &e) {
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
