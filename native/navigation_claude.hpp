#pragma once
// Claude navigation: capture registry info at task start, open/focus/resume at click.
#include <tlhelp32.h>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace nav {
namespace cl {
enum class Life { Alive, Exited, Unknown };

inline bool sameId(string_view a, string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false;
    return true;
}
inline bool hostOk(string_view h) { return h.size() == 42 && h.substr(0, 6) == "local_" && uuid(h.substr(6)); }
inline LL unixMs(ULONGLONG ft) {
    const ULONGLONG epoch = 116444736000000000ULL;
    return ft > epoch ? LL((ft - epoch) / 10000) : 0;
}
// A registry file written by the process must postdate its creation; a reused PID starts later.
inline bool startMatches(ULONGLONG created, LL startedMs) {
    LL c = unixMs(created);
    return c > 0 && startedMs > 0 && c - 1000 <= startedMs;
}
inline DWORD stemPid(const fs::path &p) {
    W s = p.stem().wstring();
    if (s.empty() || s.size() > 10) return 0;
    ULONGLONG v = 0;
    for (wchar_t c : s) {
        if (c < L'0' || c > L'9') return 0;
        v = v * 10 + ULONGLONG(c - L'0');
    }
    return v && v <= 0xFFFFFFFFULL ? DWORD(v) : 0;
}
inline bool entryMatch(const J &j, DWORD pid, string_view session) {
    return j.is_object() && pid && uuid(session) && val(j, "pid") == LL(pid) && sameId(str(j, "sessionId"), session);
}
// Do not infer a host ID from arbitrary strings in the registry entry.
inline S hostFrom(const J &j) {
    const auto id = str(j, "hostSessionId");
    return hostOk(id) ? id : S{};
}
inline bool desktopEntry(const S &e) {
    S l = e;
    for (auto &c : l) c = (char)tolower((unsigned char)c);
    return l.find("desktop") != S::npos;
}
inline W plain(W p) {
    if (p.size() >= 7 && p.compare(0, 4, L"\\\\?\\") == 0 && p[5] == L':') p.erase(0, 4);
    return p;
}
inline bool cwdShape(const W &c) {
    return c.size() >= 3 && c.size() < 2048 &&
           ((c[0] >= L'A' && c[0] <= L'Z') || (c[0] >= L'a' && c[0] <= L'z')) && c[1] == L':' &&
           (c[2] == L'\\' || c[2] == L'/') && c.find(L'\0') == W::npos && c.find(L'"') == W::npos;
}
inline bool fixedDrive(const W &c) {
    if (!cwdShape(c)) return false;
    W root = c.substr(0, 3);
    root[2] = L'\\';
    return GetDriveTypeW(root.c_str()) == DRIVE_FIXED;
}
inline W resumeCmd(const W &exe, const W &id) { return L"\"" + exe + L"\" --resume " + id; }
inline W continueUri(const S &host) { return L"claude://code/continue?session=" + wide(host); }
inline Result clamp(Result r) { return r == Result::Confirmed ? Result::Focused : r; }

// created != 0: compare exact creation time; else validate against registry startedAt (ms).
inline Life probe(DWORD pid, ULONGLONG created, LL startedMs) {
    if (!pid) return Life::Unknown;
    HANDLE raw = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
    if (!raw) return GetLastError() == ERROR_INVALID_PARAMETER ? Life::Exited : Life::Unknown;
    Handle h(raw);
    DWORD w = WaitForSingleObject(h.h, 0);
    if (w == WAIT_OBJECT_0) return Life::Exited;
    if (w != WAIT_TIMEOUT) return Life::Unknown;
    ULONGLONG c = processStart(pid);
    if (!c) return Life::Unknown;
    if (created) return c == created ? Life::Alive : Life::Exited;
    if (startedMs <= 0) return Life::Unknown;
    return startMatches(c, startedMs) ? Life::Alive : Life::Exited;
}

// Returns false on directory errors (caller fails closed). A missing directory cannot prove that no CLI is running.
template <class F> bool scan(F f) {
    if (claudeRoot.empty()) return false;
    error_code ec;
    fs::path dir = claudeRoot / L"sessions";
    if (!fs::exists(dir, ec)) return false;
    fs::directory_iterator it(dir, ec), end;
    if (ec) return false;
    for (int n = 0; !ec && it != end && n < 1024; it.increment(ec), ++n) {
        error_code e2;
        const fs::path &p = it->path();
        if (p.extension() != L".json") continue;
        if (!it->is_regular_file(e2) || e2) return false;
        if (DWORD pid = stemPid(p)) {
            if (it->file_size(e2) > 1024 * 1024 || e2) return false;
            f(pid, loadJson(p));
        }
    }
    return !ec && it == end;
}
inline bool otherActive(const S &session) {
    bool active = false;
    bool ok = scan([&](DWORD pid, const J &j) {
        if (active) return;
        if (!j.is_object()) { if (probe(pid, 0, 0) != Life::Exited) active = true; return; }
        if (sameId(str(j, "sessionId"), session) && probe(pid, 0, val(j,"startedAt")) != Life::Exited) active = true;
    });
    return !ok || active;
}

// A running claude.exe. image is its full path, empty when it cannot be read.
struct Running { DWORD pid; ULONGLONG created; W image; };
// Resuming starts a second writer for the transcript. Allow it only when every
// running copy of this CLI has its own current registry entry and none of them
// holds the session. A CLI without an entry proves nothing, so it blocks.
inline bool resumeClear(const vector<Running> &procs, const map<DWORD, J> &entries, const W &cli,
                        const S &session) {
    if (cli.empty() || !uuid(session)) return false;
    for (auto &p : procs) {
        if (p.image.empty()) return false;
        if (lower(plain(p.image)) != lower(plain(cli))) continue;
        auto it = entries.find(p.pid);
        if (it == entries.end() || !it->second.is_object() || val(it->second, "pid") != LL(p.pid)) return false;
        const auto id = str(it->second, "sessionId");
        if (!uuid(id) || sameId(id, session)) return false;
        if (!startMatches(p.created, val(it->second, "startedAt"))) return false;
    }
    return true;
}
inline bool runningClaude(vector<Running> &out) {
    HANDLE raw = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (raw == INVALID_HANDLE_VALUE) return false;
    Handle snap(raw);
    PROCESSENTRY32W e{};
    e.dwSize = sizeof e;
    for (BOOL ok = Process32FirstW(snap.h, &e); ok; ok = Process32NextW(snap.h, &e)) {
        if (lower(e.szExeFile) != L"claude.exe") continue;
        Running r{e.th32ProcessID, 0, {}};
        HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, r.pid);
        if (!h) {
            if (GetLastError() == ERROR_INVALID_PARAMETER) continue; // already gone
            out.push_back(move(r));
            continue;
        }
        Handle process(h);
        if (WaitForSingleObject(process.h, 0) == WAIT_OBJECT_0) continue;
        FILETIME start{}, stop{}, kernel{}, user{};
        wchar_t path[2048]{};
        DWORD length = 2048;
        if (GetProcessTimes(process.h, &start, &stop, &kernel, &user) &&
            QueryFullProcessImageNameW(process.h, 0, path, &length)) {
            r.created = (ULONGLONG(start.dwHighDateTime) << 32) | start.dwLowDateTime;
            r.image = path;
        }
        out.push_back(move(r));
    }
    // A partial process snapshot cannot establish that a session is idle.
    return GetLastError() == ERROR_NO_MORE_FILES;
}
inline bool cliIdle(const W &cli, const S &session) {
    map<DWORD, J> entries;
    bool complete = scan([&](DWORD pid, const J &j) { entries[pid] = j; });
    vector<Running> procs;
    return complete && runningClaude(procs) && resumeClear(procs, entries, cli, session);
}

