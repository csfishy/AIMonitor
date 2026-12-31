#pragma once
#include "glass_preview.hpp"
// Compare the optimized sliding windows with zero-padded integer box blurs,
// including the narrowest valid surfaces and reuse after a DPI change.
bool testInkBlur() {
    Surface s;
    tokenbar::InkShadow shadow;
    for (int radius = 8; radius >= 1; --radius) {
        for (int extra : {0, 7, 16, 33, 64, 1024}) {
            if (extra == 1024 && radius != 6)
                continue;
            // Uneven partition boundaries exercise the large high-DPI path.
            int divisor = radius * 2 + 1, w = divisor + extra, h = extra == 1024 ? 1001 : divisor + 2;
            int pitch = (w + 3) & ~3;
            if (!s.allocate(w, h, nullptr, pitch))
                return false;
            fill_n(s.bits, size_t(pitch) * h, 0xff22aa77u);
            vector<unsigned char> expected(w * h), next(w * h);
            for (int i = 0; i < w * h; ++i) {
                int alpha = (i * 197 + i / w * 71) & 255;
                s.row(i / w)[i % w] = DWORD(alpha) << 24;
                expected[i] = static_cast<unsigned char>(2 * max(0, alpha - 128));
            }
            for (int step = 0; step < 4; ++step) {
                for (int y = 0; y < h; ++y)
                    for (int x = 0; x < w; ++x) {
                        int sum = 0;
                        for (int k = -radius; k <= radius; ++k) {
                            int i = x + (step % 2 ? 0 : k), j = y + (step % 2 ? k : 0);
                            if (i >= 0 && i < w && j >= 0 && j < h)
                                sum += expected[j * w + i];
                        }
                        next[y * w + x] = static_cast<unsigned char>(sum / divisor);
                    }
                expected.swap(next);
            }
            shadow.apply(s, radius / 2.5f, 0);
            if (!equal(expected.begin(), expected.end(), shadow.mask.begin()))
                return false;
            for (int y = 0; y < h; ++y)
                for (int x = w; x < pitch; ++x)
                    if (s.row(y)[x] != 0xff22aa77u)
                        return false;
        }
    }
    return true;
}
void testTokenBar() {
    using namespace tokenbar;
    auto require = [](bool ok, const char *what) {
        if (!ok)
            throw runtime_error(what);
    };
    require(testInkBlur(), "Glass blur matches exact integer division at all supported radii");
    auto original = pref;
    pref.tokenBar = true;
    pref.barQuota = false;
    pref.syncCodexPins = true;
    pref.syncClaudeCodePins = true;
    pref.lang = 2;
    pref.light = false;
    for (int who : {0, 1}) {
        auto saved = pins::state[who];
        pins::Item item{};
        item.who = who;
        const W prefix = ui::provider(who) + L"  /  ";
        pins::state[who] = pins::State::Ready;
        pref.lang = 1;
        require(pinHeading(item) == prefix + L"Following", "Following heading omits global counts");
        pref.lang = 2;
        require(pinHeading(item) == prefix + L"跟隨釘選", "Both providers share the localized pin heading");
        pins::state[who] = pins::State::Paused;
        require(pinHeading(item) == prefix + L"快取", "Cached heading retains provider");
        item.manual = true;
        require(pinHeading(item) == prefix + L"本機釘選", "Local heading overrides sync state");
        pins::state[who] = saved;
    }
    const S a = "10000000-0000-0000-0000-000000000001", b = "10000000-0000-0000-0000-000000000002",
            c = "10000000-0000-0000-0000-000000000003", d = "10000000-0000-0000-0000-000000000004";
    const S id = "local_" + b, key = "claude-code:" + id;
    const S one = pins::rawKey(0, a), two = pins::rawKey(0, c);
    {
        auto prior = move(store);
        const auto due = pins::dueScan;
        store = {};
        store.add(one);
        store.cached[0] = {two};
        store.cached[1] = {key};
        store.link(id,b);
        store.index();
        auto order = [&] {
            store.update();
            vector<S> keys;
            for (auto &i : store.items) keys.push_back(i.key);
            return keys;
        };
        const vector<S> normal{one,two,key}, cx{two,one,key}, cl{key,two,one};
        pins::event({0,Begin,"cx:first",{},c});
        require(!store.liveFirst && order()==normal,"Default keeps source pin order");
        store.setLiveFirst(true);
        require(order()==cx && exchange(store.revealTop,false),"Already active conversation moves up");
        pins::event({1,Begin,"cl:first",{},b});
        require(order()==cl && exchange(store.revealTop,false),"Claude starts above local and Codex cards");
        pins::event({0,Work,"cx:first",{},c});
        pins::event({0,Begin,"cx:first",{},c});
        pins::event({0,Begin,"cx:child","cx:first",a});
        pins::event({1,Done,"cl:first",{},b});
        store.dirty=true;
        require(order()==cl && !store.revealTop,"Progress, duplicate starts, children, Done and sync preserve order");
        pins::Store loaded;
        loaded.load(store.localJson(),J::object(),store.cacheJson());
        loaded.update();
        require(loaded.liveFirst && loaded.items.size()==3 && loaded.items.front().key==key,
                "Live order survives restart");
        pins::event({0,Done,"cx:first",{},c});
        pins::event({0,Begin,"cx:second",{},c});
        require(order()==vector<S>{two,key,one},"Next turn promotes only its conversation");
        store.setLiveFirst(false);
        require(order()==normal && store.promoted.empty(),"Switch off restores source order");
        pins::dueScan=due;
        store=move(prior);
    }
    {
        const auto due = pins::dueScan;
        store.add(one);
        store.add(two);
        store.add(key);
        store.link(id, b);
        store.index();
        store.update();
        require(store.pendingTurns.empty(), "No historical completion notifications on first use");
        pins::event({0, Begin, "cx:alpha", {}, a});
        pins::event({0, Done, "cx:child", "cx:alpha", a});
        require(store.pendingTurn(one).empty(), "Mini completion does not finish its parent");
        pins::event({0, Done, "cx:alpha", {}, a, {}, 358000});
        pins::event({1, Begin, "cl:test:beta", {}, b, {}, 126000});
        require(store.pendingTurn(one) == "cx:alpha" && store.live[pins::rawKey(1,b)].active(),
                "Live and unread tasks coexist");
        select(one);
        view.expanded = true;
        compose({0, 0, 3840, 1800}, 2);
        require(view.detailTurn == "cx:alpha" && view.nextPulse, "Visible completion offers read and glow");
        view.expanded = false;
        store.expire(ms() + 121000);
        pins::Store restored;
        restored.load(store.localJson(), {}, {});
        require(restored.pendingTurn(one) == "cx:alpha", "Done survives expiry and restart");
        ReadDwell dwell;
        require(!dwell.elapsed(one, "cx:alpha", 100) && !dwell.elapsed(one, "cx:alpha", 2099) &&
                    !dwell.elapsed(one, {}, 2100) && !dwell.elapsed(one, "cx:alpha", 2150) &&
                    !dwell.elapsed(two, "cx:alpha", 4150) && !dwell.elapsed(one, "cx:new", 6200) &&
                    dwell.elapsed(one, "cx:new", 8200), "Dwell requires two uninterrupted seconds on one turn");
        pins::event({0, Begin, "cx:new", {}, a});
        require(store.pendingTurn(one).empty(), "New task supersedes unread completion");
        pins::event({0, Done, "cx:new", {}, a});
        pins::confirmResult({0, Done, "cx:alpha", {}, a});
        require(store.pendingTurn(one) == "cx:new", "Late click callback cannot acknowledge a newer turn");
        pins::confirmResult({0, Done, "cx:new", {}, a});
        pins::event({0, Done, "cx:new", {}, a});
        require(store.pendingTurn(one).empty(), "Repeated final usage cannot restore an acknowledged turn");
        pins::event({1, Done, "cl:test:beta", {}, b});
        require(store.pendingTurn(key) == "cl:test:beta" && store.acknowledge(key, "cl:test:beta"),
                "Desktop and CLI aliases acknowledge the same completion");
        restored = {};
        restored.load(store.localJson(), {}, {});
        require(restored.pendingTurns.empty(), "Acknowledged tasks restart in idle");
        compose({0, 0, 3840, 1800}, 2);
        require(!view.nextPulse, "Idle rows need no animation timer");
        view = {};
        store = {};
        pins::dueScan = due;
    }
    {
        const S raw = pins::rawKey(1, b);
        store.add(one);
        store.add(raw);
        store.update();
        select(raw);
        view.expanded = store.locked = true;
        view.chosen = "previous";
        store.items.back().lastCompanion = "sample";
        store.link(id, b);
        store.reconcile();
        store.update();
        compose({0, 0, 1366, 768}, 1);
        require(view.selected == key && view.chosen == "previous" && store.items.back().lastCompanion == "sample",
                "An upgraded CLI alias retains selection, chosen turn and returning pack");
        pins::event({1, Begin, "new", {}, b});
        auto &v = store.live.at(raw);
        v.started = 123;
        pins::event({1, Work, "new", {}, b, {}, 80});
        pins::event({1, Begin, "new", {}, b});
        require(v.phase == Work && v.tokens == 80 && v.started == 123, "Repeated starts never rewind a live estimate");
        nav::Target stale;
        stale.kind = nav::Kind::ClaudeCode;
        stale.session = b;
        stale.cliPid = 22;
        pins::capture(stale, "previous");
        require(!v.target.cliPid, "Navigation captured during an old turn cannot overwrite the current destination");
        pins::capture(stale, "new");
        require(v.target.cliPid == 22, "A matching navigation capture reaches the live session");
        pins::event({1, Done, "new", {}, b, L"sample", 93});
        pins::event({1, Work, "new", {}, b, {}, 90});
        require(v.phase == Done && v.tokens == 93, "Late progress never turns a completed pin back into work");
        require(!store.expire(v.ended + 120000) && store.expire(v.ended + 120001) &&
                    !store.provisional(store.items.back()) && !store.expire(v.ended + 120002) && v.target.cliPid == 22,
                "An expired provisional row retires once and keeps its navigation target");
        const S upper = "A0000000-0000-0000-0000-00000000000A";
        pins::apply(codexPins::Snapshot{true, {{upper, L"One"}, {pins::normalize(upper), L"Alias"}}});
        require(store.cached[0].size() == 1 && store.titles[store.cached[0].front()] == L"One",
                "Mixed case Codex IDs count as the same pin");
        store = {};
        view = {};
        pins::dueScan = 0;
    }
    {
        // Discover pins in a different order from their creation times and the directory listing.
        const S ka = "claude-code:local_" + a, kc = "claude-code:local_" + c, kd = "claude-code:local_" + d;
        claudePins::Snapshot scan;
        scan.online = true;
        scan.version = "test";
        scan.meta = {{"local_" + a, a, {}, "one", L"同名", false, false, 200},
                     {id, b, {}, "one", L"同名", false, true, 300},
                     {"local_" + c, c, {}, "one", L"同名", false, false, 100},
                     {"local_" + d, d, {}, "one", L"同名", false, false, 50}};
        claudePins::Validation guard;
        auto publish = [&](LL now) {
            scan.valid = guard.validate(scan, now, store.claudePinIds());
            pins::apply(scan);
            store.update();
        };
        publish(1);
        scan.meta[0].starred = true;
        scan.meta[2].starred = true;
        publish(2);
        require(store.cached[1] == vector<S>{key, kc, ka} && pins::status(1) == L"跟隨 Claude 釘選 · 3 個",
                "Keep earlier pins first, then append simultaneous stars in creation order");
        require(store.items.size() == 3 && pins::target(store.items[1]).hostSession == "local_" + c &&
                    pins::target(store.items[1]).session == c,
                "A followed Claude item opens its own Desktop session despite equal titles");
        scan.meta[2].starred = false;
        publish(3);
        scan.meta[2].starred = true;
        publish(4);
        require(store.cached[1] == vector<S>{key, ka, kc}, "Repinning appends at the end");
        select(kc);
        view.expanded = true;
        compose({0, 0, 1920, 1000}, 1.25f);
        auto railButton = [&](int row) {
            return at(MAKELPARAM(lround((view.railX + 38) * view.dpi),
                                 lround((view.railY + 88 + card * row) * view.dpi)));
        };
        auto from = railButton(2), to = railButton(0);
        require(from.action == Pick && to.action == Pick && from.key == kc && to.key == key,
                "Claude drag endpoints resolve to the intended rail rows");
        store.reorder(from.key, to.key);
        store.update();
        compose({0, 0, 1920, 1000}, 1.25f);
        require(railButton(0).key == kc && view.selected == kc, "The selected Claude row moves with a drag");
        saveFile(L"bar-claude.png", barFrame().png());
        view = {};
        require(store.cached[1] == vector<S>{kc, key, ka} && store.items[0].key == kc && store.manual.empty(),
                "Drag followed Claude pins in the rail without making local pins");
        // A snapshot captured before the drag must not replace the latest UI order.
        pins::apply(scan);
        require(store.cached[1] == vector<S>{kc, key, ka}, "A late scan preserves the drag");
        auto folder = fs::current_path() / format(L"pin-restart-{}-{}", GetCurrentProcessId(), ms());
        require(fs::create_directory(folder) && saveFile(folder / L"pins-cache.json", store.cacheJson().dump()),
                "Persist the actual pin cache format in an isolated directory");
        store = {};
        store.load({}, {}, loadJson(folder / L"pins-cache.json"));
        scan.meta[1].title = L"重新命名";
        publish(5);
        require(store.cached[1] == vector<S>{kc, key, ka} && store.items[1].title == L"重新命名",
                "Restart and activity update titles without sorting the bar");
        store.reorder(kc, ka);
        require(store.cached[1] == vector<S>{key, ka, kc}, "Drag a Claude pin down");
        scan.meta[0].archived = true;
        scan.meta[3].starred = true;
        scan.meta.erase(scan.meta.begin() + 1);
        scan.skipped.insert(id);
        publish(6);
        require(store.cached[1] == vector<S>{key, kc, kd} && store.titles[key] == L"重新命名",
                "A damaged pin keeps its position while another is archived and a third joins");
        auto foreign = scan;
        foreign.meta = {
            {"local_10000000-0000-0000-0000-000000000009", {}, {}, "other", L"外部", false, true, 700}};
        foreign.valid = claudePins::Validation{}.validate(foreign, 0);
        pins::apply(foreign);
        require(pins::state[1] == pins::State::Paused && store.cached[1] == vector<S>{key, kc, kd},
                "A skipped pin from another scope cannot mix with the current workspace");
        scan.skipped.clear();
        scan.meta.push_back({id, b, {}, "one", L"重新命名", false, false, 300});
        publish(7);
        require(store.cached[1] == vector<S>{kc, kd}, "An unstarred repaired file leaves the bar");
        scan.online = false;
        publish(8);
        require(pins::state[1] == pins::State::Offline && pins::status(1).find(L"Claude 未執行") != W::npos &&
                    store.items.size() == 2,
                "Desktop closed shows the cached bar and offline status");
        scan.online = true;
        store.cached[0] = {one, two};
        store.add(key);
        store.reorder(one, two);
        store.reorder(kc, one);
        store.reorder(key, kc);
        require(store.cached[0] == vector<S>{one, two} && store.cached[1] == vector<S>{kc, kd} &&
                    store.manual == vector<S>{key},
                "No drag between groups or within the Codex source");
        for (auto &m : scan.meta)
            m.starred = false;
        auto last = scan.meta[1];
        scan.meta.erase(scan.meta.begin() + 1);
        scan.skipped.insert(last.local);
        publish(10);
        require(store.cached[1] == vector<S>{kc} && pins::state[1] == pins::State::Ready,
                "An unreadable last pin keeps its position without delaying other removals");
        scan.skipped.clear();
        scan.meta.push_back(last);
        publish(10010);
        require(store.cached[1] == vector<S>{kc} && pins::state[1] == pins::State::Paused,
                "Empty confirmation starts only after the damaged pin can be checked");
        publish(20010);
        require(store.cached[1].empty() && store.manual == vector<S>{key} && store.items.size() == 3,
                "Confirmed empty only removes the followed Claude group");
        store = {};
    }
    {
        pins::Store restored;
        restored.load(J{{"version", 1},
                        {"local", J::array({one, one, "bad", key})},
                        {"hidden", J::array({two})},
                        {"scale", 270},
                        {"locked", true}},
                      J{{id, J{{"cli", J::array({b, d, "invalid"})}, {"current", b}}}},
                      J{{"codex", J::array({J{{"key", two}, {"title", "B"}}})}});
        restored.update();
        require(restored.manual.size() == 2 && restored.items.size() == 2 && !restored.height &&
                    restored.detailScale == 150 && restored.locked && !restored.visible(two) &&
                    restored.items[1].sessions.size() == 2,
                "Restore valid local pins, hidden pins and aliases");
        restored.link("local_" + a, b);
        restored.index();
        require(restored.sessions(key) == set<S>{d} &&
                    restored.canonical(pins::rawKey(1, b)) == pins::rawKey(1, b),
                "An ambiguous alias belongs to neither desktop conversation");
    }
    require(!nav::allowedUri(L"claude://claude.ai/chat/" + wide(a)) &&
                !nav::allowedUri(L"claude://claude.ai/chat/" + wide(a) + L"?bad") &&
                nav::allowedUri(L"claude://code/continue?session=local_" + wide(a)),
            "Claude Chat URI is never launched; only verified Code continue requests are");
    {
        auto keep = pins::state[1];
        auto cachedPins = store.cached[1];
        claudePins::Snapshot many;
        many.online = true;
        many.ambiguous = true;
        many.scopes = 2;
        pins::apply(many);
        require(pins::claudeAmbiguous && pins::state[1] != pins::State::Ready && store.cached[1] == cachedPins,
                "Several Claude accounts pause with a reason and keep the last list");
        pins::apply(claudePins::Snapshot{});
        require(!pins::claudeAmbiguous, "The ambiguity reason clears with the next scan");
        pins::state[1] = keep;
    }
    pins::apply(codexPins::Snapshot{true, {{a, L"精靈互動與測試"}, {c, L"模組創作"}}});
    pins::apply(codexPins::Snapshot{});
    require(pins::state[0] == pins::State::Paused && store.cached[0].size() == 2, "Unreachable source kept cache");
    pins::apply(codexPins::Snapshot{true, {}});
    require(store.cached[0].size() == 2, "Unverified empty Codex snapshot discarded");
    pins::apply(codexPins::Snapshot{true, {{a, L"精靈互動與測試"}, {c, L"模組創作"}}});
    store.add(pins::rawKey(1, b));
    claudePins::Snapshot source;
    source.meta = {{id, b, d, "test", L"繁中安裝指南", false, true}};
    source.online = true;
    source.valid = claudePins::Validation{}.validate(source, 0);
    pins::apply(source);
    store.update();
    require(store.items.size() == 3 && store.manual[0] == key && store.items.front().sessions.size() == 2,
            "Desktop pin and CLI resolve to one item with two aliases");
    auto other = source;
    other.meta[0].scope = "different";
    other.meta[0].title = L"Foreign";
    pins::apply(other);
    require(pins::state[1] == pins::State::Paused && store.titles[key] == L"繁中安裝指南",
            "Metadata in a different workspace cannot replace a link");
    source.online = false;
    source.ordered.clear();
    pins::apply(source);
    require(pins::state[1] == pins::State::Offline && !store.cached[1].empty(), "Offline cache preserved");
    source.online = true;
    source.ordered = {id};
    pins::apply(source);
    store.remove(key);
    store.update();
    require(store.items.size() == 2 && store.hidden.contains(key), "Hide only locally");
    store.add(one);
    store.add(key);
    store.reorder(one, key);
    store.update();
    require(store.items[0].key == key && store.items[2].key == two, "Manual ordering precedes source ordering");
    store.reorder(key, one);
    store.update();
    require(store.items.size() == 3 && store.items[1].key == key && pins::target(store.items[1]).hostSession == id,
            "Correct Claude launch target");
    for (int i = 0; i < 3; ++i) {
        auto &u = store.items[i].usage;
        int n = i == 0 ? 8 : i == 1 ? 5 : 4;
        const LL values[] = {38020, 29634, 77024, 44692, 60705, 105170, 57274, 114174};
        for (int j = 0; j < n; ++j) {
            TaskRow t{};
            t.id = "turn-" + to_string(j);
            t.end = 1797673800 - 600 * (n - j);
            t.began = t.end - 75;
            t.prompt = i == 0 ? L"調整精靈靠近時的互動效果" : i == 1 ? L"補上安裝與額度設定說明" : L"製作精靈模組";
            t.known = true;
            t.used.total = (j == n - 1 && i) ? (i == 1 ? 39579 : 873528) : values[j];
            t.child = {3610, 0, 250, 0, 3860};
            t.used.total -= t.child.total;
            t.used.out = 1475;
            t.used.in = t.used.total - t.used.out;
            u.total += t.used.total + t.child.total;
            u.known = true;
            u.rows.push_back(t);
            u.count++;
        }
    }
    {
        // Round-trip only closed, aggregated turns. No text, live events or Claude aliases in this file.
        auto savedStore = move(store);
        auto savedView = move(view);
        auto previousRows = move(logs::ledger[0]);
        auto previousIndex = move(logs::ledgerIndex[0]);
        auto previousRevision = logs::revision[0];
        auto previousUnread = unread[0];
        logs::ledger[0].clear();
        logs::ledgerIndex[0] = {};
        logs::revision[0] = 0;
        unread[0] = 0;
        auto fixture = savedStore.items;
        auto &pin = fixture[0];
        for (int j = 0; j < int(pin.usage.rows.size()); ++j) {
            auto &t = pin.usage.rows[j];
            t.id = format("20000000-0000-0000-0000-{:012}", j);
            t.prompt = L"PRIVATE PROMPT";
            t.session = a;
        }
        pin.usage.rows.front().failed = true;
        pins::CodexTrends saved;
        saved.load({}, "root");
        saved.save(fixture);
        auto data = parse(saved.snapshot().dump());
        require(saved.entries.size() == 1 && data.dump().find("PRIVATE") == S::npos &&
                    !saved.entries.contains(key),
                "Only Codex usage with UUIDs persists; prompts and Claude aliases stay out");
        store = {};
        store.trends.load(data, "different");
        pins::Usage recovered;
        require(!store.trends.read(one, recovered), "Do not reuse trends across Codex homes");
        auto outdated = data;
        outdated["version"] = logs::HistoryIndex::version - 1;
        store.trends.load(outdated, "root");
        require(!store.trends.read(one, recovered), "Invalidate display totals alongside the history index");
        pins::Usage older;
        older.total = 42;
        older.count = 21;
        older.known = older.partial = true;
        for (int j = 0; j < 20; ++j)
            older.rows.push_back({format("20000000-0000-0000-0000-{:012}", j), {}, {}, 100 + j});
        require(pins::CodexTrends::decode(pins::CodexTrends::encode(older), recovered) &&
                    recovered.known && recovered.total == 42 && recovered.partial,
                "A measurement before the last twenty gaps survives a warm start");
        auto broken = data;
        broken["codex"][one]["recent"][0]["main"][0] = -1;
        store.trends.load(broken, "root");
        require(!store.trends.read(one, recovered), "Reject invalid token counts");
        broken = data;
        broken["codex"][one]["total"] = 1;
        store.trends.load(broken, "root");
        require(!store.trends.read(one, recovered), "Recent rows must agree with the cached total");
        store.trends.load(data, "root");
        store.add(one);
        store.titles[one] = pin.title;
        store.update();
        auto &initial = store.items.front();
        require(initial.fromCache && initial.usage.count == 8 && initial.usage.total == pin.usage.total &&
                    initial.usage.rows.front().failed && initial.usage.rows.front().prompt.empty() &&
                    initial.usage.rows.back().child.total == 3860 && logs::ledger[0].empty() && !logs::revision[0],
                "Startup shows a sanitized snapshot without changing the accounting ledger");
        view = {};
        select(one);
        view.expanded = true;
        compose({0, 0, 1920, 1000}, 1);
        saveFile(L"bar-cache.png", barFrame().png());
        const auto &last = pin.usage.rows.back();
        store.live[one] = {"cx:" + last.id, Done, last.used.total, ms(), ms()};
        require(!store.provisional(initial), "Cached turn ID suppresses duplicate end events");
        logs::ledger[0] = {last};
        logs::LedgerBuilder builder;
        builder.build(logs::ledger[0]);
        logs::ledgerIndex[0] = move(builder.index);
        ++logs::revision[0];
        unread[0] = 1;
        store.update();
        require(!initial.fromCache && initial.usage.count == 1 &&
                    initial.usage.total == last.used.total + last.child.total &&
                    initial.usage.rows.front().prompt == last.prompt && store.trends.snapshot() == data,
                "A partial scan replaces the view, never the last good snapshot");
        unread[0] = 0;
        ++logs::revision[0];
        store.update();
        require(store.trends.read(one, recovered) && recovered.count == 1 &&
                    recovered.total == initial.usage.total,
                "A complete revision replaces cached totals without adding them");
        store.remove(one);
        store.update();
        require(store.trends.entries.empty(), "Unpinned items do not persist across successful refreshes");
        logs::ledger[0] = move(previousRows);
        logs::ledgerIndex[0] = move(previousIndex);
        logs::revision[0] = previousRevision;
        unread[0] = previousUnread;
        view = move(savedView);
        store = move(savedStore);
    }
    {
        auto savedView = view;
        auto savedItems = store.items;
        auto savedLive = store.live;
        auto savedPending = store.pendingTurns;
        store.items[0].title = L"Dashboard";
        store.items[1].title = L"Review";
        store.items[2].title = L"Tests";
        store.live[one] = {"cx:running", Work, 126000, ms(), 0};
        store.pendingTurns[pins::rawKey(1, b)] = "cl:test:turn-4";
        pref.lang = 1;
        view.expanded = false;
        compose({0, 0, 3840, 1800}, 2);
        glassTest::example(barFrame(), L"bar-task-states.png");
        pref.lang = 2;
        compose({0, 0, 3840, 1800}, 2);
        glassTest::example(barFrame(), L"bar-task-states-zh.png");
        select(key);
        view.expanded = true;
        view.chosen = "turn-1";
        compose({0, 0, 3840, 1800}, 2);
        require(view.detailTurn.empty(), "Older history points cannot clear a newer result");
        view.chosen.clear();
        compose({0, 0, 3840, 1800}, 2);
        require(view.detailTurn == "cl:test:turn-4", "Claude history matches the live turn suffix");
        store.pendingTurns = move(savedPending);
        store.live = move(savedLive);
        store.items = move(savedItems);
        view = move(savedView);
    }
    select(one);
    compose({-1600, 0, 0, 900}, 1);
    require(barFrame().w == 77 && view.origin.x == -77, "Exactly 77 DIP and flush right");
    auto collapsed = barFrame().png();
    saveFile(L"bar-rail.png", collapsed);
    auto originalAlpha = pref.alpha;
    pref.alpha = 20;
    pref.light = true;
    compose({-1600, 0, 0, 900}, 1);
    require(barFrame().png() == collapsed, "Glass finish does not inherit panel theme or opacity");
    auto medianAlpha = [](int left, int top, int right, int bottom) {
        vector<unsigned> alphas;
        for (int y = top; y < bottom; ++y)
            for (int x = left; x < right; ++x)
                alphas.push_back(barFrame().row(y)[x] >> 24);
        auto middle = alphas.begin() + alphas.size() / 2;
        nth_element(alphas.begin(), middle, alphas.end());
        return *middle;
    };
    auto railAlpha = medianAlpha(5, 8, 72, barFrame().h - 8);
    require(railAlpha > 30 && railAlpha < 135,
            "The majority of the idle rail transmits about half the desktop or more");
    pref.alpha = originalAlpha;
    pref.light = false;
    auto screen = [](float x, float y) {
        return POINT{view.origin.x + lround(x * view.dpi), view.origin.y + lround(y * view.dpi)};
    };
    wheel(screen(34, 88), -WHEEL_DELTA);
    require(view.expanded && view.selected == key, "A short rail scrolls through conversations on a left monitor");
    {
        auto held = view.wheelPoint;
        compose({-1600, 0, 0, 900}, 1);
        auto moveAt = [&](int dx) {
            auto pos = MAKELPARAM(held.x - view.origin.x + dx, held.y - view.origin.y);
            moveHover(at(pos), pos);
        };
        moveAt(0);
        require(view.holdHover && view.selected == key,
                "A synthetic move after resizing cannot undo a wheel selection");
        moveAt(1);
        require(!view.holdHover && view.selected == one,
                "A one-pixel move after wheel navigation resumes hover immediately");
        hoverChanged({});
    }
    select(one);
    view.expanded = true;
    compose({0, 0, 1920, 1000}, 1);
    saveFile(L"bar-glass.png", barFrame().png());
    require(barFrame().w == 433 && barFrame().h == 482 &&
                (!sheetBuffer->target || (barFrame().stride == 436 && sheetBuffer->target->GetPixelSize().height == 484)),
            "Padding a shared sheet leaves the visible 433 by 482 pixel frame unchanged");
    auto sheetAlpha = medianAlpha(10, 15, 336, 465);
    require(sheetAlpha > 30 && sheetAlpha < 135, "The detail material stays clear between glyphs");
    auto alphaAt = [](int x, int y) { return barFrame().row(y)[x] >> 24; };
    require(!alphaAt(0, 0) && !alphaAt(390, 440) && alphaAt(351, 103) > 0 && alphaAt(351, 103) < 12,
            "Empty desktop and corners pass through while the narrow hover bridge stays active");
    for (const auto &btn : areas) {
        int x = lround((btn.rect.left + btn.rect.right) / 2 + (btn.railSide ? view.railX : 0));
        int y = lround((btn.rect.top + btn.rect.bottom) / 2 + (btn.railSide ? view.railY : view.detailY));
        require(x >= 0 && x < barFrame().w && y >= 0 && y < barFrame().h && alphaAt(x, y) != 0,
                "Transparent material keeps every control clickable");
    }
    const auto clearGlass = barFrame().png();
    auto railBefore = medianAlpha(365, 30, 420, 350);
    auto bridge = alphaAt(351, 103);
    auto blank = MAKELPARAM(140, 133);
    require(at(blank).action == None && inDetail(blank) && hoverChanged(at(blank), inDetail(blank)),
            "Reading contrast also engages on non-interactive detail space");
    compose({0, 0, 1920, 1000}, 1);
    auto focusAlpha = medianAlpha(10, 15, 336, 465);
    require(focusAlpha > sheetAlpha + 70 && focusAlpha < 213 && railBefore == medianAlpha(365, 30, 420, 350) &&
                alphaAt(351, 103) == bridge && !alphaAt(0, 0) && !alphaAt(390, 440),
            "Focus tint preserves rail, corners, pointer bridge and transparent hit tests");
    saveFile(L"bar-focus.png", barFrame().png());
    require(!hoverChanged({}, true) && hoverChanged({}),
            "Pointer movement within the same reading area needs no repaint");
    compose({0, 0, 1920, 1000}, 1);
    require(barFrame().png() == clearGlass, "Leaving restores the exact clear material");
    {
        // Simulate a machine where a WIC target could not be created.
        auto target = move(sheetBuffer->target);
        compose({0, 0, 1920, 1000}, 1);
        require(&barFrame() == &railSurface && barFrame().png() == clearGlass,
                "Standard DC fallback keeps the same pixels without a shared target");
        sheetBuffer->target = move(target);
        compose({0, 0, 1920, 1000}, 1);
    }
    saveFile(L"bar-opacity.txt",
             format("rail median alpha {} / 255\ndetail median alpha {} / 255\nreading median alpha {} / 255\n",
                    railAlpha, sheetAlpha, focusAlpha));
    {
        // Exercise the actual premultiplied window surface against a synthetic desktop.
        // The preview uses fixture data only and never captures the user's screen.
        compose({0, 0, 3840, 2000}, 2);
        Sprite pane;
        pane.w = barFrame().w;
        pane.h = barFrame().h;
        barFrame().copyPixels(pane.pixels);
        pane.upload();
        Surface desktop;
        desktop.begin(1000, 1180, 2);
        auto sky = gradient(
            {20, 0}, {480, 520},
            {{0, ColorF(0x193257)}, {.44f, ColorF(0x4e86be)}, {.85f, ColorF(0x9ee5ec)}, {1, ColorF(0xf6d5c4)}});
        rt->FillRectangle(box(0, 0, 500, 590), sky.Get());
        auto wave = gradient({380, 115}, {50, 580},
                             {{0, ColorF(0x96edf2)}, {.45f, ColorF(0x5684b1)}, {1, ColorF(0x0c3350)}});
        rt->FillEllipse(Ellipse({605, 538}, 673, 348), wave.Get());
        auto coast = gradient({120, 230}, {460, 590}, {{0, ColorF(0x296391)}, {1, ColorF(0x141e44)}});
        rt->FillEllipse(Ellipse({-95, 627}, 615, 330), coast.Get());
        pane.paint(box(67, 54, 433, 482), box(0, 0, float(pane.w), float(pane.h)));
        desktop.finish();
        saveFile(L"bar-desktop.png", desktop.png());
        // Use the optional deeper tint on busy documents, at the same size and position.
        pins::Store settings;
        settings.load(J{{"version", 1}, {"contrast", true}}, {}, {});
        require(settings.contrast && !store.contrast, "Deep glass tint is opt-in and reloads from preferences");
        store.contrast = true;
        compose({0, 0, 3840, 2000}, 2);
        require(medianAlpha(20, 30, 672, 930) > 178 && medianAlpha(725, 25, 848, 710) > 178 && !alphaAt(0, 0) &&
                    !alphaAt(780, 880),
                "Reading tint deepens both panes without blocking desktop clicks");
        barFrame().copyPixels(pane.pixels);
        pane.upload();
        for (int mode : {0, 1, 2}) {
            bool light = mode != 0;
            if (mode == 2) {
                store.contrast = false;
                hoverChanged({}, true);
                compose({0, 0, 3840, 2000}, 2);
                barFrame().copyPixels(pane.pixels);
                pane.upload();
                hoverChanged({});
            }
            desktop.begin(1000, 1180, 2);
            rt->Clear(ColorF(light ? 0xfcfdfe : 0x141922));
            for (int k = 0; k < 28; ++k) {
                float y = 10.f + k * 21;
                label(k % 3 == 0 ? L"Review tasks   /   Design, feedback and implementation"
                                 : L"系統設計與開發進度    週報摘要    本週工作項目    討論與追蹤",
                      10, y, 486, 18, light ? 0x506176 : 0xa6b4c9, 13);
            }
            pane.paint(box(67, 54, 433, 482), box(0, 0, float(pane.w), float(pane.h)));
            desktop.finish();
            saveFile(mode == 2 ? L"bar-focus-document.png"
                     : light   ? L"bar-document.png"
                               : L"bar-editor.png",
                     desktop.png());
        }
        store.contrast = false;
        compose({0, 0, 1920, 1000}, 1);
    }
    auto point = [](float x, float y) { return MAKELPARAM(lround(x * view.dpi), lround(y * view.dpi)); };
    require(at(point(270, 450)).action == Open && at(point(view.railX + 35, 200)).key == key,
            "Details and rail use distinct input coordinates");
    for (int x = 62; x <= 317; x++)
        require(at(point(float(x), view.detailY + 320)).action == Point, "Every plot column supports preview");
    auto third = at(point(62 + 255.f * 2 / 7, view.detailY + 320));
    require(third.action == Point && hoverChanged(third) && view.preview == "turn-2" && view.chosen.empty(),
            "Inspect an earlier task by hovering without changing the selected task");
    require(!hoverChanged(third), "Motion within one plot sample does not redraw the view");
    compose({0, 0, 1920, 1000}, 1);
    saveFile(L"bar-inspect.png", barFrame().png());
    require(hoverChanged({}) && view.preview.empty() && view.chosen.empty(), "Leaving the chart restores latest");
    act(third);
    hoverChanged(at(point(62, view.detailY + 320)));
    require(view.preview == "turn-0" && view.chosen == "turn-2", "A hover does not overwrite a clicked task");
    hoverChanged({});
    require(view.chosen == "turn-2", "Click selection survives leaving the graph");
    act({{}, Point, 7});
    auto graph = screen(152, view.detailY + 320);
    hoverChanged(third);
    wheel(screen(135, view.detailY + 320), WHEEL_DELTA);
    require(view.preview.empty() && view.chosen == "turn-1", "Scroll starts at the visible preview");
    act({{}, Point, 7});
    for (int j = 0; j < 3; j++)
        wheel(graph, 30);
    require(view.chosen.empty(), "Partial detents accumulate without early movement");
    wheel(graph, 30);
    require(view.chosen == "turn-6" && view.offset == 0, "Four small deltas scroll one task in the detail");
    wheel(graph, WHEEL_DELTA * 10);
    require(view.chosen == "turn-0", "Detail wheel stops at the oldest task");
    wheel(graph, -WHEEL_DELTA * 10);
    require(view.chosen.empty(), "Detail wheel returns to the live end");
    act({{}, Prev});
    require(view.chosen == "turn-6", "History navigation");
    act({{}, Next});
    require(view.chosen.empty(), "Return to latest");
    pins::event({0, Begin, "cx:fresh", {}, a});
    pins::event(
        {0, Work, "cx:fresh", {}, a, {}, 24560, -1, {}, {23085, 0, 1475, 0, 24560}, L"調整精靈靠近時的互動效果"});
    store.live[one].started -= 71000;
    pins::event({0, Work, "cx:helper", "cx:fresh", a, {}, 5000});
    Series live(store.items[0]);
    require(live.rows.size() == 9 && live.rows.back().used.total == 24560, "Child is not a separate live row");
    compose({0, 0, 1920, 1000}, 1);
    saveFile(L"bar-live.png", barFrame().png());
    pins::event({0, Done, "cx:fresh", {}, a, {}, 30000});
    store.items.front().usage.rows.back().id = "fresh";
    require(!store.provisional(store.items.front()), "Ledger replaces the provisional row");
    require(store.acknowledge(one, "cx:fresh"), "Ledger update preserves unread completion");
    pref.light = true;
    pref.lang = 1;
    store.cumulative = true;
    select(key);
    compose({-1920, -100, 0, 920}, 1.25f);
    require(view.origin.x + barFrame().w == 0 && at(point(view.railX + 20, 200)).key == key,
            "Secondary monitor at 125 percent");
    saveFile(L"bar-glass-en.png", barFrame().png());
    compose({0, 0, 1280, 680}, 2);
    require(view.origin.x + barFrame().w == 1280 && barFrame().h <= 680 && view.capacity == 2, "Fit small work area");
    for (int i = 0; i < 12; i++)
        store.add(format("codex:40000000-0000-0000-0000-{:012}", i));
    store.update();
    view.offset = 0;
    select(one);
    compose({-1920, -100, 0, 930}, 1);
    const int limit = int(store.items.size()) - view.capacity;
    require(limit > 1, "The fixture spans multiple pages");
    auto overRail = screen(view.railX + 30, view.railY + 88);
    view.hoverKey = key;
    wheel(overRail, -60);
    require(view.offset == 0, "High resolution rail retains the first partial wheel event");
    wheel(overRail, -60);
    require(view.offset == 1 && view.selected == store.items[1].key && view.hoverKey.empty(),
            "A stationary pointer follows the row after scrolling and cancels stale hover");
    store.locked = true;
    wheel(overRail, -WHEEL_DELTA * 20);
    require(view.offset == limit && view.selected == store.items[1].key,
            "Locked detail stays put during rail scroll");
    wheel(overRail, WHEEL_DELTA * 20);
    require(view.offset == 0, "Rail clamps at the first conversation");
    store.locked = false;
    Scrollbar scroll;
    require(at(point(view.railX + 73, view.railY + scroll.position + 5)).action == Scroll,
            "Scrollbar is interactive and takes priority over a row");
    beginScroll(scroll.position + 5);
    scrollTo(scroll.offsetAt(scroll.top + scroll.height - scroll.thumb + 5, view.thumbGrab));
    require(view.offset == limit, "Dragging the thumb reaches the last conversation");
    beginScroll(scroll.top);
    require(view.offset == 0, "Clicking the track pages up");
    auto lastRow = view.railY + 80 + card * (view.capacity - 1);
    wheel(screen(view.railX + 30, lastRow), -WHEEL_DELTA * 15);
    compose({-1920, -100, 0, 930}, 1);
    require(view.selected == store.items.back().key && at(point(view.railX + 30, lastRow)).key == view.selected &&
                at(point(270, view.detailY + 450)).action == Open && view.detailY > 400,
            "Scrolling a tall rail keeps the last row and detail actions adjacent");
    require(!inDetail(point(100, 10)) && inDetail(point(100, view.detailY + 150)) &&
                !inDetail(point(view.railX + 38, view.railY + 80)),
            "Focus detection respects vertical offsets and excludes the rail");
    saveFile(L"bar-scroll.png", barFrame().png());
    {
        RECT work{-1920, -100, 0, 930};
        view = {};
        store.top = 64;
        store.height = 414;
        auto folder = fs::current_path() / format(L"bar-restart-{}-{}", GetCurrentProcessId(), ms());
        require(fs::create_directory(folder), "Create an isolated settings directory");
        auto originalStorage = storage;
        storage = folder;
        pref.barAutoHide = true;
        bool written = savePrefs() && saveFile(folder / L"pins.json", store.localJson().dump());
        storage = originalStorage;
        pref.barAutoHide = false;
        pins::Store restored;
        restored.load(loadJson(folder / L"pins.json"), {}, {});
        require(written && flag(loadJson(folder / L"panel-appearance.json"), "BarAutoHide") &&
                    restored.top == 64 && restored.height == 414, "Auto-hide and rail geometry survive a reload");
        compose(work, 1.25f);
        require(barFrame().h == 518 && view.origin.y == -20 && view.capacity == 3 &&
                    at(point(38, 3)).action == ResizeTop && at(point(38, 8)).action == MoveBar &&
                    at(point(38, 395)).action == Add && at(point(38, 410)).action == ResizeBottom,
                "Custom height preserves both resize edges, the move grip and add button at 125 percent");
        int railCenter = view.origin.y + barFrame().h / 2;
        select(store.items[2].key);
        store.locked = true;
        compose(work, 1.25f);
        pref.barAutoHide = true;
        compose(work, 1.25f);
        POINT center{};
        require(barFrame().w == 13 && barFrame().h == 250 && view.origin.x == -13 &&
                    view.origin.y + barFrame().h / 2 == railCenter &&
                    !view.expanded && areas.empty() && !rowCenter(view.selected, center) &&
                    alphaAt(12, 125) && alphaAt(12, 125) < 255 && !alphaAt(0, 0),
                "The translucent tab follows the rail center at 125 percent and covers the rightmost pixel");
        glassTest::example(barFrame(), L"bar-tab.png");
        wheel(screen(5, 100), -WHEEL_DELTA);
        require(!view.offset, "A hidden list cannot be scrolled");
        pref.barQuota = true;
        compose(work, 1.25f);
        require(view.hidden() && view.offset == 1 && quotaTip::locate(screen(38, quotaCenter(0))).who == -1,
                "Hidden quota changes preserve the locked row without creating tooltip targets");
        view.revealed = true;
        compose(work, 1.25f);
        require(view.expanded && view.capacity == 2 && rowCenter(view.selected, center) &&
                    at(MAKELPARAM(center.x - view.origin.x, center.y - view.origin.y)).key == store.items[2].key,
                "Revealing a custom height restores the locked card and its updated hit regions");
        pref.barAutoHide = false;
        store.locked = view.expanded = false;
        compose({0, 0, 1280, 500}, 2);
        require(barFrame().h == 500 && view.capacity == 1 && store.height == 414 && !view.revealed,
                "A shorter monitor fits one full row without overwriting the preferred height");
        compose(work, 1.25f);
        require(barFrame().h == 518, "Returning to a larger work area restores the preferred height");
        view.startTop = store.top;
        view.startHeight = store.height;
        view.down.action = ResizeBottom;
        resizeRail(-2000);
        require(store.top == 64 && store.height == view.minHeight(), "A resize preserves one row below both dials");
        view.down.action = ResizeTop;
        resizeRail(-2000);
        require(!store.top && store.height == 478, "The upper edge stops at the work area boundary");
        view.down = {};
        pref.barAutoHide = true;
        pref.barQuota = false;
        store.height = 172;
        store.top = 300;
        compose(work, 1);
        require(view.origin.y + barFrame().h / 2 == work.top + 300 + 86,
                "Moving a short rail repositions the taller tab around its midpoint");
        store.top = 0;
        compose(work, 1);
        require(view.origin.y == work.top, "A short rail at the top keeps the whole tab on screen");
        store.top = 900;
        compose(work, 1);
        require(view.origin.y + barFrame().h == work.bottom, "The tab remains visible at the bottom edge");
        store.height = 0;
        store.top = -1;
        pref.barAutoHide = false;
        view = {};
    }
    {
        // Exercise both DPI transforms and negative monitor coordinates without a desktop or network query.
        auto originalQuotas = array{quotas[0], quotas[1]};
        quotas[0] = {{{-1}, {78}}, epoch()};
        quotas[1] = {{{52}, {60, 0, LimitState::Cached, epoch() - 120}}, epoch()};
        pref.lang = 2;
        pref.barQuota = true;
        store.cumulative = false;
        view = {};
        select(one);
        view.expanded = true;
        compose({0, 0, 3840, 980}, 2);
        require(view.capacity == 2 && view.displayed == railQuotas() && view.displayed[0] == Dial{1, 78, false, -1, false, true} && view.displayed[1] == Dial{0, 52, false, 52},
                "Fixed quotas reserve room for weekly and five-hour-only readings");
        glassTest::example(barFrame(), L"bar-quota.png");
        {
            // Without a leave timer every pixel on the route to the sheet
            // must belong to the layered window, even on the first/last row.
            const auto originalView = view;
            int originalScale = store.detailScale;
            view = {};
            compose({-2560, 0, 0, 1440}, 1.25f);
            auto neutral = barFrame().png();
            auto enter = [&](float y) {
                auto pos = point(view.railX + 32, view.railY + y * view.railScale);
                moveHover(at(pos), pos);
            };
            enter(view.listTop() + 48);
            require(view.expanded && (!sheetBuffer->target || view.neutralRail),
                    "Hovering a pin keeps the independent neutral rail available");
            enter(railCap + 3);
            require(!view.expanded && barFrame().png() == neutral &&
                        none_of(areas.begin(), areas.end(), [](const Button &b) { return !b.railSide; }) &&
                        at(point(32, view.listTop() + 48)).key == store.items.front().key,
                    "Quota hover restores the rail with only its own click targets");
            enter(view.listTop() + 48);
            quotas[0].period[1].left = 22;
            compose(view.work, view.dpi);
            require(!view.neutralRail, "Refreshing during hover invalidates old rail pixels");
            enter(railCap + 3);
            require(!view.expanded && barFrame().png() != neutral && view.displayed == railQuotas(),
                    "Collapsing after a quota change cannot restore the old percentage");
            quotas[0].period[1].left = 78;
            for (int percent : {85, 150}) {
                store.detailScale = percent;
                view = {};
                compose({-2560, 0, 0, 1440}, 1.25f);
                bool connected = true;
                for (int row = 0; row < view.capacity; ++row) {
                    float y = view.listTop() + (row + .5f) * card;
                    enter(y);
                    int py = lround((view.railY + y * view.railScale) * view.dpi);
                    int left = lround((view.railX - 24) * view.dpi);
                    int right = lround((view.railX + 8) * view.dpi);
                    connected &= view.expanded && view.selected == store.items[row].key &&
                                 left >= 0 && right < barFrame().w && py >= 0 && py < barFrame().h;
                    for (int x = left; connected && x <= right; ++x)
                        connected &= (barFrame().row(py)[x] >> 24) != 0;
                }
                require(connected, "Every pin has a continuous hover path into its detail sheet");
            }
            store.detailScale = originalScale;
            view = originalView;
            compose(view.work, view.dpi);
        }
        auto dial = [&](int who, float dx) {
            return screen(view.railX + rail * .5f + dx * view.railScale,
                          view.railY + quotaCenter(who) * view.railScale);
        };
        auto singleHit = quotaTip::locate(dial(0, 0.f));
        require(singleHit.who == 0 && singleHit.period == 1, "Weekly-only Codex on expanded rail uses entire dial");
        auto weeklyTip = quotaTip::describe(singleHit);
        require(weeklyTip.single && weeklyTip.rows[1].percent == L"78%" &&
                    weeklyTip.x + lround(quotaTip::width * weeklyTip.scale) <= view.origin.x,
                "Single-week tip avoids the open conversation and omits the empty row");
        require(quotaTip::locate(dial(1, 27)).who == -1 && quotaTip::locate(dial(1, 0)).who == 1,
                "Hover covers the whole circle but not the surrounding glass");
        view.expanded = false;
        quotas[0].period[0] = {86, epoch() + 3600};
        quotas[0].period[1].reset = epoch() + 3 * 86400 + 7200;
        quotas[1].period[1].reset = epoch() + 2 * 86400;
        quotas[1].period[0] = {100, 0, LimitState::Idle, epoch(), LimitSource::Desktop};
        quotas[1].error = 4;
        compose({0, 0, 3840, 980}, 2);
        require(barFrame().w == 154 && view.displayed[0] == Dial{1, 78, false, 86} && view.displayed[1] == Dial{1, 60, true, 100},
                "Weekly center and idle outer ring retain independent availability");
        require(quotaTip::locate(dial(0, 24)).period == 0 && quotaTip::locate(dial(0, quotaRadius)).period == 1 &&
                quotaTip::locate(dial(1, 24)).period == 0 && quotaTip::locate(dial(1, 0)).period == 1,
                "Hovering across each provider's rings changes the selected period");
        glassTest::example(barFrame(), L"bar-quota-rail.png");
        // Combine the two offscreen surfaces over a synthetic background, with the same pixel gap as on screen.
        auto tipPreview = [&](int who, float radius, const wchar_t *name) {
            auto hit = quotaTip::locate(dial(who, radius));
            require(hit.who == who && hit.period == (radius >= 22.8f ? 0 : 1),
                    "The center selects weekly and the rim selects five-hour readings");
            auto frame = quotaTip::describe(hit);
            Surface tip, combined;
            quotaTip::draw(tip, frame);
            int dx = view.origin.x - frame.x;
            int top = min<int>(frame.y, view.origin.y);
            int railY = view.origin.y - top, tipY = frame.y - top;
            require(dx >= tip.w && top >= view.work.top && frame.y + tip.h <= view.work.bottom,
                    "Hover preview remains beside its ring and inside the monitor work area");
            combined.resize(dx + barFrame().w, max(railY + barFrame().h, tipY + tip.h));
            fill_n(combined.bits, combined.w * combined.h, 0);
            for (int i = 0; i < barFrame().h; ++i)
                copy_n(barFrame().row(i), barFrame().w, combined.row(railY + i) + dx);
            for (int i = 0; i < tip.h; ++i)
                copy_n(tip.bits + i * tip.w, tip.w, combined.bits + (tipY + i) * combined.w);
            glassTest::example(combined, name);
            return frame;
        };
        auto codexTip = tipPreview(0, 0.f, L"bar-quota-hover.png");
        require(!codexTip.single && codexTip.rows[0].percent == L"86%" &&
                    codexTip.rows[1].primary == date(quotas[0].period[1].reset),
                "Both percentages and local reset times are available without opening the monitor");
        pref.lang = 1;
        auto claudeTip = tipPreview(1, 24.f, L"bar-quota-hover-en.png");
        require(claudeTip.rows[0].primary == L"Timer not started" &&
                    claudeTip.rows[1].primary == date(quotas[1].period[1].reset) &&
                    claudeTip.rows[1].note.starts_with(L"Cached"), "Tip keeps idle and cached periods distinct");
        pref.lang = 2;
        quotas[1].error = 0;
        quotas[1].period[0] = {100, 0, LimitState::Idle};
        quotas[1].period[1].state = LimitState::Value;
        require(view.displayed != railQuotas(), "Weekly recovery invalidates the dimmed center");
        // Read only the fixed dial region of our offscreen surface, excluding the pin count.
        auto pixels = [&] {
            auto first = barFrame().row(lround(railCap * view.dpi));
            auto last = barFrame().row(lround((view.listTop() - 6) * view.dpi));
            return vector<DWORD>(first, last);
        };
        auto beforeRefresh = pixels();
        compose({0, 0, 3840, 980}, 2);
        auto fresh = pixels();
        require(beforeRefresh != fresh, "Weekly recovery brightens the center even without a percentage change");
        {
            auto saved = array{quotas[0], quotas[1]};
            auto t = epoch();
            for (int i : {0, 1}) {
                Quota failed{};
                failed.error = 4;
                saved[i].at = t - 310;
                for (auto &period : saved[i].period) period.at = saved[i].at;
                mergeQuota(i, saved[i], failed, false, t);
                quotas[i] = failed;
            }
            require(needsQuotaRefresh(), "An outage redraws unchanged dial numbers");
            compose({0, 0, 3840, 980}, 2);
            require(view.displayed[0].cached && view.displayed[1].cached && pixels() != fresh,
                    "Both providers keep their dial position with visible dimming");
            auto cachedTip = tipPreview(0, 0.f, L"bar-quota-offline.png");
            require(cachedTip.connection == W(L"連線暫時中斷 · 最後更新 ") + date(t - 310, L"%H:%M"),
                    "Cached tooltip gives original local time");
            pref.lang = 1;
            auto idleTip = tipPreview(1, 0.f, L"bar-quota-offline-en.png");
            require(idleTip.connection.starts_with(L"Offline") && idleTip.rows[0].primary == L"Timer not started",
                    "English tooltip preserves an idle window during an outage");
            for (auto &period : quotas[0].period) period.at = t - railCacheSeconds;
            require(needsQuotaRefresh() && quotaDial(0).period < 0,
                    "The idle host tick detects elapsed cache lifetime without another API response");
            pref.lang = 2;
            copy_n(saved.begin(), 2, quotas);
            compose({0, 0, 3840, 980}, 2);
            require(pixels() == fresh, "Recovery restores original rail pixels");
        }
        pref.lang = 1;
        compose({0, 0, 3840, 980}, 2);
        require(pixels() == fresh, "Dial pixels are language-independent");
        pref.lang = 2;
        auto dialPixel = [&](int who, float radius) {
            int x = lround((rail / 2 + radius * view.railScale) * view.dpi);
            int y = lround(quotaCenter(who) * view.railScale * view.dpi);
            return barFrame().row(y)[x];
        };
        quotas[0].period[0] = {0};
        quotas[0].period[1] = {100};
        quotas[1].period[1] = {0};
        compose({0, 0, 3840, 980}, 2);
        auto emptyTrack = pixels();
        glassTest::example(barFrame(), L"bar-quota-extremes.png");
        saveFile(L"bar-quota-extremes-raw.png", barFrame().png());
        const auto fullGlass = dialPixel(0, 15);
        require((dialPixel(0, quotaRadius) & 0xffffff) == accent(0) &&
                    (dialPixel(1, quotaRadius) & 0xffffff) != accent(1) &&
                    view.displayed[0] == Dial{1, 100, false, 0} && view.displayed[1] == Dial{1, 0, false, 100},
                "The weekly ring remains independent of an exhausted or full five-hour window");
        require(fiveHourTint(100) == 0xffffff && fiveHourTint(35) == 0xffffff &&
                fiveHourTint(34) < fiveHourTint(35) && fiveHourTint(5) < fiveHourTint(25) &&
                fiveHourTint(0) == 0xff424d, "Outer glow shifts from white to red as five-hour quota decreases");
        quotas[1].period[1] = {-1, 0, LimitState::NotReported};
        compose({0, 0, 3840, 980}, 2);
        require(emptyTrack != pixels() && view.displayed[1] == Dial{0, 100, false, 100},
                "A missing weekly value is distinct from zero and keeps the outer ring");
        quotas[0].period[0] = {15};
        quotas[0].period[1] = {15};
        quotas[1].period[0] = {3};
        quotas[1].period[1] = {35};
        compose({0, 0, 3840, 980}, 2);
        // Sample the same provider away from text and the progress stroke.
        const auto lowGlass = dialPixel(0, 15), amberGlass = dialPixel(1, 15);
        require((fullGlass >> 24) < 220 && (amberGlass >> 24) < 220 && (lowGlass >> 24) < 220,
                "Quota glass stays translucent at high, medium and low readings");
        require((lowGlass & 0xff0000) > (fullGlass & 0xff0000) && (lowGlass & 0xff) < (fullGlass & 0xff) &&
                    quotaTint(15) != quotaTint(16), "Inner glass changes from teal to amber as quota drops");
        glassTest::example(barFrame(), L"bar-quota-low.png");
        saveFile(L"bar-quota-low-raw.png", barFrame().png());
        {
            auto saved = array{quotas[0], quotas[1]};
            const auto now = epoch();
            quotas[0] = {{{-1}, {78}}, now};
            quotas[1] = {{{100}, {78}}, now};
            compose({0, 0, 3840, 980}, 2);
            glassTest::example(barFrame(), L"bar-quota-weekly.png");
            auto soft = dialPixel(0, outerRadius);
            auto edge = quotaTip::locate(dial(0, 24.f));
            require(edge.who == 0 && edge.period == 1 && quotaTip::describe(edge).single &&
                        view.displayed[0].softRim && !view.displayed[1].softRim,
                    "Decorative rim targets weekly only, not a five-hour balance");
            quotas[0].period[0] = {100};
            compose({0, 0, 3840, 980}, 2);
            auto bright = dialPixel(0, outerRadius);
            quotas[0].period[0] = {30, now - 1};
            compose({0, 0, 3840, 980}, 2);
            auto bare = dialPixel(0, outerRadius);
            require(!view.displayed[0].softRim && (bare & 255) < (soft & 255) && (soft & 255) < (bright & 255),
                    "Weekly rim is brighter than bare glass and softer than a full active arc");
            quotas[1] = {{{-1, 0, LimitState::NotReported}, {78}}, now, 0, 3, now - 899};
            require(!quotaDial(1).softRim, "One short gap does not imply weekly-only Claude");
            quotas[1].missingFiveSince--;
            require(quotaDial(1).softRim && quotaTip::describe({1, 1}).single,
                    "Persistent weekly-only Claude gets a soft rim and one tip row");
            quotas[1].error = 4;
            quotas[1].period[1] = {78, now + 300, LimitState::Cached, now};
            require(quotaDial(1).cached && !quotaDial(1).softRim, "Offline cache never invents a weekly-only rim");
            copy_n(saved.begin(), 2, quotas);
        }
        quotas[0].period[0] = {100, 0, LimitState::Cached};
        quotas[0].period[1] = {100};
        quotas[1].period[1] = {60};
        quotas[1].period[0] = {-1, 0, LimitState::NotReported};
        RECT work{-1920, -100, 0, 930};
        compose(work, 1.25f);
        require(barFrame().w == lround(rail * view.dpi) && view.origin.x + barFrame().w == 0,
                "Quota strip preserves rail width and secondary monitor placement");
        auto leftHit = quotaTip::locate(dial(1, 0.f));
        require(leftHit.who == 1 && leftHit.period == 1, "Weekly percentage targets the live week at 125 percent");
        auto leftTip = quotaTip::describe(leftHit);
        require(leftTip.x >= work.left && leftTip.x < 0 && leftTip.y >= work.top &&
                    leftTip.rows[0].percent == L"—" && leftTip.rows[0].primary == L"未提供",
                "Unreported quota on a secondary screen does not invent a reset time");
        {
            auto saved = array{quotas[0], quotas[1]};
            auto both = view.displayed;
            quotas[0].error = 4;
            require(both != railQuotas(), "Connection failure invalidates unchanged percentages");
            compose(work, 1.25f);
            require(view.listTop() == railCap + 61 && quotaTip::locate(dial(0, 0)).who == 1,
                    "Claude moves to the first slot when Codex disconnects");
            glassTest::example(barFrame(), L"bar-claude-week.png");
            quotas[1].period[1].state = LimitState::Cached;
            compose(work, 1.25f);
            require(view.listTop() == railCap && quotaTip::locate(dial(0, 0)).who < 0 &&
                        !inQuotaStrip(38, railCap + 1), "Cache alone leaves no quota space or hover target");
            quotas[0] = {{{-1}, {0}}, epoch()};
            quotas[1] = saved[1];
            quotas[1].error = 4;
            compose(work, 1.25f);
            require(view.listTop() == railCap + 61 && quotaTip::locate(dial(0, 0)).period == 1 &&
                    quotaTip::locate(screen(38, railCap + 81)).who < 0, "Zero percent is live, disconnected Claude is hidden");
            quotas[0].period[1].left = 100;
            compose(work, 1.25f);
            glassTest::example(barFrame(), L"bar-codex-week.png");
            copy_n(saved.begin(), 2, quotas);
            compose(work, 1.25f);
            require(view.listTop() == railCap + 116, "Both quota rows return on reconnect");
        }
        auto header = point(72, view.listTop() - 12);
        auto row = point(38, view.listTop() + 36);
        require(at(header).action == None && at(row).key == store.items.front().key && at(point(38, 12)).action == MoveBar,
                "Quota strip never intercepts a pin, the thumb or the drag grip");
        auto end = barFrame().row(lround((view.listTop() - 6) * view.dpi));
        vector<DWORD> before(barFrame().bits, end);
        wheel(screen(38, 65), -WHEEL_DELTA);
        require(view.offset == 0, "Quota strip does not select or scroll a conversation");
        wheel(screen(38, view.listTop() + 36), -WHEEL_DELTA);
        compose(work, 1.25f);
        require(view.offset == 1 && at(row).key == store.items[1].key &&
                    equal(before.begin(), before.end(), barFrame().bits),
                "All quota pixels stay fixed as the conversations scroll");
        Scrollbar track;
        require(at(point(73, track.position + 5)).action == Scroll && track.top > view.listTop(),
                "Scrollbar starts below quota information");
        beginScroll(track.position + 5);
        scrollTo(track.offsetAt(track.top + track.height - track.thumb + 5, view.thumbGrab));
        require(view.offset == track.limit, "Dragging below the fixed strip reaches the last pin");
        compose({0, 0, 1280, 500}, 2);
        auto smallHit = quotaTip::locate(dial(0, quotaRadius));
        require(smallHit.who == 0 && smallHit.period == 1 && view.displayed[0] == Dial{1, 100}, "Compressed quota dial still matches pointer");
        auto smallTip = quotaTip::describe(smallHit);
        require(smallTip.y >= 0 && smallTip.y + lround(smallTip.height() * smallTip.scale) <= 500,
                "Clamp the tip to the short work area");
        require(view.railScale < 1 && (dialPixel(0, quotaRadius) & 0xffffff) == accent(0),
                "Dial radius follows the compressed rail in both axes");
        require(barFrame().h <= 500 && at(point(38, (view.listTop() + 42) * view.railScale)).action == Pick &&
                    at(point(38, (view.railHeight() - 16) * view.railScale)).action == Add,
                "Small display preserves a complete pin, scrollbar and add control");
        auto pinned = store.items.front();
        store.items.clear();
        store.locked = true;
        compose(work, 1);
        require(!view.expanded, "A locked empty bar has no phantom detail sheet");
        store.items.push_back(pinned);
        compose(work, 1);
        require(view.expanded && view.selected == pinned.key, "First asynchronous pin restores a locked sheet");
        store.locked = false;
        store.items.clear();
        compose(work, 1);
        require(at(point(38, 63)).action == None && at(point(38, view.railHeight() - 16)).action == Add &&
                    view.displayed == railQuotas(),
                "Empty rail retains quotas and a usable add control");
        pref.barQuota = false;
        compose(work, 1);
        require(view.listTop() == railCap && barFrame().h == 172 && quotaTip::locate(dial(0, 0)).who == -1,
                "Hiding fixed quotas restores original rail layout and removes the hover zone");
        copy_n(originalQuotas.begin(), 2, quotas);
    }
    store = {};
    view = {};
    pref = original;
    ui::theme();
    pins::state[0] = pins::state[1] = pins::State::Off;
    pins::dueScan = pins::nextCodex = pins::emptyCodex = 0;
}
