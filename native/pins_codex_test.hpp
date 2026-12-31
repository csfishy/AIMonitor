#pragma once
// Offline protocol fixtures only. No installed Codex client or user profile is needed.
void testCodexPins() {
    auto require = [](bool ok) {
        if (!ok)
            throw runtime_error("Codex pinned thread snapshot");
    };
    const S section = "12345678-1234-1234-1234-123456789abc";
    const S a = "aaaaaaaa-1234-1234-1234-123456789abc", b = "bbbbbbbb-1234-1234-1234-123456789abc";
    J pinned{{"name", "Pinned"}, {"id", section}};
    J first{{"id", b}, {"name", "  釘選\n對話 "}, {"section", pinned}};
    J second{{"id", a}, {"name", nullptr}, {"preview", "private"}, {"section", pinned}};
    auto page = [](J data, J next = nullptr) { return J{{"data", move(data)}, {"nextCursor", move(next)}}; };
    int calls = 0;
    auto ordered = [&](string_view method, const J &params) {
        ++calls;
        require(val(params, "limit") > 0);
        if (method == "threadSection/list") {
            if (calls == 1)
                return page(J::array({J{{"name", "Custom"}, {"id", b}}}), "moreSections");
            require(calls == 2 && str(params, "cursor") == "moreSections");
            return page(J::array({pinned}));
        }
        require(method == "thread/list" && str(params, "sectionId") == section &&
                str(params, "sortKey") == "section_position" && str(params, "sortDirection") == "asc" &&
                flag(params, "useStateDbOnly"));
        if (calls == 3) {
            require(!params.contains("cursor"));
            return page(J::array({first}), "moreThreads");
        }
        require(calls == 4 && str(params, "cursor") == "moreThreads");
        return page(J::array({first, second}));
    };
    auto result = codexPins::detail::collect(ordered);
    require(result.valid && calls == 4 && result.ordered.size() == 2 && result.ordered[0].id == b &&
            result.ordered[0].title == L"釘選 對話" && result.ordered[1].id == a &&
            result.ordered[1].title == L"Codex · aaaaaaaa");

    auto query = [](deque<J> replies) {
        auto mock = [&](const char *, const J &) {
            if (replies.empty())
                return J{};
            J reply = move(replies.front());
            replies.pop_front();
            return reply;
        };
        return codexPins::detail::collect(mock);
    };
    auto invalid = [&](deque<J> replies) {
        auto bad = query(move(replies));
        require(!bad.valid && bad.ordered.empty());
    };
    J sections = page(J::array({pinned})), empty = page(J::array());
    J repeated = page(J::array({first}), "cursor");
    auto cleared = query({sections, empty});
    require(cleared.valid && cleared.ordered.empty());
    invalid({empty}); // Missing Pinned section is not the same as no pinned threads.
    invalid({page(J::array({pinned, J{{"name", "Pinned"}, {"id", a}}})), empty});
    invalid({sections, repeated, repeated, empty});
    invalid({sections, repeated, J{}});
    invalid({sections, J{{"data", J::array()}}});
    invalid({sections, page(J::array(), 123)});
    second["id"] = "not-a-uuid";
    invalid({sections, page(J::array({first, second}))});
    first["section"]["id"] = a;
    invalid({sections, page(J::array({first}))});

    using codexPins::detail::RowState;
    auto project = [&](J ids, S archived = {}) {
        return codexPins::detail::project(ids,"scope",[&](const S &id,W &title){
            if (id == archived) return RowState::Archived;
            if (id == a) title = L"Test";
            return id == a || id == b ? RowState::Available : RowState::Missing;
        });
    };
    require(project(J::array({a})).ordered.size()==1);
    auto added = project(J::array({a,b}));
    require(added.valid && added.ordered.size()==2 && added.ordered.back().id==b);
    auto moved = project(J::array({b,a,b}));
    require(moved.valid && moved.ordered.size()==2 && moved.ordered.front().id==b &&
            moved.ordered.front().title==L"Codex · bbbbbbbb");
    auto removed = project(J::array({a}));
    require(removed.valid && removed.ordered.front().id==a && removed.ordered.size()==1);
    require(project(J::array({a,b}),a).ordered.front().id==b);
    require(project(J::array()).valid && !project(J{}).valid);
    auto partial = project(J::array({a,section,section,b}));
    require(partial.valid && partial.ordered.size()==2 && partial.ordered.back().id==b &&
            partial.missing==set<S>{section});
    auto failure = codexPins::detail::project(J::array({a,b}),"scope",[&](const S &id,W&){
        return id==a ? RowState::Available : RowState::Error;
    });
    require(!failure.valid && failure.ordered.empty() && !project(J::array({"'"})).valid);
    require(!project(J::array({a,a,a,a,a,a,a,a,a,a,a})).valid);
}