// Claude Desktop's own image (MSIX package or per-user install), never the CLI.
inline bool desktopImage(const W &path,const W &family,const W &local) {
    auto p=lower(path);
    if(!family.empty())
        return lower(family)==L"claude_pzs8sxrjxfjjc" && p.ends_with(L"\\app\\claude.exe");
    if(local.empty() || !p.ends_with(L"\\claude.exe")) return false;
    auto dir=fs::path(p).parent_path();
    auto root=fs::path(lower(local));
    if(dir==root/L"anthropicclaude") return true;
    auto version=dir.filename().wstring();
    return version.starts_with(L"app-") && version.size()>4 &&
           (dir.parent_path()==root/L"claude" || dir.parent_path()==root/L"anthropicclaude");
}
// Windows lets only the foreground process hand focus on. A user's click makes
// AI Monitor foreground, so pass that right to the running Desktop processes,
// identified by image path, before asking Desktop to open a session. Never ASFW_ANY.
inline int allowDesktopForeground() {
    HANDLE raw = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (raw == INVALID_HANDLE_VALUE) return 0;
    Handle snap(raw);
    PROCESSENTRY32W e{};
    e.dwSize = sizeof e;
    int granted = 0;
    for (BOOL ok = Process32FirstW(snap.h, &e); ok && granted < 32; ok = Process32NextW(snap.h, &e)) {
        if (lower(e.szExeFile) != L"claude.exe") continue;
        Handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID));
        wchar_t path[2048]{};
        DWORD length = 2048;
        if(!h.h) continue;
        wchar_t family[PACKAGE_FAMILY_NAME_MAX_LENGTH+1]{};
        UINT32 size=UINT32(std::size(family));
        auto status=GetPackageFamilyName(h.h,&size,family);
        if(status!=ERROR_SUCCESS && status!=APPMODEL_ERROR_NO_PACKAGE) continue;
        if (QueryFullProcessImageNameW(h.h, 0, path, &length) &&
            desktopImage(path,status==ERROR_SUCCESS?W(family):W{},env(L"LOCALAPPDATA")) &&
            AllowSetForegroundWindow(e.th32ProcessID))
            ++granted;
    }
    return granted;
}

