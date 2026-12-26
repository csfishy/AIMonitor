// Claude Code's own session list: what it proves about an open turn. The
// entries are invented; the only real process is the test itself.
void testClaudeRegistry(auto &check) {
    namespace cc = nav::cl;
    using cc::Life, cc::Presence;
    const S session = "cccccccc-0000-4000-8000-000000000001", other = "cccccccc-0000-4000-8000-000000000002";
    {
        cc::Owner owner;
        auto state = [&](vector<cc::Listed> list, Life life = Life::Unknown) { return cc::assess(list, session, owner, life).state; };
        check(state({}) == Presence::Unknown && state({}, Life::Exited) == Presence::Unknown, "A session that was never listed proves nothing");
        check(state({{7, session, "busy", 0, 0}}, Life::Exited) == Presence::Unknown && !owner.pid,
              "An entry without a running process on this PC proves nothing");
        check(state({{7, session, "busy", 0, 70}}) == Presence::Busy && owner.pid == 7 && owner.created == 70, "A running process owns its session");
        check(state({{7, session, "waiting", 0, 70}}) == Presence::Waiting && state({{7, session, "idle", 0, 70}}) == Presence::Idle &&
                  state({{7, session, "sleeping", 0, 70}}) == Presence::Unknown && state({{7, session, "", 0, 70}}) == Presence::Unknown,
              "Only known states are used");
        check(state({{7, session, "idle", 0, 70}, {8, session, "busy", 0, 80}}) == Presence::Busy, "A second process keeps the session busy");
        owner = {7, 70};
        check(state({}, Life::Alive) == Presence::Unknown && state({}, Life::Exited) == Presence::Gone &&
                  state({{7, session, "busy", 0, 0}}, Life::Exited) == Presence::Gone,
              "A session is gone only after its own process has exited");
        check(state({{7, other, "busy", 0, 70}}, Life::Alive) == Presence::Gone && state({{9, other, "busy", 0, 90}}, Life::Alive) == Presence::Unknown,
              "A process that moved on to another conversation has left this one");
        check(state({{8, session, "busy", 0, 80}}, Life::Exited) == Presence::Busy && owner.pid == 8, "A resumed session belongs to its new process");
    }
    ClaudeScript c;
    struct Live {
        logs::Reader reader;
        vector<Event> events;
        LL now = ms();
        Live(const vector<J> &rows) {
            reader.claude = reader.live = true;
            reader.emit = [this](Event e) { events.push_back(move(e)); };
            for (auto &row : rows)
                reader.line(row.dump());
        }
        // The same answer again after a number of seconds.
        void see(Presence state, int seconds = 0, LL since = 0) {
            now += seconds * 1000LL;
            reader.presence({state, since * 1000}, now);
        }
        Phase last() const { return events.back().phase; }
    };
    const vector<J> tool{c.ask("u1", "", "Build"), c.say("a1", "u1", "tool_use", c.call("Bash"))};
    const LL logged = isoTime(str(tool.back(), "timestamp"));
    {
        Live turn(tool);
        turn.see(Presence::Gone);
        turn.see(Presence::Gone, 4);
        check(turn.reader.active, "Leave time for the last records of a closing session");
        turn.see(Presence::Gone, 2);
        check(turn.last() == Abort && turn.events.back().duration == 1000 && !turn.reader.active, "Closing the terminal stops the turn at its last record");
        turn.see(Presence::Gone, 60);
        check(ClaudeScript::count(turn.events, Abort) == 1, "A closed session is reported once");
    }
    {
        Live turn(tool);
        for (auto state : {Presence::Gone, Presence::Unknown, Presence::Gone, Presence::Busy, Presence::Gone})
            turn.see(state, 4);
        check(turn.reader.active, "Changing answers never end a turn");
        turn.reader.line(c.result("r1", "a1", "Bash", {{"stdout", "ok"}}).dump());
        turn.see(Presence::Gone, 4);
        check(turn.reader.active, "A new record restarts the wait");
        Live silent(tool);
        silent.see(Presence::Unknown);
        silent.see(Presence::Unknown, 3600);
        check(silent.reader.active, "Without the list a quiet turn stays open");
    }
    {
        Live turn(tool);
        turn.see(Presence::Idle, 0, logged - 5);
        turn.see(Presence::Idle, 60, logged - 5);
        check(turn.reader.active, "An idle state older than the turn is ignored");
        turn.see(Presence::Idle, 1, logged + 2);
        turn.see(Presence::Idle, 6, logged + 2);
        check(turn.last() == Abort, "A session that went idle has left its turn");
    }
    {
        Live turn(tool);
        turn.see(Presence::Waiting);
        check(turn.last() != Wait, "A prompt that is answered at once raises no question");
        turn.see(Presence::Waiting, 2);
        check(turn.last() == Wait && turn.events.back().summary.empty() && turn.events.back().query == Query{}, "A permission prompt asks for the user");
        const auto count = turn.events.size();
        turn.see(Presence::Waiting, 30);
        check(turn.events.size() == count, "A permission prompt is announced once");
        turn.see(Presence::Busy, 2);
        check(turn.last() == Work && !turn.reader.waiting, "An answered permission prompt resumes the work");
        turn.see(Presence::Waiting, 2);
        turn.see(Presence::Waiting, 2);
        turn.reader.line(c.result("r1", "a1", "Bash", {{"stdout", "ok"}}).dump());
        check(turn.last() == Work && !turn.reader.waiting, "A tool result also ends the permission prompt");
        turn.see(Presence::Waiting, 2);
        turn.see(Presence::Waiting, 2);
        turn.see(Presence::Gone, 2);
        turn.see(Presence::Gone, 6);
        check(turn.last() == Abort, "Closing a session that waits for permission stops its turn");
    }
    {
        J question{{"questions", J::array({{{"question", "Which colour?"}, {"options", J::array({{{"label", "Red"}}})}}})}};
        J block{{"type", "tool_use"}, {"id", "t-ask"}, {"name", "AskUserQuestion"}, {"input", question}};
        Live turn({c.ask("u1", "", "Paint"), c.say("a1", "u1", "tool_use", J::array({block}))});
        const auto summary = turn.events.back().summary;
        const auto count = turn.events.size();
        turn.see(Presence::Waiting);
        turn.see(Presence::Waiting, 9);
        turn.see(Presence::Busy, 9);
        check(turn.last() == Wait && turn.events.size() == count && !summary.empty(), "A logged question keeps its own text");
    }
    {
        const S task = "a5b6c7d8e9f0";
        Live turn({c.ask("u1", "", "Audit"), c.say("a1", "u1", "tool_use", c.call("Agent")),
                   c.result("r1", "a1", "Agent", {{"isAsync", true}, {"status", "async_launched"}, {"agentId", task}}),
                   c.say("a2", "r1", "end_turn", c.text("A helper is running."))});
        const LL ended = c.clock;
        logs::helperSeen.erase(c.id);
        turn.reader.heldSince = turn.now;
        turn.see(Presence::Busy, 3 * logs::Reader::holdLimit / 1000);
        turn.reader.expire(turn.now, epoch());
        check(turn.reader.holding, "A busy session keeps waiting for its helpers");
        turn.see(Presence::Idle, 1, ended);
        turn.see(Presence::Idle, 30, ended);
        check(turn.reader.holding, "A short idle state does not end the wait for helpers");
        turn.see(Presence::Idle, 100, ended);
        check(turn.last() == Done && turn.events.back().summary == L"A helper is running.", "A turn whose helpers ended without a notice is completed");
    }
    {
        // The whole path: transcript, list and a real process, this one.
        auto root = fs::absolute(L"claude-sessions-fixture"), project = root / L"projects" / L"demo";
        error_code ec;
        fs::remove_all(root, ec);
        fs::create_directories(project);
        fs::create_directories(root / L"sessions");
        struct Root {
            fs::path before = claudeRoot;
            ~Root() { claudeRoot = before; }
        } restore;
        claudeRoot = root;
        const DWORD pid = GetCurrentProcessId();
        auto list = [&](S status, LL started) {
            J entry{{"pid", pid}, {"sessionId", c.id}, {"status", status}, {"startedAt", started}, {"statusUpdatedAt", (epoch() + 60) * 1000}};
            saveFile(root / L"sessions" / (to_wstring(pid) + L".json"), entry.dump());
        };
        {
            logs::Watch watch(root / L"projects", true);
            vector<Event> events;
            watch.notify = [&](Event e) { events.push_back(move(e)); };
            auto file = project / (wide(c.id) + L".jsonl");
            c.clock = epoch();
            auto log = [&](const J &row) { ofstream(file, ios::binary | ios::app) << row.dump() << "\n"; };
            log(c.ask("u1", "", "Build"));
            watch.tail(file);
            auto &reader = watch.files.at(file).reader;
            auto look = [&](LL seconds) {
                reader.listedSince -= seconds * 1000;
                watch.checkSessions();
            };
            list("waiting", 1000);
            look(0);
            check(!reader.owner.pid, "An entry older than its process belongs to a reused process ID");
            list("waiting", epoch() * 1000);
            look(0);
            look(2);
            check(reader.owner.pid == pid && reader.owner.created && events.back().phase == Wait, "The monitor finds the session that waits for the user");
            list("idle", epoch() * 1000);
            look(0);
            look(9);
            check(events.back().phase == Abort && events.back().id == c.key + "u1" && !reader.active, "The monitor ends a turn that its session has left");
            log(c.ask("u2", "u1", "Test"));
            watch.tail(file);
            log(c.say("a2", "u2", "end_turn", c.text("Passed.")));
            look(0);
            look(9);
            check(events.back().phase == Done && events.back().id == c.key + "u2" && events.back().summary == L"Passed.",
                  "The monitor reads the end of a turn before it asks the session list");
        }
        fs::remove_all(root, ec);
    }
}
