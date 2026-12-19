#pragma once
namespace nav {
ULONGLONG processStart(DWORD pid) {
    if (!pid) return 0;
    Handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
    FILETIME creation{}, end{}, kernel{}, user{};
    if (!h.h || !GetProcessTimes(h.h, &creation, &end, &kernel, &user)) return 0;
    return (ULONGLONG(creation.dwHighDateTime) << 32) | creation.dwLowDateTime;
}
bool sameWindow(const Target &t) {
    DWORD current = 0;
    return t.window && t.pid && t.created && IsWindow(t.window) &&
        GetWindowThreadProcessId(t.window, &current) && current == t.pid && processStart(current) == t.created;
}
Result focusOriginal(const Target &t) {
    if (!sameWindow(t)) return Result::Failed;
    if (IsIconic(t.window)) ShowWindowAsync(t.window, SW_RESTORE);
    if (!sameWindow(t)) return Result::Failed;
    for (int i = 0; i < 25; ++i) {
        if (!sameWindow(t)) return Result::Failed;
        if (i == 0 || (i == 8 && GetForegroundWindow() != t.window)) SetForegroundWindow(t.window);
        if (GetForegroundWindow() == t.window && !IsIconic(t.window) && sameWindow(t)) return Result::Focused;
        Sleep(40);
    }
    return Result::Failed;
}
bool allowedUri(const W &uri) {
    for (wstring_view prefix :
         {L"codex://threads/", L"claude://code/continue?session=local_", L"claude://claude.ai/chat/"})
        if (uri.starts_with(prefix) && uri.size() == prefix.size() + 36)
            return uuid(utf(uri.substr(prefix.size())));
    return false;
}
Result launchUri(const W &uri) {
    if (demo || testing || !allowedUri(uri)) return Result::Failed;
    W scheme = uri.substr(0, uri.find(L':'));
    DWORD size{};
    if (RegGetValueW(HKEY_CLASSES_ROOT, scheme.c_str(), L"URL Protocol", RRF_RT_REG_SZ, nullptr, nullptr, &size))
        return Result::Failed;
    SHELLEXECUTEINFOW info{sizeof(info)};
    info.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_NOASYNC;
    info.lpVerb = L"open";
    info.lpFile = uri.c_str();
    info.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&info) ? Result::Requested : Result::Failed;
}
}
#include "navigation_codex.hpp"
#include "navigation_chatgpt.hpp"
#include "navigation_claude.hpp"
namespace nav {
Result open(const Target &t, bool finished) {
    if (demo || testing) return Result::Failed;
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr)) return Result::Failed;
    Result r = Result::Failed;
    try {
        switch (t.kind) {
        case Kind::ClaudeCode: case Kind::ClaudeChat: r = openClaude(t, finished); break;
        case Kind::ChatGPT: r = openChatGPT(t); break;
        case Kind::Codex: r = openCodex(t, finished); break;
        default: break;
        }
    } catch (...) {}
    CoUninitialize();
    return r;
}
}