struct Find { DWORD pid; HWND w; int n; };
inline HWND topWindow(DWORD pid, int &n) {
    Find f{pid, nullptr, 0};
    EnumWindows([](HWND w, LPARAM l) -> BOOL {
        auto &f = *(Find *)l;
        DWORD p = 0;
        GetWindowThreadProcessId(w, &p);
        if (p == f.pid && IsWindowVisible(w) && !GetWindow(w, GW_OWNER) &&
            !(GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) {
            if (!f.w) f.w = w;
            ++f.n;
        }
        return TRUE;
    }, (LPARAM)&f);
    n = f.n;
    return f.w;
}
inline bool stopName(const W &n) {
    static const wchar_t *stop[] = {L"explorer.exe", L"svchost.exe", L"services.exe", L"wininit.exe",
                                    L"winlogon.exe", L"userinit.exe", L"sihost.exe", L"runtimebroker.exe"};
    for (auto s : stop) if (n == s) return true;
    return false;
}
// Walk the verified parent chain (each parent created no later than its child) to a unique window.
inline void findTerminal(Target &t, DWORD cli, ULONGLONG cliStart) {
    HANDLE raw = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (raw == INVALID_HANDLE_VALUE) return;
    Handle snap(raw);
    struct P { DWORD pid, parent; W name; };
    vector<P> procs;
    PROCESSENTRY32W e{};
    e.dwSize = sizeof e;
    for (BOOL ok = Process32FirstW(snap.h, &e); ok; ok = Process32NextW(snap.h, &e))
        procs.push_back({e.th32ProcessID, e.th32ParentProcessID, lower(e.szExeFile)});
    DWORD cur = cli, self = GetCurrentProcessId();
    ULONGLONG start = cliStart;
    for (int depth = 0; depth < 12 && cur && cur != self; ++depth) {
        auto it = find_if(procs.begin(), procs.end(), [&](const P &p) { return p.pid == cur; });
        if (it == procs.end() || stopName(it->name)) return;
        int n = 0;
        HWND w = topWindow(cur, n);
        if (n > 1) return;
        if (w) {
            if (processStart(cur) != start) return;
            wchar_t cls[80]{};
            GetClassNameW(w, cls, 80);
            if (W(cls) != L"ConsoleWindowClass" && it->name != L"windowsterminal.exe" && it->name != L"windowsterminalpreview.exe" &&
                it->name != L"conhost.exe" && it->name != L"wezterm-gui.exe" && it->name != L"alacritty.exe") return;
            t.window = w; t.pid = cur; t.created = start;
            return;
        }
        DWORD par = it->parent;
        ULONGLONG ps = par ? processStart(par) : 0;
        if (!ps || ps > start) return;
        cur = par; start = ps;
    }
}
inline Result focusTerminal(const Target &t) {
    if (!t.window || !t.pid || !t.created || !IsWindow(t.window)) return Result::Failed;
    return clamp(focusOriginal(t));
}
// The new CLI may take several seconds to create its registry entry. Retain a real
// process handle across clicks from different companions, independent of PID reuse.
inline Result resume(const Target &t) {
    static mutex resumeLock;
    static map<W, unique_ptr<Handle>> spawned;
    lock_guard guard(resumeLock);
    erase_if(spawned, [](const auto &it) { return WaitForSingleObject(it.second->h, 0) == WAIT_OBJECT_0; });
    W key = lower(wide(t.session));
    if (spawned.contains(key) || otherActive(t.session)) return Result::Failed;
    if (!uuid(t.session) || !fixedDrive(t.cwd) || home.empty()) return Result::Failed;
    error_code ec;
    if (!fs::is_directory(fs::path(t.cwd), ec) || ec) return Result::Failed;
    if (!fixedDrive(plain(home.wstring()))) return Result::Failed;
    fs::path base = fs::canonical(home / L".local", ec);
    if (ec) return Result::Failed;
    fs::path exe = fs::canonical(home / L".local" / L"bin" / L"claude.exe", ec);
    if (ec || !fs::is_regular_file(exe, ec) || ec) return Result::Failed;
    W es = plain(exe.wstring()), bs = lower(plain(base.wstring()));
    if (bs.empty()) return Result::Failed;
    if (bs.back() != L'\\') bs += L'\\';
    if (!fixedDrive(es) || lower(es).rfind(bs, 0) != 0 || lower(exe.extension().wstring()) != L".exe")
        return Result::Failed;
    if (!cliIdle(es, t.session)) return Result::Failed;
    W cmd = resumeCmd(es, wide(t.session));
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(es.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NEW_CONSOLE, nullptr,
                        t.cwd.c_str(), &si, &pi))
        return Result::Failed;
    Handle b(pi.hThread);
    spawned.emplace(key, make_unique<Handle>(pi.hProcess));
    return Result::Requested;
}
} // namespace cl

