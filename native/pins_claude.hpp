#pragma once
#include <tuple>
#include <tlhelp32.h>

// This is an optional, one-way source. A failed read is distinct from a valid
// empty set: the caller keeps the last successful native list on failures.
namespace claudePins {
struct Meta {
    S local, cli, last, scope;
    W title;
    bool archived = false, starred = false;
    LL createdAt = 0;
};
struct ScopeOption {
    S tag;
    W label;
    bool operator==(const ScopeOption &) const = default;
};
struct Snapshot {
    vector<Meta> meta;
    // Creation time only breaks ties among pins first seen in the same scan.
    vector<S> ordered;
    set<S> skipped; // Unreadable files can neither add nor remove their own pin.
    bool valid = false, online = false;
    // More than one account/workspace folder and no unique evidence for one.
    bool ambiguous = false;
    int scopes = 0;
    S version;
    vector<ScopeOption> options;
    S selected;
};

inline S canonical(S s) {
    for (char &c : s)
        if (c >= 'A' && c <= 'F')
            c += 'a' - 'A';
    return s;
}
inline bool localId(string_view id) {
    return id.starts_with("local_") && nav::uuid(id.substr(6));
}

struct BadMetadata {};
inline void require(bool ok) {
    if (!ok)
        throw BadMetadata{};
}
inline bool directory(const fs::path &p, bool enumerated = false) {
    DWORD a = GetFileAttributesW(p.c_str());
    if (enumerated && a == INVALID_FILE_ATTRIBUTES)
        throw runtime_error("Incomplete Claude directory listing");
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) && !(a & FILE_ATTRIBUTE_REPARSE_POINT);
}
constexpr DWORD shared = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;

