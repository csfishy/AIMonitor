#pragma once
void demoData() {
    for (int i = 0; i < 2; i++) {
        quotas[i] = {{{73 - 12 * i, epoch() + 13200}, {54 - 8 * i, epoch() + 274000}}, epoch()};
        for (int k = 0; k < 12; k++) {
            hist[i].push_back({epoch() - (11 - k) * 3600, 98 - 4 * k});
            TaskRow t{to_string(k),
                      {},
                      k % 2 ? L"Demo · 產生專案測試報告" : L"Demo · 檢查桌面精靈的互動效果",
                      epoch() - k * 1234};
            t.used = {10100, 1500, 1400, 690, 11500};
            t.known = true;
            rows[i].push_back(t);
        }
    }
}
int selfTest() {
    ofstream report("selftest.txt");
    auto check = [&](bool valid, const char *test) {
        report << test << " " << (valid ? "OK" : "FAIL") << endl;
        if (!valid)
            throw runtime_error(test);
    };
    ui::layout({-1920, -150, 0, 890}, 1.25f);
    check(ui::pos.x == -700 && ui::pos.y == 172, "Panel on secondary display at 125%");
    ui::layout({0, 0, 1024, 768}, 2.f);
    check(ui::pos.y == 16 && ui::pos.x > 0, "Panel fits small work area");
    ui::scale = 1;
    vector<Event> events;
    logs::Reader codex, claude;
    codex.live = claude.live = claude.claude = true;
    codex.emit = claude.emit = [&](Event e) { events.push_back(e); };
    for (
        auto line :
        {R"({"type":"session_meta","payload":{"id":"desktop","originator":"Codex Desktop"}})",
         R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"A","started_at":100}})",
         R"({"type":"event_msg","payload":{"type":"user_message","message":"first"}})",
         R"({"type":"event_msg","payload":{"type":"user_message","message":"second"}})",
         R"({"type":"token_usage_record","payload":{"turn_id":"A","turn_token_usage":{"input_tokens":12,"output_tokens":3}}})",
         R"({"type":"event_msg","payload":{"type":"task_complete","turn_id":"A","last_agent_message":"answer","completed_at":103}})"})
        codex.line(line);
    check(events.size() >= 3 && events.front().phase == Begin && events[1].phase == Guide &&
              events.back().phase == Done && events.back().summary == L"answer" &&
              events.back().duration == 3000 && events.back().tokens == 15,
          "Codex live events");
    check(events.front().target.kind == nav::Kind::Codex && events.front().target.session == "desktop",
          "Codex uses conversation instead of turn ID");
    // A thread_spawn log contains a fresh header, the parent's replayed header and
    // prior turns, including a synthetic abort for the still-running parent.
    events.clear();
    logs::Reader fork;
    fork.live = true;
    fork.emit = codex.emit;
    for (
        auto line :
        {R"({"type":"session_meta","payload":{"id":"helper","originator":"Codex Desktop","source":{"subagent":{"thread_spawn":{"parent_thread_id":"main"}}}}})",
         R"({"type":"session_meta","payload":{"id":"main","originator":"Codex Desktop","source":"vscode"}})",
         R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"past","root_turn_id":"past","started_at":10}})",
         R"({"type":"event_msg","payload":{"type":"task_complete","turn_id":"past","root_turn_id":"past"}})",
         R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"active","root_turn_id":"active","started_at":200}})",
         R"({"type":"event_msg","payload":{"type":"turn_aborted","turn_id":"active","root_turn_id":"active","reason":"interrupted"}})",
         R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"mini","root_turn_id":"active","started_at":205}})"})
        fork.line(line, 100);
    for (const auto &event : events)
        report << "fork " << event.id << " "
               << (event.phase == Abort   ? "ABORT"
                   : event.phase == Begin ? "BEGIN"
                                          : "OTHER")
               << endl;
    check(events.size() == 1 && events[0].id == "cx:mini" && events[0].parent == "cx:active" &&
              events[0].conversation == "helper" && events[0].phase == Begin,
          "Fork only starts its own helper");
    events.clear();
    fork.line(R"({"type":"event_msg","payload":{"type":"task_complete","turn_id":"mini"}})");
    check(events.size() == 1 && events[0].phase == Done && events[0].id == "cx:mini", "Helper completion");
    events.clear();
    codex.line(R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"old","started_at":44}})", 100);
    codex.line(R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"wrong","thread_id":"other"}})");
    check(events.empty(), "Ignore copied starts and foreign threads");
    codex.line(R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"live","started_at":300}})");
    codex.line(R"({"type":"event_msg","payload":{"type":"turn_aborted","turn_id":"live","thread_id":"other"}})");
    check(codex.active && events.size() == 1, "Foreign abort ignored");
    codex.line(R"({"type":"event_msg","payload":{"type":"turn_aborted","turn_id":"live","thread_id":"desktop"}})");
    check(!codex.active && events.size() == 2 && events.back().phase == Abort, "Explicit stop preserved");
    events.clear();
    claude.line(
        R"({"type":"user","uuid":"u","sessionId":"thread","entrypoint":"claude-desktop","cwd":"D:/Demo","message":{"content":"sample"}})");
    claude.line(
        R"({"type":"assistant","uuid":"v","parentUuid":"u","sessionId":"thread","message":{"id":"m","content":[{"type":"text","text":"done"}],"usage":{"input_tokens":24,"output_tokens":5,"cache_read_input_tokens":8},"stop_reason":"end_turn"}})");
    check(events.size() == 2 && events.front().phase == Begin && events.back().phase == Done &&
              events.back().tokens == 37,
          "Claude live events");
    check(events.front().target.kind == nav::Kind::ClaudeCode && events.front().target.session == "thread" &&
              events.front().target.entry == "claude-desktop" && events.front().target.cwd == L"D:/Demo",
          "Claude metadata");
    check(nav::testClaude(), "Claude routing");
    S guid = "12345678-1234-1234-1234-123456789abc";
    const W unified = LR"(C:\Program Files\OpenAI.Codex\app\ChatGPT.exe)";
    check((fs::path(LR"(C:\Program Files\OpenAI.Codex)") / L"app/ChatGPT.exe").make_preferred().wstring() ==
              unified,
          "Normalize package path before process comparison");
    const W legacy = LR"(C:\Program Files\OpenAI.Codex\app\Codex.exe)";
    check(nav::codexCommand(unified, guid) ==
              L"\"" + unified + L"\" --single-argument codex://threads/" + wide(guid),
          "Unified ChatGPT protocol arguments");
    check(nav::codexCommand(legacy, guid) == L"\"" + legacy + L"\" codex://threads/" + wide(guid),
          "Legacy Codex protocol arguments");
    check(nav::codexCommand(unified, guid + " --new").empty() && nav::codexCommand(L"other.exe", guid).empty(),
          "Reject malformed navigation targets");
    check(nav::allowedUri(L"codex://threads/" + wide(guid)) &&
              nav::allowedUri(L"claude://code/continue?session=local_" + wide(guid)) &&
              !nav::allowedUri(L"codex://threads/" + wide(guid) + L"?new=1") &&
              !nav::allowedUri(L"claude://resume?session=" + wide(guid)) && !nav::uuid("bad"),
          "Deep link validation");
    check(nav::exactDocument(L"app://-/local/" + wide(guid), guid) &&
              !nav::exactDocument(L"app://-/local/other?next=" + wide(guid), guid) &&
              !nav::exactDocument(L"https://example.com/" + wide(guid), guid),
          "Exact document verification");
    nav::Target missing;
    check(!nav::sameWindow(missing) && nav::focusOriginal(missing) == nav::Result::Failed, "Stale window");
    for (auto r : {nav::Result::Requested, nav::Result::Focused, nav::Result::Confirmed}) {
        pets::Pet stub;
        pets::receive(stub, r, false);
        check(!stub.exitAt, "Working pet stays visible");
        stub.finished = ms();
        pets::receive(stub, r, false);
        check(!stub.exitAt, "Completion during navigation keeps new result");
        pets::receive(stub, r, true);
        check(stub.exitAt != 0, "Completed pet returns to tray");
    }
    pets::Pet failed;
    failed.finished = ms();
    pets::receive(failed, nav::Result::Failed, true);
    check(!failed.exitAt && !failed.notice.empty(), "Keep failed result for retry");
    pets::Pet disabled;
    disabled.finished = ms();
    disabled.e.target.kind = nav::Kind::Codex;
    pref.navigate = false;
    pets::activate(disabled);
    check(disabled.exitAt && !disabled.request, "Opt out preserves click to dismiss");
    pref.navigate = true;
    check(
        codexQuota(
            parse(
                R"({"rateLimits":{"primary":{"windowDurationMins":300,"usedPercent":40},"secondary":{"windowDurationMins":10080,"usedPercent":80}}})"))
                .period[1]
                .left == 20,
        "Codex quota");
    check(claudeQuota(parse(R"({"five_hour":{"utilization":47.1}})")).period[0].left == 52, "Claude quota");
    J asset = {{"name", "AIMonitor-win-x64.exe"}, {"size", 122}, {"digest", "sha256:" + S(64, '0')}};
    J current = {{"tag_name", "v0.4.2"}, {"assets", J::array({asset})}};
    check(updates::decode(current).tag.empty(), "Ignore current release");
    J future = {{"tag_name", "v0.4.3"}, {"assets", J::array({asset})}};
    check(updates::decode(future).tag == "v0.4.3", "Accept next Windows x64 release");
    future["assets"][0].erase("digest");
    check(updates::decode(future).tag.empty(), "Ignore release without checksum");
    demoData();
    ui::draw();
    saveFile(L"tasks.png", ui::screen.png());
    ui::dialog = 1;
    ui::draw();
    saveFile(L"settings.png", ui::screen.png());
    ui::dialog = 0;
    ui::history = true;
    pref.light = true;
    pref.lang = 1;
    ui::draw();
    saveFile(L"history.png", ui::screen.png());
    ui::dialog = 2;
    ui::draw();
    ui::dialog = 3;
    ui::draw();
    check(updates::hash("abc") == "sha256:ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
          "SHA256");
    Audio sequence;
    for (int i = Pickup1; i <= Pickup5; ++i)
        check(sequence.pickupCue() == i && res(201 + i).size == 44 + 3744 * 2, "Pickup tone and duration");
    check(sequence.pickupCue() == Pickup1, "Pickup tones cycle");
    for (int i = 0; i < SoundCount; i++)
        check(res(201 + i).size > 44, "PCM");
    loadArt();
    packs::restore({});
    manager::init();
    manager::render(1000, 700, 1);
    saveFile(L"packs.png", manager::screen.png());
    check(res(301).size > 10000, "Embedded creator kit");
    check(creator::summaryText(L"Cloud", 1, false).find(L"Computer") != W::npos &&
              creator::summaryText(L"Cloud", 1, false).find(L"Writing") == W::npos,
          "Selected prompt actions");
    check(creator::prompt(L"小雲", 2, true).find(L"小雲") != W::npos, "Chinese creator prompt");
    for (bool light : {true, false}) {
        pref.light = light;
        pref.lang = light ? 1 : 2;
        for (int i = 0; i < creator::tour::Count; i++) {
            auto item = creator::tour::tip(i);
            ComPtr<IDWriteTextFormat> font;
            verify(fonts->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                                           DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                           creator::tour::bodyFont, L"zh-TW", &font));
            ComPtr<IDWriteTextLayout> text;
            verify(fonts->CreateTextLayout(item.body.c_str(), UINT32(item.body.size()), font.Get(),
                                           346 - 2 * creator::tour::padding, 1000, &text));
            DWRITE_TEXT_METRICS metrics{};
            verify(text->GetMetrics(&metrics));
            check(metrics.height <= creator::tour::bodyHeight && !item.title.empty(),
                  "Walkthrough description fits");
        }
        auto parent = CreateWindowExW(WS_EX_LAYERED, L"STATIC", L"Center", WS_POPUP, 0, 0, 1000, 700, nullptr,
                                      nullptr, inst, nullptr);
        SetLayeredWindowAttributes(parent, 0, BYTE(ui::contrast ? 255 : pref.alpha * 255 / 100), LWA_ALPHA);
        auto dialog = CreateDialogParamW(inst, MAKEINTRESOURCEW(300), parent, creator::dialog, 0);
        check(dialog && GetDlgItem(dialog, 321) && IsDlgButtonChecked(dialog, 302), "Creator controls");
        check(GetDlgItem(dialog, 312) && !GetDlgItem(dialog, 313) && !GetDlgItem(dialog, 314) &&
                  !GetDlgItem(dialog, 315) && !GetDlgItem(dialog, 316),
              "Creator has advanced menu without legacy tools");
        check(IsDlgButtonChecked(dialog, light ? 322 : 323), "Creator language");
        auto &v = *creator::view(dialog);
        creator::layout(dialog, v);
        auto capture = [&](bool image, const wchar_t *extra = nullptr) {
            RECT bounds{};
            GetClientRect(dialog, &bounds);
            Surface shot;
            shot.resize(bounds.right, bounds.bottom);
            SendDlgItemMessageW(dialog, 320, EM_SETSEL, 0, 0);
            SendMessageW(dialog, WM_PRINTCLIENT, WPARAM(shot.dc), PRF_CLIENT);
            bool within = true;
            for (HWND child = GetWindow(dialog, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
                RECT r{};
                if (!(GetWindowLongPtrW(child, GWL_STYLE) & WS_VISIBLE))
                    continue;
                GetWindowRect(child, &r);
                MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT *>(&r), 2);
                within &= r.left >= 0 && r.top >= 0 && r.right <= bounds.right && r.bottom <= bounds.bottom;
                int saved = SaveDC(shot.dc);
                IntersectClipRect(shot.dc, r.left, r.top, r.right, r.bottom);
                SetViewportOrgEx(shot.dc, r.left, r.top, nullptr);
                SendMessageW(child, WM_PRINT, WPARAM(shot.dc), PRF_CLIENT | PRF_NONCLIENT | PRF_ERASEBKGND);
                RestoreDC(shot.dc, saved);
            }
            check(within, "Creator controls inside client area");
            BYTE alpha = 0;
            DWORD flags = 0;
            check(GetLayeredWindowAttributes(parent, nullptr, &alpha, &flags) &&
                      alpha == (ui::contrast ? 255 : pref.alpha * 255 / 100),
                  "Creator opacity");
            for (int i = 0; i < shot.w * shot.h; i++)
                shot.bits[i] |= 0xff000000;
            check(saveFile(extra   ? extra
                           : image ? (light ? L"reference-light.png" : L"reference-dark.png")
                           : light ? L"creator-light.png"
                                   : L"creator-dark.png",
                           shot.png()),
                  "Creator preview");
        };
        capture(false);
        auto click = [&](int id) { SendDlgItemMessageW(dialog, id, BM_CLICK, 0, 0); };
        {
            creator::Layout g(1000, 700);
            creator::tour::State motion{creator::tour::Text, {650.f, 32.f}, 100};
            auto a = creator::tour::cursorAt(motion, g, 100), b = creator::tour::cursorAt(motion, g, 330),
                 c = creator::tour::cursorAt(motion, g, 560);
            check(a.x > b.x && b.x > c.x && c.y > g.tabs && c.y < g.tabs + 38,
                  "Tour cursor moves and lands on tab");
        }
        auto original = creator::compose(dialog);
        auto expanded = [&] { return (GetWindowLongPtrW(GetDlgItem(dialog, 321), GWL_STYLE) & WS_VISIBLE) != 0; };
        check(!expanded(), "Creator starts with token breakdown");
        click(348);
        check(v.guide.index == 0 && !IsWindowEnabled(GetDlgItem(dialog, 350)), "Tour opens on text");
        SendMessageW(dialog, WM_COMMAND, 311, 0);
        SendMessageW(dialog, WM_COMMAND, 342, 0);
        check(v.plan == 1 && !v.copied && v.guide.index == 0, "Block real creator actions during tour");
        constexpr creator::tour::Step order[] = {creator::tour::Text,   creator::tour::Brief, creator::tour::Image,
                                                 creator::tour::Load,   creator::tour::Notes, creator::tour::Style,
                                                 creator::tour::Plan,   creator::tour::Usage, creator::tour::Draft,
                                                 creator::tour::Manual, creator::tour::Result};
        static_assert(size(order) == creator::tour::Count);
        for (int i = 0; i < creator::tour::Count; i++) {
            check(v.guide.index == order[i], "Shared steps follow image style");
            if (i == creator::tour::Image || i == creator::tour::Plan) {
                click(350);
                check(v.guide.index == order[i - 1] && v.photoPage() == (i == creator::tour::Plan),
                      "Previous across sections");
                click(351);
            }
            check(v.guide.index == i && v.photoPage() == (i >= creator::tour::Image), "Walkthrough order");
            v.guide.start = 0;
            if (i == creator::tour::Brief)
                capture(false, light ? L"tour-light.png" : L"tour-dark.png");
            if (i == creator::tour::Plan && !light)
                capture(true, L"tour-plan.png");
            if (i == creator::tour::Usage && !light)
                capture(false, L"tour-usage.png");
            if (i == creator::tour::Load && !light)
                capture(true, L"tour-image.png");
            if (i + 1 < creator::tour::Count)
                click(351);
        }
        check(!IsWindowEnabled(GetDlgItem(dialog, 351)), "No step after last");
        click(350);
        check(v.guide.index == creator::tour::Count - 2, "Previous step");
        click(352);
        check(!v.guide.active() && creator::compose(dialog) == original, "Close guide restores text");
        click(347);
        click(348);
        SendMessageW(dialog, WM_COMMAND, IDCANCEL, 0);
        check(expanded() && v.detail == 1 && GetWindowTextLengthW(GetDlgItem(dialog, 321)) > 2000,
              "Show full prompt");
        click(347);
        check(!expanded() && creator::compose(dialog) == original, "Collapse without losing draft");
        check(v.plan == 1 && v.count == 16 && v.estimated > 2000, "Standard plan defaults");
        click(340);
        check(v.count == 4, "Light plan");
        click(342);
        check(v.count == 37 && creator::compose(dialog, true).find(L"meeting.6, builtin") != W::npos, "Full plan");
        click(341);
        click(331);
        if (!light)
            capture(true, L"image-empty.png");
        check(v.imageMode && !IsWindowEnabled(GetDlgItem(dialog, 335)) &&
                  GetWindowTextLengthW(GetDlgItem(dialog, 320)) == 0,
              "Separate image draft");
        Surface sample;
        sample.begin(240, 240);
        packs::loadDefaults();
        packs::defaults[0]->paint("idle", 0, 120, 230, 220, false, false);
        sample.finish();
        v.photo = creator::reference::decode(sample.png());
        creator::reference::Payload payload(creator::reference::encode(v.photo));
        auto restored = creator::reference::readPng(payload.mem);
        check(restored.pixels.size() == v.photo.pixels.size() &&
                  equal(restored.pixels.begin(), restored.pixels.end(), v.photo.pixels.begin(),
                        [](DWORD a, DWORD b) { return (a >> 24) == (b >> 24); }),
              "Clipboard PNG alpha round trip");
        check(restored.w == 240 && restored.h == 240 &&
                  creator::reference::dib(v.photo).size() == 40 + 240 * 240 * 4,
              "Clipboard image formats");
        for (int id : {334, 335})
            EnableWindow(GetDlgItem(dialog, id), TRUE);
        SetDlgItemTextW(dialog, 320, light ? L"Keep the tiny cloud curls." : L"請保留頭上的雲朵捲毛。");
        for (int i : {2, 3, 1, 0}) {
            click(336 + i);
            auto content = creator::compose(dialog, true);
            check(content.find(creator::referenceIdea(i, !light, true)) != W::npos &&
                      content.find(L"manifest-v1.schema.json") != W::npos,
                  "Image style and specs");
        }
        {
            namespace cj = creator::jobs;
            auto oldStorage = storage;
            storage = fs::absolute(L"creator-fixture");
            auto ticket = cj::prepare(0, 1, v.mask, !light, creator::compose(dialog, true), &v.photo);
            auto brief = cj::brief(ticket, !light);
            auto pathHint = creator::reportPath(!light);
            check(brief.find(pathHint) != W::npos &&
                      readFile(ticket.dir() / L"request.md").find(utf(pathHint)) != S::npos,
                  "File path requested in both prompts");
            check(brief.starts_with(ticket.tag()) && brief.find(L"reference.png") != W::npos &&
                      brief.find_first_of(L"\r\n") == W::npos && fs::exists(ticket.dir() / L"reference.png") &&
                      fs::exists(ticket.dir() / L"actions.json") &&
                      fs::exists(ticket.dir() / L"Luma" / L"character" / L"identity.json") &&
                      readFile(ticket.dir() / L"request.md").find("manifest-v1.schema.json") != S::npos,
                  "Draft workspace and image");
            check(creator::draft::blank(L"\n") && !creator::draft::blank(L"draft") &&
                      !creator::draft::blank(L" ") && !creator::draft::activate(0, dialog),
                  "Draft fails closed");
            TaskRow one{}, other{};
            one.prompt = brief;
            one.used.total = 333;
            one.child.total = 10;
            one.known = true;
            other = one;
            other.prompt = L"unrelated";
            one.session = "s";
            one.began = ticket.created + 1;
            one.end = one.began + 10;
            one.id = "root";
            other = one;
            other.prompt = L"follow up";
            other.id = "follow";
            other.began += 12;
            other.end += 12;
            other.failed = true;
            auto outside = other;
            outside.session = "other";
            auto after = other;
            after.began += 30;
            after.id = "later";
            ticket.cutoff = other.began + 1;
            check(cj::reconcile(ticket, {one, other, outside, after}, 0) && ticket.total == 686 &&
                      ticket.failedCost == 343 && ticket.failures == 1 && ticket.turns == 2,
                  "Multi-turn session and cutoff");
            one.used.total = 120;
            check(cj::reconcile(ticket, {one, other}, 0) && ticket.total == 473, "Correct totals downwards");
            auto later = other;
            later.prompt = L"[AIMonitor-1234567890abcdef] new";
            later.failed = false;
            check(cj::reconcile(ticket, {one, later, after}, 0) && ticket.total == 130 && ticket.failures == 0,
                  "Stop at next ticket");
            auto manual = ticket;
            manual.anchor.clear();
            manual.who = -1;
            manual.cutoff = 0;
            manual.created -= 172800;
            manual.closed = false;
            one.end = 0;
            one.waiting = true;
            check(cj::reconcile(manual, {one}, 1) && manual.who == 1 && manual.waiting && manual.live,
                  "Manual tracking beyond 24 hours");
            manual.cancelled = true;
            check(!cj::reconcile(manual, {one, other}, 1), "Cancelled remains frozen");
            check(!creator::draft::newRoute(0, L"app://-/local/123") &&
                      !creator::draft::newRoute(1, L"https://claude.ai/epitaxy/local_123") &&
                      creator::draft::newRoute(0, L"app://-/index.html"),
                  "Reject existing routes");
            check(logs::promptExcerpt("# Files mentioned by the user:\n" + S(400, 'a') + "\n## My request:\n" +
                                      utf(brief))
                      .starts_with(ticket.tag()),
                  "Tag after long file preface");
            logs::Tasks parsed;
            logs::Reader replay;
            replay.tasks = &parsed;
            replay.line(R"({"type":"session_meta","payload":{"id":"thread","originator":"Codex Desktop"}})");
            replay.line(
                R"({"timestamp":"2026-12-16T11:01:00Z","type":"event_msg","payload":{"type":"turn_started","turn_id":"bad"}})");
            replay.line(
                R"({"type":"event_msg","payload":{"type":"user_message","message":"[AIMonitor-0123456789abcdef] make"}})");
            replay.line(
                R"({"type":"token_usage_record","payload":{"turn_id":"bad","turn_token_usage":{"input_tokens":40,"output_tokens":20}}})");
            replay.line(
                R"({"timestamp":"2026-12-16T11:01:01Z","type":"event_msg","payload":{"type":"task_complete","turn_id":"bad","status":"failed"}})");
            auto &bad = parsed.at("bad");
            check(bad.failed && bad.used.total == 60 && bad.end && bad.session == "thread",
                  "Codex failure retains its cost");
            logs::Tasks parents;
            parents["one"] = one;
            parents["other"] = other;
            logs::Billing child;
            child.session = "s";
            child.tool = "x";
            child.messages["duplicate"].total = 50;
            child.messages["unique"].total = 320;
            logs::mergeChildren(parents, {{"t:x", "one"}}, {&child, &child}, {"duplicate"});
            check(parents["one"].child.total == 330 && parents["other"].child.total == 10,
                  "Claude child owner and usage deduplication");
            check(!creator::draft::Guard::cancel(RIM_TYPEMOUSE, 0) &&
                      creator::draft::Guard::cancel(RIM_TYPEMOUSE, RI_MOUSE_LEFT_BUTTON_DOWN) &&
                      creator::draft::Guard::cancel(RIM_TYPEMOUSE, RI_MOUSE_WHEEL) &&
                      creator::draft::Guard::cancel(RIM_TYPEKEYBOARD, 0),
                  "Motion allowed, clicks and typing interrupt handoff");
            auto codex = cj::benchmarks[0].breakdown(37, true), claude = cj::benchmarks[1].breakdown(37, true);
            check(codex.input == 863998 && codex.output == 9530 && claude.input == 2063039 &&
                      claude.output == 54626,
                  "Full image input and output include linked usage");
            for (auto &model : cj::benchmarks) {
                bool balanced = true;
                for (int count = 1; count <= 37; count++) {
                    auto usage = model.breakdown(count, false);
                    balanced &=
                        usage.input > 0 && usage.output > 0 && usage.total == model.project(count) &&
                        usage.input + usage.output == usage.total &&
                        abs(double(usage.output) - double(usage.total) * model.output / model.tokens) <= 50.;
                }
                check(balanced, "Projected input and output match plan total");
            }
            auto before = cj::history(0, 1, v.mask, true);
            check(cj::measured(2, 511, true) && !cj::measured(2, 511, false) && !cj::measured(1, 511, true) &&
                      !cj::measured(3, 511, true) && !cj::measured(2, 510, true),
                  "Only full image jobs use measured reference");
            check(cj::benchmarks[0].tokens == 873528 && cj::benchmarks[1].tokens == 2117665 &&
                      cj::history(0, 2, 511, true).empty() && cj::history(1, 2, 511, true).empty(),
                  "Model references separate from history");
            check(cj::benchmarks[0].project(4) == 289000 && cj::benchmarks[1].project(16) == 1216000 &&
                      cj::benchmarks[0].project(1) < cj::benchmarks[0].project(2),
                  "Pose estimates including custom");
            for (int i = 0; i < 3; i++) {
                ticket.total = 300 + i;
                ticket.poses = 5;
                cj::list.push_back(ticket);
                if (i == 0)
                    check(cj::history(0, 1, v.mask, true) == L"300 (1)", "Single local sample");
                if (i == 1)
                    check(cj::history(0, 1, v.mask, true) == L"300–301 (2)", "Two local samples");
            }
            check(cj::history(0, 1, v.mask, true) != before && cj::history(1, 1, v.mask, true) == before,
                  "Separate provider history");
            cj::list.clear();
            check(cj::stamp(ticket) == 0 && saveFile(ticket.output(), "bad") && cj::stamp(ticket) != 0,
                  "Creation output discovery");
            bool invalid = false;
            try {
                cj::validate(ticket.output());
            } catch (...) {
                invalid = true;
            }
            check(invalid, "Reject malformed creation");
            storage = oldStorage;
        }
        click(342);
        capture(true);
        auto imagePrompt = creator::compose(dialog, true);
        click(348);
        check(!v.photoPage() && v.imageMode, "Tour starts in text and preserves photo");
        SendMessageW(dialog, WM_COMMAND, IDOK, 0);
        check(v.guide.index == 1, "Enter advances without writing a draft");
        click(352);
        check(v.photoPage() && v.photo.w && creator::compose(dialog, true) == imagePrompt, "Image mode restored");
        HWND bulb = GetDlgItem(dialog, 348);
        auto bulbPixels = [&] {
            RECT r{};
            GetClientRect(bulb, &r);
            Surface shot;
            shot.resize(r.right, r.bottom);
            SendMessageW(bulb, WM_PRINTCLIENT, WPARAM(shot.dc), PRF_CLIENT);
            GdiFlush();
            return vector<DWORD>(shot.bits, shot.bits + shot.w * shot.h);
        };
        auto rest = bulbPixels();
        SendMessageW(bulb, WM_MOUSEMOVE, 0, MAKELPARAM(10, 10));
        check(GetPropW(bulb, L"Hot") && rest != bulbPixels(), "Guide bulb lights on hover");
        capture(true, light ? L"hover-light.png" : L"hover-dark.png");
        SendMessageW(bulb, WM_MOUSELEAVE, 0, 0);
        check(!GetPropW(bulb, L"Hot") && rest == bulbPixels(), "Guide bulb restores on leave");
        click(341);
        click(330);
        check(creator::compose(dialog) == original, "Text draft restored");
        click(331);
        check(v.photo.w && GetWindowTextLengthW(GetDlgItem(dialog, 320)) > 0, "Reference restored");
        click(334);
        check(!v.photo.w && !IsWindowEnabled(GetDlgItem(dialog, 335)), "Remove reference");
        click(330);
        click(343);
        SetDlgItemTextW(dialog, 320, L"Test Pet");
        SendDlgItemMessageW(dialog, 305, BM_CLICK, 0, 0);
        SendDlgItemMessageW(dialog, light ? 323 : 322, BM_CLICK, 0, 0);
        wchar_t text[4096]{};
        GetDlgItemTextW(dialog, 321, text, 4096);
        check(W(text).find(L"Test Pet") != W::npos && W(text).find(light ? L"大掃除" : L"Sweeping") != W::npos,
              "Creator live preview");
        auto full = creator::compose(dialog, true);
        check(!GetDlgItem(dialog, 324) && W(text).find(L"schema.json") == W::npos &&
                  W(text) == creator::compose(dialog),
              "Readable preview only");
        check(full.find(L"work.sweep") != W::npos && full.find(L"manifest-v1.schema.json") != W::npos &&
                  full.find(L"Luma/manifest.json") != W::npos,
              "Full prompt reference");
        check(creator::kitJson(0).find(L"Luma/manifest.json") == W::npos &&
                  creator::kitJson(0).find(L"identity.json") != W::npos,
              "Idle only prompt");
        check(creator::kitJson(16).find(L"lift1.png") != W::npos &&
                  creator::kitJson(16).find(L"work0.png") == W::npos,
              "Filtered example");
        check(saveFile(light ? L"example-zh.txt" : L"example-en.txt", utf(full)),
              "Write reference prompt fixture");
        for (auto [width, height] : {pair{920, 640}, pair{704, 516}, pair{1200, 720}, pair{960, 910}}) {
            SetWindowPos(parent, nullptr, 0, 0, width, height, SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER);
            creator::layout(dialog, v);
            auto slot = [&](int id) {
                RECT r{};
                GetWindowRect(GetDlgItem(dialog, id), &r);
                return r;
            };
            auto tabs = slot(330), preview = slot(321), poses = slot(302);
            auto help = slot(348), exitButton = slot(317);
            check(abs((help.right - help.left) - (help.bottom - help.top)) <= 1 && help.top == exitButton.top &&
                      help.bottom == exitButton.bottom && help.right < exitButton.left,
                  "Square guide left of return button");
            check(slot(320).right - slot(320).left > preview.right - preview.left &&
                      slot(320).right < preview.left && preview.bottom < slot(347).top &&
                      slot(347).bottom < slot(344).top,
                  "Creator prioritizes editor");
            click(331);
            creator::Layout guideLayout(width / v.scale, height / v.scale);
            check(abs(guideLayout.editor(true).bottom - guideLayout.edit - guideLayout.preview) < .01f,
                  "Image notes and preview share baseline");
            bool clear = true;
            for (int i = 0; i < creator::tour::Count; i++) {
                auto scene = creator::tour::scene(guideLayout, i);
                auto a = scene.focus, b = scene.card;
                clear &= (a.right + 5 < b.left || b.right + 5 < a.left) && b.left >= 0 &&
                         b.right <= width / v.scale && b.top > 0 && b.bottom < height / v.scale &&
                         scene.pointer.x > a.left && scene.pointer.x < a.right && scene.pointer.y > a.top &&
                         scene.pointer.y < a.bottom;
            }
            check(clear, "Tour card clears highlighted region and pointer");
            click(348);
            creator::layout(dialog, v);
            check(!(GetWindowLongPtrW(GetDlgItem(dialog, 320), GWL_STYLE) & WS_VISIBLE) &&
                      !(GetWindowLongPtrW(GetDlgItem(dialog, 344), GWL_STYLE) & WS_VISIBLE) &&
                      (GetWindowLongPtrW(GetDlgItem(dialog, 351), GWL_STYLE) & WS_VISIBLE),
                  "Resize leaves only guide interactive");
            click(352);
            auto aligned = [&](int top, int bottom) {
                auto a = slot(top), b = slot(bottom);
                return a.left == b.left && a.right == b.right;
            };
            check(aligned(344, 311) && aligned(345, 335), "Copy buttons align with provider columns");
            auto nextTabs = slot(330), nextPreview = slot(321), nextPoses = slot(302);
            check(EqualRect(&tabs, &nextTabs) && EqualRect(&preview, &nextPreview) &&
                      EqualRect(&poses, &nextPoses) && slot(320).bottom < slot(336).top &&
                      slot(336).bottom < nextPoses.top,
                  "Creator modes share bounds and guide height");
            click(330);
            check(slot(344).left == slot(311).left && slot(345).right == slot(311).right,
                  "Text copy spans both providers");
            RECT client{};
            GetClientRect(dialog, &client);
            bool ok = client.right == width && client.bottom == height;
            for (HWND child = GetWindow(dialog, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
                RECT r{};
                if (!(GetWindowLongPtrW(child, GWL_STYLE) & WS_VISIBLE))
                    continue;
                GetWindowRect(child, &r);
                MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT *>(&r), 2);
                ok &= r.left >= 0 && r.top >= 0 && r.right <= width && r.bottom <= height;
            }
            RECT back{};
            GetWindowRect(GetDlgItem(dialog, 317), &back);
            MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT *>(&back), 2);
            float z = manager::centerZoom(width, height, GetDpiForWindow(parent) / 96.f);
            check(v.scale == z && abs(back.left - (width - 316 * z)) < 1 && abs(back.top - 14 * z) < 1 &&
                      abs(back.right - (width - 174 * z)) < 1 && abs(back.bottom - 50 * z) < 1,
                  "Creator return matches center button bounds");
            check(ok && creator::compose(dialog, true) == full, "Creator resize preserves draft and layout");
        }
        DestroyWindow(parent);
    }
    pref.lang = 2;
    pref.light = false;
    ui::theme();
    manager::init();
    manager::render(1000, 700, 1);
    saveFile(L"packs-zh.png", manager::screen.png());
    manager::selected.reset();
    ui::dialog = 1;
    for (auto &a : packs::defaults) {
        creator::Project sheet;
        sheet.useArt(a);
        check(sheet.sheet(true).starts_with("\x89PNG") && sheet.art == a, "Details render built-in contact sheet");
        check(a->jobs.size() == 7, "Seven work timelines");
        check(&a->resolve("stretch") == &a->resolve("wave"), "Future stretch fallback");
        check(&a->resolve("work.future") == &a->resolve("typing"), "Future job fallback");
        check(a->resolve("work.water").duration == 2900, "Water cycle");
        check(a->resolve("work.write").at(1760).src.left == 836, "Writing frame boundary");
    }
    // A single transparent image must support every lifecycle state without a provider-specific sprite.
    {
        auto resource = res(101);
        packs::Files files = {{"sprites/pet.png", S((char *)resource.data, resource.size)}};
        files["manifest.json"] =
            R"({"schemaVersion":1,"id":"test.pet","name":"Test","version":"1.0.0","role":"codex","actions":{"idle":{"frames":[{"file":"sprites/pet.png","rect":[0,0,411,410]}]}}})";
        auto a = packs::decode(files, 0);
        for (S key : {"carried", "work.unknown", "success", "worried", "reminder.2", "wait", "fail", "party.3",
                      "meeting.6"})
            check(&a->resolve(key) == &a->resolve("idle"), "Idle-only fallback");
        check(a->supports(0) && !a->supports(1), "Provider compatibility");
        auto scratch = fs::current_path() / (L"test-" + to_wstring(ms()));
        packs::restore(scratch);
        auto next = packs::library;
        next.add(files, a);
        next.use(a->id, 0);
        packs::commit(next);
        auto output = scratch / L"export.aimon-pet";
        check(saveFile(output, packs::zip(files)) && packs::collect(output) == files, "Round trip ZIP");
        packs::active[0].reset();
        packs::restore(scratch);
        check(packs::active[0] && packs::active[0]->id == "test.pet" && packs::active[1] == packs::defaults[1],
              "Pack restored after restart");
        auto snapshot = packs::installed[0];
        check(saveFile(scratch / L"Packs" / wide(snapshot) / L"manifest.json", "{}"), "Corrupt test snapshot");
        packs::restore(scratch);
        check(packs::active[0] == packs::defaults[0] && !packs::error[0].empty(), "Corruption restores built-in");
        auto changed = packs::library;
        changed.entries.at("test.pet").favorite = true;
        packs::commit(changed);
        check(str(loadJson(scratch / L"PackSettings.json"), "codex") == snapshot, "Retain damaged selection");
        manager::importFile(output, false);
        check(packs::installed[0] == snapshot && fs::exists(scratch / L"Quarantine") &&
                  packs::collect(scratch / L"Packs" / wide(snapshot)) == files,
              "Reimport repairs matching snapshot");
        packs::commit(packs::library);
        check(saveFile(scratch / L"PackSettings.json", "{"), "Damage settings");
        packs::restore(scratch);
        check(packs::installed[0] == snapshot && !packs::warning.empty(), "Recover backup index");
        manager::init();
        manager::change(manager::Reload);
        check(manager::selected && manager::selected->id == "test.pet" &&
                  manager::selected->textures.begin()->second.bitmap.Get(),
              "Reload uploads background textures");
        auto repetitive = files;
        repetitive["README.md"] = S(400000, 'A');
        auto zipped = packs::zip(repetitive);
        check(packs::collect({}, &zipped) == repetitive, "Highly compressible export round trip");
        check(saveFile(scratch / L"PackSettings.json", J{{"codex", snapshot}, {"claude", ""}}.dump()),
              "Write v0.4.0 settings");
        packs::restore(scratch);
        check(packs::active[0]->id == "test.pet", "Upgrade previous selection");
        manager::init();
        manager::change(manager::Candidate0);
        manager::change(manager::Mode0);
        manager::change(manager::Mode1);
        auto original = packs::forTask(0);
        check(original->id == "test.pet" && packs::forTask(1) == packs::defaults[1],
              "Empty pool falls back independently");
        auto updated = files;
        auto m = J::parse(files.at("manifest.json"));
        m["version"] = "1.1.0";
        m["name"] = "Updated";
        auto &idle = m["actions"]["idle"];
        idle["displayName"] = {{"en", "Rest"}, {"zh-TW", "休息"}};
        idle["anchors"] = {{"toolTip", {0.25, 0.75}}};
        idle["particles"] =
            J::parse(R"([{"type":"heart","anchor":"toolTip"},{"type":"dust","anchor":"missing"}])");
        updated["manifest.json"] = m.dump();
        auto update = scratch / L"update.aimon-pet";
        check(saveFile(update, packs::zip(updated)), "Build upgrade");
        manager::importFile(update, false, true);
        auto &pose = packs::active[0]->resolve("idle");
        check(pose.emitters.size() == 1 && pose.emitters.at(0).at.x == .25f && pose.chinese == L"休息",
              "Named action and particle anchor");
        check(original->ver == "1.0.0" && packs::forTask(0)->ver == "1.1.0", "Upgrade pins existing pets");
        packs::restore(scratch);
        check(packs::library.shuffle[0] && packs::library.entries.at("test.pet").favorite &&
                  packs::forTask(0)->ver == "1.1.0",
              "Persist favorites and modes");
        auto old = packs::library;
        old.rollback("test.pet", 1);
        packs::commit(old);
        check(packs::active[0]->ver == "1.0.0" && packs::library.entries.at("test.pet").versions.size() == 2,
              "Reversible rollback");
        auto broken = packs::installed[0];
        check(saveFile(scratch / L"Packs" / wide(broken) / L"manifest.json", "{}"), "Corrupt active edition");
        packs::restore(scratch);
        check(packs::active[0]->ver == "1.1.0" && packs::active[0]->id == "test.pet",
              "Recover last valid edition");
        check(packs::library.config().at("codex") == broken &&
                  packs::library.entries.at("test.pet").effective().ver == "1.1.0",
              "Fallback preserves preferred version");
        manager::importFile(output, false);
        check(packs::installed[0] == broken, "Repair restores preferred version");
        auto again = packs::library;
        again.rollback("test.pet", 1);
        packs::commit(again);
        auto working = packs::active[0];
        auto dir = scratch / L"Packs" / wide(packs::installed[0]);
        auto erase = packs::library;
        erase.remove("test.pet");
        packs::commit(erase);
        check(fs::is_directory(dir) && working->ver == "1.1.0" && packs::forTask(0) == packs::defaults[0],
              "Delayed cleanup");
        check(!field(loadJson(scratch / L"PackSettings.json"), "pending").empty(), "Persist deferred removal");
        working.reset();
        manager::selected.reset();
        packs::restore(scratch);
        check(!fs::exists(dir), "Retire unused snapshot");
        bool failed = false;
        try {
            erase.remove("builtin.moku");
        } catch (...) {
            failed = true;
        }
        check(failed, "Built-in removal rejected");
        auto large = packs::library.config();
        for (int i = 0; i < 100; i++) {
            auto hash = updates::hash(to_string(i)).substr(7);
            J item = {{"id", "lazy." + to_string(i)}, {"keys", J::array({hash})}};
            item["meta"][hash] = {{"name", "Lazy"}, {"version", "1.0.0"}};
            large["items"].push_back(item);
        }
        check(saveFile(scratch / L"PackSettings.json", large.dump()), "Create 100-entry index");
        packs::restore(scratch);
        check(packs::library.entries.size() == 102 && !packs::library.entries.at("lazy.99").broken(),
              "Lazy restore without reading unselected packs");
        try {
            packs::library.current("lazy.99");
        } catch (...) {
        }
        check(packs::library.entries.at("lazy.99").broken(), "Validate when selected");
        packs::restore({});
    }
    Surface sheet;
    sheet.begin(7 * 150, 600);
    for (int row = 0; row < 4; row++)
        for (int j = 0; j < 7; j++) {
            // Use the v0.3.3 contact sheet order for pixel comparisons.
            auto &art = *packs::defaults[row % 2];
            auto key = array<S, 7>{"original", "desktop", "machine", "sweep", "write", "water", "bake"}[j];
            auto it = find(art.jobs.begin(), art.jobs.end(), "work." + key);
            check(it != art.jobs.end(), "Built-in work action");
            art.job(int(it - art.jobs.begin()), 2100, 75.f + j * 150, 148.f + row * 150, 138, row > 1, row > 1);
        }
    sheet.finish();
    saveFile(L"sprites.png", sheet.png());
    auto &liftAction = packs::defaults[0]->resolve("carried");
    auto &carried = *liftAction.at(0).image;
    check(carried.w == 1536 && carried.h == 1024 && carried.bitmap, "Pickup sprite sheet");
    check(liftAction.at(0).src.left == 512 && liftAction.at(180).src.left == 0 &&
              liftAction.at(470).src.left == 1024 && liftAction.at(1500).src.left == 512,
          "Alternate little kicks and rest");
    pets::Lift lift;
    POINT start{400, 500};
    lift.pick(1000, start);
    POINT grip = lift.follow(start, {510, 410}, 110, 0, 1.5f);
    check(grip.x == 510 && grip.y == 410 + 143, "Grip tracks pointer at 150% DPI");
    lift.swing(1032, 480, 1.f);
    check(lift.angle > 0 && lift.angle <= 21, "Feet trail rightward pull");
    lift.swing(1064, 100, 1.f);
    check(lift.angle < 0 && lift.angle >= -21, "Reverse drag caps swing");
    for (LL t = 1096; t < 3064; t += 32)
        lift.swing(t, 100, 1.f);
    check(abs(lift.angle) < .02f, "Swing settles at rest");
    lift.release(3100);
    check(!lift.held && lift.squash(3260) > 0 && lift.squash(3390) < 0 && !lift.landing(3500) &&
              !lift.squash(3500),
          "Landing compresses then recovers");
    activity({0, Begin, "a", {}, "session"});
    auto p = pets::findId("a");
    activity({0, Abort, "a", {}, "copied-session"});
    check(!p->finished && !p->card, "Foreign stop cannot create a result card");
    int job = p->job;
    activity({0, Guide, "a"});
    check(p->guide && p->job == job, "Steering");
    auto prior = p->art;
    packs::active[0] = packs::defaults[1];
    activity({0, Begin, "b", "a"});
    check(p->art == prior && pets::findId("b")->art == prior, "Active pet and child retain original pack");
    check(pets::findId("b")->mini, "Mini");
    activity({0, Done, "b", "a", {}, {}, 120});
    activity({0, Done, "a", {}, {}, L"Demo · 測試完成，圖像與音效已載入。", 6520, 5018});
    check(p->child == 120 && p->finished, "Complete");
    pets::result(*p);
    saveFile(L"result.png", p->note.png());
    activity({0, Begin, "c", {}, "session"});
    check(pets::findId("c") == p && !p->finished && p->job == job && p->art == prior, "Reuse");
    packs::active[0] = prior;
    pref.limit = 1;
    activity({1, Begin, "other"});
    activity({1, Done, "other"});
    pets::findId("other")->finished -= 10;
    activity({0, Done, "c"});
    check(!pets::findId("other") && pets::findId("c"), "Idle limit");
    for (int n : {1, 10, 30}) {
        vector<unique_ptr<pets::Pet>> group;
        for (int j = 0; j < n; j++) {
            auto &v = *group.emplace_back(make_unique<pets::Pet>());
            v.e.who = j % 2;
            v.art = packs::active[v.e.who];
            v.born = ms() - 10000;
            v.at = {500, 600};
        }
        for (auto &v : group)
            pets::frame(*v, ms());
        LL start = ms();
        int frames = 0;
        do {
            for (auto &v : group)
                pets::frame(*v, ms());
            frames++;
        } while (ms() - start < 600);
        report << n << " companions offscreen ms/frame " << double(ms() - start) / frames << endl;
    }
    report << "PASS" << endl;
    return 0;
}
