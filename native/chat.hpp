#pragma once
namespace chat {
struct State {
    S id;
    LL start = 0, idle = 0, seen = 0;
    int who = 0;
};
struct Window {
    HWND win;
    int who;
};
BOOL CALLBACK discover(HWND w, LPARAM lp) {
    if (!IsWindowVisible(w) || GetWindow(w, GW_OWNER))
        return TRUE;
    DWORD pid;
    GetWindowThreadProcessId(w, &pid);
    Handle ph(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
    DWORD n = 2048;
    wchar_t path[2048];
    if (ph.h && QueryFullProcessImageNameW(ph.h, 0, path, &n)) {
        W name = lower(PathFindFileNameW(path));
        if (name == L"claude.exe" || name == L"chatgpt.exe")
            ((vector<Window> *)lp)->push_back({w, name == L"claude.exe"});
    }
    return TRUE;
}
Limit desktopUsage(W text) {
    auto pos = text.find(L'%');
    if (pos == W::npos)
        return {};
    auto colon = text.rfind(L':', pos);
    if (colon == W::npos)
        return {};
    wchar_t *end = nullptr;
    double used = wcstod(text.c_str() + colon + 1, &end);
    if (end != text.c_str() + pos)
        return {};
    LL reset = 0;
    auto k = text.find(L"reset", pos);
    if (k != W::npos) {
        tm local{};
        LL t = epoch();
        localtime_s(&local, &t);
        W pattern = text.substr(k);
        int weekday = -1;
        const wchar_t *days[] = {L"sun", L"mon", L"tue", L"wed", L"thu", L"fri", L"sat"};
        for (int i = 0; i < 7; i++)
            if (pattern.find(days[i]) != W::npos)
                weekday = i;
        auto start = pattern.find_first_of(L"0123456789");
        if (start != W::npos) {
            int h = 0, m = 0;
            swscanf_s(pattern.c_str() + start, L"%d:%d", &h, &m);
            if (pattern.find(L"pm") != W::npos)
                h = h % 12 + 12;
            else if (pattern.find(L"am") != W::npos)
                h %= 12;
            local.tm_hour = h;
            local.tm_min = m;
            local.tm_sec = 0;
            local.tm_isdst = -1;
            if (weekday >= 0)
                local.tm_mday += (weekday - local.tm_wday + 7) % 7;
            reset = mktime(&local);
            if (reset <= t)
                reset += weekday >= 0 ? 604800 : 86400;
        }
    }
    return {int(floor(100 - clamp(used, 0., 100.))), reset};
}
void monitor() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ComPtr<IUIAutomation> ui;
    if (FAILED(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&ui))))
        return;
    ComPtr<IUIAutomationCacheRequest> cache;
    ui->CreateCacheRequest(&cache);
    if (!cache)
        return;
    for (int k : {UIA_NamePropertyId, UIA_ControlTypePropertyId, UIA_IsEnabledPropertyId,
                  UIA_IsOffscreenPropertyId, UIA_BoundingRectanglePropertyId})
        cache->AddProperty(k);
    auto type = [&](int k) {
        VARIANT v{};
        v.vt = VT_I4;
        v.lVal = k;
        ComPtr<IUIAutomationCondition> a;
        ui->CreatePropertyCondition(UIA_ControlTypePropertyId, v, &a);
        return a;
    };
    auto a = type(UIA_ButtonControlTypeId), b = type(UIA_EditControlTypeId), c = type(UIA_TextControlTypeId);
    ComPtr<IUIAutomationCondition> controls, usage;
    ui->CreateOrCondition(a.Get(), b.Get(), &controls);
    ui->CreateOrCondition(controls.Get(), c.Get(), &usage);
    map<HWND, State> states;
    vector<Window> windows;
    LL discoverAt = 0, usageAt = 0;
    auto emit = [](Event e) {
        post([e] {
            if (watching)
                activity(e);
        });
    };
    while (running) {
        LL now = ms();
        bool readUsage = now >= usageAt;
        if (readUsage)
            usageAt = now + 20000;
        if (!watching)
            states.clear();
        if (!watching && !readUsage) {
            Sleep(300);
            continue;
        }
        if (now >= discoverAt) {
            windows.clear();
            EnumWindows(discover, (LPARAM)&windows);
            discoverAt = now + 2000;
        }
        for (auto &[w, s] : states)
            if (!IsWindow(w) && !s.id.empty())
                emit({s.who, Detach, s.id});
        erase_if(states, [](auto &p) { return !IsWindow(p.first); });
        for (auto [w, who] : windows) {
            if (!IsWindowVisible(w) || IsIconic(w) || (!who && !watching))
                continue;
            ComPtr<IUIAutomationElement> root;
            ComPtr<IUIAutomationElementArray> list;
            if (FAILED(ui->ElementFromHandle(w, &root)) || !root ||
                FAILED(root->FindAllBuildCache(
                    TreeScope_Descendants, who && readUsage ? usage.Get() : controls.Get(), cache.Get(), &list)) ||
                !list)
                continue;
            bool editor = false, working = false, stop = false, send = false;
            RECT attach{}, shortStop{};
            int n = 0;
            list->get_Length(&n);
            for (int i = 0; i < n; i++) {
                ComPtr<IUIAutomationElement> el;
                list->GetElement(i, &el);
                if (!el)
                    continue;
                BOOL off = FALSE, enabled = FALSE;
                el->get_CachedIsOffscreen(&off);
                if (off)
                    continue;
                BSTR raw = nullptr;
                el->get_CachedName(&raw);
                if (!raw)
                    continue;
                W name = lower(raw);
                SysFreeString(raw);
                CONTROLTYPEID kind = 0;
                el->get_CachedControlType(&kind);
                el->get_CachedIsEnabled(&enabled);
                if (who && readUsage && name.starts_with(L"usage:") && name.find(L'%') != W::npos) {
                    bool week = name.find(L"weekly") != W::npos;
                    if ((week && (name.find(L'·') == W::npos || name.find(L"all models") != W::npos)) ||
                        name.find(L"5-hour") != W::npos || name.find(L"session") != W::npos) {
                        Quota q;
                        q.at = epoch();
                        q.period[week] = desktopUsage(name);
                        if (q.period[week].left >= 0)
                            post([q] { onQuota(1, q, true); });
                    }
                }
                auto match = [&](initializer_list<const wchar_t *> names) {
                    for (auto s : names)
                        if (name == s)
                            return true;
                    return false;
                };
                if (kind == UIA_EditControlTypeId) {
                    editor |= match({L"ask chatgpt", L"詢問 chatgpt", L"問問 chatgpt", L"問 chatgpt",
                                     L"向 chatgpt 提問", L"询问 chatgpt", L"chatgpt に質問する"});
                    working |= match({L"working…", L"working...", L"處理中…", L"執行中…", L"作業中…", L"正在處理…",
                                      L"正在处理…"});
                }
                if (kind != UIA_ButtonControlTypeId)
                    continue;
                send |= match({L"send message", L"傳送訊息", L"發送訊息", L"发送消息", L"メッセージを送信"}) ||
                        (!who && match({L"send", L"start voice mode", L"use voice mode", L"傳送", L"送出", L"發送",
                                        L"啟動語音模式", L"使用語音模式", L"发送", L"送信"}));
                if (match({L"add files, connectors, and more", L"新增檔案、連接器等",
                           L"新增檔案、連接器和其他項目"}))
                    el->get_CachedBoundingRectangle(&attach);
                if (!enabled)
                    continue;
                if (match({L"stop", L"停止"}))
                    el->get_CachedBoundingRectangle(&shortStop);
                stop |= match({L"stop response", L"stop generating", L"stop generating response",
                               L"stop streaming", L"stop replying", L"stop claude", L"stop generation",
                               L"停止回覆", L"停止回應", L"停止生成", L"停止回答", L"停止回复", L"応答を停止",
                               L"停止產生", L"停止產生回覆", L"停止生成回覆"});
            }
            if (!watching)
                continue;
            stop |= !IsRectEmpty(&shortStop) &&
                    (!who || (!IsRectEmpty(&attach) && abs(shortStop.top - attach.top) < 160));
            State &s = states[w];
            s.who = who;
            if ((!who && !(editor || (working && stop))) || (!send && !stop)) {
                s.idle = 0;
                if (!s.id.empty() && now - s.seen > 15000) {
                    emit({who, Detach, s.id});
                    s.id.clear();
                }
                continue;
            }
            s.seen = now;
            if (stop) {
                s.idle = 0;
                if (s.id.empty()) {
                    s.start = now;
                    s.id = "chat:" + to_string((uintptr_t)w) + ":" + to_string(now);
                    Event start{who, Begin, s.id};
                    auto &target = start.target;
                    target.kind = who ? nav::Kind::ClaudeChat : nav::Kind::ChatGPT;
                    target.window = w;
                    GetWindowThreadProcessId(w, &target.pid);
                    target.created = nav::processStart(target.pid);
                    emit(move(start));
                }
            } else if (!s.id.empty()) {
                if (!s.idle)
                    s.idle = now;
                else {
                    emit({who, ChatEnd, s.id, {}, {}, {}, -1, s.idle - s.start});
                    s.id.clear();
                    s.idle = 0;
                }
            }
        }
        Sleep(350);
    }
}
} // namespace chat
