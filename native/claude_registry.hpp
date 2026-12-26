#pragma once
// Claude Code's own list of running sessions: one <pid>.json per process under
// ~/.claude/sessions. Read-only. Navigation uses it to find or resume a session,
// the live monitor to learn what a transcript never records.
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

// Claude Code rewrites and deletes these files at any time. Reading one must
// not get in its way, and an entry caught halfway through a write is ignored.
inline J readEntry(const fs::path &p, size_t size) {
    Handle file(CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    S bytes(size, '\0');
    DWORD n = 0;
    if (file.h == INVALID_HANDLE_VALUE || !ReadFile(file.h, bytes.data(), DWORD(size), &n, nullptr)) return {};
    bytes.resize(n);
    auto j = parse(bytes);
    return j.is_discarded() ? J() : j;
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
            const auto size = it->file_size(e2);
            if (e2 || size > 1024 * 1024) return false;
            f(pid, readEntry(p, size_t(size)));
        }
    }
    return !ec && it == end;
}

// What the list says about one conversation. Everything that is not proven
// stays Unknown, and the monitor then relies on the transcript alone.
enum class Presence { Unknown, Busy, Waiting, Idle, Gone };
struct Report {
    Presence state = Presence::Unknown;
    LL since = 0; // Unix time in ms of the last status change, 0 when not given.
};
struct Owner {
    DWORD pid{};
    ULONGLONG created{};
};
struct Listed {
    DWORD pid{};
    S session, status;
    LL changed = 0;
    // Creation time of the process. 0 unless it is proven to be running here:
    // the entry may be left over from a crash, or come from a container or WSL.
    ULONGLONG created = 0;
};
// owner: the process last seen running this conversation, kept by the caller.
// Only a process that was seen alive can later be reported as gone.
inline Report assess(const vector<Listed> &list, string_view session, Owner &owner, Life ownerLife) {
    Report out;
    bool live = false, moved = false, unknown = false, busy = false, waiting = false;
    for (const auto &e : list) {
        if (!sameId(e.session, session)) {
            // The same process has gone on to another conversation (/clear, /resume).
            moved |= owner.pid && e.pid == owner.pid && uuid(e.session);
            continue;
        }
        if (!e.created) continue;
        live = true;
        owner = {e.pid, e.created};
        busy |= e.status == "busy";
        waiting |= e.status == "waiting";
        unknown |= e.status != "busy" && e.status != "waiting" && e.status != "idle";
        out.since = max(out.since, e.changed);
    }
    if (live)
        out.state = unknown ? Presence::Unknown : busy ? Presence::Busy : waiting ? Presence::Waiting : Presence::Idle;
    else if (owner.pid && (moved || ownerLife == Life::Exited))
        out.state = Presence::Gone;
    return out;
}
} // namespace cl
} // namespace nav
