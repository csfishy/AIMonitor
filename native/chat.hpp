#pragma once
namespace chat {
// Only the ordinary chat composer belongs to this observer. Desktop Code
// publishes its own transcript, often from a different child process.
enum class Page { Unknown, Chat, Other };
Page documentPage(W url) {
    constexpr wstring_view origin=L"https://claude.ai/";
    if(!url.starts_with(origin)) return Page::Unknown;
    url.erase(0,origin.size());
    auto end=url.find_first_of(L"/?#");
    auto path=url.substr(0,end);
    if(path==L"epitaxy" || path==L"code" || path==L"cowork") return Page::Other;
    if(path==L"chat" || path==L"new") return Page::Chat;
    return Page::Unknown;
}
struct ClaudePage {
    bool chat{}, other{};
    void observe(Page p) {
        chat |= p==Page::Chat;
        other |= p==Page::Other;
    }
    void selected(const W &name) {
        if(name==L"chat" || name==L"聊天" || name==L"對話" || name==L"对话" || name==L"チャット" ||
           name==L"채팅") chat=true;
        if(name==L"code" || name==L"claude code" || name==L"cowork" ||
           name==L"程式碼" || name==L"代码" || name==L"コード" || name==L"코드") other=true;
    }
    void button(const W &name) {
        if(name==L"runs on: local" || name==L"執行位置：本機" || name==L"在本機執行") other=true;
    }
    Page mode() const { return other ? Page::Other : chat ? Page::Chat : Page::Unknown; }
};
// Claude Desktop shows Dictate, not Send message, in an empty composer after
// a reply. A Dictate button alone proves nothing; it must be enabled (the
// caller only records enabled buttons) and sit on the composer's own row,
// next to the attach button. State::observe treats this like Send: only a
// chat it saw generating ends, and only after two consecutive observations.
bool idleComposer(const RECT &dictate, const RECT &attach) {
    if (IsRectEmpty(&dictate) || IsRectEmpty(&attach)) return false;
    auto overlap = min(dictate.bottom,attach.bottom) - max(dictate.top,attach.top);
    return 2 * overlap >= min(dictate.bottom-dictate.top,attach.bottom-attach.top);
}
struct State {
    S id;
    LL start = 0, idle = 0, seen = 0;
    int who = 0, others = 0;
    template<class Emit> void observe(HWND w,int provider,Page mode,bool composer,bool stop,bool send,LL now,Emit emit) {
        who=provider;
        auto detach=[&] {
            if(!id.empty()) emit(Event{who,Detach,id});
            id.clear();
            idle=0;
        };
        if(who && mode==Page::Other) {
            // A tab switch is not a successful chat completion. Code signals
            // never start a chat, but a running chat retires only after two
            // consecutive Code observations, so one stale or flickering marker
            // cannot split one chat into two companions.
            idle=0;
            if(++others>=2) detach();
            return;
        }
        others=0;
        if((who ? mode!=Page::Chat : !composer) || (!send && !stop)) {
            idle=0;
            if(now-seen>15000) detach();
            return;
        }
        seen=now;
        if(stop) {
            idle=0;
            if(id.empty()) {
                start=now;
                id="chat:"+to_string((uintptr_t)w)+":"+to_string(now);
                Event e{who,Begin,id};
                e.target.kind=who ? nav::Kind::ClaudeChat : nav::Kind::ChatGPT;
                e.target.window=w;
                emit(move(e));
            }
        } else if(!id.empty()) {
            if(!idle) idle=now;
            else {
                emit(Event{who,ChatEnd,id,{}, {}, {},-1,idle-start});
                id.clear();
                idle=0;
            }
        }
    }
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
                  UIA_IsOffscreenPropertyId, UIA_BoundingRectanglePropertyId, UIA_SelectionItemIsSelectedPropertyId})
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
    auto doc=type(UIA_DocumentControlTypeId), tab=type(UIA_TabItemControlTypeId);
    ComPtr<IUIAutomationCondition> controls, modes, claudeControls, usage;
    ui->CreateOrCondition(a.Get(), b.Get(), &controls);
    ui->CreateOrCondition(doc.Get(),tab.Get(),&modes);
    ui->CreateOrCondition(controls.Get(),modes.Get(),&claudeControls);
    ui->CreateOrCondition(claudeControls.Get(), c.Get(), &usage);
    map<HWND, State> states;
    vector<Window> windows;
    LL discoverAt = 0, usageAt = 0;
    auto emit = [](Event e) {
        if(e.phase==Begin) {
            GetWindowThreadProcessId(e.target.window,&e.target.pid);
            e.target.created=nav::processStart(e.target.pid);
        }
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
                    TreeScope_Descendants, who ? (readUsage ? usage.Get() : claudeControls.Get()) : controls.Get(), cache.Get(), &list)) ||
                !list)
                continue;
            bool editor = false, working = false, stop = false, send = false, claudeEditor = false;
            ClaudePage page;
            RECT attach{}, shortStop{}, dictate{};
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
                CONTROLTYPEID kind = 0;
                el->get_CachedControlType(&kind);
                if(kind==UIA_DocumentControlTypeId) {
                    // Never request Value on edits. Discard the route immediately.
                    VARIANT v{};
                    if(SUCCEEDED(el->GetCurrentPropertyValue(UIA_ValueValuePropertyId,&v)) &&
                       v.vt==VT_BSTR && v.bstrVal)
                        page.observe(documentPage(lower(v.bstrVal)));
                    VariantClear(&v);
                    continue;
                }
                BSTR raw = nullptr;
                el->get_CachedName(&raw);
                if (!raw)
                    continue;
                W name = lower(raw);
                SysFreeString(raw);
                if(kind==UIA_TabItemControlTypeId) {
                    VARIANT v{};
                    if(SUCCEEDED(el->GetCachedPropertyValue(UIA_SelectionItemIsSelectedPropertyId,&v)) &&
                       v.vt==VT_BOOL && v.boolVal==VARIANT_TRUE)
                        page.selected(name);
                    VariantClear(&v);
                    continue;
                }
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
                    if (who && enabled) claudeEditor = true;
                    editor |= match({L"ask chatgpt", L"詢問 chatgpt", L"問問 chatgpt", L"問 chatgpt",
                                     L"向 chatgpt 提問", L"询问 chatgpt", L"chatgpt に質問する"});
                    working |= match({L"working…", L"working...", L"處理中…", L"執行中…", L"作業中…", L"正在處理…",
                                      L"正在处理…"});
                }
                if (kind != UIA_ButtonControlTypeId)
                    continue;
                if(who) page.button(name);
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
                if (who && match({L"dictate", L"聽寫", L"听写", L"語音輸入", L"语音输入", L"音声入力", L"받아쓰기"}))
                    el->get_CachedBoundingRectangle(&dictate);
                stop |= match({L"stop response", L"stop generating", L"stop generating response",
                               L"stop streaming", L"stop replying", L"stop claude", L"stop generation",
                               L"停止回覆", L"停止回應", L"停止生成", L"停止回答", L"停止回复", L"応答を停止",
                               L"停止產生", L"停止產生回覆", L"停止生成回覆"});
            }
            if (!watching)
                continue;
            stop |= !IsRectEmpty(&shortStop) &&
                    (!who || (!IsRectEmpty(&attach) && abs(shortStop.top - attach.top) < 160));
            states[w].observe(w,who,page.mode(),editor || (working && stop),stop,
                              send || (who && claudeEditor && idleComposer(dictate,attach)),now,emit);
        }
        Sleep(350);
    }
}
} // namespace chat