inline S copyBytes(const fs::path &src, size_t &budget, size_t limit) {
    Handle file(CreateFileW(src.c_str(), GENERIC_READ, shared, nullptr, OPEN_EXISTING,
                            FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    BY_HANDLE_FILE_INFORMATION info{};
    require(file.h != INVALID_HANDLE_VALUE && GetFileInformationByHandle(file.h, &info) &&
            !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) &&
            !info.nFileSizeHigh && info.nFileSizeLow <= limit);
    DWORD n = info.nFileSizeLow;
    if (n > budget)
        throw runtime_error("Claude metadata scan limit");
    budget -= n;
    S bytes(n, '\0');
    DWORD got = 0;
    require(ReadFile(file.h, bytes.data(), n, &got, nullptr) && got == n);
    BY_HANDLE_FILE_INFORMATION after{};
    require(GetFileInformationByHandle(file.h, &after) && !after.nFileSizeHigh && after.nFileSizeLow == n &&
            !CompareFileTime(&info.ftLastWriteTime, &after.ftLastWriteTime));
    return bytes;
}

inline bool usable(const fs::path &data) {
    if (data.empty() || !directory(data) || !directory(data / L"claude-code-sessions"))
        return false;
    error_code ec;
    for (auto &entry : fs::directory_iterator(data, ec))
        if (entry.path().filename().wstring().starts_with(L".user-data-left."))
            return false;
    return !ec;
}

inline fs::path dataPath(fs::path local, fs::path roaming) {
    if (!local.empty())
        for (auto base : {L"Claude-Data", L"Packages"}) {
            auto dir = local / base;
            if (!directory(dir))
                continue;
            fs::path result;
            for (auto &entry : fs::directory_iterator(dir)) {
                auto p = entry.path();
                if (!lower(p.filename().wstring()).starts_with(L"claude_") || !directory(p))
                    continue;
                if (wstring_view(base) == L"Packages")
                    p /= L"LocalCache/Roaming/Claude";
                if (!usable(p))
                    continue;
                if (!result.empty())
                    return {}; // multiple installs, no safe default
                result = p;
            }
            if (!result.empty())
                return result;
        }
    if (!roaming.empty() && usable(roaming / L"Claude"))
        return roaming / L"Claude";
    return {};
}
inline fs::path dataPath() {
    return dataPath(env(L"LOCALAPPDATA"), env(L"APPDATA"));
}

inline Meta metadata(const J &j, const S &local, const S &scope) {
    require(localId(local) && local == str(j, "sessionId"));
    auto cli = str(j, "cliSessionId");
    auto last = str(j, "lastAssistantCliSessionId");
    return {canonical(local),
            nav::uuid(cli) ? canonical(cli) : "",
            nav::uuid(last) ? canonical(last) : "",
            scope,
            clean(wide(str(j, "title")), 160),
            flag(j, "isArchived"),
            flag(j, "isStarred"),
            val(j, "createdAt")};
}

struct Cache {
    struct Entry {
        logs::FileStamp stamp;
        Meta meta;
    };
    map<fs::path, Entry> records;
    // Desktop keeps one account/workspace folder per signed-in scope, and an
    // old folder may remain after signing out. Only one scope is read per scan:
    // the only one present, the one a verified live Desktop session (hosts)
    // belongs to, or the one the user chose (prefer, a hashed tag). Folder
    // times, names and titles are never evidence. Without a unique answer the
    // scan fails (ambiguous), so no other account's pins or aliases are mixed in.
    bool scan(const fs::path &dir, Snapshot &out, const set<S> &hosts = {}, const S &prefer = {}) {
        out.meta.clear();
        out.skipped.clear();
        out.ordered.clear();
        out.valid = false;
        out.ambiguous = false;
        out.scopes = 0;
        out.options.clear();
        out.selected.clear();
        map<S, vector<pair<fs::path, S>>> scopes;
        size_t files = 0;
        for (const auto &a : fs::directory_iterator(dir)) {
            if (!directory(a.path(), true))
                continue;
            for (const auto &w : fs::directory_iterator(a.path())) {
                if (!directory(w.path(), true))
                    continue;
                const auto owner = utf(lower(w.path().lexically_relative(dir).wstring()));
                for (const auto &entry : fs::directory_iterator(w.path())) {
                    const auto &file = entry.path();
                    if (file.extension() != L".json")
                        continue;
                    auto id = utf(file.stem().wstring());
                    if (!localId(id))
                        continue;
                    if (owner.empty() || ++files > 16384)
                        return false;
                    scopes[owner].emplace_back(file, id);
                }
            }
        }
        out.scopes = int(scopes.size());
        // UI labels are transient. Neither directory names nor account IDs
        // are stored in preferences or copied into the pin cache.
        for(const auto &[owner,list] : scopes) {
            auto tag=updates::hash(owner);
            if(tag.empty()) return false;
            auto path=fs::path(wide(owner));
            auto tail=[](W s){return s.size()>6 ? L"…"+s.substr(s.size()-6) : s;};
            out.options.push_back({tag,tail(path.parent_path().filename().wstring())+L" / "+tail(path.filename().wstring())});
        }
        // An interrupted scan must not leave an old workspace in the
        // metadata cache once the new scope has been selected.
        S scope;
        if (scopes.size() == 1)
            scope = scopes.begin()->first;
        else if (scopes.size() > 1) {
            set<S> proven;
            for (const auto &[owner, list] : scopes)
                for (const auto &item : list)
                    if (hosts.contains(canonical(item.second)))
                        proven.insert(owner);
            if (proven.size() == 1)
                scope = *proven.begin();
            else if (proven.empty() && !prefer.empty()) {
                for (const auto &[owner, list] : scopes)
                    if (updates::hash(owner) == prefer)
                        scope = owner;
            }
            if (scope.empty()) {
                out.ambiguous = true;
                records.clear(); // never keep another scope's parsed metadata
                return false;
            }
        }
        if(!scope.empty()) out.selected=updates::hash(scope);
        erase_if(records,[&](const auto &row){return row.second.meta.scope!=scope;});
        set<fs::path> found;
        size_t budget = 128 * 1024 * 1024;
        vector<Meta> meta;
        set<S> skipped;
        for (const auto &[owner, list] : scopes) {
            if (owner != scope)
                continue;
            for (const auto &[file, id] : list) {
                {
                    found.insert(file);
                    try {
                        // A replace can preserve both file length and timestamp.
                        logs::FileStamp stamp;
                        const bool stamped = logs::fileStamp(file, stamp, true);
                        auto it = records.find(file);
                        if (!stamped || it == records.end() || it->second.stamp != stamp) {
                            auto data = copyBytes(file, budget, 4 * 1024 * 1024);
                            auto m = metadata(parse(data), id, scope);
                            logs::FileStamp after;
                            require(!stamped || (logs::fileStamp(file, after, true) && after == stamp));
                            it = records.insert_or_assign(file, Entry{stamp, move(m)}).first;
                        }
                        meta.push_back(it->second.meta);
                        continue;
                    } catch (const BadMetadata &) {
                        // Invalid UTF-8, incomplete JSON, ID mismatch or a concurrent write.
                    } catch (const fs::filesystem_error &) {
                        // This one file disappeared or was temporarily inaccessible.
                    }
                    records.erase(file);
                    skipped.insert(canonical(id));
                }
            }
        }
        erase_if(records, [&](const auto &v) { return !found.contains(v.first); });
        if (meta.empty())
            return false; // No readable scope is not confirmation of an empty list.
        out.meta = move(meta);
        out.skipped = move(skipped);
        return true;
    }
};

struct Validation {
    S emptySource;
    LL firstEmpty = -1;
    bool validate(Snapshot &s, LL now, const set<S> &cached = {}) {
        s.ordered.clear();
        set<S> seen = s.skipped;
        vector<const Meta *> pins;
        for (const auto &m : s.meta) {
            if (m.scope.empty() || m.scope != s.meta.front().scope || !seen.insert(m.local).second) {
                *this = {};
                return false;
            }
            if (m.starred && !m.archived)
                pins.push_back(&m);
        }
        if (s.meta.empty()) {
            *this = {};
            return false;
        }
        // A damaged, previously pinned file still has a place in the bar. Do not
        // start the empty streak until we can actually confirm that it left.
        bool retained =
            any_of(s.skipped.begin(), s.skipped.end(), [&](const S &id) { return cached.contains(id); });
        if (pins.empty() && !retained) {
            auto tag = s.version + "/" + s.meta.front().scope;
            if (firstEmpty < 0 || tag != emptySource || now < firstEmpty) {
                emptySource = tag;
                firstEmpty = now;
                return false;
            }
            return now - firstEmpty >= 10000;
        }
        *this = {};
        sort(pins.begin(), pins.end(), [](const Meta *a, const Meta *b) {
            return tie(a->createdAt, a->local) < tie(b->createdAt, b->local);
        });
        for (auto *m : pins)
            s.ordered.push_back(m->local);
        return true;
    }
};

// Only Desktop is a source of pins. A running Claude Code CLI by itself does
// not mean that Desktop is online.
inline bool desktop(S &version, Handle *lifetime = nullptr) {
    Handle processes(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    PROCESSENTRY32W e{sizeof(e)};
    for (BOOL ok = Process32FirstW(processes.h, &e); ok; ok = Process32NextW(processes.h, &e)) {
        if (_wcsicmp(e.szExeFile, L"Claude.exe"))
            continue;
        Handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID));
        if (!h.h)
            continue;
        wchar_t path[2048]{};
        DWORD size = 2048;
        if (!QueryFullProcessImageNameW(h.h, 0, path, &size))
            continue;
        auto p = lower(path);
        if (p.find(L"\\windowsapps\\claude_") != W::npos && p.ends_with(L"\\app\\claude.exe")) {
            auto start = p.find(L"\\windowsapps\\claude_") + wstring_view(L"\\windowsapps\\claude_").size();
            version = utf(p.substr(start, p.find('_', start) - start));
        } else if (p.find(L"\\anthropicclaude\\") != W::npos || p.find(L"\\claude\\app-") != W::npos) {
            version = utf(fs::path(p).parent_path().filename().wstring());
        } else
            continue;
        if (lifetime)
            lifetime->h = OpenProcess(SYNCHRONIZE, FALSE, e.th32ProcessID);
        return true;
    }
    return false;
}

