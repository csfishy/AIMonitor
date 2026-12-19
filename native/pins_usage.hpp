#pragma once
namespace pins {
struct Usage {
    vector<TaskRow> rows; // The last 20 finished turns, oldest first. An unknown amount is a gap.
    LL total = 0;
    int count = 0;
    bool known = false, partial = false;
};
// Called on the UI thread after a complete scan, or after changing a pin's aliases.
// In-flight Work events are a separate snapshot, never an increment to this ledger.
Usage aggregate(int who, const set<S> &sessions) {
    Usage out;
    if ((who != 0 && who != 1) || sessions.empty())
        return out;
    const auto &ledger = logs::ledger[who];
    const auto &index = logs::ledgerIndex[who];
    vector<size_t> selected;
    for (const auto &session : sessions) {
        auto it = index.sessions.find(logs::sessionKey(session));
        if (it == index.sessions.end())
            continue;
        for (auto i : it->second) {
            const auto &row = ledger[i];
            if (row.parent.empty() && !row.id.empty() && row.end > 0)
                selected.push_back(i);
        }
    }
    sort(selected.begin(), selected.end(), [&](size_t a, size_t b) {
        const auto &x = ledger[a], &y = ledger[b];
        return tie(x.end, x.began, x.sequence, x.id) < tie(y.end, y.began, y.sequence, y.id);
    });
    set<string_view> turns;
    set<size_t> billed;
    deque<pair<size_t, Tokens>> recent;
    for (auto i : selected) {
        const auto &row = ledger[i];
        if (!turns.insert(row.id).second)
            continue;
        Tokens cost = row.used;
        bool duplicate = false;
        // Deduplicate within this pin only. A standalone CLI session can still
        // show all of its own costs, including messages copied by a fork.
        if (auto found = index.overlaps.find(i); row.known && found != index.overlaps.end()) {
            for (auto &[key, amount] : found->second)
                if (!billed.insert(key).second) {
                    cost = cost - amount;
                    duplicate = true;
                }
        }
        // A replay with a new prompt UUID and no new messages is not a new task.
        if (duplicate && !cost.total && !row.child.total)
            continue;
        out.partial |= row.partialUsage || !row.known;
        if (row.known || row.child.total > 0) {
            out.known = true;
            out.total += (row.known ? cost.total : 0) + row.child.total;
        }
        ++out.count;
        recent.emplace_back(i, cost);
        if (recent.size() > 20)
            recent.pop_front();
    }
    out.rows.reserve(recent.size());
    for (auto &[i, cost] : recent) {
        out.rows.push_back(ledger[i]);
        out.rows.back().used = cost;
    }
    return out;
}
nav::Target historyTarget(const S &session) {
    if (!nav::uuid(session))
        return {};
    const auto &origins = logs::ledgerIndex[1].origins;
    auto found = origins.find(logs::sessionKey(session));
    if (found == origins.end())
        return {};
    const auto &source = found->second;
    if (source.conflict || !nav::cl::cwdShape(source.cwd) ||
        (source.entry != "cli" && source.entry != "claude-desktop" && source.entry != "desktop"))
        return {};
    nav::Target target;
    target.kind = nav::Kind::ClaudeCode;
    target.session = found->first;
    target.cwd = source.cwd;
    target.entry = source.entry;
    return target;
}
} // namespace pins
