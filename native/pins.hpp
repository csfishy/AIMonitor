#pragma once
#include <climits>
#include <tuple>
#include "pins_usage.hpp"
#include "pins_trends.hpp"
#include "pins_claude.hpp"
#include "pins_codex.hpp"

namespace tokenbar {
void configure();
void refresh();
void historyChanged();
void menu(int who, const S &session);
RECT reserve(RECT r);
bool cardCenter(const S &key, POINT &center);
} // namespace tokenbar
namespace pins {
// The UI thread owns all pin state. Source threads only publish complete snapshots.
enum class State {
    Off,
    Loading,
    Ready,
    Paused,
    Offline
};
State state[2]{};
struct Link {
    set<S> sessions;
    S scope, current;
};
struct Item {
    S key;
    W title;
    int who = 0;
    bool manual = false;
    bool fromCache = false;
    Usage usage;
    set<S> sessions;
    unsigned revision = UINT_MAX;
    S lastCompanion; // In memory only, no retained textures or pack files.
};
struct Live {
    S id;
    Phase phase = Begin;
    LL tokens = -1, started = 0, ended = 0;
    nav::Target target;
    Tokens reported;
    W task;
    S conversation; // Original case for matching subsequent events.
    bool expired = false;
    W question;
    Query query;
    ContextInfo context;
    fs::path transcript;
    LL finalDurationMs = -1;
    logs::Timeline progress; // In memory only, while a visible pin has no companion.
    LL elapsedMs(LL now) const {
        if (ended && finalDurationMs >= 0) return finalDurationMs;
        LL until = ended ? ended : now;
        return started > 0 && until >= started ? until - started : -1;
    }
    bool active() const { return !id.empty() && !ended && phase <= Wait; }
};
S normalize(S s) {
    for (char &c : s)
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
    return s;
}
bool validKey(const S &s) {
    return (s.starts_with("codex:") && nav::uuid(s.substr(6))) ||
           (s.starts_with("claude-cli:") && nav::uuid(s.substr(11))) ||
           (s.starts_with("claude-code:") && nav::cl::hostOk(s.substr(12)));
}
S rawKey(int who, const S &id) {
    return nav::uuid(id) ? (who ? "claude-cli:" : "codex:") + normalize(id) : "";
}
W fallback(const S &key) {
    return (key.starts_with("codex:") ? L"Codex " : L"Claude ") + wide(key.substr(key.size() - 6));
}
struct Store {
    vector<S> manual, cached[2];
    // Display order only. Never write activity back to a provider's pin order.
    bool liveFirst = false, revealTop = false;
    vector<S> promoted;
    S codexScope;
    // Confirmed sidebar membership without local thread metadata. Keep Live
    // ranks through temporary gaps, but never synthesize a card or an event.
    set<S> missingCodexKeys;
    size_t waitingCodex = 0; // Diagnostic from the current read, even if all rows are missing.
    set<S> hidden;
    map<S, W> titles;
    map<S, Link> links;
    map<S, S> owner;
    set<S> conflict;
    vector<Item> items;
    CodexTrends trends;
    map<S, Live> live;
    // Keep receipts separate from provisional usage, which expires once indexed.
    // Raw keys survive Claude CLI -> Desktop alias discovery.
    map<S, S> pendingTurns;
    map<S, S> companions; // Stable pack IDs only, independent of favorites and provider defaults.
    S assigned(const S &key) const {
        auto it = companions.find(key);
        return it != companions.end() && visible(key) ? it->second : S{};
    }
    bool dirty = false, error = false;
    int top = -1, height = 0, detailScale = 100; // Logical pixels. Zero height fits the pin list.
    W monitor;
    bool locked = false, cumulative = false, contrast = false;
    // A Claude account/workspace the user chose when several exist. Stored only
    // as a hash of the folder names, never the names themselves.
    S claudeScope;
    vector<claudePins::ScopeOption> scopeOptions;
    S selectedScope;
    bool scopePending=false;
    bool knownScope(const S &tag) const {
        return tag.empty() || any_of(scopeOptions.begin(),scopeOptions.end(),[&](auto &v){return v.tag==tag;});
    }
    void index() {
        owner.clear();
        for (const auto &[id, link] : links) {
            if (conflict.contains(id))
                continue;
            for (const auto &cli : link.sessions) {
                auto [it, unique] = owner.emplace(cli, id);
                if (!unique && it->second != id)
                    it->second.clear();
            }
        }
    }
    bool link(S id, S cli, S scope = {}, bool current = false) {
        id = normalize(id);
        cli = normalize(cli);
        if (!nav::cl::hostOk(id) || conflict.contains(id))
            return false;
        auto &l = links[id];
        if (!scope.empty() && !l.scope.empty() && scope != l.scope) {
            conflict.insert(id);
            return true;
        }
        bool changed = false;
        if (!scope.empty() && l.scope.empty()) {
            l.scope = scope;
            changed = true;
        }
        if (nav::uuid(cli)) {
            changed |= l.sessions.insert(cli).second;
            if ((current || l.current.empty()) && l.current != cli) {
                l.current = cli;
                changed = true;
            }
        }
        return changed;
    }
    S canonical(S key) const {
        if (key.starts_with("claude-cli:")) {
            auto it = owner.find(key.substr(11));
            if (it != owner.end() && !it->second.empty())
                return "claude-code:" + it->second;
        }
        return key;
    }
    set<S> sessions(const S &key) const {
        if (!key.starts_with("claude-code:"))
            return {key.substr(key.find(':') + 1)};
        auto id = key.substr(12);
        auto it = links.find(id);
        set<S> ids;
        if (it != links.end() && !conflict.contains(id))
            for (auto &session : it->second.sessions)
                if (canonical(rawKey(1, session)) == key)
                    ids.insert(session);
        return ids;
    }
    bool local(const S &key) const { return find(manual.begin(), manual.end(), key) != manual.end(); }
    bool synced(const S &key) const {
        int w = !key.starts_with("codex:");
        return (w ? pref.syncClaudeCodePins && !scopePending : pref.syncCodexPins) &&
               find(cached[w].begin(), cached[w].end(), key) != cached[w].end();
    }
    bool visible(const S &key) const { return local(key) || (synced(key) && !hidden.contains(key)); }
    S pendingTurn(const S &key) const {
        if (pendingTurns.empty()) return {};
        if (!key.starts_with("claude-code:")) {
            auto it = pendingTurns.find(key);
            return it == pendingTurns.end() ? S{} : it->second;
        }
        for (const auto &[raw, turn] : pendingTurns)
            if (canonical(raw) == key) return turn;
        return {};
    }
    bool clearPending(const S &key, const S &turn = {}) {
        return erase_if(pendingTurns, [&](const auto &p) {
            return (turn.empty() || p.second == turn) && canonical(p.first) == key;
        }) != 0;
    }
    bool acknowledge(const S &key, const S &turn) {
        if (turn.empty() || !clearPending(canonical(key), turn)) return false;
        saveLocal();
        return true;
    }
    void write(const wchar_t *file, const J &value) {
        if (!demo && !testing &&
            !saveFile(storage / file, value.dump(-1, ' ', false, J::error_handler_t::replace)))
            error = true;
    }
    J localJson() const {
        return J{{"version", 1},
                 {"local", manual},
                 {"liveFirst", liveFirst},
                 {"promoted", promoted},
                 {"companions", companions},
                 {"hidden", hidden},
                 {"pendingTurns", pendingTurns},
                 {"top", top},
                 {"height", height},
                 {"scale", detailScale},
                 {"monitor", utf(monitor)},
                 {"locked", locked},
                 {"contrast", contrast},
                 {"cumulative", cumulative},
                 {"claudeScope", claudeScope}};
    }
    void saveLocal() { write(L"pins.json", localJson()); }
    void saveLinks() {
        J json = J::object();
        for (auto &[id, l] : links)
            json[id] = J{{"cli", l.sessions},
                         {"scope", l.scope},
                         {"current", l.current},
                         {"conflict", conflict.contains(id)}};
        write(L"claude-session-links.json", json);
    }
    J cacheJson() const {
        // Never persist a prompt, output, transcript, cwd or PID in a pin file.
        J json = J::object();
        if (!codexScope.empty()) json["codexSidebarScope"] = codexScope;
        if (!missingCodexKeys.empty()) json["missingCodexKeys"] = missingCodexKeys;
        for (int w : {0, 1}) {
            J a = J::array();
            for (const auto &key : cached[w]) {
                auto it = titles.find(key);
                a.push_back({{"key", key}, {"title", it == titles.end() ? S{} : utf(it->second)}});
            }
            json[w ? "claude" : "codex"] = move(a);
        }
        return json;
    }
    void saveCache() { write(L"pins-cache.json", cacheJson()); }
    set<S> claudePinIds() const {
        set<S> ids;
        for (const auto &key : cached[1])
            ids.insert(key.substr(12));
        return ids;
    }
    void load(const J &prefs, const J &records, const J &cache) {
        codexScope = str(cache, "codexSidebarScope");
        const auto &missing = field(cache, "missingCodexKeys");
        if (!codexScope.empty() && missing.is_array() && missing.size() <= 10) {
            for (const auto &v : missing) {
                if (!v.is_string()) continue;
                const auto &key = v.get_ref<const S&>();
                if (key.starts_with("codex:") && validKey(key)) missingCodexKeys.insert(key);
            }
        }
        if (val(prefs, "version") == 1) {
            for (auto &v : field(prefs, "local"))
                if (v.is_string() && validKey(v.get<S>()) && !local(v.get<S>()))
                    manual.push_back(v.get<S>());
            const auto &choices = field(prefs, "companions");
            if (choices.is_object())
                for (auto &[key, id] : choices.items())
                    if (validKey(key) && id.is_string() && !id.get_ref<const S &>().empty() &&
                        id.get_ref<const S &>().size() <= 256)
                        companions[key] = id.get<S>();
            for (auto &v : field(prefs, "hidden"))
                if (v.is_string() && validKey(v.get<S>()))
                    hidden.insert(v.get<S>());
            top = int(clamp(val(prefs, "top", -1), -1LL, 100000LL));
            height = int(clamp(val(prefs, "height"), 0LL, 100000LL));
            detailScale = int(clamp(val(prefs, "scale", 100), 85LL, 150LL));
            monitor = clean(wide(str(prefs, "monitor")), 64);
            locked = flag(prefs, "locked");
            liveFirst = flag(prefs, "liveFirst");
            if (liveFirst) {
                set<S> seen;
                for (const auto &v : field(prefs,"promoted"))
                    if (v.is_string() && validKey(v.get<S>()) && seen.insert(v.get<S>()).second)
                        promoted.push_back(v.get<S>());
            }
            contrast = flag(prefs, "contrast");
            cumulative = flag(prefs, "cumulative");
            claudeScope = str(prefs, "claudeScope");
            if (claudeScope.size() > 128)
                claudeScope.clear();
            const auto &pending = field(prefs, "pendingTurns");
            if (pending.is_object())
                for (const auto &[key, value] : pending.items())
                    if (validKey(key) && !key.starts_with("claude-code:") && value.is_string()) {
                        auto turn = value.get<S>();
                        if (!turn.empty() && turn.size() <= 256) pendingTurns[key] = move(turn);
                    }
        }
        if (records.is_object())
            for (auto &[id, v] : records.items()) {
                if (!nav::cl::hostOk(id))
                    continue;
                for (auto &c : field(v, "cli"))
                    if (c.is_string())
                        link(id, c.get<S>(), str(v, "scope"));
                link(id, str(v, "current"), str(v, "scope"), true);
                if (flag(v, "conflict"))
                    conflict.insert(id);
            }
        index();
        for (int w : {0, 1}) {
            set<S> seen;
            for (auto &v : field(cache, w ? "claude" : "codex")) {
                auto k = str(v, "key");
                if (validKey(k) && k.starts_with(w ? "claude-code:" : "codex:") && seen.insert(k).second) {
                    cached[w].push_back(k);
                    titles[k] = clean(wide(str(v, "title")));
                }
            }
        }
        dirty = true;
    }
    void restore() {
        if (!testing && !demo)
            load(loadJson(storage / L"pins.json"), loadJson(storage / L"claude-session-links.json"),
                 loadJson(storage / L"pins-cache.json"));
    }
    void reconcile() {
        index();
        vector<S> keys;
        set<S> seen, hide;
        for (auto &v : manual) {
            S k = canonical(v);
            if (seen.insert(k).second)
                keys.push_back(k);
        }
        for (auto &v : hidden)
            hide.insert(canonical(v));
        map<S, S> choices;
        for (auto &[key, id] : companions) {
            auto dest = canonical(key);
            if (key == dest || !choices.contains(dest)) choices[dest] = id;
        }
        if (keys != manual || hide != hidden || choices != companions) {
            companions = move(choices);
            manual = move(keys);
            hidden = move(hide);
            saveLocal();
        }
        saveLinks();
        dirty = true;
    }
    void add(S key) {
        if (!validKey(key))
            return;
        key = canonical(key);
        hidden.erase(key);
        if (!local(key))
            manual.push_back(key);
        saveLocal();
        dirty = true;
    }
    void importClaude() {
        if(scopePending) return;
        for (const auto &key : cached[1]) {
            hidden.erase(key);
            if (!local(key))
                manual.push_back(key);
        }
        saveLocal();
        dirty = true;
    }
    void remove(const S &key) {
        erase(promoted, key);
        clearPending(key);
        companions.erase(key);
        erase(manual, key);
        if (synced(key))
            hidden.insert(key);
        saveLocal();
        dirty = true;
    }
    void promote(const S &pin) {
        if (!liveFirst || !visible(pin)) return;
        revealTop = dirty = true;
        if (!promoted.empty() && promoted.front() == pin) return;
        erase(promoted, pin);
        promoted.insert(promoted.begin(), pin);
        saveLocal();
    }
    void setLiveFirst(bool on) {
        liveFirst = on;
        promoted.clear();
        if (on) {
            vector<pair<LL,S>> active;
            for (const auto &item : items)
                if (auto v = latest(item); v && v->active())
                    active.emplace_back(v->started,item.key);
            stable_sort(active.begin(),active.end(),[](auto &a, auto &b){return a.first>b.first;});
            for (auto &[time,key] : active) promoted.push_back(key);
        }
        revealTop = !promoted.empty();
        dirty = true;
        saveLocal();
    }
    void reorder(const S &from, const S &to) {
        bool manualMove = local(from);
        if (from == to || manualMove != local(to))
            return;
        // Only the local group and Claude Code have user-defined order.
        if (!manualMove && (!pref.syncClaudeCodePins || hidden.contains(from) || hidden.contains(to)))
            return;
        auto &keys = manualMove ? manual : cached[1];
        auto src = find(keys.begin(), keys.end(), from);
        auto dest = find(keys.begin(), keys.end(), to);
        if (src == keys.end() || dest == keys.end())
            return;
        if (liveFirst && !promoted.empty()) {
            auto displayed = [&](const S &key) {
                return find_if(items.begin(),items.end(),[&](const Item &i){return i.key==key;});
            };
            auto a = displayed(from), b = displayed(to);
            if (a==items.end() || b==items.end()) return;
            promoted.clear();
            for (auto &item : items) promoted.push_back(item.key);
            auto i = promoted.begin() + (a-items.begin()), j = promoted.begin() + (b-items.begin());
            if (i<j) rotate(i,next(i),next(j));
            else rotate(j,i,next(i));
            dirty = true;
            saveLocal();
            return;
        }
        if (src < dest)
            rotate(src, next(src), next(dest));
        else
            rotate(dest, src, next(src));
        if (manualMove)
            saveLocal();
        else
            saveCache();
        dirty = true;
    }
    // The bar, conversation navigation and companion must follow the same
    // alias. A later completed turn never eclipses another running session.
    const Live *latest(const Item &item, const S **session = nullptr) const {
        const Live *found = nullptr;
        for (const auto &id : item.sessions) {
            auto it = live.find(rawKey(item.who, id));
            if (it == live.end() || it->second.id.empty())
                continue;
            const auto &v = it->second;
            if (!found || pair{v.active(), v.started} > pair{found->active(), found->started}) {
                found = &v;
                if (session)
                    *session = &id;
            }
        }
        return found;
    }
    bool running(const Item &item, Event &event) const {
        const S *id = nullptr;
        const Live *v = latest(item, &id);
        if (!v || !v->active())
            return false;
        event = {item.who, v->phase, v->id, {}, v->conversation.empty() ? *id : v->conversation, {},
                 v->tokens, -1, v->target, v->reported, v->task, v->transcript};
        event.context=v->context;
        if (v->phase == Wait) { event.summary = v->question; event.query=v->query; }
        if (event.target.kind == nav::Kind::None) {
            event.target.kind = item.who ? nav::Kind::ClaudeCode : nav::Kind::Codex;
            event.target.session = event.conversation;
        }
        if (item.key.starts_with("claude-code:"))
            event.target.hostSession = item.key.substr(12);
        return true;
    }
    // Never add live totals to ledger totals. The next complete scan supersedes the live row.
    const Live *provisional(const Item &item) const {
        auto v = latest(item);
        if (!v || v->phase == Detach || v->expired)
            return nullptr;
        if (v->ended) {
            auto id = v->id;
            if (id.starts_with("cl:") || id.starts_with("cx:"))
                id = id.substr(id.rfind(':') + 1);
            for (auto &t : item.usage.rows)
                if (t.id == id || t.id == v->id)
                    return nullptr;
            // An interrupted, missing or deduplicated turn may never enter the ledger.
            if (ms() - v->ended > 120000)
                return nullptr;
        }
        return v;
    }
    // Retain navigation metadata for visible pins but retire provisional
    // amounts exactly once, even on a collapsed rail with no later events.
    bool expire(LL now) {
        bool repaint = false;
        for (auto it = live.begin(); it != live.end();) {
            auto &v = it->second;
            if (v.ended && now - v.ended > 120000) {
                if (!visible(canonical(it->first))) {
                    it = live.erase(it);
                    continue;
                }
                if (!v.expired) {
                    v.expired = true;
                    v.task.clear();
                    repaint = true;
                }
            }
            ++it;
        }
        return repaint;
    }
    void update() {
        if (!trends.loaded && pref.tokenBar && !demo && !testing)
            trends.restore();
        bool changed = dirty;
        if (dirty) {
            map<S, Item> old;
            for (auto &item : items) {
                auto k = canonical(item.key);
                // A later host link upgrades a CLI pin in place. Preserve the
                // returning companion, but prefer an existing Desktop entry.
                if (k == item.key || !old.contains(k))
                    old.insert_or_assign(k, move(item));
            }
            items.clear();
            set<S> seen;
            vector<pair<LL,S>> joined;
            auto append = [&](const S &key, bool pinned) {
                if ((!pinned && hidden.contains(key)) || !seen.insert(key).second)
                    return;
                auto &item = items.emplace_back(move(old[key]));
                item.key = key;
                item.who = !key.starts_with("codex:");
                item.manual = pinned;
                auto ids = sessions(key);
                bool newSessions = ids != item.sessions;
                if (newSessions)
                    item.revision = UINT_MAX;
                item.sessions = move(ids);
                if (liveFirst && newSessions && !count(promoted.begin(),promoted.end(),key))
                    if (auto v = latest(item); v && v->active())
                        joined.emplace_back(v->started,key);
            };
            for (auto &key : manual)
                append(key, true);
            if (pref.syncCodexPins)
                for (auto &key : cached[0])
                    append(key, false);
            if (pref.syncClaudeCodePins && !scopePending)
                for (auto &key : cached[1])
                    append(key, false);
            if (liveFirst) {
                // A new pin or a late Claude alias can first appear mid-turn.
                stable_sort(joined.begin(),joined.end());
                for (auto &[time,key] : joined) promote(key);
                map<S,size_t> rank;
                set<S> retained(manual.begin(),manual.end());
                retained.insert(missingCodexKeys.begin(),missingCodexKeys.end());
                for (auto &source : cached)
                    for (const auto &k : source)
                        if (!hidden.contains(k)) retained.insert(k);
                vector<S> keep;
                for (const auto &raw : promoted) {
                    auto k = canonical(raw);
                    if (retained.contains(k) && rank.emplace(k,keep.size()).second)
                        keep.push_back(k);
                }
                if (keep != promoted) {
                    promoted = move(keep);
                    saveLocal();
                }
                auto position = [&](const Item &i) {
                    auto it = rank.find(i.key);
                    return it == rank.end() ? rank.size() : it->second;
                };
                stable_sort(items.begin(),items.end(),[&](const Item &a,const Item &b){return position(a)<position(b);});
            }
            dirty = false;
        }
        for (auto &item : items) {
            if (item.revision != logs::revision[item.who]) {
                changed |= !item.who;
                item.fromCache = !item.who && !logs::revision[0] && trends.read(item.key, item.usage);
                if (!item.fromCache)
                    item.usage = aggregate(item.who, item.sessions);
                item.revision = logs::revision[item.who];
            }
            auto it = titles.find(item.key);
            item.title = it == titles.end() ? W{} : it->second;
            if (item.title.empty())
                item.title = fallback(item.key);
        }
        if (changed && logs::revision[0] && !unread[0] && pref.tokenBar)
            trends.save(items);
    }
};
Store store;
bool busy[2]{}, again[2]{};
bool claudeAmbiguous = false; // Several Claude accounts and no unique evidence.
unsigned generation = 0;
LL dueScan = 0, scanned = 0, nextCodex = 0, emptyCodex = 0;
atomic<bool> watchStarted = false, watchEnabled = false;
bool enabled(int w) {
    return pref.tokenBar && (w == 0 ? pref.syncCodexPins : pref.syncClaudeCodePins);
}
void apply(codexPins::Snapshot s, LL now = ms()) {
    store.waitingCodex = s.valid ? s.missing.size() : 0;
    // Never count an unresolved snapshot as evidence of an empty sidebar.
    if (!s.valid || (s.ordered.empty() && !s.missing.empty())) {
        emptyCodex = 0;
        state[0] = State::Paused;
        return;
    }
    if (s.ordered.empty() && !store.cached[0].empty()) {
        if (!emptyCodex)
            emptyCodex = now;
        if (now - emptyCodex < 10000) {
            state[0] = State::Paused;
            nextCodex = emptyCodex + 10100;
            return;
        }
    }
    emptyCodex = 0;
    vector<S> next;
    set<S> missing;
    for (const auto &id : s.missing) missing.insert(rawKey(0,id));
    set<S> seen;
    bool changed = false;
    for (auto &item : s.ordered) {
        S k = rawKey(0, item.id);
        if (k.empty()) {
            state[0] = State::Paused;
            return;
        }
        if (!seen.insert(k).second)
            continue;
        next.push_back(k);
        changed |= store.titles[k] != item.title;
        store.titles[k] = move(item.title);
    }
    if (next != store.cached[0] || changed || store.codexScope != s.sidebarScope ||
        missing != store.missingCodexKeys) {
        store.missingCodexKeys = move(missing);
        store.codexScope = move(s.sidebarScope);
        store.cached[0] = move(next);
        store.saveCache();
        store.dirty = true;
    }
    state[0] = State::Ready;
}
// The scope picker uses updates::hash of the
// account/workspace folder pair, or empty to rely on live Desktop evidence only.
// Advancing the generation drops any scan already in flight for the old scope.
void chooseClaudeScope(S tag);
void apply(claudePins::Snapshot s) {
    bool linked = false, changed = false;
    claudeAmbiguous = s.ambiguous;
    if(store.scopeOptions!=s.options || store.selectedScope!=s.selected) {
        store.scopeOptions=move(s.options);
        store.selectedScope=s.selected;
        store.dirty=true;
    }
    // Keep the last good ordering on disk, but do not show or import stale
    // synced cards while another workspace is being established.
    if(s.ambiguous || (!s.selected.empty() && any_of(store.cached[1].begin(),store.cached[1].end(),[&](const S &k){
        auto link=store.links.find(k.substr(12));
        return link==store.links.end() || link->second.scope!=s.selected;
    }))) store.scopePending=store.dirty=true;
    const set<S> previous(store.cached[1].begin(), store.cached[1].end());
    const S scope = s.meta.empty() ? S{} : s.meta.front().scope;
    const S tag = scope.empty() ? S{} : updates::hash(scope);
    auto foreign = [&](const S &id) {
        auto it = store.links.find(id);
        return it != store.links.end() && !it->second.scope.empty() && it->second.scope != tag;
    };
    // A skipped file must not carry a previous workspace's pin into this one.
    set<S> seen = s.skipped;
    if ((!s.meta.empty() && (tag.empty() || (!s.selected.empty() && s.selected!=tag))) ||
        any_of(s.skipped.begin(), s.skipped.end(), foreign) ||
        any_of(s.meta.begin(), s.meta.end(), [&](const auto &m) {
            return m.scope != scope || !seen.insert(m.local).second || foreign(m.local);
        })) {
        if(pref.syncClaudeCodePins) store.scopePending=store.dirty=true;
        state[1] = pref.syncClaudeCodePins ? State::Paused : State::Off;
        return;
    }
    for (auto &m : s.meta) {
        S id = normalize(m.local), k = "claude-code:" + id;
        if (!validKey(k))
            continue;
        linked |= store.link(id, m.cli, tag, true);
        linked |= store.link(id, m.last, tag);
        if (store.conflict.contains(id)) {
            s.valid = false;
            continue;
        }
        bool cached = previous.contains(k);
        if (!cached || !pref.syncClaudeCodePins || (s.online && s.valid)) {
            if (store.titles[k] != m.title) {
                changed |= cached;
                store.dirty |= store.local(k);
            }
            store.titles[k] = move(m.title);
        }
    }
    if (linked)
        store.reconcile();
    if (!pref.syncClaudeCodePins) {
        state[1] = State::Off;
        return;
    }
    if (!s.online || !s.valid) {
        state[1] = s.online ? State::Paused : State::Offline;
        return;
    }
    // Merge on the UI thread so a drag during a scan cannot be undone by its result.
    set<S> incoming(s.ordered.begin(), s.ordered.end());
    vector<S> next;
    for (const auto &key : store.cached[1]) {
        auto id = key.substr(12);
        if (incoming.erase(id) || s.skipped.contains(id))
            next.push_back(key);
    }
    for (const auto &id : s.ordered)
        if (incoming.erase(id))
            next.push_back("claude-code:" + id);
    if (next != store.cached[1] || changed) {
        store.cached[1] = move(next);
        store.saveCache();
        store.dirty = true;
    }
    if(store.scopePending) { store.scopePending=false;store.dirty=true; }
    state[1] = State::Ready;
}

void fetch(int w) {
    if (demo || testing || !pref.tokenBar || (!w && !pref.syncCodexPins))
        return;
    if (busy[w]) {
        again[w] = true;
        return;
    }
    busy[w] = true;
    if (!w)
        nextCodex = ms() + 30000;
    bool includePins = w && pref.syncClaudeCodePins;
    thread([w, gen = generation, includePins, cached = includePins ? store.claudePinIds() : set<S>{},
            prefer = store.claudeScope, previousScope = store.codexScope] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        codexPins::Snapshot codex;
        claudePins::Snapshot claude;
        try {
            if (w)
                claude = claudePins::read(includePins, cached, prefer);
            else
                codex = codexPins::read(previousScope);
        } catch (...) {
        }
        post([=, codex = move(codex), claude = move(claude)]() mutable {
            busy[w] = false;
            if (gen == generation && pref.tokenBar) {
                auto before = state[w];
                auto waiting = store.waitingCodex;
                if (w)
                    apply(move(claude));
                else
                    apply(move(codex));
                // Claude frequently touches its session metadata during a turn.
                // Repaint only after a change visible on the rail or in settings.
                if (store.dirty || state[w] != before || waiting != store.waitingCodex) {
                    tokenbar::refresh();
                    refreshPanel();
                }
            }
            if (again[w]) {
                again[w] = false;
                fetch(w);
            }
        });
    }).detach();
}
void chooseClaudeScope(S tag) {
    if (!store.knownScope(tag) || tag == store.claudeScope)
        return;
    store.claudeScope = move(tag);
    store.scopePending=store.dirty=true;
    store.saveLocal();
    generation++; // A scan in flight for the previous scope is discarded, then repeated.
    if(busy[0]) again[0]=true;
    state[1] = enabled(1) ? State::Loading : State::Off;
    tokenbar::refresh();
    fetch(1);
}
void configure() {
    generation++;
    emptyCodex = 0;
    store.waitingCodex = 0;
    watching = pref.pets || pref.tokenBar;
    store.dirty = true;
    for (int w : {0, 1})
        state[w] = enabled(w) ? State::Loading : State::Off;
    watchEnabled = pref.tokenBar;
    if (!pref.tokenBar) {
        store.live.clear();
        return;
    }
    if (demo || testing)
        return;
    if (!watchStarted.exchange(true))
        thread([] {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            try {
                claudePins::watch(
                    [] {
                        if (watchEnabled)
                            post([] { fetch(1); });
                    },
                    &watchEnabled);
            } catch (...) {
                watchStarted = false;
            }
        }).detach();
    fetch(0);
    fetch(1);
    if (!scanning) {
        scanned = ms();
        logs::scan();
    }
}
S conversationKey(const Event &event) {
    if (!event.parent.empty() || event.id.starts_with("chat:"))
        return {};
    return store.canonical(rawKey(event.who, event.conversation));
}
void confirmResult(const Event &event) {
    if (store.acknowledge(conversationKey(event), event.id))
        tokenbar::refresh();
}
void capture(const nav::Target &target, const S &turnId = {}) {
    if (!pref.tokenBar || target.kind != nav::Kind::ClaudeCode || !nav::uuid(target.session))
        return;
    auto it = store.live.find(rawKey(1, target.session));
    if (it != store.live.end() && it->second.id == turnId)
        it->second.target = target;
    if (store.link(target.hostSession, target.session)) {
        store.reconcile();
        tokenbar::refresh();
    }
}
void event(const Event &e) {
    if (!pref.tokenBar || e.id.starts_with("chat:"))
        return;
    if (e.phase >= Done && e.phase <= Abort && !dueScan)
        dueScan = ms() + 1500;
    if (!e.parent.empty())
        return;
    S key = rawKey(e.who, e.conversation);
    if (key.empty())
        return;
    if (e.revision) {
        auto it = store.live.find(key);
        if (it == store.live.end() || it->second.id != e.id || !it->second.ended) return;
    }
    auto &v = store.live[key];
    if (v.id == e.id && (e.phase == Begin || (v.ended && e.phase <= Wait)))
        return;
    if (e.phase == Begin || ((v.id.empty() || (v.ended && v.id != e.id)) && e.phase <= Wait)) {
        const auto pin = store.canonical(key);
        if (store.pendingTurn(pin) != e.id && store.clearPending(pin))
            store.saveLocal();
        v = {e.id, Begin, e.tokens, ms(), 0, e.target};
        if (!e.id.empty()) store.promote(pin);
        v.conversation = e.conversation;
        if (!pref.pets && e.who && !demo && !testing)
            thread([t = e.target, id = e.id]() mutable {
                try {
                    nav::captureClaude(t);
                    post([t, id] { capture(t, id); });
                } catch (...) {
                }
            }).detach();
    }
    if (v.id != e.id)
        return;
    bool changed = e.phase == Begin || e.phase != v.phase ||
                   (e.tokens >= 0 && (v.tokens != e.tokens || v.reported.in != e.reported.in ||
                                     v.reported.out != e.reported.out)) ||
                   (!e.task.empty() && v.task != e.task);
    v.phase = e.phase;
    v.query=e.query;
    v.context=e.context;
    v.question = e.phase == Wait ? e.summary : W{};
    if (!e.transcript.empty()) v.transcript = e.transcript;
    if (!e.task.empty())
        v.task = e.task;
    if (e.tokens >= 0) {
        v.tokens = e.tokens;
        v.reported = e.reported;
    }
    if (e.phase >= Done && !v.ended) {
        v.ended = ms();
        v.finalDurationMs = e.duration;
        v.progress={};
        const auto pin = store.canonical(key);
        if (e.phase == Done && store.visible(pin) && !e.id.empty()) {
            store.clearPending(pin);
            store.pendingTurns[key] = e.id;
            store.saveLocal();
        }
    }
    if (changed && store.visible(store.canonical(key)))
        tokenbar::refresh();
}
void tick() {
    if (!pref.tokenBar || demo || testing)
        return;
    LL now = ms();
    if (pref.syncCodexPins && now >= nextCodex && !busy[0])
        fetch(0);
    // A completion can arrive before the first pin. Keep the pending scan
    // until the result has somewhere to be shown.
    if (dueScan && !store.items.empty() && now >= dueScan && now - scanned > 5000 && !scanning) {
        dueScan = 0;
        scanned = now;
        logs::scan();
    }
    if (store.expire(now))
        tokenbar::refresh();
}
W status(int w) {
    if (!pref.tokenBar)
        return tr(L"Enable the floating bar first", L"請先啟用用量浮窗");
    if (!enabled(w))
        return tr(L"Off · local pins only", L"已關閉，僅顯示本機釘選");
    if (state[w] == State::Loading)
        return tr(L"Checking…", L"正在讀取…");
    if (state[w] == State::Offline)
        return tr(L"Claude offline · cached", L"Claude 未執行，顯示快取");
    if (!w && store.waitingCodex) {
        auto count = to_wstring(store.waitingCodex);
        if (state[w] == State::Paused)
            return count + tr(L" pending · keeping last list", L" 筆待確認，保留上次清單");
        return tr(L"Sidebar · ", L"側欄 · 已同步 ") + to_wstring(store.cached[0].size()) +
               tr(L" synced · ", L" 筆，") + count + tr(L" pending", L" 筆待確認");
    }
    if (w == 1 && state[w] == State::Paused && claudeAmbiguous)
        return tr(L"Multiple accounts · select a fallback below",
                  L"偵測到多個帳戶，請在下方選擇備援範圍");
    if (state[w] == State::Paused)
        return tr(L"Sync paused · cached", L"同步暫停，保留上次清單");
    if (w == 1)
        return tr(L"Following Claude pins · ", L"跟隨 Claude 釘選 · ") + to_wstring(store.cached[1].size()) +
               tr(L"", L" 個");
    if (!store.codexScope.empty())
        return tr(L"Sidebar · ", L"側欄 · ") + to_wstring(store.cached[0].size()) +
               tr(L"/10 local · may include groups", L"/10 筆本機對話，可能含自訂分組");
    return tr(L"App Server · ", L"本機服務 · ") + to_wstring(store.cached[w].size()) + tr(L" pins", L" 個釘選");
}
nav::Target target(const Item &item) {
    nav::Target t;
    Event active{};
    if (store.running(item, active))
        t = active.target;
    else if (auto v = store.latest(item))
        t = v->target;
    if (!item.who) {
        t.kind = nav::Kind::Codex;
        t.session = item.key.substr(6);
    } else {
        S id;
        if (item.key.starts_with("claude-code:")) {
            id = item.key.substr(12);
            if (store.conflict.contains(id))
                return {};
        }
        if (t.session.empty() && !item.sessions.empty()) {
            auto session = *item.sessions.begin();
            if (!id.empty() && item.sessions.contains(store.links[id].current))
                session = store.links[id].current;
            t = historyTarget(session);
            t.session = session;
        }
        t.kind = nav::Kind::ClaudeCode;
        t.hostSession = id;
    }
    return t;
}
} // namespace pins
