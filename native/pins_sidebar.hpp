#pragma once
// Included inside codexPins. Windows' inbox SQLite, no external DLL search or write access.
namespace detail {
struct SidebarDb {
    struct Db;
    struct Stmt;
    HMODULE lib = LoadLibraryExW(L"winsqlite3.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    template<class T> T api(const char *name) {
        return lib ? reinterpret_cast<T>(GetProcAddress(lib, name)) : nullptr;
    }
    using Open = int(*)(const char*,Db**,int,const char*);
    using Prepare = int(*)(Db*,const char*,int,Stmt**,const char**);
    using Step = int(*)(Stmt*);
    using Text = const char*(*)(Stmt*,int);
    using Bytes = int(*)(Stmt*,int);
    using Close = int(*)(Db*);
    Open open = api<Open>("sqlite3_open_v2");
    Prepare prepare = api<Prepare>("sqlite3_prepare_v2");
    Step step = api<Step>("sqlite3_step"), finish = api<Step>("sqlite3_finalize");
    Text text = api<Text>("sqlite3_column_text");
    Bytes bytes = api<Bytes>("sqlite3_column_bytes");
    Close close = api<Close>("sqlite3_close");
    Db *db = nullptr;
    SidebarDb() = default;
    SidebarDb(const SidebarDb&) = delete;
    ~SidebarDb() { if (db) close(db); if (lib) FreeLibrary(lib); }
    bool connect(const fs::path &path) {
        return open && prepare && step && finish && text && bytes && close &&
               !open(utf(path.wstring()).c_str(), &db, 1 /* SQLITE_OPEN_READONLY */, nullptr);
    }
    template<class F> bool rows(const char *sql, F visit) {
        Stmt *q = nullptr;
        if (prepare(db,sql,-1,&q,nullptr) || !q) return false;
        unique_ptr<Stmt,Step> guard(q,finish);
        for (;;) {
            int rc = step(q);
            if (rc == 101) return true;
            if (rc != 100) return false;
            auto col = [&](int i) {
                auto p = text(q,i);
                int len = bytes(q,i);
                if (len > 8192) throw runtime_error("oversized sidebar field");
                return p ? S(p,len) : S{};
            };
            if (!visit(col)) return false;
        }
    }
};

// Never merge old pins into a newer snapshot. Unpinned threads can stay in
// the legacy Pinned section and in unified-sidebar-pinned-order-v1 indefinitely.
enum class RowState { Available, Archived, Missing, Error };
template<class Lookup> Snapshot project(const J &ids, S scope, Lookup lookup) {
    Snapshot out;
    if (!ids.is_array() || ids.size()>10 || scope.empty()) return {};
    set<S> seen;
    for (const auto &v : ids) {
        if (!v.is_string()) return {};
        S id = v.get<S>();
        if (!nav::uuid(id)) return {};
        for (char &c : id) if (c >= 'A' && c <= 'F') c += 'a'-'A';
        if (!seen.insert(id).second) continue;
        W title;
        switch (lookup(id,title)) {
        case RowState::Error: return {};
        case RowState::Archived: continue;
        case RowState::Missing:
            out.missing.insert(id);
            continue;
        case RowState::Available: break;
        }
        title = clean(title);
        if (title.empty()) title = L"Codex · " + wide(id.substr(0,8));
        out.ordered.push_back({move(id),move(title)});
    }
    out.sidebarScope = move(scope);
    out.valid = true;
    return out;
}

// nullopt means legacy only. An invalid snapshot pauses instead of resurrecting
// removed pins on a lock, ambiguous account, missing database or partial update.
optional<Snapshot> sidebar(const fs::path &root, const S &previous) {
    auto path = root / L".codex-global-state.sqlite";
    if (!fs::exists(path) && previous.empty()) return nullopt;
    SidebarDb settings;
    if (!settings.connect(path)) return Snapshot{};
    S owner, value;
    if (!settings.rows("SELECT scope,value FROM settings WHERE key='sidebar-startup-thread-ids-v1' LIMIT 2",
        [&](auto col) {
            if (!owner.empty()) return false;
            owner = col(0);
            value = col(1);
            return owner.starts_with("electron-owner-atoms:") && owner.size()==85;
        })) return Snapshot{};
    if (owner.empty()) {
        if (previous.empty()) return nullopt;
        // Desktop removes the key on last unpin. Confirm the same owner still
        // has settings, then let apply() require a second empty read after 10s.
        bool present = false;
        if (!settings.rows("SELECT DISTINCT scope FROM settings WHERE scope LIKE 'electron-owner-atoms:%'",
            [&](auto col) { present |= updates::hash(col(0)) == previous; return true; }) || !present)
            return Snapshot{};
        return Snapshot{true,{},previous};
    }
    auto scope = updates::hash(owner);
    if (!previous.empty() && previous != scope) return Snapshot{};
    SidebarDb threads;
    // All lookups see one read-only snapshot, released on close.
    if (!threads.connect(root / L"state_5.sqlite") ||
        !threads.rows("BEGIN", [](auto) { return false; })) return Snapshot{};
    return project(parse(value),scope,[&](const S &id,W &title) {
        // id is strictly UUID-validated by project(). Never use title/preview
        // (which can contain a prompt) in place of an explicit display name.
        S sql = "SELECT substr(name,1,256),archived FROM threads WHERE id='" + id + "'";
        RowState result = RowState::Missing;
        bool ok = threads.rows(sql.c_str(),[&](auto col) {
            if (result != RowState::Missing) return false;
            auto archived = col(1);
            if (archived != "0" && archived != "1") return false;
            result = archived == "1" ? RowState::Archived : RowState::Available;
            title = wide(col(0));
            return true;
        });
        return ok ? result : RowState::Error;
    });
}
} // namespace detail
