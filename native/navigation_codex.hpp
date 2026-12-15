#pragma once
namespace nav {
bool exactDocument(W url, const S &session) {
    if (!uuid(session)) return false;
    const auto cut = url.find_first_of(L"?#");
    if (cut != W::npos) url.resize(cut);
    if (url.ends_with(L"/")) url.pop_back();
    const W path = lower(url), id = lower(wide(session));
    return path == L"app://-/local/" + id || path == L"app://-/threads/" + id ||
           path == L"codex://threads/" + id;
}
// A successful shell launch alone cannot confirm which conversation is displayed.
// Only accept an exact document URL in the foreground packaged Codex process.
bool codexDocument(const W &app, const S &session) {
    HWND w = GetForegroundWindow();
    DWORD pid{};
    if (!w || !GetWindowThreadProcessId(w, &pid)) return false;
    Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
    wchar_t path[2048]{};
    DWORD n = 2048;
    if (!process.h || !QueryFullProcessImageNameW(process.h, 0, path, &n) || lower(path) != lower(app)) return false;
    ComPtr<IUIAutomation> u;
    ComPtr<IUIAutomationElement> root, doc;
    ComPtr<IUIAutomationCondition> cond;
    VARIANT kind{}; kind.vt = VT_I4; kind.lVal = UIA_DocumentControlTypeId;
    if (FAILED(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&u))) ||
        FAILED(u->ElementFromHandle(w, &root)) || !root ||
        FAILED(u->CreatePropertyCondition(UIA_ControlTypePropertyId, kind, &cond)) ||
        FAILED(root->FindFirst(TreeScope_Descendants, cond.Get(), &doc)) || !doc) return false;
    VARIANT v{};
    BOOL hidden = TRUE;
    bool match = SUCCEEDED(doc->get_CurrentIsOffscreen(&hidden)) && !hidden &&
        SUCCEEDED(doc->GetCurrentPropertyValue(UIA_ValueValuePropertyId, &v)) &&
        v.vt == VT_BSTR && v.bstrVal && exactDocument(v.bstrVal, session) && GetForegroundWindow() == w;
    VariantClear(&v);
    return match;
}
// The unified Codex package ships both ChatGPT.exe and a small Codex.exe stub.
// Follow the Windows protocol argument convention for the unified desktop host.
W codexCommand(const W &app, const S &session) {
    if (app.empty() || !uuid(session)) return {};
    const W name = lower(PathFindFileNameW(app.c_str()));
    if (name != L"chatgpt.exe" && name != L"codex.exe") return {};
    const W prefix = name == L"chatgpt.exe" ? L" --single-argument " : L" ";
    return L"\"" + app + L"\"" + prefix + L"codex://threads/" + wide(session);
}
struct CodexWindows {
    W path;
    Target candidate{};
    int count = 0;
    bool active = false;
};
BOOL CALLBACK matchCodexWindow(HWND w, LPARAM data) {
    if (!IsWindowVisible(w) || GetWindow(w, GW_OWNER) || (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW))
        return TRUE;
    wchar_t cls[64]{};
    GetClassNameW(w, cls, 64);
    if (wcscmp(cls, L"Chrome_WidgetWin_1")) return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
    wchar_t path[2048]{};
    DWORD n = 2048;
    auto &windows = *reinterpret_cast<CodexWindows *>(data);
    if (!process.h || !QueryFullProcessImageNameW(process.h, 0, path, &n) || lower(path) != windows.path)
        return TRUE;
    ++windows.count;
    windows.candidate.window = w;
    windows.candidate.pid = pid;
    windows.candidate.created = processStart(pid);
    windows.active = GetForegroundWindow() == w && !IsIconic(w);
    return !windows.active;
}
Result openCodex(const Target &t, bool finished) {
    if (testing || demo || !uuid(t.session) || t.kind != Kind::Codex) return Result::Failed;
    const W uri = L"codex://threads/" + wide(t.session);
    W app = packaged(L"app/ChatGPT.exe");
    if (app.empty()) app = packaged(L"app/Codex.exe");
    if (app.empty()) return launchUri(uri);
    W cmd = codexCommand(app, t.session);
    if (cmd.empty()) return Result::Failed;
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    bool accepted = false;
    if (CreateProcessW(app.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        Handle process(pi.hProcess), primary(pi.hThread);
        DWORD code = 0;
        accepted = WaitForSingleObject(process.h, 350) == WAIT_TIMEOUT ||
                   (GetExitCodeProcess(process.h, &code) && code == 0);
    }
    if (!accepted && launchUri(uri) == Result::Failed) return Result::Failed;
    bool triedFocus = false, foreground = false;
    for (int k = 0; k < 10; ++k) {
        Sleep(200);
        CodexWindows windows{lower(app)};
        EnumWindows(matchCodexWindow, reinterpret_cast<LPARAM>(&windows));
        foreground = windows.active;
        // Let the app select the destination first. Never guess between multiple windows.
        if (!foreground && !triedFocus && windows.count == 1 && k >= 2) {
            triedFocus = true;
            foreground = focusOriginal(windows.candidate) == Result::Focused;
        }
        // Finished pets return as soon as the launch is accepted and the host is visible.
        if (finished && foreground)
            return Result::Requested;
        if (foreground && (k == 1 || k == 5 || k == 9) && codexDocument(app, t.session))
            return Result::Confirmed;
    }
    return foreground ? Result::Requested : Result::Failed;
}
} // namespace nav
