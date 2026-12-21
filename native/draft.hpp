#pragma once
// Only the exact New conversation command and the value of a verified editor are automated.
// No keyboard synthesis, clipboard, submit commands or automatic permission changes.
namespace creator::draft {

using Element = ComPtr<IUIAutomationElement>;
W appPath(int who) {
    if (who)
        return packaged(L"app/claude.exe", L"Claude_pzs8sxrjxfjjc");
    W name = packaged(L"app/ChatGPT.exe");
    return name.empty() ? packaged(L"app/Codex.exe") : name;
}
W property(IUIAutomationElement *e, PROPERTYID key) {
    VARIANT v{};
    W result;
    if (SUCCEEDED(e->GetCurrentPropertyValue(key, &v)) && v.vt == VT_BSTR && v.bstrVal)
        result = v.bstrVal;
    VariantClear(&v);
    return result;
}
bool blank(const W &s) {
    return s.empty() || s == L"\n" || s == L"\r\n";
}
bool visible(IUIAutomationElement *e) {
    BOOL off = true, enabled = false;
    return SUCCEEDED(e->get_CurrentIsOffscreen(&off)) && !off && SUCCEEDED(e->get_CurrentIsEnabled(&enabled)) &&
           enabled;
}
enum class Result {
    Ready,
    Interrupted,
    Focus,
    Ambiguous,
    Unavailable,
    Existing,
    NewChat,
    Page,
    Unverified,
    Missing
};
W explain(Result why) {
    switch (why) {
    case Result::Ready:
        return tr(L"Draft ready. Review the folder before sending.", L"已填入草稿，請確認工作資料夾再自行送出。");
    case Result::Interrupted:
        return tr(L"Input detected. Check the draft before retrying.",
                  L"偵測到按鍵、點擊或捲動，請先檢查草稿再重試。");
    case Result::Focus:
        return tr(L"Window changed. Check the draft before retrying.", L"視窗焦點已改變，請先檢查草稿再重試。");
    case Result::Ambiguous:
        return tr(L"Multiple windows. Keep one open and retry.", L"偵測到多個視窗，請保留一個再重試。");
    case Result::Existing:
        return tr(L"Draft or attachment found. Open a blank chat.", L"輸入框已有草稿或附件，請先開啟空白對話。");
    case Result::NewChat:
        return tr(L"Open a new local Code chat and retry.", L"找不到新增對話按鈕，請先開啟空白 Code 對話。");
    case Result::Page:
        return tr(L"Cannot verify a blank local Code editor.",
                  L"無法確認空白的本機 Code 輸入框，請開新對話再試。");
    case Result::Unverified:
        return tr(L"Check the editor. Text may already be present.",
                  L"無法確認寫入結果，請先檢查輸入框，避免重複貼上。");
    case Result::Missing:
        return tr(L"Creation files missing. Prepare a new draft.", L"創作檔案不完整，請重新建立草稿。");
    default:
        return tr(L"Open the desktop app, sign in and retry.", L"無法開啟桌面程式，請先開啟並登入後再試。");
    }
}
// Scoped to one handoff. Inspect only device type for keyboard activity, never
// the key, and only button flags for the mouse. Motion is not a cancellation.
struct Guard {
    atomic<bool> stopped = false;
    RAWINPUTDEVICE devices[2] = {{1, 2, RIDEV_INPUTSINK, nullptr}, {1, 6, RIDEV_INPUTSINK, nullptr}};
    static inline Guard *current = nullptr;
    bool armed = false;
    explicit Guard(HWND page) {
        if (current) return;
        for (auto &d : devices)
            d.hwndTarget = page;
        armed = RegisterRawInputDevices(devices, 2, sizeof(RAWINPUTDEVICE)) != FALSE;
        if (armed)
            current = this;
    }
    ~Guard() {
        if (!armed)
            return;
        current = nullptr;
        for (auto &d : devices) {
            d.dwFlags = RIDEV_REMOVE;
            d.hwndTarget = nullptr;
        }
        RegisterRawInputDevices(devices, 2, sizeof(RAWINPUTDEVICE));
    }
    static bool cancel(DWORD type, USHORT flags) { return type != RIM_TYPEMOUSE || flags != 0; }
    static void observe(HRAWINPUT h) {
        if (!current)
            return;
        RAWINPUTHEADER hdr{};
        UINT size = sizeof hdr;
        if (GetRawInputData(h, RID_HEADER, &hdr, &size, sizeof hdr) != sizeof hdr) {
            current->stopped = true;
            return;
        }
        RAWINPUT raw{};
        size = sizeof raw;
        if (GetRawInputData(h, RID_INPUT, &raw, &size, sizeof hdr) == UINT(-1)) {
            current->stopped=true;
            return;
        }
        if (cancel(hdr.dwType, hdr.dwType==RIM_TYPEMOUSE?raw.data.mouse.usButtonFlags:0)) current->stopped=true;
    }
};
bool newRoute(int who, const W &url) {
    if (who)
        return url == L"https://claude.ai/epitaxy" || url == L"https://claude.ai/epitaxy/";
    return url == L"app://-/index.html" || url == L"app://-/";
}
struct UI {
    ComPtr<IUIAutomation> api;
    HWND win;
    DWORD pid;
    int who;
    const Guard &guard;
    Result reason = Result::Page;
    bool stop(Result r) {
        reason = r;
        return false;
    }
    bool active() {
        DWORD id = 0;
        if (guard.stopped)
            return stop(Result::Interrupted);
        if (GetForegroundWindow() != win || IsIconic(win) || !GetWindowThreadProcessId(win, &id) || id != pid)
            return stop(Result::Focus);
        return true;
    }
    vector<Element> find(Element root, PROPERTYID prop, int id, W text = {}) {
        VARIANT v{};
        v.vt = VT_I4;
        v.lVal = id;
        if (!text.empty()) {
            v.vt = VT_BSTR;
            v.bstrVal = SysAllocString(text.c_str());
        }
        ComPtr<IUIAutomationCondition> c;
        auto hr = api->CreatePropertyCondition(prop, v, &c);
        VariantClear(&v);
        verify(hr);
        ComPtr<IUIAutomationElementArray> a;
        verify(root->FindAll(TreeScope_Descendants, c.Get(), &a));
        int n = 0;
        verify(a->get_Length(&n));
        vector<Element> matches;
        for (int i = 0; i < n; i++) {
            Element e;
            verify(a->GetElement(i, &e));
            if (e && visible(e.Get()))
                matches.push_back(e);
        }
        return matches;
    }
    bool has(Element root, initializer_list<const wchar_t *> names) {
        for (auto name : names)
            if (!find(root, UIA_NamePropertyId, 0, name).empty())
                return true;
        return false;
    }
    Element root() {
        Element el;
        verify(api->ElementFromHandle(win, &el));
        return el;
    }
    Element editor(Element doc) {
        auto list = find(doc, UIA_ControlTypePropertyId, UIA_EditControlTypeId);
        erase_if(list, [](const Element &item) {
            return property(item.Get(), UIA_ClassNamePropertyId).find(L"ProseMirror") == W::npos;
        });
        if (list.size() != 1)
            return {};
        return list.front();
    }
    bool attached(Element doc) {
        return has(doc,
                   {L"Remove attachment", L"Remove image", L"Remove file", L"移除附件", L"移除圖片", L"移除檔案"});
    }
    bool newPage(Element doc, Element edit) {
        if (attached(doc)) {
            reason = Result::Existing;
            return false;
        }
        if (has(doc, {L"Stop", L"Stop generating", L"停止", L"停止產生"}))
            return false;
        auto url = property(doc.Get(), UIA_ValueValuePropertyId);
        if (!newRoute(who, url))
            return false;
        if (who)
            return has(doc, {L"Runs on: Local", L"執行位置：本機", L"在本機執行"});
        ComPtr<IUIAutomationTreeWalker> walker;
        verify(api->get_ControlViewWalker(&walker));
        Element parent;
        verify(walker->GetParentElement(edit.Get(), &parent));
        return parent && has(parent, {L"Change permissions", L"變更權限", L"更改權限"}) &&
               has(parent, {L"Location", L"Don't work in a project", L"位置", L"不在專案中工作"}) &&
               !has(parent, {L"Stop", L"停止", L"Remove attachment", L"移除附件"});
    }
    bool sameTarget(Element doc, Element edit) {
        auto current = root();
        auto candidate = editor(current);
        BOOL same = false;
        if (!candidate || FAILED(api->CompareElements(edit.Get(), candidate.Get(), &same)) || !same)
            return false;
        int matches = 0;
        for (auto &d : find(current, UIA_ControlTypePropertyId, UIA_DocumentControlTypeId)) {
            auto item = editor(d);
            if (!item || !newPage(d, item))
                continue;
            if (FAILED(api->CompareElements(doc.Get(), d.Get(), &same)) || !same)
                return false;
            ++matches;
        }
        return matches == 1 && active();
    }
    static bool empty(IUIAutomationValuePattern *value) {
        BOOL ro = true;
        BSTR b = nullptr;
        if (FAILED(value->get_CurrentIsReadOnly(&ro)) || ro || FAILED(value->get_CurrentValue(&b)) || !b)
            return false;
        bool result = blank(b);
        SysFreeString(b);
        return result;
    }
    bool prepare(const W &text) {
        verify(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&api)));
        auto main = root();
        // Prime the Chromium accessibility tree before querying its controls.
        find(main, UIA_ControlTypePropertyId, UIA_DocumentControlTypeId);
        Sleep(350);
        if (!active())
            return false;
        bool ready = false;
        for (int tries = 0; tries < 5; tries++) {
            if (!active())
                return false;
            auto docs = find(main, UIA_ControlTypePropertyId, UIA_DocumentControlTypeId);
            for (auto &doc : docs) {
                auto entry = editor(doc);
                if (entry && newPage(doc, entry)) {
                    ready = true;
                    break;
                }
            }
            if (ready || (!docs.empty() && tries >= 2))
                break;
            Sleep(250);
        }
        if (!ready) {
            if (attached(main))
                return stop(Result::Existing);
            if (!editor(main))
                return stop(Result::Page);
            auto start = find(main, UIA_NamePropertyId, 0, who ? L"New session" : L"New chat");
            if (start.empty())
                start = find(main, UIA_NamePropertyId, 0, who ? L"新增工作階段" : L"新對話");
            if (start.empty())
                start = find(main, UIA_NamePropertyId, 0, who ? L"新工作階段" : L"新增對話");
            if (start.empty())
                start = find(main, UIA_NamePropertyId, 0, who ? L"新工作階段" : L"新聊天");
            if (start.size() != 1)
                return stop(Result::NewChat);
            CONTROLTYPEID type = 0;
            start[0]->get_CurrentControlType(&type);
            if (type != UIA_ButtonControlTypeId && type != UIA_HyperlinkControlTypeId)
                return false;
            for (auto &e : find(main, UIA_ControlTypePropertyId, UIA_EditControlTypeId)) {
                if (property(e.Get(), UIA_ClassNamePropertyId).find(L"ProseMirror") == W::npos)
                    continue;
                ComPtr<IUIAutomationValuePattern> value;
                if (FAILED(e->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&value))) || !value ||
                    !empty(value.Get()))
                    return stop(Result::Existing);
            }
            ComPtr<IUIAutomationInvokePattern> invoke;
            verify(start.front()->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&invoke)));
            if (!invoke || !active() || FAILED(invoke->Invoke()))
                return false;
        }
        for (int i = 0; i < 10; i++) {
            Sleep(i || ready ? 300 : 800);
            if (!active())
                return false;
            for (auto &doc : find(root(), UIA_ControlTypePropertyId, UIA_DocumentControlTypeId)) {
                auto edit = editor(doc);
                if (!edit || !newPage(doc, edit))
                    continue;
                ComPtr<IUIAutomationValuePattern> value;
                verify(edit->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&value)));
                if (!value || !empty(value.Get()))
                    return stop(Result::Existing);
                if (!sameTarget(doc, edit) || FAILED(edit->SetFocus()))
                    return false;
                Sleep(180);
                BOOL focused = false;
                if (!sameTarget(doc, edit) || FAILED(edit->get_CurrentHasKeyboardFocus(&focused)) || !focused ||
                    !empty(value.Get()) || !active())
                    return false;
                BSTR data = SysAllocString(text.c_str());
                if (!data)
                    return false;
                // Never retry a write. UIA has no atomic compare-and-set operation.
                reason = Result::Unverified;
                auto hr = active() ? value->SetValue(data) : E_ABORT;
                SysFreeString(data);
                if (FAILED(hr))
                    return false;
                Sleep(250);
                BSTR result = nullptr;
                if (FAILED(value->get_CurrentValue(&result)) || !result)
                    return false;
                W actual = result;
                SysFreeString(result);
                return actual == text || actual == text + L"\n";
            }
        }
        return false;
    }
};
bool activate(int who, HWND owner, Result *status = nullptr) {
    if (status && owner != GetForegroundWindow())
        *status = Result::Focus;
    if (testing || owner != GetForegroundWindow())
        return false;
    auto app = appPath(who);
    if (app.empty())
        return false;
    nav::CodexWindows windows{lower(app)};
    EnumWindows(nav::matchCodexWindow, reinterpret_cast<LPARAM>(&windows));
    if (status && windows.count > 1)
        *status = Result::Ambiguous;
    if (windows.count > 1 || owner != GetForegroundWindow())
        return false;
    if (windows.count == 1 && nav::sameWindow(windows.candidate)) {
        auto w = windows.candidate.window;
        if (IsIconic(w))
            ShowWindowAsync(w, SW_RESTORE);
        SetForegroundWindow(w);
        if (GetForegroundWindow() == w)
            return true;
        if (GetForegroundWindow() != owner && GetForegroundWindow() != nullptr) {
            if (status)
                *status = Result::Focus;
            return false;
        }
    }
    auto uri = who ? L"shell:AppsFolder\\Claude_pzs8sxrjxfjjc!Claude"
                   : L"shell:AppsFolder\\OpenAI.Codex_2p2nqsd0c76g0!App";
    return INT_PTR(ShellExecuteW(owner, L"open", uri, nullptr, nullptr, SW_SHOWNORMAL)) > 32;
}
Result fill(int who, const W &text, HWND owner, const Guard &guard) {
    try {
        if (testing || text.empty() || text.find_first_of(L"\r\n") != W::npos)
            return Result::Unavailable;
        auto app = appPath(who);
        if (app.empty())
            return Result::Unavailable;
        for (int i = 0; i < 36; i++) {
            nav::CodexWindows windows{lower(app)};
            EnumWindows(nav::matchCodexWindow, reinterpret_cast<LPARAM>(&windows));
            if (windows.active && nav::sameWindow(windows.candidate)) {
                auto &t = windows.candidate;
                UI ui{{}, t.window, t.pid, who, guard};
                if (!ui.active())
                    return ui.reason;
                return ui.prepare(text) ? Result::Ready : ui.reason;
            }
            if (GetForegroundWindow() && GetForegroundWindow() != owner)
                return Result::Focus;
            Sleep(150);
        }
        return Result::Unavailable;
    } catch (...) {
        return Result::Unavailable;
    }
}
} // namespace creator::draft