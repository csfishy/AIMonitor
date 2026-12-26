// Where a Claude Code turn starts and ends. Record shapes follow Claude Code
// 2.1.358, all content is invented.
struct ClaudeScript {
    const S id = "bbbbbbbb-0000-4000-8000-000000000001", key = "cl:" + id + ":";
    LL clock = epoch();
    J record(S type, S uuid, S parent, J message, J extra = J::object()) {
        J r{{"type", type}, {"uuid", uuid}, {"sessionId", id}, {"timestamp", iso(clock++)}, {"message", move(message)}};
        r["parentUuid"] = parent.empty() ? J(nullptr) : J(parent);
        for (auto &[k, v] : extra.items())
            r[k] = v;
        return r;
    }
    J ask(S uuid, S parent, S text, J extra = J::object()) {
        return record("user", uuid, parent, {{"role", "user"}, {"content", text}}, move(extra));
    }
    J say(S uuid, S parent, S stop, J content, J extra = J::object(), S model = "claude-opus-5-6") {
        return record("assistant", uuid, parent,
                      {{"id", "m-" + uuid}, {"model", model}, {"stop_reason", stop}, {"content", move(content)},
                       {"usage", {{"input_tokens", 10}, {"output_tokens", 1}}}},
                      move(extra));
    }
    J result(S uuid, S parent, S name, J data) {
        J block{{"type", "tool_result"}, {"tool_use_id", "t-" + name}};
        return record("user", uuid, parent, {{"role", "user"}, {"content", J::array({block})}}, {{"toolUseResult", move(data)}});
    }
    J notice(S uuid, S parent, S task) {
        return ask(uuid, parent, "<task-notification>\n<task-id>" + task + "</task-id>\n<status>completed</status>\n</task-notification>",
                   {{"origin", {{"kind", "task-notification"}}}, {"promptSource", "system"}});
    }
    static J text(S t) { return J::array({{{"type", "text"}, {"text", t}}}); }
    static J call(S name) { return J::array({{{"type", "tool_use"}, {"id", "t-" + name}, {"name", name}, {"input", J::object()}}}); }
    // The live monitor. The first rows were written before it attached.
    static vector<Event> live(const vector<J> &rows, size_t before = 0) {
        vector<Event> events;
        logs::Reader r;
        r.claude = r.live = true;
        r.emit = [&](Event e) { events.push_back(move(e)); };
        for (size_t i = 0; i < before; ++i)
            r.primeClaude(rows[i].dump());
        for (size_t i = before; i < rows.size(); ++i)
            r.line(rows[i].dump());
        return events;
    }
    // What the history scan keeps of the finished transcript.
    static logs::Tasks history(const vector<J> &rows) {
        const auto file = fs::absolute(L"claude-boundaries-fixture.jsonl");
        S lines;
        for (auto &row : rows)
            lines += row.dump() + "\n";
        saveFile(file, lines);
        logs::Cached parsed;
        logs::parseHistoryFile(file, 1, false, parsed);
        error_code ec;
        fs::remove(file, ec);
        return parsed.tasks;
    }
    integrated::Reply read(const vector<J> &rows, S wanted) const {
        integrated::Reply r;
        r.session = id;
        for (auto &row : rows)
            if (integrated::claudeRelevant(row.dump(), id))
                r.read(row, true, wanted);
        return r;
    }
    static LL count(const vector<Event> &events, Phase phase) {
        return count_if(events.begin(), events.end(), [&](auto &e) { return e.phase == phase; });
    }
};
void testClaudeBoundaries(auto &check) {
    ClaudeScript c;
    auto text = [](S t) { return ClaudeScript::text(move(t)); };
    auto call = [](S name) { return ClaudeScript::call(move(name)); };
    auto count = [](const vector<Event> &events, Phase phase) { return ClaudeScript::count(events, phase); };
    const J api{{"isApiErrorMessage", true}};
    const S note = "<local-command-caveat>The command below was run directly in Claude Code.</local-command-caveat>";
    // Resuming an interrupted session first writes a placeholder reply.
    {
        vector<J> rows{c.ask("u1", "", "Refactor"), c.say("a1", "u1", "tool_use", call("Read")),
                       c.result("r1", "a1", "Read", {{"stdout", "ok"}})};
        const LL stopped = isoTime(str(rows.back(), "timestamp"));
        c.clock += 3600;
        rows.push_back(c.say("s1", "r1", "stop_sequence", text("No response requested."), {{"isApiErrorMessage", false}}, "<synthetic>"));
        rows.push_back(c.ask("u2", "s1", "Continue"));
        rows.push_back(c.say("a2", "u2", "end_turn", text("Refactored")));
        auto events = c.live(rows), attached = c.live(rows, 2);
        auto end = find_if(events.begin(), events.end(), [](auto &e) { return e.phase == Abort; });
        check(count(events, Done) == 1 && count(events, Abort) == 1 && end->id == c.key + "u1" && end->duration == 2000 &&
                  events.back().id == c.key + "u2",
              "Resuming stops the interrupted turn at its last record instead of completing it");
        check(count(attached, Done) == 1 && attached.back().id == c.key + "u2", "A placeholder after attaching is not a completed task");
        auto tasks = c.history(rows);
        check(tasks["u1"].failed && tasks["u1"].end == stopped && !tasks["u2"].failed, "History keeps an interrupted turn interrupted after resuming");
        check(!c.read(rows, c.key + "u1").match && c.read(rows, c.key + "u2").body == L"Refactored", "A placeholder is never shown as a reply");
    }
    // A message cut at the output limit is continued without the user.
    {
        vector<J> rows{c.ask("u1", "", "Write it"), c.say("a1", "u1", "max_tokens", text("First half, ")),
                       c.ask("c1", "a1", "Output token limit hit. Resume directly.", {{"isMeta", true}}),
                       c.say("a2", "c1", "end_turn", text("second half."))};
        auto events = c.live(rows);
        check(count(events, Begin) == 1 && !count(events, Fail) && count(events, Done) == 1 && !c.history(rows)["u1"].failed,
              "The output limit does not end a turn that continues");
        check(c.read(rows, c.key + "u1").body == L"First half, second half.", "A reply joins the parts of a cut message");
        auto tool = rows;
        tool.back() = c.say("a2", "c1", "tool_use", call("Read"));
        tool.push_back(c.result("r2", "a2", "Read", {{"stdout", "ok"}}));
        tool.push_back(c.say("a3", "r2", "end_turn", text("Finished.")));
        auto reply = c.read(tool, c.key + "u1");
        check(count(c.live(tool), Begin) == 1 && reply.body == L"Finished." && !reply.trail.rows.empty() && reply.trail.rows.front().text == L"First half,",
              "Cut text that led to more work is progress, not the answer");
        rows.back() = c.say("e1", "c1", "stop_sequence", text("API Error"), api, "<synthetic>");
        events = c.live(rows);
        check(count(events, Fail) == 1 && !count(events, Done) && c.history(rows)["u1"].failed && !c.read(rows, c.key + "u1").match,
              "Giving up after the output limit fails the turn once");
        // One message is logged line by line, each with the same ID and stop reason.
        rows.back() = c.say("a2", "c1", "end_turn", J::array({{{"type", "thinking"}, {"thinking", ""}}}));
        rows.push_back(c.say("a3", "a2", "end_turn", text("second half.")));
        rows.back()["message"]["id"] = "m-a2";
        // Older versions leave the stop reason out of all but the last line.
        auto old = rows, more = rows;
        old[3]["message"]["stop_reason"] = nullptr;
        more[3] = c.say("a2", "c1", "", text("second half."));
        more[4]["message"]["content"] = call("Read");
        more[4]["message"]["stop_reason"] = "tool_use";
        more.push_back(c.result("r3", "a3", "Read", {{"stdout", "ok"}}));
        more.push_back(c.say("a4", "r3", "end_turn", text("Finished.")));
        for (auto &log : {rows, old})
            check(c.read(log, c.key + "u1").body == L"First half, second half." && c.read(log, {}).body == L"First half, second half.",
                  "A reply keeps its first part when the rest has several lines");
        reply = c.read(more, c.key + "u1");
        check(reply.body == L"Finished." && reply.trail.rows.size() == 2 && reply.trail.rows[0].text == L"First half," && reply.trail.rows[1].text == L"second half.",
              "Progress after a cut message stays in order");
        // The log can also end here: the terminal was closed, or an older version stopped.
        rows.resize(2);
        {
            const LL last = isoTime(str(rows.back(), "timestamp"));
            auto turn = c.history(rows)["u1"];
            check(turn.failed && turn.end == last && turn.known, "History closes a turn that ends on a cut message");
            logs::Reader reader;
            events.clear();
            reader.claude = reader.live = true;
            reader.emit = [&](Event e) { events.push_back(move(e)); };
            for (auto &row : rows)
                reader.line(row.dump());
            reader.expire(ms(), last + 60);
            reader.listed = nav::cl::Presence::Busy;
            reader.expire(ms(), last + 3600);
            check(reader.active, "A cut message may take a while to continue");
            reader.listed = nav::cl::Presence::Unknown;
            reader.expire(ms(), last + 3600);
            check(!reader.active && count(events, Fail) == 1 && events.back().duration < 10000, "A cut message that nothing continues fails in the end");
        }
        // Older versions stopped here and waited for the user.
        for (int between : {0, 1, 2}) {
            rows.resize(2);
            c.clock = isoTime(str(rows.back(), "timestamp")) + 1;
            if (between == 1)
                rows.push_back(c.record("system", "d1", "a1", J::object(), {{"subtype", "turn_duration"}}));
            if (between == 2) {
                rows.push_back(c.ask("q1", "a1", note, {{"isMeta", true}}));
                rows.push_back(c.ask("l1", "q1", "<command-name>/context</command-name>"));
                rows.push_back(c.ask("l2", "l1", "<local-command-stdout>2k tokens</local-command-stdout>"));
            }
            c.clock += 600;
            rows.push_back(c.ask("u2", str(rows.back(), "uuid"), "Something else"));
            rows.push_back(c.say("a2", "u2", "end_turn", text("Other answer")));
            events = c.live(rows);
            auto end = find_if(events.begin(), events.end(), [](auto &e) { return e.phase == Fail; });
            auto tasks = c.history(rows);
            check(events.back().id == c.key + "u2" && count(events, Fail) == 1 && end->duration < 10000 && tasks["u1"].failed &&
                      tasks["u1"].durationMs() < 10000 && tasks["u2"].end && !c.read(rows, c.key + "u1").match,
                  "A new request after a cut message starts its own turn");
        }
    }
    // Esc before any reply writes no end record. The prompt returns to the
    // input, and the next one follows the same record.
    for (S parent : {"", "z9"}) {
        vector<J> rows{c.ask("u1", parent, "Fix the tpyo"), c.record("attachment", "x1", "u1", J::object(), {{"attachment", {{"type", "hook_success"}}}})};
        c.clock += 60;
        rows.push_back(c.ask("u2", parent, "Fix the typo"));
        rows.push_back(c.say("a1", "u2", "end_turn", text("Fixed")));
        auto events = c.live(rows);
        auto tasks = c.history(rows);
        check(count(events, Abort) == 1 && !count(events, Guide) && events.back().phase == Done && events.back().id == c.key + "u2" &&
                  events.back().task == L"Fix the typo" && events.back().duration < 10000,
              "A resubmitted prompt replaces the cancelled one");
        check(tasks.size() == 1 && tasks["u2"].end && !tasks["u2"].failed && !c.read(rows, c.key + "u1").match && c.read(rows, {}).prompt == L"Fix the typo",
              "A cancelled prompt gets no reply and is not a task with unknown usage");
        // The command in between gets no reply, and the next request follows it.
        auto quiet = rows;
        quiet[2] = c.ask("q1", parent, note, {{"isMeta", true}});
        quiet.push_back(quiet[3]);
        quiet[3] = c.ask("b1", "q1", "<command-name>/compact</command-name>");
        quiet.insert(quiet.begin() + 4, c.ask("u2", "b1", "Fix the typo"));
        events = c.live(quiet);
        check(count(events, Begin) == 2 && count(events, Abort) == 1 && events.back().id == c.key + "u2" && events.back().phase == Done && c.history(quiet).size() == 1 &&
                  !c.read(quiet, c.key + "u1").match && c.read(quiet, {}).prompt == L"Fix the typo",
              "A command without a reply also replaces a cancelled prompt");
        rows.insert(rows.begin() + 1, c.say("a0", "u1", "tool_use", call("Read")));
        rows[2] = c.result("r0", "a0", "Read", {{"stdout", "ok"}});
        rows[3]["parentUuid"] = "r0";
        events = c.live(rows);
        check(count(events, Guide) == 1 && !count(events, Abort) && events.back().id == c.key + "u1", "Guidance typed during a turn still belongs to it");
    }
    // Shell mode: ! command.
    {
        vector<J> rows{c.ask("u1", "", "<bash-input>git status</bash-input>"),
                       c.ask("o1", "u1", "<bash-stdout>clean</bash-stdout><bash-stderr></bash-stderr>"),
                       c.say("a1", "o1", "end_turn", text("Nothing to commit"))};
        auto events = c.live(rows);
        auto tasks = c.history(rows);
        check(events.front().task == L"! git status" && events.back().phase == Done && events.back().id == c.key + "u1" &&
                  tasks.size() == 1 && tasks["u1"].prompt == L"! git status",
              "A shell command names its own turn");
        rows.back() = c.ask("u2", "o1", "Real question");
        rows.push_back(c.say("a2", "u2", "end_turn", text("Answer")));
        events = c.live(rows);
        check(events.front().task == L"Real question" && events.back().id == c.key + "u2", "A shell command without a reply does not hide the next request");
    }
    // The reply to a command never joins an earlier turn that was only waiting.
    {
        const vector<J> shell{c.ask("b1", "", "<bash-input>git status</bash-input>"), c.ask("o1", "b1", "<bash-stdout>clean</bash-stdout><bash-stderr></bash-stderr>"),
                              c.say("a8", "o1", "end_turn", text("Nothing")), c.say("a9", "a8", "end_turn", text("to commit"))};
        auto after = [&](vector<J> rows, size_t take = 4) {
            auto parent = rows.size() == 1 ? str(rows[0], "parentUuid") : str(rows.back(), "uuid");
            for (size_t i = 0; i < take; ++i)
                rows.push_back(shell[i]);
            rows[rows.size() - take]["parentUuid"] = parent.empty() ? J(nullptr) : J(parent);
            if (take > 3)
                rows.back()["message"]["id"] = "m-a8";
            return rows;
        };
        auto own = [&](const vector<Event> &events, Phase before) {
            auto end = find_if(events.begin(), events.end(), [&](auto &e) { return e.phase == before; });
            auto &last = events.back();
            return end != events.end() && end->id == c.key + "u1" && count(events, Begin) == 2 && last.id == c.key + "b1" && last.phase == Done &&
                   last.task == L"! git status" && last.summary == L"Nothing to commit";
        };
        check(own(c.live(after({c.ask("u1", "", "Fix the tpyo")})), Abort), "A shell command after Esc is its own turn");
        vector<J> cut{c.ask("u1", "", "Write it"), c.say("a1", "u1", "max_tokens", text("First half"))};
        check(own(c.live(after(cut)), Fail), "A shell command after a cut message is its own turn");
        cut.push_back(c.ask("l1", "a1", "<command-name>/context</command-name>"));
        cut.push_back(c.ask("l2", "l1", "<local-command-stdout>2k tokens</local-command-stdout>"));
        cut.push_back(c.say("a2", "l2", "end_turn", text("second half")));
        auto events = c.live(cut);
        check(count(events, Begin) == 1 && events.back().phase == Done && events.back().id == c.key + "u1", "A local command does not end a cut turn that continues");
        const S task = "a5b6c7d8e9f0";
        vector<J> held{c.ask("u1", "", "Audit"), c.say("a1", "u1", "tool_use", call("Agent")),
                       c.result("r1", "a1", "Agent", {{"isAsync", true}, {"status", "async_launched"}, {"agentId", task}}), c.say("a2", "r1", "end_turn", text("Running in the background."))};
        auto notice = [&](vector<J> rows) {
            rows.push_back(c.notice("n1", str(rows.back(), "uuid"), task));
            rows.push_back(c.say("a3", "n1", "end_turn", text("The agent finished.")));
            rows.push_back(c.say("a4", "a3", "end_turn", text("All good.")));
            rows.back()["message"]["id"] = "m-a3";
            return rows;
        };
        check(own(c.live(after(held)), Done) && own(c.live(notice(after(held))), Done), "A shell command during a background agent is its own turn");
        events = c.live(notice(after(held, 2)));
        auto kept = [&] {
            return count(events, Begin) == 1 && events.back().id == c.key + "u1" && events.back().phase == Done && events.back().summary == L"The agent finished. All good.";
        };
        check(kept(), "A shell command without a reply leaves the waiting turn open");
        auto desktop = notice(after(held, 2));
        auto report = find_if(desktop.begin(), desktop.end(), [](auto &row) { return row["uuid"] == "n1"; });
        *report = c.ask("n1", "o1", "A subagent sent a message. Agent " + task + " reports:", {{"isMeta", true}});
        events = c.live(desktop);
        check(kept(), "A report from Claude Desktop does not answer an earlier command");
        auto quiet = held;
        quiet.push_back(c.ask("q1", "a2", note, {{"isMeta", true}}));
        quiet.push_back(shell[0]);
        quiet.back()["parentUuid"] = "q1";
        quiet.push_back(shell[1]);
        quiet = notice(quiet);
        events = c.live(quiet);
        auto tasks = c.history(quiet);
        check(count(events, Begin) == 1 && events.back().phase == Done && c.read(quiet, c.key + "u1").body == L"The agent finished.\nAll good." && tasks.size() == 1 &&
                  tasks["u1"].used.total == 33,
              "The turn keeps its final reply and usage after such a command");
        held.push_back(c.notice("n1", "a2", task));
        held.push_back(c.say("a3", "n1", "tool_use", call("Read")));
        held.push_back(c.result("r3", "a3", "Read", {{"stdout", "ok"}}));
        held.push_back(c.ask("u2", "r3", "Also check the tests"));
        held.push_back(c.say("a4", "u2", "end_turn", text("Done")));
        events = c.live(held);
        tasks = c.history(held);
        auto reply = c.read(held, c.key + "u1");
        check(count(events, Begin) == 1 && count(events, Guide) == 1 && events.back().id == c.key + "u1" && reply.body == L"Done" &&
                  reply.trail.rows.front().text == L"Running in the background." && tasks.size() == 1 && tasks["u1"].used.total == 44,
              "Guidance after an agent reported back stays in its turn");
        // A Stop hook makes Claude go on as well, but the reply before it stands.
        vector<J> hook{c.ask("u1", "", "Fix it"), c.say("a1", "u1", "end_turn", text("Fixed")), c.ask("h1", "a1", "Stop hook feedback: run the tests", {{"isMeta", true}}),
                       c.say("a2", "h1", "tool_use", call("Read")), c.result("r2", "a2", "Read", {{"stdout", "ok"}}), c.ask("u2", "r2", "Also check the docs"),
                       c.say("a3", "u2", "end_turn", text("Checked"))};
        tasks = c.history(hook);
        check(tasks.size() == 2 && c.read(hook, c.key + "u1").body == L"Fixed" && c.read(hook, c.key + "u2").body == L"Checked",
              "The history and the result window agree on a request typed after a Stop hook");
    }
    // Titles are verified against a digest after a restart.
    {
        auto row = c.ask("u1", "", "<command-message>init</command-message>\n<command-name>/init</command-name>");
        check(logs::promptIO::extract(row.dump(), true) == c.history({row})["u1"].prompt, "A slash command keeps its title after a restart");
    }
    // Guidance typed while a tool runs, as current versions record it.
    {
        J sent{{"type", "queued_command"}, {"commandMode", "prompt"}, {"prompt", "Also check this"}, {"origin", {{"kind", "human"}}}, {"humanTurn", true},
               {"delivery_id", "01234567-0000-4000-8000-000000000001"}, {"source_uuid", "01234567-0000-4000-8000-000000000002"}};
        vector<J> rows{c.ask("u1", "", "Build"), c.say("a1", "u1", "tool_use", call("Read")), c.result("r1", "a1", "Read", {{"stdout", "ok"}}),
                       c.record("attachment", "g1", "r1", J::object(), {{"attachment", sent}})};
        auto guides = [&](J origin) {
            rows.back()["attachment"]["origin"] = move(origin);
            return count(c.live(rows), Guide);
        };
        check(guides({{"kind", "human"}}) == 1, "Guidance without a row source is recognized");
        check(!guides({{"kind", "task-notification"}}) && !guides(nullptr), "Only an explicit human origin counts as guidance");
        rows.back()["attachment"]["rowSource"] = "local";
        check(guides(nullptr) == 1, "Guidance in the earlier format is still recognized");
    }
    // Work that goes on in the background after the first reply.
    for (bool workflow : {true, false}) {
        S name = workflow ? "Workflow" : "Agent", task = workflow ? "w349n2ada" : "a5b6c7d8e9f0";
        J launch = workflow ? J{{"status", "async_launched"}, {"taskId", task}, {"taskType", "local_workflow"}, {"runId", "wf_1"}}
                            : J{{"isAsync", true}, {"status", "async_launched"}, {"agentId", task}};
        vector<J> rows{c.ask("u1", "", "Audit"), c.say("a1", "u1", "tool_use", call(name)), c.result("r1", "a1", name, launch),
                       c.say("a2", "r1", "end_turn", text("Running in the background.")), c.notice("n1", "a2", task),
                       c.say("a3", "n1", "end_turn", text("All good."))};
        auto complete = [&](const vector<Event> &events) {
            return count(events, Done) == 1 && events.back().summary == L"All good." && events.back().id == c.key + "u1";
        };
        check(complete(c.live(rows)) && c.read(rows, c.key + "u1").body == L"All good.",
              workflow ? "A background workflow completes with its final reply" : "A background agent completes with its final reply");
        check(complete(c.live(rows, 3)), workflow ? "Attaching during a workflow waits for its final reply" : "Attaching during a background agent waits for its final reply");
        check(complete(c.live(rows, 4)), workflow ? "Attaching after a workflow's first reply restores the turn" : "Attaching after an agent's first reply restores the turn");
        // The wait is counted from the helper's last sign of life.
        logs::Reader main, helper;
        vector<Event> events;
        main.claude = main.live = helper.claude = helper.live = helper.child = true;
        main.emit = helper.emit = [&](Event e) { events.push_back(move(e)); };
        for (int i = 0; i < 4; ++i)
            main.line(rows[i].dump());
        const LL now = ms();
        main.heldSince = now - 2 * logs::Reader::holdLimit;
        logs::helperSeen.erase(c.id);
        auto step = c.say("h1", "", "tool_use", call("Read"), {{"isSidechain", true}, {"agentId", "a5b6c7d8e9f0"}});
        helper.line(step.dump());
        main.expire(now, epoch());
        check(main.holding, "A helper that is still writing keeps its turn open");
        logs::helperSeen.erase(c.id);
        main.expire(now, epoch());
        check(!main.active && count(events, Done) == 1, "A helper without any sign of life ends the wait");
    }
}
