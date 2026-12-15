#pragma once
// Included by core.hpp before Event. Shared between the live log readers and the UI.
namespace nav {
enum class Kind { None, Codex, ClaudeCode, ChatGPT, ClaudeChat };
enum class Result { Confirmed, Requested, Focused, Failed };
struct Target {
    Kind kind = Kind::None;
    S session, entry, hostSession;
    W cwd;
    HWND window{};
    DWORD pid{}, cliPid{};
    ULONGLONG created{}, cliCreated{};
};
inline bool uuid(string_view id) {
    if (id.size() != 36) return false;
    for (size_t i = 0; i < id.size(); ++i) {
        char c = id[i];
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (c != '-') return false;
        } else if (!((c >= 'a' && c <= 'f') || (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}
ULONGLONG processStart(DWORD pid);
bool sameWindow(const Target &target);
Result focusOriginal(const Target &target);
Result launchUri(const W &uri);
void captureClaude(Target &target);
Result openClaude(const Target &target, bool finished);
bool testClaude();
} // namespace nav