inline void captureClaude(Target &t) {
    if (t.kind != Kind::ClaudeCode || !uuid(t.session)) return;
    DWORD pid = 0;
    S host, cwd, entry;
    LL started = 0;
    int n = 0;
    bool complete = cl::scan([&](DWORD p, const J &j) {
        if (!cl::entryMatch(j, p, t.session)) return;
        LL s = val(j, "startedAt");
        if (cl::probe(p, 0, s) != cl::Life::Alive) return;
        ++n; pid = p; started = s;
        host = cl::hostFrom(j); cwd = str(j, "cwd"); entry = str(j, "entrypoint");
    });
    if (!complete || n != 1) return;
    Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid));
    FILETIME start{}, stop{}, kernel{}, user{};
    if (!process.h || WaitForSingleObject(process.h, 0) != WAIT_TIMEOUT ||
        !GetProcessTimes(process.h, &start, &stop, &kernel, &user)) return;
    ULONGLONG c = (ULONGLONG(start.dwHighDateTime) << 32) | start.dwLowDateTime;
    if (!cl::startMatches(c, started)) return;
    wchar_t path[2048]{};
    DWORD length = 2048;
    if (!process.h || !QueryFullProcessImageNameW(process.h, 0, path, &length)) return;
    W filename = lower(PathFindFileNameW(path));
    if (!cl::hostOk(host) && filename != L"claude.exe") return;
    t.cliPid = pid;
    t.cliCreated = c;
    if (t.cwd.empty() && cl::cwdShape(wide(cwd))) t.cwd = wide(cwd);
    if (!cl::hostOk(host) && cl::cwdShape(t.cwd) && cl::cwdShape(wide(cwd)) && !cl::sameId(utf(t.cwd), cwd)) {
        error_code ec;
        if (!fs::equivalent(fs::path(t.cwd), fs::path(wide(cwd)), ec) || ec) t.cwd.clear();
    }
    if (!cl::cwdShape(wide(cwd))) t.cwd.clear();
    if (t.entry.empty()) t.entry = entry;
    if (cl::hostOk(host)) {
        if (!cl::hostOk(t.hostSession)) t.hostSession = host;
        return;
    }
    if (t.entry == "cli" && entry == "cli") cl::findTerminal(t, pid, c);
    else { t.cliPid = 0; t.cliCreated = 0; }
}

