#pragma once
// Exercise serialized records through the same filters as live monitoring and
// history imports. In particular, a copied header is not a new file.
void testTurnConsistency(auto &check) {
    auto replay = [](initializer_list<const char *> records) {
        logs::Reader r;
        logs::Tasks history;
        r.tasks = &history;
        for (auto line : records)
            r.line(line);
        return history;
    };
    constexpr auto header = R"({"type":"session_meta","payload":{"id":"main","originator":"Codex Desktop"}})";
    constexpr auto begin = R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"t","started_at":100}})";
    constexpr auto prompt = R"({"type":"event_msg","payload":{"type":"user_message","message":"sample"}})";
    constexpr auto end = R"({"type":"event_msg","payload":{"type":"task_complete","turn_id":"t","completed_at":110}})";
    constexpr auto total = R"({"type":"event_msg","payload":{"type":"token_count","info":{"total_token_usage":{"input_tokens":700,"output_tokens":10,"total_tokens":710}}}})";
    constexpr auto direct = R"({"type":"token_usage_record","payload":{"turn_id":"t","turn_token_usage":{"input_tokens":32,"output_tokens":3}}})";
    auto fork = replay({
        R"({"type":"session_meta","payload":{"id":"fork","originator":"Codex Desktop","forked_from_id":"main"}})",
        header, begin, prompt, total, end});
    check(fork.at("t").session == "fork" && !fork.at("t").known,
          "A replayed parent header cannot assign a fork to its source or charge inherited totals");
    auto datedFork = replay({
        R"({"timestamp":"2026-01-01T00:00:00Z","type":"session_meta","payload":{"id":"fork","originator":"Codex Desktop","forked_from_id":"main"}})",
        header, begin, prompt, total, direct, end,
        R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"own","started_at":1767225610}})",
        prompt, total, direct});
    check(datedFork.size() == 1 && datedFork.contains("own") && !datedFork.at("own").known,
          "Source turns older than a fork and their counters stay out of the new thread");
    auto helper = replay({
        R"({"type":"session_meta","payload":{"id":"helper","originator":"Codex Desktop","source":{"subagent":{"thread_spawn":{}}}}})",
        header,
        R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"t","turn_attribution":{"root_turn_id":"root"}}})",
        prompt, direct, end});
    check(helper.at("t").session == "helper" && helper.at("t").parent == "root" && helper.at("t").used.total == 35,
          "Archived thread_spawn preserves the child identity and nested root attribution");
    auto events = replay({header, begin, prompt, direct,
                          R"({"type":"event_msg","payload":{"type":"turn_started","turn_id":"t","started_at":100}})",
                          R"({"type":"event_msg","payload":{"type":"task_failed","turn_id":"t","completed_at":105}})"});
    auto &failed = events.at("t");
    check(failed.failed && failed.began == 100 && failed.end == 105 && failed.prompt == L"sample" &&
              failed.known && failed.used.total == 35, "Duplicate starts and explicit failure preserve task usage");
    auto mixed = replay({header, begin, prompt,
                         R"({"type":"event_msg","payload":{"type":"token_count","turn_id":"other","info":{"total_token_usage":{"input_tokens":900,"output_tokens":8}}}})",
                         R"({"type":"token_usage_record","payload":{"turn_id":"t","thread_id":"copy","turn_token_usage":{"input_tokens":80,"output_tokens":5}}})",
                         end});
    check(!mixed.at("t").known, "Usage from another turn or thread cannot overwrite selected history");
    auto missing = replay({header, begin, prompt, direct, end,
                           R"({"type":"event_msg","payload":{"type":"turn_started","turn_id":"next"}})",
                           prompt, total});
    check(!missing.at("next").known, "Turn-specific usage alone is not a cumulative baseline");
    auto gap = replay({header, begin, prompt, total, end,
                       R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"gap"}})", prompt,
                       R"({"type":"event_msg","payload":{"type":"task_complete","turn_id":"gap","completed_at":120}})",
                       R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"next"}})", prompt,
                       R"({"type":"event_msg","payload":{"type":"token_count","info":{"total_token_usage":{"input_tokens":900,"output_tokens":18}}}})"});
    check(gap.at("t").known && gap.at("t").used.total == 710 && !gap.at("next").known,
          "An unmeasured turn breaks the next delta instead of billing two turns at once");

    auto literal = replay({header, begin,
                           R"({"type":"event_msg","payload":{"type":"user_message","message":"Explain exec_command_begin, agent_reasoning and patch_apply_end."}})",
                           end});
    check(literal.at("t").prompt.starts_with(L"Explain exec_command_begin"),
          "Tool names inside a real prompt do not turn the prompt into a tool event");
    auto reordered = replay({header, begin,
                             R"({"type":"event_msg","payload":{"message":"type is last, after the long text of the payload. It has to survive the fast path even with noncanonical field order and trailing attributes.","type":"user_message"}})",
                             end});
    check(reordered.at("t").prompt.starts_with(L"type is last"), "Payload field order does not hide the prompt");
    auto late = replay({header, begin, prompt, total, end,
                        R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"second"}})",
                        R"({"type":"event_msg","payload":{"type":"token_count","turn_id":"second","info":{"total_token_usage":{"total_tokens":810}}}})",
                        R"({"type":"event_msg","payload":{"type":"task_complete","turn_id":"second"}})",
                        R"({"type":"token_usage_record","payload":{"turn_id":"t","thread_token_usage":{"total_tokens":710},"turn_token_usage":{"input_tokens":32,"output_tokens":3}}})",
                        R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"third"}})",
                        R"({"type":"event_msg","payload":{"type":"token_count","info":{"total_token_usage":{"total_tokens":900}}}})"});
    check(late.at("t").used.total == 35 && late.at("third").known && late.at("third").used.total == 90,
          "Late usage corrects its own row without rewinding a newer completed turn's baseline");

    logs::Reader attached;
    attached.live = true;
    attached.line(header);
    attached.hasLast = false;
    attached.primeCodex(begin);
    attached.primeCodex(total);
    attached.primeCodex(R"({"type":"event_msg","payload":{"type":"turn_started","turn_id":"t"}})");
    attached.primeCodex(R"({"type":"token_usage_record","payload":{"turn_id":"t","thread_id":"unrelated","thread_token_usage":{"total_tokens":999}}})");
    check(attached.hasLast && attached.last.total == 710, "Warm attachment keeps a valid endpoint across duplicate starts");
    attached.primeCodex(R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"missing"}})");
    attached.primeCodex(R"({"type":"token_usage_record","payload":{"turn_id":"t","thread_token_usage":{"total_tokens":999}}})");
    attached.line(R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"next"}})");
    attached.line(total);
    check(!attached.turn.known, "Warm attachment never charges a gap or a late previous counter");
    auto totalOnly = replay({header, begin, prompt,
                             R"({"type":"token_usage_record","payload":{"turn_id":"t","turn_token_usage":{"total_tokens":27}}})", end});
    check(totalOnly.at("t").known && totalOnly.at("t").used.total == 27 && !totalOnly.at("t").used.in,
          "A measured per-turn total is usable without an input and output breakdown");

    logs::Reader live;
    live.live = true;
    vector<Event> eventsSeen;
    live.emit = [&](Event e) { eventsSeen.push_back(move(e)); };
    for (auto line : {header, begin, prompt, direct,
                      R"({"type":"event_msg","payload":{"type":"task_complete","turn_id":"t","status":"cancelled"}})"})
        live.line(line);
    check(!eventsSeen.empty() && eventsSeen.back().phase == Abort && eventsSeen.back().tokens == 35,
          "Cancelled live turn is not reported as a success");
    auto count = eventsSeen.size();
    live.line(R"({"type":"event_msg","payload":{"type":"item_completed","turn_id":"t","item":{"type":"Reasoning"}}})");
    live.line(begin);
    check(!live.active && eventsSeen.size() == count, "A late tool or duplicate start cannot revive an aborted pet");
    live.line(R"({"type":"token_usage_record","payload":{"turn_id":"t","turn_token_usage":{"total_tokens":46}}})");
    check(!live.active && eventsSeen.back().phase == Abort && eventsSeen.back().tokens == 46,
          "A late total preserves the terminal state of a cancelled turn");
    live.line(R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"later"}})");
    live.line(R"({"type":"event_msg","payload":{"type":"task_complete","turn_id":"later"}})");
    count = eventsSeen.size();
    live.line(begin);
    live.line(R"({"type":"event_msg","payload":{"type":"item_completed","turn_id":"t","item":{"type":"Reasoning"}}})");
    check(!live.active && eventsSeen.size() == count, "A turn older than the latest completion cannot be revived");
    logs::Reader cl;
    cl.live = cl.claude = true;
    cl.emit = live.emit;
    cl.line(R"({"type":"user","sessionId":"cl","uuid":"p","message":{"content":"sample"}})");
    cl.line(R"({"type":"assistant","sessionId":"cl","uuid":"a","parentUuid":"p","message":{"id":"m","usage":{"input_tokens":5,"output_tokens":3},"stop_reason":"error"}})");
    check(!cl.active && eventsSeen.back().phase == Fail && eventsSeen.back().tokens == 8,
          "Claude stop_reason error finishes the live pet and retains its measured usage");

    count = eventsSeen.size();
    cl.line(R"({"type":"assistant","sessionId":"cl","uuid":"a","parentUuid":"p","message":{"id":"m","stop_reason":"error"}})");
    check(!cl.active && eventsSeen.size() == count, "Duplicate Claude errors do not spawn an extra pet");

    pins::Store state;
    const S a = "10000000-0000-0000-0000-000000000001", b = "20000000-0000-0000-0000-000000000002";
    pins::Item item;
    item.key = "claude-code:local_" + a;
    item.who = 1;
    item.sessions = {a, b};
    state.live[pins::rawKey(1, a)] = {"working", Wait, 8, 100};
    state.live[pins::rawKey(1, b)] = {"finished", Done, 2, 110, ms()};
    Event active{};
    auto row = state.provisional(item);
    check(state.running(item, active) && row && row->id == active.id && row->phase == Wait &&
              state.latest(item) == row, "Rail, recall and navigation agree on a still-running Claude alias");
}
void testTranscriptWatcher(auto &check) {
    auto root = fs::current_path() / format(L"watch-test-{}-{}", GetCurrentProcessId(), ms());
    check(fs::create_directory(root), "Create isolated live watcher directory");
    auto f = root / L"events.jsonl";
    const S header = R"({"type":"session_meta","payload":{"id":"demo","originator":"Codex Desktop"}})" "\n";
    auto start = [](S id) {
        return J{{"type", "event_msg"}, {"payload", {{"type", "turn_started"}, {"turn_id", id}}}}.dump() + "\n";
    };
    auto first = start("A");
    check(saveFile(f, header + first.substr(0, 24)), "Start with an incomplete event");
    vector<Event> events;
    logs::Watch watcher(root, false);
    watcher.notify = [&](Event e) { events.push_back(move(e)); };
    ofstream(f, ios::binary | ios::app) << first.substr(24);
    watcher.tail(f);
    watcher.tail(f);
    check(events.size() == 1 && events.back().id == "cx:A" && events.back().phase == Begin,
          "A split start at startup is delivered once");
    auto time = fs::last_write_time(f);
    check(saveFile(f, header + start("B")), "Replace the active transcript with a same-length file");
    fs::last_write_time(f, time);
    watcher.tail(f);
    check(events.size() == 3 && events[1].phase == Detach && events[1].id == "cx:A" &&
              events.back().id == "cx:B" && events.back().phase == Begin,
          "Same-size file replacement detaches only the previous turn");
    auto next = start("C");
    ofstream(f, ios::binary | ios::app) << next.substr(0, 17);
    watcher.tail(f);
    check(events.size() == 3, "Never parse an unfinished JSON line");
    ofstream(f, ios::binary | ios::app) << next.substr(17);
    watcher.rescan();
    check(events.size() == 5 && events.back().id == "cx:C", "Rescan recovers a complete missed event");
    fs::rename(f, root / L"moved.fixture");
    watcher.rescan();
    watcher.rescan();
    check(events.size() == 6 && events.back().phase == Detach && watcher.files.empty(),
          "A lost file removal cannot leave a ghost task or an invented completion");
    auto later = root / L"later";
    logs::Watch late(later, false);
    late.notify = watcher.notify;
    check(!late.armed && fs::create_directory(later) && saveFile(later / L"new.jsonl", header + start("D")),
          "Start a provider after the monitor");
    late.poll();
    check((!watcher.armed || late.armed) && events.back().id == "cx:D" && events.back().phase == Begin,
          "A new provider directory gains live notifications and captures its first task");
    auto c = root / L"new.jsonl";
    logs::Watch claude(root, true);
    claude.notify = watcher.notify;
    check(saveFile(c, R"({"type":"user","sessionId":"local-test","uuid":"p","message":{"content":"sample"}})" "\n"),
          "Write a new Claude turn");
    claude.tail(c);
    check(logs::parents.contains("local-test"), "A live Claude parent is available to helpers");
    fs::rename(c, root / L"moved-claude.fixture");
    claude.tail(c);
    check(!logs::parents.contains("local-test") && events.back().phase == Detach,
          "Removing a Claude transcript also removes its parent mapping");
}
void testPinsUsage() {
    auto check = [](bool ok, const char *message) {
        if (!ok)
            throw runtime_error(message);
    };
    struct Restore {
        vector<TaskRow> rows = move(logs::ledger[1]);
        logs::LedgerIndex index = move(logs::ledgerIndex[1]);
        ~Restore() {
            logs::ledger[1] = move(rows);
            logs::ledgerIndex[1] = move(index);
        }
    } restore;
    const S a = "00000000-0000-0000-0000-00000000000A", b = "00000000-0000-0000-0000-00000000000b";
    const S lowerA = logs::sessionKey(a);
    logs::Tasks tasks;
    logs::Billing source, fork, child;
    logs::Reader one, two;
    auto start = [&](logs::Reader &r, logs::Billing &bill, const S &id, const S &session, LL at) {
        r.claude = true;
        r.tasks = &tasks;
        r.bill = &bill;
        bill.session = logs::sessionKey(session);
        r.anthropic(J{{"uuid", id},
                      {"sessionId", session},
                      {"entrypoint", "cli"},
                      {"cwd", "C:/Demo"},
                      {"message", {{"content", "identical title"}}}},
                    "user", at);
    };
    auto answer = [](logs::Reader &r, const S &turn, const S &id, LL cost, LL at) {
        J usage = {{"input_tokens", cost - 4},
                   {"output_tokens", 1},
                   {"cache_read_input_tokens", 2},
                   {"cache_creation_input_tokens", 1}};
        r.anthropic(J{{"uuid", id + to_string(at)},
                      {"parentUuid", turn},
                      {"message", {{"id", id}, {"usage", usage}, {"stop_reason", "end_turn"}}}},
                    "assistant", at);
    };
    start(one, source, "old", a, 1);
    answer(one, "old", "copied", 6, 2);
    answer(one, "old", "copied", 8, 3); // Final assistant revision replaces the streamed cost.
    start(two, fork, "new", b, 4);
    answer(two, "new", "copied", 8, 5);
    answer(two, "new", "fresh", 5, 6);
    child.session = lowerA;
    child.parent = "old";
    child.messages["copied"].total = 8;
    child.messages["helper"].total = 6;
    logs::LedgerBuilder builder;
    builder.observe(source);
    builder.observe(fork);
    logs::mergeChildren(tasks, source.owners, {&child, &child}, move(builder.charged));
    builder.winners = {{"old", &source}, {"new", &fork}};
    auto &ledger = logs::ledger[1];
    ledger = {tasks.at("new"), tasks.at("old")};
    builder.build(ledger);
    logs::ledgerIndex[1] = move(builder.index);
    auto joined = pins::aggregate(1, {a, lowerA, b});
    check(joined.count == 2 && joined.known && !joined.partial && joined.total == 19 &&
              joined.rows.front().used.total == 8 && joined.rows.front().child.total == 6 &&
              joined.rows.back().used.total == 5 && joined.rows.back().used.in == 4,
          "Pinned aliases deduplicate Claude message revisions, copies and helpers");
    check(pins::aggregate(1, {lowerA}).total == 14 && pins::aggregate(1, {b}).total == 13 &&
              ledger.front().used.total == 13,
          "Independent pins with matching titles do not change each other's usage or the ledger");
    check(logs::claudeMessageId(J{{"requestId", "request"}}, J{{"id", ""}}, "row") == "request" &&
              logs::claudeMessageId(J{{"requestId", ""}}, J{}, "row") == "row",
          "Blank Claude message IDs fall back to the request or transcript row");
    auto target = pins::historyTarget(a);
    check(target.kind == nav::Kind::ClaudeCode && target.entry == "cli" && target.session == lowerA &&
              target.cwd == L"C:/Demo" && !target.cliPid && !target.window,
          "Claude historical target requires an explicit origin");
    logs::ledgerIndex[1].origins.at(lowerA).observe("claude-desktop", L"C:/Demo");
    check(pins::historyTarget(a).kind == nav::Kind::None &&
              pins::historyTarget("not-a-session").kind == nav::Kind::None,
          "Conflicting Claude origins do not authorize CLI resume");
    auto publish = [&] {
        logs::LedgerBuilder index;
        index.build(ledger);
        logs::ledgerIndex[1] = move(index.index);
    };
    ledger.clear();
    for (int i = 22; i > 0; --i) {
        TaskRow row;
        row.id = to_string(i);
        row.session = a;
        row.end = i;
        row.known = true;
        row.used.total = i;
        ledger.push_back(row);
    }
    auto copy = ledger.back();
    ledger.push_back(copy);
    copy.id = "pending";
    copy.end = 0;
    ledger.push_back(copy);
    publish();
    auto trend = pins::aggregate(1, {a});
    check(trend.count == 22 && trend.total == 253 && trend.rows.size() == 20 && trend.rows.front().end == 3 &&
              trend.rows.back().end == 22,
          "Count all unique completed tasks and retain only the last twenty");
    ledger.front().known = false;
    auto mixed = pins::aggregate(1, {a});
    check(mixed.total == 231 && mixed.known && mixed.partial && !mixed.rows.back().known,
          "An unknown final task is a gap with a lower bound total");
    ledger.resize(1);
    publish();
    check(!pins::aggregate(1, {a}).known && !pins::aggregate(1, {}).known,
          "Unknown or absent usage is never a measured zero");
    ledger.front().known = ledger.front().partialUsage = true;
    check(pins::aggregate(1, {a}).partial, "Partial child charges stay marked");
    logs::Reader codex;
    vector<LL> work;
    codex.live = true;
    codex.emit = [&](Event e) {
        if (e.phase == Work)
            work.push_back(e.tokens);
    };
    codex.line(R"({"type":"session_meta","payload":{"id":"s","originator":"Codex Desktop"}})");
    codex.line(
        R"({"type":"event_msg","payload":{"type":"token_count","info":{"total_token_usage":{"total_tokens":500}}}})");
    codex.line(R"({"type":"event_msg","payload":{"type":"turn_started","turn_id":"now"}})");
    codex.line(
        R"({"type":"event_msg","payload":{"type":"token_count","turn_id":"foreign","info":{"total_token_usage":{"total_tokens":700}}}})");
    codex.line(
        R"({"type":"event_msg","payload":{"type":"token_count","info":{"total_token_usage":{"total_tokens":538}}}})");
    codex.line(
        R"({"type":"token_usage_record","payload":{"turn_id":"now","turn_token_usage":{"input_tokens":40,"output_tokens":2}}})");
    codex.line(
        R"({"type":"event_msg","payload":{"type":"token_count","info":{"total_token_usage":{"total_tokens":560}}}})");
    check(work == vector<LL>{38, 42}, "Live Codex uses a measured delta then the authoritative turn total");
    logs::Reader resumed;
    resumed.live = true;
    resumed.emit = codex.emit;
    resumed.line(
        R"({"type":"session_meta","payload":{"id":"copy","forked_from_id":"s","originator":"Codex Desktop"}})");
    resumed.line(R"({"type":"event_msg","payload":{"type":"turn_started","turn_id":"copy-task"}})");
    resumed.line(
        R"({"type":"event_msg","payload":{"type":"token_count","info":{"total_token_usage":{"total_tokens":800}}}})");
    check(!resumed.turn.known && work.size() == 2, "A fork without a baseline never reports its inherited total");
}
