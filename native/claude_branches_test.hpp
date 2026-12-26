// A branch repeats earlier records under a new session ID, and a workflow keeps
// its helpers one folder deeper. Record shapes follow Claude Code 2.1.358, all
// content is invented.
void testClaudeBranches(auto &check) {
    const S first = "aaaaaaaa-0000-4000-8000-000000000001", second = "bbbbbbbb-0000-4000-8000-000000000001";
    auto root = fs::absolute(L"claude-branch-fixture"), dir = root / L"projects" / L"demo";
    error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(dir);
    auto write = [](const fs::path &file, const vector<J> &rows) {
        ofstream out(file, ios::binary | ios::app);
        for (auto &row : rows)
            out << row.dump() << "\n";
    };
    ClaudeScript c; // Writes the branch; the original has the same records under its own ID.
    auto original = [&](vector<J> rows) {
        for (auto &row : rows) {
            row["sessionId"] = first;
            row.erase("forkedFrom");
        }
        return rows;
    };
    const J origin{{"forkedFrom", {{"sessionId", first}, {"messageUuid", "u1"}}}};
    c.clock = epoch() - 600;
    const vector<J> old{c.ask("u1", "", "Old question", origin), c.say("a1", "u1", "end_turn", ClaudeScript::text("Old answer"), origin)};
    c.clock = epoch() - 60;
    const vector<J> later{c.ask("u2", "a1", "New question"), c.say("a2", "u2", "end_turn", ClaudeScript::text("New answer"))};
    {
        // Both turns ran while the monitor was watching the original.
        vector<Event> events;
        logs::Watch watch(dir, true);
        watch.since = epoch() - 3600;
        watch.notify = [&](Event e) { events.push_back(move(e)); };
        auto branch = dir / (wide(second) + L".jsonl"), plain = dir / L"dddddddd-0000-4000-8000-000000000001.jsonl",
             aside = dir / (wide(second) + L".orphaned-1798279873652-a1b2.jsonl");
        write(branch, old);
        watch.tail(branch);
        // --fork-session copies the same records without naming their origin.
        auto unmarked = old;
        for (auto &row : unmarked) {
            row.erase("forkedFrom");
            row["sessionId"] = "dddddddd-0000-4000-8000-000000000001";
        }
        write(plain, unmarked);
        watch.tail(plain);
        write(aside, original(old));
        watch.tail(aside);
        check(events.empty(), "Copied turns are not announced again");
        c.clock = epoch();
        write(branch, {c.ask("u3", "a1", "Another question"), c.say("a3", "u3", "end_turn", ClaudeScript::text("Another answer"))});
        watch.tail(branch);
        check(ClaudeScript::count(events, Done) == 1 && events.back().id == c.key + "u3" && events.back().task == L"Another question",
              "New turns of a branch are announced");
        events.clear();
        for (auto &[path, file] : watch.files)
            file.reader.adopt(ms() + 2000);
        check(events.empty(), "Copied turns are never taken for a delayed prompt");
        // A slow prompt hook: the first record is older than the file.
        c.clock = epoch() - 10;
        auto late = dir / L"eeeeeeee-0000-4000-8000-000000000001.jsonl";
        write(late, {c.ask("u4", "", "Asked before the hook")});
        watch.tail(late);
        auto &reader = watch.files[late].reader;
        reader.adopt(ms());
        check(events.empty(), "An old first prompt waits for the rest of a copy");
        reader.adopt(ms() + 2000);
        check(events.size() == 1 && events.back().phase == Begin && events.back().id == c.key + "u4" && events.back().task == L"Asked before the hook",
              "A first prompt delayed by a hook starts its turn");
        c.clock = epoch();
        write(late, {c.say("a4", "u4", "end_turn", ClaudeScript::text("Reply"))});
        watch.tail(late);
        reader.adopt(ms() + 4000);
        check(events.size() == 2 && events.back().phase == Done && events.back().id == c.key + "u4", "A delayed first prompt finishes once");
    }
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    {
        struct Restore {
            vector<TaskRow> shown = move(rows[1]), rows_ = move(logs::ledger[1]);
            logs::LedgerIndex index = move(logs::ledgerIndex[1]);
            vector<integrated::Page> pages = move(integrated::pages);
            ~Restore() {
                rows[1] = move(shown);
                logs::ledger[1] = move(rows_);
                logs::ledgerIndex[1] = move(index);
                integrated::pages = move(pages);
            }
        } restore;
        auto a = dir / (wide(first) + L".jsonl"), b = dir / (wide(second) + L".jsonl");
        write(a, original(old));
        auto all = old;
        all.insert(all.end(), later.begin(), later.end());
        write(b, all);
        logs::Cached files[2];
        check(logs::parseHistoryFile(a, 1, false, files[0]) && logs::parseHistoryFile(b, 1, false, files[1]), "Read a conversation and its branch");
        files[0].stamp.created = 100;
        files[1].stamp.created = 200;
        logs::Billing helper;
        helper.session = first;
        helper.parent = "a1";
        helper.messages["helper"].total = 5;
        for (bool reversed : {false, true}) {
            logs::Tasks tasks;
            map<S, S> links;
            logs::LedgerBuilder builder;
            for (int i : {0, 1}) {
                auto &file = files[reversed ? 1 - i : i];
                links.insert(file.billing.owners.begin(), file.billing.owners.end());
                builder.observe(file.billing);
                for (auto &[id, row] : file.tasks)
                    builder.claim(tasks[id], row, file.billing, file.stamp.created);
            }
            check(tasks["u1"].session == first && tasks["u1"].copies == vector<S>{second} && tasks["u2"].session == second && tasks["u2"].copies.empty(),
                  "The oldest transcript owns a copied turn");
            logs::mergeChildren(tasks, links, {&helper}, move(builder.charged));
            auto &ledger = logs::ledger[1];
            ledger = {tasks["u2"], tasks["u1"]};
            builder.build(ledger);
            logs::ledgerIndex[1] = move(builder.index);
            check(pins::aggregate(1, {first}).total == 16 && pins::aggregate(1, {second}).total == 27 && pins::aggregate(1, {second}).count == 2 &&
                      pins::aggregate(1, {first, second}).total == 27 && pins::aggregate(1, {first, second}).count == 2,
                  "A conversation and its branch each show the shared turn, together they count it once");
            rows[1] = ledger;
            auto pages = [&](set<S> ids) {
                S out;
                integrated::buildPages(Event{1}, ids);
                for (auto &page : integrated::pages)
                    out += page.id + "@" + page.session + " ";
                return out;
            };
            check(pages({first}) == "cl:" + first + ":u1@" + first + " " &&
                      pages({second}) == "cl:" + second + ":u2@" + second + " cl:" + second + ":u1@" + second + " " &&
                      pages({first, second}) == "cl:" + second + ":u2@" + second + " cl:" + first + ":u1@" + first + " ",
                  "Task results list a shared turn in the conversation being viewed");
        }
        // A copy that was completed later still wins over an unfinished original.
        logs::LedgerBuilder builder;
        TaskRow owner, open = files[0].tasks["u1"];
        open.end = 0;
        builder.claim(owner, open, files[0].billing, 100);
        builder.claim(owner, files[1].tasks["u1"], files[1].billing, 200);
        builder.claim(owner, open, files[0].billing, 100);
        check(owner.session == second && owner.end && owner.copies == vector<S>{first}, "The most complete record of a turn is kept");
    }
    {
        // Two turns overlap in time, so only the run ID can tell whose helper this is.
        const S run = "wf_0123abcd-e45", task = "w349n2ada";
        auto folder = dir / wide(second) / L"subagents" / L"workflows" / wide(run);
        auto script = folder / L"agent-a5b6c7d8e9f0.jsonl";
        check(logs::subagentOwner(script) == dir / wide(second) && logs::subagentOwner(dir / wide(second) / L"subagents" / L"agent-x.jsonl") == dir / wide(second) &&
                  logs::subagentOwner(folder / L"journal.jsonl").empty() && logs::subagentOwner(dir / L"agent-x.jsonl").empty(),
              "Workflow helpers belong to the conversation that started them");
        fs::create_directories(folder);
        c.clock = 1000000;
        J launch{{"status", "async_launched"}, {"taskId", task}, {"taskType", "local_workflow"}, {"runId", run}};
        vector<J> main{c.ask("w1", "", "Audit"), c.say("w2", "w1", "tool_use", ClaudeScript::call("Workflow")), c.result("w3", "w2", "Workflow", launch),
                       c.say("w4", "w3", "end_turn", ClaudeScript::text("Running.")), c.ask("v1", "w4", "Meanwhile"),
                       c.say("v2", "v1", "end_turn", ClaudeScript::text("Sure."))};
        J step = c.say("h1", "", "end_turn", ClaudeScript::text("Checked"), {{"isSidechain", true}, {"agentId", "a5b6c7d8e9f0"}});
        step["timestamp"] = main[4]["timestamp"];
        auto file = dir / L"workflow.jsonl";
        write(file, main);
        write(script, {step});
        logs::Cached parent, child;
        check(logs::parseHistoryFile(file, 1, false, parent) && logs::parseHistoryFile(script, 1, true, child) && child.billing.tool == run,
              "Read a workflow helper");
        logs::mergeChildren(parent.tasks, parent.billing.owners, {&child.billing}, {});
        check(parent.tasks["w1"].child.total == 11 && !parent.tasks["v1"].child.total && !parent.tasks["w1"].partialUsage,
              "Workflow helpers count toward the turn that launched them");
    }
    fs::remove_all(root, ec);
}
