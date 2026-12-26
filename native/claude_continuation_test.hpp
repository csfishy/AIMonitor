// A turn that started a background command ends its message, then continues
// when the command's notice arrives. Synthetic records only.
void testClaudeContinuation(auto &check) {
    const S id = "aaaaaaaa-0000-4000-8000-000000000001";
    int second = 0;
    auto rec = [&](S type, S uuid, S parent, J message, J extra = J::object()) {
        char at[40];
        snprintf(at, sizeof at, "2026-12-20T12:%02d:%02dZ", second / 60, second % 60);
        ++second;
        J r{{"type", type}, {"uuid", uuid}, {"sessionId", id}, {"timestamp", at}, {"version", "2.1.354"}, {"message", move(message)}};
        r["parentUuid"] = parent.empty() ? J(nullptr) : J(parent);
        for (auto &[k, v] : extra.items()) r[k] = v;
        return r;
    };
    auto say = [&](S uuid, S parent, S mid, S stop, J content, int in) {
        return rec("assistant", uuid, parent, {{"id", mid}, {"model", "claude-opus-5-6"}, {"stop_reason", stop}, {"content", move(content)},
                   {"usage", {{"input_tokens", in}, {"output_tokens", 1}}}});
    };
    auto text = [](S t) { return J::array({{{"type", "text"}, {"text", t}}}); };
    auto call = [](S tool, S name) { return J::array({{{"type", "tool_use"}, {"id", tool}, {"name", name}, {"input", J::object()}}}); };
    auto result = [&](S uuid, S parent, S tool, J data) {
        return rec("user", uuid, parent, {{"role", "user"}, {"content", J::array({{{"type", "tool_result"}, {"tool_use_id", tool}}})}},
                   {{"toolUseResult", move(data)}});
    };
    auto ask = [&](S uuid, S parent, S t) { return rec("user", uuid, parent, {{"role", "user"}, {"content", t}}); };
    // Desktop logs this notice without isMeta; origin marks it instead.
    auto notice = [&](S uuid, S parent, S task) {
        return rec("user", uuid, parent, {{"role", "user"}, {"content", "<task-notification>\n<task-id>" + task + "</task-id>\n<status>completed</status>\n</task-notification>"}},
                   {{"origin", {{"kind", "task-notification"}}}, {"promptSource", "system"}});
    };
    S body = "Deployed.\n\n";
    for (int i = 0; i < 40; ++i) body += "- Step " + to_string(i) + " verified on both sizes\n";
    body += "\nEND";
    vector<J> log = {ask("u1", "", "Deploy the site"),
                     say("a1", "u1", "m1", "tool_use", call("t1", "Bash"), 100),
                     result("r1", "a1", "t1", {{"backgroundTaskId", "bg1234567"}}),
                     say("a2", "r1", "m2", "end_turn", text("Waiting for the build."), 110),
                     notice("n1", "a2", "bg1234567"),
                     say("a3", "n1", "m3", "tool_use", call("t2", "Read"), 120),
                     result("r2", "a3", "t2", {{"stdout", "ok"}}),
                     say("a4", "r2", "m4", "tool_use", call("t3", "Read"), 130),
                     result("r3", "a4", "t3", {{"stdout", "ok"}}),
                     say("a5", "r3", "m5", "end_turn", J::array({{{"type", "thinking"}, {"thinking", ""}}}), 140),
                     say("a6", "a5", "m5", "end_turn", text(body), 140)};
    auto read = [&](const vector<J> &rows, S wanted) {
        integrated::Reply r;
        r.session = id;
        for (auto &row : rows)
            if (integrated::claudeRelevant(row.dump(), id)) r.read(row, true, wanted);
        return r;
    };
    auto attach = [&](size_t split, const vector<J> &rows) {
        vector<Event> events;
        logs::Reader live;
        live.claude = live.live = true;
        live.emit = [&](Event e) { events.push_back(move(e)); };
        for (size_t i = 0; i < split; ++i) live.primeClaude(rows[i].dump());
        if (live.seed) live.context = live.seed->context;
        for (size_t i = split; i < rows.size(); ++i) live.line(rows[i].dump());
        return events;
    };
    const S turn = "cl:" + id + ":u1";
    auto whole = read(log, turn);
    check(whole.match && whole.resultId == turn && whole.body == wide(body),
          "A turn continued by its background command shows its last full reply");
    check(any_of(whole.trail.rows.begin(), whole.trail.rows.end(), [](auto &v) { return v.text == L"Waiting for the build."; }),
          "The reply before the background command finished stays in the trail");
    // Seen from the start, the continuation is a new pet named after its
    // first assistant record. Its result must still be the full reply.
    auto online = attach(0, log);
    auto segment = online.back().id;
    auto later = read(log, segment);
    check(online.back().phase == Done && later.match && later.body == wide(body) && later.resultId == turn,
          "A continuation opened by its assistant record resolves to the original turn");
    // Attach in the middle: the seed saw an earlier end_turn of this turn.
    auto mid = attach(7, log);
    check(!mid.empty() && mid.front().phase == Begin && mid.front().id == turn && mid.front().task == L"Deploy the site" &&
              mid.back().phase == Done && mid.back().tokens == 100 + 110 + 120 + 130 + 140 + 5 && mid.back().context.used == 140,
          "Attaching inside a proven continuation keeps the prompt, ID and complete cost");
    {
        // Opening that segment lands on the listed turn, not on an extra page.
        namespace ui = integrated;
        auto keepPages = ui::pages; auto keepSource = ui::source; auto keepTurn = ui::turn; auto keepSession = ui::session; auto keepWho = ui::who;
        ui::pages = {{segment, id, L"", L"8s"}, {turn, id, L"Deploy the site", L"16m"}, {"cl:" + id + ":u0", id, L"Earlier", L"1m"}};
        ui::turn = segment; ui::session = id; ui::who = 1; ui::indexNow = 0;
        ui::source = {}; ui::source.who = 1; ui::source.id = segment; ui::source.conversation = id; ui::source.summary = W(170, L'x');
        ui::applyPage(later, {}, true);
        check(ui::pages.size() == 2 && ui::pages[ui::indexNow].id == turn && ui::reply.body == wide(body) && ui::flow::book.usage == 140,
              "A joined segment opens its listed turn once, with the full reply and the lamp");
        auto older = read({log[0], log[1]}, "cl:" + id + ":u0");
        ui::indexNow = 1;
        ui::applyPage(older, {}, false);
        check(ui::flow::book.usage == 140, "Reading an earlier page keeps the conversation's context");
        ui::turn = "cl:" + id + ":gone"; ui::source.id = ui::turn; ui::indexNow = 0;
        ui::applyPage(read(log, ui::turn), {}, true);
        check(ui::reply.body.find(L"xxx…") != W::npos, "A shortened summary says so");
        ui::pages = keepPages; ui::source = keepSource; ui::turn = keepTurn; ui::session = keepSession; ui::who = keepWho; ui::indexNow = 0;
        ui::reply = {}; ui::context = {}; ui::flow::reset();
    }
    // No evidence: unknown task, new request, failure and another session.
    auto unlinked = log;
    unlinked[4] = notice("n1", "a2", "bg7654321");
    auto unproven = read(unlinked, turn);
    check(unproven.body == L"Waiting for the build.", "An unlinked notice never extends the turn");
    auto loose = attach(7, unlinked);
    auto part = read(unlinked, loose.back().id);
    check(!loose.empty() && loose.front().id != turn && loose.back().tokens < 0 && loose.back().context.used == 140 &&
              part.match && part.body == wide(body) && part.resultId == loose.back().id && part.prompt.empty(),
          "Without proof a joined segment keeps its own ID, full reply, unknown cost and known context");
    vector<J> crossed = {log[0], log[1], log[2], log[3], ask("u2", "a2", "Something else"),
                         say("b1", "u2", "k1", "end_turn", text("Second answer"), 90), notice("n1", "b1", "bg1234567"),
                         say("b2", "n1", "k2", "end_turn", text("About the build"), 95)};
    check(read(crossed, turn).body == L"Waiting for the build." && read(crossed, "cl:" + id + ":u2").body == L"Second answer",
          "A notice after a new request changes neither turn's reply");
    // Real shape: the command belongs to an older request, a short question was
    // answered in between, and the unowned work starts commands of its own.
    vector<J> chain = {log[0], log[1], log[2], log[3], ask("u2", "a2", "Short question"), say("b1", "u2", "k1", "end_turn", text("Second answer"), 90),
                       notice("n1", "b1", "bg1234567"), say("b2", "n1", "k2", "tool_use", call("t8", "Bash"), 95),
                       result("r8", "b2", "t8", {{"backgroundTaskId", "bg8888888"}}), say("b3", "r8", "k3", "end_turn", text("Still building."), 96),
                       notice("n2", "b3", "bg8888888"), say("b4", "n2", "k4", "tool_use", call("t9", "Read"), 97),
                       result("r9", "b4", "t9", {{"stdout", "ok"}}), say("b5", "r9", "k5", "end_turn", text(body), 98)};
    for (size_t split : {size_t(7), size_t(9)}) {
        auto events = attach(split, chain);
        auto reply = events.empty() ? integrated::Reply{} : read(chain, events.back().id);
        check(!events.empty() && events.back().phase == Done && events.back().id != "cl:" + id + ":u2" && events.back().tokens < 0 &&
                  events.back().context.used == 98 && reply.match && reply.body == wide(body),
              "Work of unclear ownership is not credited to the latest question and shows its own full reply");
    }
    check(attach(12, chain).empty(), "Only a closing message left to see: nothing is credited to the latest question");
    check(read(chain, "cl:" + id + ":u2").body == L"Second answer", "The question in between keeps its own reply");
    {
        namespace ui=integrated;
        namespace nav=integrated::navigator;
        auto oldPages=ui::pages;auto oldSource=ui::source;auto oldTurn=ui::turn;
        auto oldSession=ui::session;auto oldWho=ui::who;auto oldTitle=ui::title;
        auto oldSubtitle=ui::subtitle;auto oldLive=ui::live;auto oldNav=nav::state;
        auto oldIndex=ui::indexNow;
        ui::turn="rest:fixture";ui::source={};ui::source.id=ui::turn;ui::source.who=ui::who=1;
        ui::session=ui::source.conversation=id;ui::indexNow=0;ui::live=false;nav::state={};
        ui::title=L"Claude · Navigator";ui::pages={{"cl:"+id+":u2",id,L"Short question",L"9s"},{turn,id,L"Deploy the site",L"16m"}};
        auto last=read(chain,"");
        check(last.match && last.resultId.empty() && last.pageId()=="cl:"+id+":b5","Standalone reply has a stable address without a prompt ID");
        ui::applyPage(last,{},true);
        check(ui::pages.size()==3 && ui::pages.front().standalone && ui::pages.front().tokens<0 &&
            ui::reply.prompt.empty() && ui::reply.body==wide(body) && ui::subtitle!=L"9s" &&
            nav::available() && ui::hit(ui::pageX()+60,29)==nav::toggle,"Pinned Claude background reply preserves page counter and original turns");
        ui::draw(1);glassTest::example(ui::surface,L"claude-navigation.png");
        nav::show(true);ui::draw(1);glassTest::example(ui::surface,L"claude-navigation-list.png");
        nav::show(false);
        auto anchor=nav::ref(ui::pages[0]);
        auto back=read(chain,anchor.id);
        check(nav::resolve(anchor)==0 && back.match && back.body==wide(body) && back.prompt.empty() &&
            read(chain,ui::pages[1].id).body==L"Second answer","Returning to a background reply never borrows the previous question");
        ui::applyPage(last,{},true);
        check(ui::pages.size()==3,"Reopening an unowned reply does not duplicate the page");
        auto path=fs::current_path()/L"claude-navigation-fixture.jsonl";
        S rows;
        for(auto &v:chain)rows+=v.dump()+"\n";
        vector<nav::Ref> refs={nav::ref(ui::pages[2]),nav::ref(ui::pages[1]),anchor};
        ui::flow::Run job;ui::flow::Scan scan(job,refs);
        check(saveFile(path,rows),"Write anonymous Claude navigation fixture");
        scan.read(path,id,true);
        check(job.progress==3,"Claude scan pairs both prompts and the standalone completion");
        check(scan.text[2]==L"USER\r\nASSISTANT\r\n"+ui::flow::excerpt(wide(body))+L"\r\n" &&
              scan.text[2].find(L"Short question")==W::npos,"AI review matches standalone Claude reply in one pass");
        fs::remove(path);
        ui::pages=move(oldPages);ui::source=oldSource;ui::turn=oldTurn;ui::session=oldSession;ui::who=oldWho;
        ui::title=oldTitle;ui::subtitle=oldSubtitle;ui::live=oldLive;nav::state=oldNav;ui::indexNow=oldIndex;
        ui::reply={};ui::context={};ui::flow::reset();
    }
    auto failed = log;
    failed.resize(5);
    failed.push_back(say("f1", "n1", "mf", "refusal", text("no"), 120));
    failed.back()["isApiErrorMessage"] = true;
    check(!read(failed, turn).match, "A failed continuation does not pass off the earlier reply as the result");
    check(!read(log, "cl:" + id + ":nobody").match, "An unknown turn finds no reply");
}
