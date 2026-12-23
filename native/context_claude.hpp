// Included in namespace logs. Claude Code reports usage per request and has
// no capacity field. One set of rules serves the live reader, its seed and the
// result reader. Everything here is read-only and keeps counters, model names
// and session IDs only, never message text.
namespace claudeContext {
// The newest main-thread request is what occupies the window now. Turn totals
// bill the cached prefix again for every request and must never be used here.
bool observe(ContextInfo &c, const J &row, const S &expected = {}) {
    auto type = str(row, "type"), session = str(row, "sessionId");
    if ((type != "assistant" && type != "system") || flag(row, "isSidechain") ||
        (!expected.empty() && session != expected)) return false;
    LL at = isoTime(str(row, "timestamp"));
    if (!c.session.empty() && session != c.session) return false;
    if (type == "system") {
        if (str(row, "subtype") != "compact_boundary") return false;
        c.claude = true;
        c.session = session;
        const auto &meta = field(row, "compactMetadata");
        LL before = val(meta, "preTokens", -1);
        if (str(meta, "trigger") == "auto" && before > 0 && before <= 100000000 && !c.model.empty())
            c.remember({at, before, c.model});
        // A replayed older boundary is a sample, not a new state.
        if (at && c.at && at < c.at) return false;
        c.at = max(c.at, at);
        c.used = -1;
        c.compacted = true;
        return true;
    }
    const auto &m = field(row, "message");
    auto model = str(m, "model");
    if (flag(row, "isMeta") || flag(row, "isApiErrorMessage") || model.empty() || model.front() == '<' ||
        model.size() > 128 || (at && c.at && at < c.at)) return false;
    auto id = str(m, "id", str(row, "requestId"));
    // A late block of the request that was compacted away is not new usage.
    if (c.compacted && !id.empty() && id == c.request) return false;
    const auto &u = field(m, "usage");
    Tokens t;
    if (!readUsage(u, t, true)) return false;
    // More than one iteration has no confirmed meaning for the window. Accept
    // it only when the last one repeats the top-level counters.
    const auto &steps = field(u, "iterations");
    if (steps.is_array() && steps.size() > 1) {
        Tokens last;
        if (!readUsage(steps.back(), last, true) || last.in != t.in) return false;
    }
    c.claude = true;
    c.compacted = false;
    c.session = session;
    c.model = wide(model);
    c.request = move(id);
    if (auto v = str(row, "version"); !v.empty() && v.size() <= 32) c.version = move(v);
    c.at = max(c.at, at);
    c.used = t.in;
    return true;
}
struct Settings {
    bool automatic = true, held = false, shifted = false;
    LL window = 0;
    map<S, LL> models; // 0: explicitly back to automatic
    void add(const J &j) {
        auto size = [](const J &v) -> LL {
            if (!v.is_number_integer()) return -1;
            auto n = v.get<LL>();
            return n >= 100000 && n <= 100000000 ? n : -1;
        };
        const auto &on = field(j, "autoCompactEnabled");
        if (on.is_boolean()) automatic = on.get<bool>();
        if (auto n = size(field(j, "autoCompactWindow")); n > 0) { window = n; models.clear(); }
        const auto &each = field(j, "modelSettings");
        if (each.is_object()) for (auto &[name, v] : each.items()) {
            const auto &w = field(v, "autoCompactWindow");
            if (auto n = size(w); n > 0) models[name] = n;
            else if (w.is_string() && w.get_ref<const S &>() == "auto") models[name] = 0;
        }
        const auto &e = field(j, "env");
        auto one = [&](const char *k) { return str(e, k) == "1"; };
        if (one("DISABLE_AUTO_COMPACT") || one("DISABLE_COMPACT")) off = true;
        if (one("CLAUDE_CODE_DISABLE_1M_CONTEXT")) held = true;
        if (!str(e, "CLAUDE_AUTOCOMPACT_PCT_OVERRIDE").empty()) shifted = true;
        auto text = str(e, "CLAUDE_CODE_AUTO_COMPACT_WINDOW");
        if (!text.empty() && text.size() < 10 && text.find_first_not_of("0123456789") == S::npos) {
            LL n = stoll(text);
            if (n >= 100000) override_ = n;
        }
    }
    bool off = false;
    LL override_ = 0;
    bool enabled() const { return automatic && !off; }
    LL size(const S &model) const {
        if (override_) return override_;
        auto it = models.find(model);
        return it != models.end() ? it->second : window;
    }
};
// The managed file wins over the user's. Project files, launch flags and the
// process environment are out of reach, so the result is always an inference.
fs::path managed = L"C:\\Program Files\\ClaudeCode\\managed-settings.json";
struct Source {
    mutex guard;
    map<S, LL> limits; // 0: catalogs disagree
    Settings settings;
    vector<tuple<fs::path, uintmax_t, fs::file_time_type>> stamps;
    fs::path root;
    LL checked = 0;
    int loads = 0;
    map<S, vector<ContextInfo::Compact>> known;
} source;
void parseCatalog(const J &j, map<S, LL> &out) {
    const auto &models = field(field(field(j, "catalog"), "config"), "models");
    if (!models.is_array() || models.size() > 500) return;
    for (const auto &m : models) {
        auto id = str(m, "id");
        const auto &n = field(field(m, "runtime"), "max_input_tokens");
        if (id.empty() || id.size() > 128 || !n.is_number_integer()) continue;
        auto size = n.get<LL>();
        if (size < 1000 || size > 100000000) continue;
        auto [it, added] = out.try_emplace(id, size);
        if (!added && it->second != size) it->second = 0;
    }
}
// Caller holds the lock. Never called from painting or hover code.
void refresh(LL now) {
    if (source.checked && source.root == claudeRoot && now - source.checked < 10000) return;
    source.checked = now;
    vector<fs::path> files;
    error_code ec;
    for (fs::directory_iterator it(claudeRoot / L"cache" / L"model-catalog", ec), end; !ec && it != end && files.size() < 32; it.increment(ec))
        if (it->path().extension() == L".json") files.push_back(it->path());
    sort(files.begin(), files.end());
    const auto catalogs = files.size();
    files.push_back(claudeRoot / L"settings.json");
    files.push_back(managed);
    decltype(source.stamps) next;
    for (auto &p : files) {
        error_code a, b;
        auto size = fs::file_size(p, a);
        auto time = fs::last_write_time(p, b);
        next.emplace_back(p, a ? 0 : size, b ? fs::file_time_type{} : time);
    }
    if (source.root == claudeRoot && next == source.stamps && source.loads) return;
    source.root = claudeRoot;
    source.stamps = move(next);
    source.limits.clear();
    source.settings = {};
    ++source.loads;
    for (size_t i = 0; i < files.size(); ++i) {
        auto size = get<1>(source.stamps[i]);
        if (!size || size > 4 * 1024 * 1024) continue;
        auto j = loadJson(files[i]);
        if (!j.is_object()) continue;
        if (i < catalogs) parseCatalog(j, source.limits);
        else source.settings.add(j);
    }
}
// Documented default: models with a native 1M window compact on a 400K window
// from Claude Code 2.1.334. No other model or version has a stated default.
bool nativeDefault(const S &model, const S &version) {
    int a = 0, b = 0, c = 0;
    if (sscanf_s(version.c_str(), "%d.%d.%d", &a, &b, &c) != 3 || tie(a, b, c) < make_tuple(2, 1, 334)) return false;
    auto newer = [&](const char *family, int major, int minor) {
        S prefix = S("claude-") + family + "-";
        if (!model.starts_with(prefix)) return false;
        int x = 0, y = 0;
        auto tail = model.substr(prefix.size());
        int n = sscanf_s(tail.c_str(), "%d-%d", &x, &y);
        if (n < 1 || y > 99) y = 0;
        return n >= 1 && (x > major || (x == major && y >= minor));
    };
    return newer("opus", 4, 7) || newer("sonnet", 5, 0) || newer("haiku", 5, 5) || newer("fable", 0, 0);
}
constexpr LL automaticWindow = 400000, smallWindow = 200000;
void resolve(ContextInfo &c, const Settings &s, const map<S, LL> &limits) {
    using Basis = ContextInfo::Basis;
    c.capacity = 0;
    c.basis = Basis::None;
    c.samples = 0;
    auto id = utf(c.model);
    auto found = limits.find(id);
    c.limit = found == limits.end() ? 0 : found->second;
    if (c.model.empty()) return;
    if (!s.enabled()) {
        if (c.limit) { c.capacity = s.held ? min(c.limit, smallWindow) : c.limit; c.basis = Basis::Full; }
        return;
    }
    auto fits = [&](LL n) { return n > 0 && (!c.limit || n <= c.limit) && c.used <= n + n / 10; };
    if (LL n = s.size(id); n > 0) {
        if (c.limit) n = min(n, c.limit);
        if (s.held) n = min(n, smallWindow);
        c.capacity = n;
        c.basis = Basis::Setting;
        return;
    }
    vector<LL> seen;
    for (auto it = c.compacts.rbegin(); it != c.compacts.rend() && seen.size() < 5; ++it)
        if (it->model == c.model) seen.push_back(it->tokens);
    if (seen.size() >= 3) {
        const int count = int(seen.size());
        sort(seen.begin(), seen.end());
        LL middle = count % 2 ? seen[count / 2] : (seen[count / 2 - 1] + seen[count / 2]) / 2;
        // Usage well past an estimate disproves it.
        if (fits(middle)) {
            c.capacity = middle;
            c.basis = Basis::History;
            c.samples = count;
            return;
        }
    }
    LL standard = s.held ? smallWindow : automaticWindow;
    if (!s.shifted && nativeDefault(id, c.version) && !(found != limits.end() && !c.limit) && fits(standard)) {
        c.capacity = standard;
        c.basis = Basis::Default;
        return;
    }
    if (c.limit) { c.capacity = c.limit; c.basis = Basis::Model; }
}
// Worker threads only. The live reader attaches with a short tail while the
// result reader sees the whole file, so samples are shared per session.
void resolve(ContextInfo &c) {
    if (!c.claude) return;
    lock_guard lock(source.guard);
    refresh(ms());
    if (!c.session.empty()) {
        if (source.known.size() > 256 && !source.known.contains(c.session)) source.known.clear();
        auto &all = source.known[c.session];
        ContextInfo joined;
        joined.compacts = all;
        for (auto &v : c.compacts) joined.remember(v);
        all = c.compacts = move(joined.compacts);
    }
    resolve(c, source.settings, source.limits);
}
} // namespace claudeContext
