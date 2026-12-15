#pragma once
namespace nav {
Result openChatGPT(const Target &t) {
    if (t.kind != Kind::ChatGPT || !sameWindow(t)) return Result::Failed;
    Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, t.pid));
    wchar_t path[2048]{};
    DWORD n = 2048;
    if (!process.h || !QueryFullProcessImageNameW(process.h, 0, path, &n) ||
        lower(PathFindFileNameW(path)) != L"chatgpt.exe") return Result::Failed;
    return focusOriginal(t);
}
}
