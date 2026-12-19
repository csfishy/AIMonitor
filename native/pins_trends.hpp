#pragma once
namespace pins {
// A display-only snapshot. Never populate the ledger, panel or creation matcher
// with these rows. Only UUIDs and numeric data from closed Codex turns are allowed.
struct CodexTrends {
    static constexpr auto file = L"pin-trends.json";
    static constexpr size_t limit = 2 * 1024 * 1024;
    J entries = J::object();
    S scope;
    bool loaded = false;

    static J encode(const Usage &usage) {
        J recent = J::array();
        for (const auto &t : usage.rows) {
            if (!nav::uuid(t.id) || !t.parent.empty() || t.end <= 0)
                return nullptr;
            auto pack = [](const Tokens &v) { return J::array({v.in, v.out, v.total}); };
            recent.push_back({{"turn", t.id},
                              {"start", t.began},
                              {"end", t.end},
                              {"failed", t.failed},
                              {"known", t.known},
                              {"partial", t.partialUsage},
                              {"main", pack(t.used)},
                              {"child", pack(t.child)}});
        }
        return J{
            {"count", usage.count}, {"total", usage.total}, {"partial", usage.partial}, {"recent", move(recent)}};
    }
    static bool decode(const J &j, Usage &out) {
        const auto &recent = field(j, "recent");
        // Bounds also leave headroom for child costs, cumulative sums and labels.
        constexpr LL bound = 1000000000000000LL;
        auto number = [](const J &n) -> LL { return n.is_number_integer() ? n.get<LL>() : -1; };
        auto unpack = [&](const J &v, Tokens &t) {
            if (!v.is_array() || v.size() != 3)
                return false;
            t.in = number(v[0]);
            t.out = number(v[1]);
            t.total = number(v[2]);
            return min({t.in, t.out, t.total}) >= 0 && max({t.in, t.out, t.total}) <= bound;
        };
        Usage u;
        LL count = number(field(j, "count"));
        u.total = number(field(j, "total"));
        if (count <= 0 || count > 100000000 || u.total < 0 || u.total > bound ||
            !field(j, "partial").is_boolean() || !recent.is_array() ||
            recent.size() != min(size_t(count), size_t(20)))
            return false;
        u.count = int(count);
        u.partial = flag(j, "partial");
        LL subtotal = 0, last = 0;
        set<S> turns;
        for (auto &row : recent) {
            auto &t = u.rows.emplace_back();
            t.id = str(row, "turn");
            t.began = number(field(row, "start"));
            t.end = number(field(row, "end"));
            if (!nav::uuid(t.id) || !turns.insert(t.id).second || t.began < 0 || t.end <= 0 || t.end < last ||
                t.end > 32503680000LL || t.began > 32503680000LL || !field(row, "known").is_boolean() ||
                !field(row, "failed").is_boolean() || !field(row, "partial").is_boolean() ||
                !unpack(field(row, "main"), t.used) || !unpack(field(row, "child"), t.child))
                return false;
            last = t.end;
            t.failed = flag(row, "failed");
            t.known = flag(row, "known");
            t.partialUsage = flag(row, "partial");
            u.known |= t.known || t.child.total > 0;
            subtotal += (t.known ? t.used.total : 0) + t.child.total;
            if ((!t.known || t.partialUsage) && !u.partial)
                return false;
        }
        if (subtotal > u.total || (count <= 20 && subtotal != u.total))
            return false;
        u.known |= u.total > 0; // Older measurements may be outside the last 20 rows.
        out = move(u);
        return true;
    }
    void load(const J &data, S rootTag) {
        loaded = true;
        scope = move(rootTag);
        entries = J::object();
        if (!scope.empty() && field(data, "version") == logs::HistoryIndex::version && str(data, "root") == scope &&
            field(data, "codex").is_object())
            entries = field(data, "codex");
    }
    void restore() {
        error_code ec;
        auto path = storage / file;
        auto size = fs::file_size(path, ec);
        load(!ec && size <= limit ? loadJson(path) : J{},
             updates::hash(utf(codexRoot.lexically_normal().wstring())));
    }
    J snapshot() const { return J{{"version", logs::HistoryIndex::version}, {"root", scope}, {"codex", entries}}; }
    bool read(const S &key, Usage &out) const {
        return key.starts_with("codex:") && nav::uuid(key.substr(6)) && decode(field(entries, key.c_str()), out);
    }
    // Only run when a complete revision or the set of pins changes.
    template <class Items> void save(const Items &items) {
        if (scope.empty())
            return;
        J next = J::object();
        for (auto &item : items) {
            if (item.who || !item.usage.count || item.fromCache || !item.key.starts_with("codex:") ||
                !nav::uuid(item.key.substr(6)))
                continue;
            auto j = encode(item.usage);
            if (!j.is_null())
                next[item.key] = move(j);
        }
        if (next == entries)
            return;
        auto old = move(entries);
        entries = move(next);
        if (demo || testing)
            return;
        auto bytes = snapshot().dump();
        if (bytes.size() > limit || !saveFile(storage / file, bytes))
            entries = move(old); // Optional cache. Retry on a later scan.
    }
};
} // namespace pins
