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
Result openCodex(const Target &t) {
    if (!uuid(t.session) || t.kind != Kind::Codex) return Result::Failed;
    W uri = L"codex://threads/" + wide(t.session);
    auto cli = packaged();
    if (cli.empty()) return launchUri(uri);
    W app = (fs::path(cli).parent_path().parent_path() / L"Codex.exe").wstring();
    W cmd = L"\"" + app + L"\" \"" + uri + L"\"";
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(app.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    } else if (launchUri(uri) == Result::Failed) return Result::Failed;
    for (int k = 0; k < 4; ++k) {
        Sleep(300);
        if (codexDocument(app, t.session)) return Result::Confirmed;
    }
    return Result::Requested;
}
}