inline Result openClaude(const Target &t, bool finished) {
    if (t.kind == Kind::ClaudeChat) {
        // A chat observed through UI Automation has no verified conversation ID.
        // Only its original, still-running Claude window can be brought back.
        Handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, t.pid));
        wchar_t path[2048]{};
        DWORD length = 2048;
        if (!h.h || !QueryFullProcessImageNameW(h.h, 0, path, &length) ||
            lower(PathFindFileNameW(path)) != L"claude.exe") return Result::Failed;
        return cl::clamp(focusOriginal(t));
    }
    if (t.kind != Kind::ClaudeCode)
        return Result::Failed;
    if (cl::hostOk(t.hostSession)) {
        // An unanswered continue request does not show that the Desktop
        // session is idle, so never start a second writer from here.
        if (!demo && !testing && allowedUri(cl::continueUri(t.hostSession)))
            cl::allowDesktopForeground();
        return launchUri(cl::continueUri(t.hostSession));
    }
    if (!uuid(t.session))
        return Result::Failed;
    if (t.entry != "cli") return Result::Failed;
    if (!t.cliPid || !t.cliCreated) return Result::Failed;
    auto state = cl::probe(t.cliPid, t.cliCreated, 0);
    if (state == cl::Life::Alive) return cl::focusTerminal(t);
    if (state != cl::Life::Exited) return Result::Failed;
    if (!finished) return Result::Failed;
    return cl::resume(t);
}