// Desktop sessions that are running now, from the Claude Code session
// registry: a Desktop entrypoint, a well-formed host ID, and a live process
// whose start time matches the entry. A reused PID or a stale file proves nothing.
inline set<S> liveHosts() {
    set<S> hosts;
    bool complete = nav::cl::scan([&](DWORD pid, const J &j) {
        if (!j.is_object() || val(j, "pid") != LL(pid) || !nav::cl::desktopEntry(str(j, "entrypoint")))
            return;
        auto host = nav::cl::hostFrom(j);
        if (!host.empty() && nav::cl::probe(pid, 0, val(j, "startedAt")) == nav::cl::Life::Alive)
            hosts.insert(canonical(host));
    });
    // A truncated registration scan cannot establish a unique owner.
    return complete ? hosts : set<S>{};
}
inline atomic<LL> verifyAt{0};
inline Snapshot read(bool includePins, const set<S> &cached = {}, const S &prefer = {}) {
    static mutex access;
    static Validation validation;
    static Cache cache;
    lock_guard guard(access);
    Snapshot s;
    try {
        s.online = desktop(s.version);
        auto root = dataPath();
        if (!root.empty() && cache.scan(root / L"claude-code-sessions", s, s.online ? liveHosts() : set<S>{}, prefer) &&
            includePins && s.online) {
            s.valid = validation.validate(s, ms(), cached);
            verifyAt = !s.valid && validation.firstEmpty >= 0 ? validation.firstEmpty + 10000 : 0;
            return s;
        }
    } catch (...) {
        // Never publish a partial directory listing or log local metadata.
        s.meta.clear();
    }
    validation = {};
    verifyAt = 0;
    return s;
}

