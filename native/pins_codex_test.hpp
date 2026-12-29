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

    auto project = [&](J ids, S archived = {}) {
        return codexPins::detail::project(ids,"scope",[&](const S &id,W &title,bool &ignored){
            ignored = id == archived;
            if (id == a) title = L"Test";
            return id == a || id == b;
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
    require(!project(J::array({a,section})).valid && !project(J::array({"'"})).valid);
    require(!project(J::array({a,a,a,a,a,a,a,a,a,a,a})).valid);
}