inline bool testClaude() {
    bool ok = true;
    auto check = [&](bool c) { ok = ok && c; };
    const S u = "0123abcd-4567-89ef-0123-456789abcdef", U = "0123ABCD-4567-89EF-0123-456789ABCDEF";
    const S u2 = "fedcba98-7654-3210-fedc-ba9876543210";
    check(cl::hostOk("local_" + u) && cl::hostOk("local_" + U));
    check(!cl::hostOk(u) && !cl::hostOk("remote" + u) && !cl::hostOk("local_" + u + "0") && !cl::hostOk("local_"));
    check(cl::sameId(u, U) && !cl::sameId(u, u2) && !cl::sameId(u, u + "x"));
    const ULONGLONG ep = 116444736000000000ULL;
    check(cl::unixMs(ep + 10000ULL * 1234) == 1234 && cl::unixMs(0) == 0);
    check(cl::startMatches(ep + 10000ULL * 1000000, 1000500));
    check(!cl::startMatches(ep + 10000ULL * 1003000, 1000000) && !cl::startMatches(ep + 10000ULL * 5, 0));
    check(cl::stemPid(L"1234.json") == 1234 && !cl::stemPid(L"12a.json") && !cl::stemPid(L"0.json") &&
          !cl::stemPid(L"99999999999.json") && !cl::stemPid(L".json"));
    J e = {{"pid", 1234}, {"sessionId", U}, {"startedAt", 1}};
    check(cl::entryMatch(e, 1234, u) && !cl::entryMatch(e, 1235, u) && !cl::entryMatch(e, 1234, u2));
    check(!cl::entryMatch(J(), 1234, u) && !cl::entryMatch(e, 1234, "bad"));
    check(cl::hostFrom(J{{"hostSessionId", "local_" + u}, {"name", "local_" + u2}}) == "local_" + u);
    check(cl::hostFrom(J{{"name", "local_" + u}}).empty());
    check(cl::hostFrom(J{{"hostSessionId", "local_bad"}}).empty());
    check(cl::desktopEntry("claude-desktop") && cl::desktopEntry("Desktop") && !cl::desktopEntry("cli"));
    check(cl::cwdShape(L"C:\\x") && cl::cwdShape(L"d:/y") && !cl::cwdShape(L"\\\\srv\\share") &&
          !cl::cwdShape(L"\\\\?\\C:\\x") && !cl::cwdShape(L"x\\y") && !cl::cwdShape(L"C:x") &&
          !cl::cwdShape(L"C:\\a\"b") && !cl::cwdShape(L""));
    check(cl::plain(L"\\\\?\\C:\\a") == L"C:\\a" && cl::plain(L"\\\\?\\UNC\\s\\x") == L"\\\\?\\UNC\\s\\x");
    check(cl::resumeCmd(L"C:\\a b\\claude.exe", wide(u)) == L"\"C:\\a b\\claude.exe\" --resume " + wide(u));
    check(cl::continueUri("local_" + u) == L"claude://code/continue?session=local_" + wide(u));
    check(cl::clamp(Result::Confirmed) == Result::Focused && cl::clamp(Result::Failed) == Result::Failed);
    check(cl::probe(0, 0, 0) == cl::Life::Unknown);
    {
        // Resume gate: synthetic processes and registry entries only.
        const W cli = L"C:\\Users\\demo\\.local\\bin\\claude.exe";
        const ULONGLONG born = ep + 10000ULL * 1000000;
        vector<cl::Running> procs{{11, born, L"C:\\Apps\\Claude\\claude.exe"}, {12, born, cli}};
        map<DWORD, J> entries{{12, J{{"pid", 12}, {"sessionId", u2}, {"startedAt", 1000500}}}};
        check(cl::resumeClear(procs, entries, cli, u));
        check(cl::resumeClear({{12, born, L"c:\\users\\DEMO\\.local\\bin\\CLAUDE.EXE"}}, entries, cli, u));
        check(!cl::resumeClear(procs, {}, cli, u));            // running CLI without an entry
        check(!cl::resumeClear(procs, entries, cli, u2));      // the CLI already holds the session
        check(!cl::resumeClear(procs, {{12, J{{"pid", 12}, {"sessionId", u2}, {"startedAt", 500}}}}, cli, u)); // stale PID
        check(!cl::resumeClear(procs, {{12, J{{"pid", 12}, {"startedAt", 1000500}}}}, cli, u)); // no session
        check(!cl::resumeClear(procs, {{12, J("broken")}}, cli, u));
        check(!cl::resumeClear({{13, 0, L""}}, entries, cli, u)); // unreadable claude.exe
        check(!cl::resumeClear({}, entries, L"", u) && !cl::resumeClear({}, entries, cli, "bad"));
        check(cl::resumeClear({}, {}, cli, u));
    }
    Target t;
    check(openClaude(t, true) == Result::Failed);
    t.kind = Kind::ClaudeCode; t.session = "not-a-uuid";
    check(openClaude(t, true) == Result::Failed);
    t.session = u; t.hostSession = "local_bad"; t.entry = "claude-desktop";
    check(openClaude(t, true) == Result::Failed);
    Target c; c.kind = Kind::ChatGPT; c.session = u;
    captureClaude(c);
    check(!c.cliPid && !c.window && c.hostSession.empty());
    return ok;
}
} // namespace nav