struct Monitor {
    fs::path path;
    Handle folder, signal;
    OVERLAPPED request{};
    alignas(DWORD) BYTE buffer[8192]{};
    bool pending = false;
    void cancel() {
        if (pending) {
            CancelIoEx(folder.h, &request);
            DWORD n;
            GetOverlappedResult(folder.h, &request, &n, TRUE);
            pending = false;
        }
        folder.close();
        signal.close();
    }
    ~Monitor() { cancel(); }
    void arm() {
        request = {};
        request.hEvent = signal.h;
        ResetEvent(signal.h);
        pending = !!ReadDirectoryChangesW(folder.h, buffer, sizeof(buffer), TRUE,
                                          FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME |
                                              FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE,
                                          nullptr, &request, nullptr);
    }
    void setPath(const fs::path &dir) {
        if (dir == path && pending)
            return;
        cancel();
        path = dir;
        if (path.empty() || !directory(path))
            return;
        folder.h =
            CreateFileW(path.c_str(), FILE_LIST_DIRECTORY, shared, nullptr, OPEN_EXISTING,
                        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (folder.h == INVALID_HANDLE_VALUE)
            return;
        signal.h = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (signal.h)
            arm();
    }
    bool changed() {
        if (!pending || WaitForSingleObject(signal.h, 0) != WAIT_OBJECT_0)
            return false;
        DWORD n = 0;
        pending = false;
        if (!GetOverlappedResult(folder.h, &request, &n, FALSE))
            return true;
        bool relevant = n == 0;
        for (DWORD pos = 0; pos < n && !relevant;) {
            const auto &entry = *(FILE_NOTIFY_INFORMATION *)(buffer + pos);
            auto p = fs::path(wstring_view(entry.FileName, entry.FileNameLength / sizeof(wchar_t)));
            auto name = p.filename().wstring();
            // Account/workspace renames and atomic metadata replacement both matter.
            relevant =
                p.parent_path().parent_path().empty() || (name.starts_with(L"local_") && name.ends_with(L".json"));
            if (!entry.NextEntryOffset)
                break;
            pos += entry.NextEntryOffset;
        }
        arm();
        return relevant;
    }
};

// Wait for metadata notifications or Desktop exit. Periodic scans are a fallback
// for missed notifications, startup and profile changes, not a polling read loop.
inline void watch(function<void()> onChange, const atomic<bool> *enabled = nullptr) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    Monitor meta;
    Handle lifetime;
    LL poll = 0, quiet = 0, latest = 0;
    while (running) {
        try {
            if (enabled && !enabled->load()) {
                meta.setPath({});
                lifetime.close();
                poll = quiet = 0;
                Sleep(500);
                continue;
            }
            const auto now = ms();
            bool refresh = now >= poll || (lifetime.h && WaitForSingleObject(lifetime.h, 0) == WAIT_OBJECT_0);
            if (meta.changed()) {
                if (!quiet)
                    latest = now + 1200;
                quiet = min(latest, now + 250);
            }
            bool changed = quiet && now >= quiet;
            if (refresh || (changed && !lifetime.h)) {
                auto root = dataPath();
                meta.setPath(root.empty() ? fs::path() : root / L"claude-code-sessions");
                lifetime.close();
                S version;
                poll = now + (desktop(version, &lifetime) ? 30000 : 120000);
            }
            auto confirm = verifyAt.load();
            bool retry = confirm && now >= confirm && verifyAt.compare_exchange_strong(confirm, 0);
            if (refresh || retry || changed) {
                quiet = 0;
                onChange();
            }
            HANDLE events[2];
            DWORD count = 0;
            if (meta.pending)
                events[count++] = meta.signal.h;
            if (lifetime.h)
                events[count++] = lifetime.h;
            auto timeout = DWORD(clamp<LL>(quiet ? quiet - ms() : 500, 1, 500));
            if (count)
                WaitForMultipleObjects(count, events, FALSE, timeout);
            else
                Sleep(timeout);
        } catch (...) {
            // An inaccessible profile is temporary. Don't spin or retain an invalid watch.
            meta.cancel();
            lifetime.close();
            poll = ms() + 30000;
            quiet = 0;
            Sleep(500);
        }
    }
}
} // namespace claudePins
