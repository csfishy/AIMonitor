// Claude context: usage, compaction, denominators and lifecycle. Synthetic only.
void testClaudeContext(auto &check) {
    namespace cc = logs::claudeContext;
    using Basis = ContextInfo::Basis;
    const S id = "bbbbbbbb-0000-4000-8000-000000000002";
    int second = 0;
    auto stamp = [&] {
        char at[40];
        snprintf(at, sizeof at, "2026-12-20T13:%02d:%02dZ", second / 60, second % 60);
        ++second;
        return S(at);
    };
    auto use = [&](S mid, LL in, S model = "claude-opus-5-6", LL write = 0, LL cached = 0) {
        return J{{"type", "assistant"}, {"uuid", "x" + to_string(second)}, {"sessionId", id}, {"timestamp", stamp()}, {"version", "2.1.354"},
                 {"message", {{"id", mid}, {"model", model}, {"stop_reason", "tool_use"},
                              {"content", J::array({{{"type", "tool_use"}, {"id", "t"}, {"name", "Read"}}})},
                              {"usage", {{"input_tokens", in}, {"cache_creation_input_tokens", write}, {"cache_read_input_tokens", cached}, {"output_tokens", 700}}}}}};
    };
    auto compact = [&](LL before, LL after, S trigger = "auto") {
        return J{{"type", "system"}, {"subtype", "compact_boundary"}, {"uuid", "c" + to_string(second)}, {"sessionId", id}, {"timestamp", stamp()},
                 {"compactMetadata", {{"trigger", trigger}, {"preTokens", before}, {"postTokens", after}}}};
    };
    {
        ContextInfo c;
        auto row = use("m1", 2, "claude-opus-5-6", 1162, 181977);
        for (int i = 0; i < 3; ++i) cc::observe(c, row, id);
        check(c.used == 183141 && c.claude && c.model == L"claude-opus-5-6", "Claude context counts cached input once, without output");
        cc::observe(c, use("m2", 100000), id);
        cc::observe(c, use("m3", 120000), id);
        check(c.used == 120000, "The last request of a tool loop is the context, not the sum");
        cc::observe(c, row, id);
        check(c.used == 120000, "A late replay of an older request is ignored");
    }
    {
        ContextInfo c;
        auto before = use("m1", 370000);
        cc::observe(c, before, id);
        cc::observe(c, compact(371000, 38000), id);
        check(c.used == -1 && c.compacted && c.compacts.size() == 1, "Compaction voids the reading instead of using postTokens");
        auto late = before;
        late["timestamp"] = str(use("z", 1), "timestamp");
        check(!cc::observe(c, late, id) && c.used == -1, "A late block of the compacted request stays ignored");
        cc::observe(c, use("m2", 126000), id);
        check(c.used == 126000 && !c.compacted, "The next request restores the reading");
        cc::observe(c, compact(200000, 9000, "manual"), id);
        check(c.used == -1 && c.compacts.size() == 1, "A manual compaction is not a sample");
    }
    {
        ContextInfo c;
        cc::observe(c, use("m1", 50), id);
        auto side = use("m2", 900); side["isSidechain"] = true;
        auto error = use("m3", 0, "<synthetic>");
        auto api = use("m4", 900); api["isApiErrorMessage"] = true;
        auto other = use("m5", 900); other["sessionId"] = "cccccccc-0000-4000-8000-000000000003";
        auto none = use("m6", 900); none["message"].erase("usage");
        auto broken = use("m7", -5);
        auto steps = use("m8", 900);
        steps["message"]["usage"]["iterations"] = J::array({{{"input_tokens", 400}, {"output_tokens", 1}}, {{"input_tokens", 500}, {"output_tokens", 1}}});
        for (auto &row : {side, error, api, other, none, broken, steps}) cc::observe(c, row, id);
        check(c.used == 50, "Sidechain, synthetic, failed, foreign, missing and unconfirmed usage never replace a reading");
        cc::observe(c, use("m9", 0), id);
        check(c.used == 0, "A measured zero is known");
    }
    map<S, LL> limits{{"claude-opus-5-6", 1000000}, {"claude-haiku-4-5", 200000}};
    auto with = [&](LL used, vector<LL> compacts, cc::Settings s = {}, W model = L"claude-opus-5-6", S version = "2.1.354") {
        ContextInfo c;
        c.claude = true; c.model = model; c.used = used; c.version = version;
        LL at = 0;
        for (auto n : compacts) c.remember({++at, n, model});
        cc::resolve(c, s, limits);
        return c;
    };
    {
        auto c = with(183141, {368730, 212342, 370002, 377420, 368700});
        check(c.capacity == 368730 && c.basis == Basis::History && c.samples == 5 && c.limit == 1000000,
              "Five automatic compactions give a median estimate");
        c = with(183141, {1, 2, 3, 370002, 377420, 368700, 212342, 368730});
        check(c.capacity == 368730, "Only the last five samples count");
        c = with(183141, {368730, 370002});
        check(c.capacity == 400000 && c.basis == Basis::Default, "Too few samples fall back to the documented default");
        c = with(183141, {}, {}, L"claude-opus-5-6", "2.1.300");
        check(c.capacity == 1000000 && c.basis == Basis::Model, "An older version has no documented default, only the model limit");
        c = with(500000, {});
        check(c.basis == Basis::Model, "Usage past an estimate disproves it");
        c = with(90000, {}, {}, L"claude-haiku-4-5");
        check(c.capacity == 200000 && c.basis == Basis::Model, "The 1M default is not applied to other models");
        c = with(10, {}, {}, L"claude-unlisted-1");
        check(c.capacity == 0 && c.basis == Basis::None && c.used == 10, "Unknown model keeps usage and leaves capacity unknown");
        cc::Settings s;
        s.add(J::parse(R"({"autoCompactWindow":500000,"modelSettings":{"claude-opus-5-6":{"autoCompactWindow":250000}}})"));
        c = with(100, {368730, 370002, 377420}, s);
        check(c.capacity == 250000 && c.basis == Basis::Setting, "A per-model setting comes before history");
        s.add(J::parse(R"({"modelSettings":{"claude-opus-5-6":{"autoCompactWindow":"auto"}}})"));
        check(with(100, {}, s).basis == Basis::Default, "An automatic per-model setting returns to the default");
        cc::Settings off;
        off.add(J{{"autoCompactEnabled", false}});
        c = with(183141, {368730, 370002, 377420}, off);
        check(c.capacity == 1000000 && c.basis == Basis::Full, "With automatic compaction off the model limit is the denominator");
        cc::Settings bad;
        bad.add(J::parse(R"({"autoCompactWindow":"lots","autoCompactEnabled":"no","modelSettings":[1],"env":7})"));
        check(bad.enabled() && !bad.window, "Malformed settings are ignored");
        ContextInfo mixed = with(100, {368730, 370002, 377420});
        mixed.model = L"claude-haiku-4-5";
        cc::resolve(mixed, {}, limits);
        check(mixed.capacity == 200000 && mixed.basis == Basis::Model, "Another model's compactions are not reused");
    }
    {
        // Disk sources: exact ID, conflicts, malformed files and one read per change.
        auto oldRoot = claudeRoot;
        auto oldManaged = cc::managed;
        claudeRoot = fs::absolute(L"claude-context-fixture");
        cc::managed = claudeRoot / L"none.json";
        auto dir = claudeRoot / L"cache" / L"model-catalog";
        fs::create_directories(dir);
        auto catalog = [](J models) { return J{{"catalog", {{"config", {{"models", move(models)}}}}}}.dump(); };
        auto entry = [](S name, J n) { return J{{"id", name}, {"runtime", {{"max_input_tokens", n}}}}; };
        saveFile(dir / L"a.json", catalog({entry("claude-x-1", 300000), entry("claude-y-1", 200000), entry("claude-z-1", "many")}));
        saveFile(dir / L"b.json", catalog({entry("claude-x-1", 300000), entry("claude-y-1", 900000)}));
        saveFile(dir / L"c.json", S("{broken"));
        auto fresh = [&](W model) {
            ContextInfo c;
            c.claude = true; c.model = model; c.used = 5; c.version = "2.1.354";
            cc::resolve(c);
            return c;
        };
        auto start = cc::source.loads;
        check(fresh(L"claude-x-1").capacity == 300000 && fresh(L"claude-x").capacity == 0 && !fresh(L"claude-y-1").capacity &&
                  !fresh(L"claude-z-1").capacity, "Catalog needs an exact, consistent and valid entry");
        for (int i = 0; i < 1000; ++i) fresh(L"claude-x-1");
        cc::source.checked = 0;
        fresh(L"claude-x-1");
        check(cc::source.loads == start + 1, "Unchanged sources are read once");
        saveFile(dir / L"a.json", catalog(J::array({entry("claude-x-1", 3000000)})));
        fs::remove(dir / L"b.json");
        cc::source.checked = 0;
        check(fresh(L"claude-x-1").capacity == 3000000 && cc::source.loads == start + 2, "A changed catalog is read again");
        fs::remove_all(claudeRoot);
        cc::source.checked = 0;
        check(!fresh(L"claude-x-1").capacity, "A missing catalog leaves capacity unknown");
        claudeRoot = oldRoot;
        cc::managed = oldManaged;
        cc::source.checked = 0;
    }
    {
        // The same rows through both paths; a joined turn has context but no total.
        vector<J> rows = {use("m1", 100), use("m2", 170000), compact(171000, 20000), use("m3", 60000)};
        rows.back()["message"]["stop_reason"] = "end_turn";
        rows.back()["message"]["content"] = J::array({{{"type", "text"}, {"text", "Finished"}}});
        vector<Event> events;
        logs::Reader live;
        live.claude = live.live = true;
        live.contextSession = id;
        live.emit = [&](Event e) { events.push_back(move(e)); };
        integrated::Reply r;
        r.session = id;
        for (auto &row : rows) { live.line(row.dump()); r.read(row, true, {}); }
        check(any_of(events.begin(), events.end(), [](auto &e) { return e.phase == Work && e.context.compacted && e.context.used == -1; }) &&
                  events.back().phase == Done && events.back().tokens < 0 && events.back().context.used == 60000 && r.context.used == 60000 &&
                  r.context.compacts == events.back().context.compacts,
              "Live and result readers agree, and a joined turn keeps context without a total");
    }
}