void testPartialCodexSync(auto &check) {
    using namespace pins;
    auto prior = move(store);
    const auto prefs = pref;
    const auto oldState = state[0];
    const LL oldEmpty = emptyCodex, oldNext = nextCodex;
    store = {};
    pref.tokenBar = pref.syncCodexPins = true;
    pref.lang = 1;
    const S a = "aaaaaaaa-1234-1234-1234-123456789abc", b = "bbbbbbbb-1234-1234-1234-123456789abc";
    const S c = "cccccccc-1234-1234-1234-123456789abc", d = "dddddddd-1234-1234-1234-123456789abc";
    const auto ka = rawKey(0,a), kb = rawKey(0,b), kc = rawKey(0,c), kd = rawKey(0,d);
    auto order = [] {
        store.update();
        vector<S> keys;
        for (auto &item : store.items) keys.push_back(item.key);
        return keys;
    };
    using Scan = codexPins::Snapshot;
    pins::apply(Scan{true,{{a,L"A"},{b,L"B"},{d,L"Old"}},"scope"});
    store.setLiveFirst(true);
    store.promote(kb);
    check(order()==vector<S>{kb,ka,kd}, "Codex sync starts with a promoted card");
    pins::apply(Scan{true,{{c,L"C"},{a,L"A"}},"scope",{b}});
    check(order()==vector<S>{kc,ka} && store.promoted==vector<S>{kb} && !store.visible(kd),
          "Missing metadata does not block additions, removals or source order");
    check(state[0]==State::Ready && status(0).find(L"2 synced")!=W::npos &&
          status(0).find(L"1 pending")!=W::npos, "Partial Codex sync reports accurate counts");
    pref.lang=2;
    pins::apply(Scan{true,{{c,L"C"},{a,L"A"}},"scope",{b,d}});
    check(status(0).find(L"2 筆待確認")!=W::npos && store.waitingCodex==2,
          "Pending count changes even without visible membership changes");
    auto cache=store.cacheJson(), local=store.localJson();
    store={};
    store.load(local,J::object(),cache);
    check(order()==vector<S>{kc,ka} && store.promoted==vector<S>{kb},
          "A missing pin preserves its rank through restart without making a card");
    pins::apply(Scan{true,{{c,L"C"},{b,L"B"},{a,L"A"}},"scope"});
    check(order()==vector<S>{kb,kc,ka} && !store.waitingCodex && store.missingCodexKeys.empty(),
          "Restored metadata restores rank and clears pending diagnostics");
    pins::apply(Scan{true,{{c,L"C"},{a,L"A"}},"scope",{d}});
    check(order()==vector<S>{kc,ka} && store.promoted.empty(), "True unpin retires the Live rank");
    cache=store.cacheJson();
    pins::apply(Scan{true,{},"scope"},1000);
    pins::apply(Scan{true,{},"scope",{a,b}},12000);
    pins::apply(Scan{true,{},"scope",{a,b}},24000);
    check(!emptyCodex && state[0]==State::Paused && store.cacheJson()==cache &&
          status(0).find(L"保留上次清單")!=W::npos, "All missing rows keep cache and cancel empty confirmation");
    pins::apply(Scan{},25000);
    check(!store.waitingCodex && store.cacheJson()==cache && state[0]==State::Paused,
          "Whole-source failures preserve cache without stale pending counts");
    pins::apply(Scan{true,{},"scope"},30000);
    pins::apply(Scan{true,{},"scope"},39999);
    check(store.cacheJson()==cache,"A true empty source still waits 10 seconds");
    pins::apply(Scan{true,{},"scope"},40000);
    check(order().empty() && store.missingCodexKeys.empty() && state[0]==State::Ready,
          "Confirmed empty source clears both visible and unresolved pins");
    store=move(prior);
    pref=prefs;
    state[0]=oldState;
    emptyCodex=oldEmpty;
    nextCodex=oldNext;
}
