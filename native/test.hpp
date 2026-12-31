#pragma once
#include "pins_claude_test.hpp"
#include "pins_codex_test.hpp"
#include "pins_usage_test.hpp"
#include "test_pins.hpp"
#include "glass_preview.hpp"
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
// Offline fixtures from docs/research/claude-five-hour-missing.md. The merge
// step has an explicit clock and never queries an account or writes history.
void testClaudeQuota(auto &check) {
    const auto a = claudeQuota(parse(
        R"({"five_hour":{"utilization":47.1,"resets_at":"2026-12-19T18:00:00.000000+00:00"},"seven_day":{"utilization":40.0,"resets_at":"2026-12-23T09:00:00.000000+00:00"}})"));
    const auto b = claudeQuota(parse(R"({"five_hour":{"utilization":0.0,"resets_at":null},"seven_day":{"utilization":40.0,"resets_at":"2026-12-23T09:00:00.000000+00:00"}})"));
    const auto c = claudeQuota(parse(R"({"five_hour":null,"seven_day":{"utilization":40.0,"resets_at":"2026-12-23T09:00:00.000000+00:00"}})"));
    const auto d = claudeQuota(parse(R"({"seven_day":{"utilization":40.0,"resets_at":"2026-12-23T09:00:00.000000+00:00"}})"));
    const auto e = claudeQuota(parse(R"({"five_hour":{"utilization":null,"resets_at":"2026-12-19T18:00:00+00:00"},"seven_day":{"utilization":40.0,"resets_at":"2026-12-23T09:00:00+00:00"}})"));
    const auto f = claudeQuota(parse(R"({"five_hour":{"utilization":100.0,"resets_at":"2026-12-19T18:00:00+00:00"},"seven_day":{"utilization":40.0,"resets_at":"2026-12-23T09:00:00+00:00"}})"));
    auto missing = [](const Quota &q) {
        return !q.error && q.period[0].left == -1 && q.period[0].state == LimitState::NotReported &&
               q.period[1].left == 60 && q.period[1].state == LimitState::Value;
    };
    check(!a.error && a.period[0].left == 52 && a.period[1].left == 60 && a.period[0].reset > 0 &&
              a.period[1].reset > 0 && a.period[0].state == LimitState::Value &&
              a.period[0].source == LimitSource::Api && a.period[0].at == a.at,
          "Claude 01 both periods with reset times");
    check(!b.error && b.period[0].left == 100 && !b.period[0].reset && b.period[0].state == LimitState::Idle,
          "Claude 02 idle before first use");
    auto resetShapes = claudeQuota(parse(R"({"five_hour":{"utilization":0,"resets_at":"2026-12-19T18:00:00+00:00"},"seven_day":{"utilization":0,"resets_at":""}})"));
    check(resetShapes.period[0].left == 100 && resetShapes.period[0].state == LimitState::Value &&
              resetShapes.period[1].left == 100 && resetShapes.period[1].state == LimitState::Idle,
          "Claude 02 zero with a reset stays active and empty weekly reset is idle");
    check(missing(c) && missing(d) && c.period[0].reset == d.period[0].reset &&
              c.period[1].reset == d.period[1].reset,
          "Claude 03 null and omitted periods agree");
    check(missing(e) && !e.period[0].reset &&
              missing(claudeQuota(parse(R"({"five_hour":{},"seven_day":{"utilization":40}})"))),
          "Claude 04 missing utilization even with a reset");
    check(!f.error && f.period[0].left == 0 && f.period[0].reset > 0 && f.period[0].state == LimitState::Value,
          "Claude 05 exhausted quota is still a value");
    auto numeric = [](J u) {
        return claudeQuota(J{{"five_hour", {{"utilization", u}}}, {"seven_day", {{"utilization", 40}}}});
    };
    check(numeric(100.4).period[0].left == 0 && numeric(-3).period[0].left == 100 && missing(numeric("47")) &&
              missing(numeric(true)), "Claude 06 clamp numbers and reject strings and booleans");
    for (auto body : {"{}", "null", "{broken"}) {
        auto bad = claudeQuota(parse(body));
        check(bad.error == 1 && bad.period[0].state == LimitState::Unknown && bad.period[0].left == -1 &&
                  bad.period[1].state == LimitState::Unknown && bad.period[1].left == -1,
              "Claude 07 invalid payload has no usable periods");
    }
    auto shortOnly = claudeQuota(parse(R"({"five_hour":{"utilization":30}})"));
    check(!shortOnly.error && shortOnly.period[1].state == LimitState::NotReported &&
              shortOnly.period[1].left == -1 && tide::gauge(shortOnly) == tide::Gauge{-1,70},
          "Claude 08 tray uses five-hour value when weekly is absent");
    check(tide::gauge(a) == tide::Gauge{60,52} && tide::gauge(b) == tide::Gauge{60,100},
          "Claude tray includes the five-hour tick even when idle");
    check(tide::gauge(c) == tide::Gauge{60,-1}, "Claude tray hides an unreported five-hour tick");
    check(tide::gauge(numeric(100)).five == 0, "Claude tray keeps an exhausted five-hour window");
    check(tide::gauge(Quota{}) == tide::Gauge{}, "Tray stays unavailable without either reading");
    auto blocked = claudeQuota(parse(R"({"five_hour":{"utilization":0,"resets_at":null},"seven_day":{"utilization":100}})"));
    check(blocked.weeklyExhausted() && tide::gauge(blocked) == tide::Gauge{0,-1} && blocked.period[0].left == 100,
          "Claude exhausted week overrides idle five hours without changing the raw value");
    auto fractional = claudeQuota(parse(R"({"five_hour":{"utilization":40},"seven_day":{"utilization":99.5}})"));
    check(!fractional.weeklyExhausted() && tide::gauge(fractional) == tide::Gauge{1,60},
          "A rounded weekly zero does not block a usable five-hour quota");
    const LL now = isoTime("2026-12-19T15:00:00+00:00");
    auto observed = [](Quota q, LL at) {
        q.at = at;
        for (auto &p : q.period)
            p.at = at;
        return q;
    };
    auto merge = [&](const Quota &old, Quota next, LL at, bool desktop = false) {
        next = observed(next, at);
        return mergeQuota(1, old, next, desktop, at) ? next : old;
    };
    auto prior = observed(a, now - 120);
    Quota failed{};
    failed.error = 4;
    check(missing(merge(prior, c, now)), "Claude 09 successful omission replaces a previous value");
    auto cached = merge(prior, failed, now);
    auto again = merge(cached, failed, now + 10);
    check(cached.error == 4 && cached.at == now && cached.period[0].state == LimitState::Cached &&
              cached.period[0].left == 52 && cached.period[0].at == now - 120 &&
              cached.period[0].source == LimitSource::Api && again.period[0].at == now - 120,
          "Claude 10 failed refresh keeps original observation time and source");
    Quota throttled{};
    throttled.error = 3;
    auto expired = merge(prior, throttled, prior.period[0].reset + 1);
    check(expired.error == 3 && expired.period[0].left == -1 && expired.period[0].state == LimitState::Unknown &&
              expired.period[1].state == LimitState::Cached, "Claude 11 expired short window cannot be cached");
    auto idle = merge(observed(b, now), failed, now + 300);
    auto last = merge(idle, failed, now + 5 * 3600);
    auto stale = merge(last, failed, now + 5 * 3600 + 1);
    auto untimed = merge(observed(shortOnly, now), failed, now + 10);
    check(idle.period[0].state == LimitState::Cached && idle.period[0].cachedIdle && idle.period[0].left == 100 &&
              last.period[0].at == now && last.period[0].left == 100 && stale.period[0].left == -1 &&
              untimed.period[0].left == 70 && untimed.period[0].state == LimitState::Cached &&
              tokenbar::selectDial(untimed, now + 1799).fiveCached &&
              tokenbar::selectDial(untimed, now + 1800).period == -1 &&
              merge(untimed, failed, now + 1800).period[0].left == -1 &&
              merge(untimed, failed, now + 5 * 3600).period[0].left == -1,
          "Claude 12 only idle readings survive up to five hours without a reset");
    Quota desktop{};
    desktop.period[0] = {30, now + 600};
    auto ignored = merge(prior, desktop, now, true);
    auto accepted = merge(cached, desktop, now + 10, true);
    check(ignored.period[0].left == 52 && ignored.at == prior.at && !ignored.error &&
              accepted.period[0].left == 30 && accepted.period[0].source == LimitSource::Desktop &&
              accepted.period[0].at == now + 10 && accepted.error == 4 &&
              accepted.period[1].state == LimitState::Cached && accepted.period[1].at == prior.at,
          "Claude 13 Desktop fallback only replaces failed readings and preserves error");
    auto first = merge(prior, c, now);
    auto second = merge(first, c, now + 450);
    auto third = merge(second, c, now + 900);
    auto interrupted = merge(second, a, now + 500);
    check(!first.persistentMissingFive() && !second.persistentMissingFive() &&
              !merge(second, c, now + 899).persistentMissingFive() && third.persistentMissingFive() &&
              !merge(first, c, now + 1000).persistentMissingFive() &&
              merge(interrupted, c, now + 900).missingFiveCount == 1 &&
              merge(second, failed, now + 900).missingFiveCount == 0,
          "Claude 14 three consecutive omissions over fifteen minutes and reset on recovery");
    // #12-3: a usage response that reports neither period is a success, not a failure.
    auto silent = claudeQuota(parse(R"({"five_hour":null,"seven_day":null})"));
    check(!silent.error && silent.period[0].state == LimitState::NotReported && silent.period[0].left == -1 &&
              silent.period[1].state == LimitState::NotReported && silent.period[1].left == -1 &&
              claudeQuota(parse(R"({"type":"error"})")).error == 1,
          "Claude 18 successful response without periods is not an error");
    auto silentMerge = merge(prior, silent, now);
    check(!silentMerge.error && silentMerge.period[0].left == -1 && silentMerge.period[1].left == -1,
          "Claude 18 successful silence never revives an older API value");
    // #11: Desktop reports one period at a time; neither arrival order erases the other.
    Quota dFive{}, dWeek{};
    dFive.period[0] = {30, 0};
    dWeek.period[1] = {55, now + 86400};
    for (bool fiveFirst : {true, false}) {
        auto one = merge(cached, fiveFirst ? dFive : dWeek, now + 10, true);
        auto both = merge(one, fiveFirst ? dWeek : dFive, now + 30, true);
        check(both.error == 4 && both.period[0].left == 30 && both.period[0].state == LimitState::Value &&
                  both.period[0].source == LimitSource::Desktop && both.period[1].left == 55 &&
                  both.period[1].state == LimitState::Value && both.period[1].source == LimitSource::Desktop,
              fiveFirst ? "Claude 19 Desktop five-hour then weekly keeps both"
                        : "Claude 19 Desktop weekly then five-hour keeps both");
        auto later = merge(both, failed, now + 30 + desktopFresh + 1);
        check(later.period[0].left == -1 && later.period[1].state == LimitState::Cached && later.period[1].left == 55,
              "Claude 20 a stale Desktop reading without reset expires, one with reset becomes cache");
        auto within = merge(both, failed, now + 10 + desktopFresh);
        check(within.period[0].state == LimitState::Value && within.period[0].at == now + 10 + 20 * !fiveFirst,
              "Claude 20 a fresh Desktop reading survives a failed API query unchanged");
    }
    {
        // #11: Desktop can remain live on sign-in failure. The API cache cannot.
        auto keep0 = quotas[0], keep1 = quotas[1];
        const LL t = epoch();
        Quota live{};
        live.error = 2;
        live.at = t;
        live.period[0] = {41, t + 3600, LimitState::Value, t - 5, LimitSource::Desktop};
        live.period[1] = {70, t + 86400, LimitState::Cached, t - 900, LimitSource::Api};
        quotas[1] = live;
        check(tokenbar::quotaDial(1) == tokenbar::Dial{0, 41, false, 41}, "Claude 21 rail shows a fresh Desktop fallback");
        auto previousDials=tokenbar::view.displayed;
        auto enabled=pref.barQuota,hidden=pref.barAutoHide;
        pref.barQuota=true;pref.barAutoHide=false;
        tokenbar::view.displayed=tokenbar::railQuotas();
        check(!tokenbar::needsQuotaRefresh(),"No redraw for unchanged Desktop dials");
        quotas[1].period[0].at = t - desktopFresh - 1;
        check(tokenbar::needsQuotaRefresh(),"Idle rail detects Desktop expiry without a history event");
        tokenbar::view.displayed=previousDials;
        pref.barQuota=enabled;pref.barAutoHide=hidden;
        check(tokenbar::quotaDial(1).period < 0, "Claude 21 rail hides a stale Desktop reading and a cache");
        quotas[1].period[1] = {70, t + 86400, LimitState::Value, t - 5, LimitSource::Desktop};
        check(tokenbar::quotaDial(1) == tokenbar::Dial{1, 70}, "Claude 21 rail falls back to a fresh weekly reading");
        quotas[1].period[1] = {70, t + 86400, LimitState::Value, t - 5, LimitSource::Api};
        check(tokenbar::quotaDial(1).period < 0, "Claude 21 an API value under a failed query is not shown live");
        Quota codex{};
        codex.at = t;
        codex.period[0] = {64, t + 3600, LimitState::Value, t, LimitSource::Api};
        quotas[0] = codex;
        check(tokenbar::quotaDial(0) == tokenbar::Dial{0, 64, false, 64}, "Codex rail unchanged by the Desktop rule");
        quotas[0] = keep0;
        quotas[1] = keep1;
    }
    auto saved = quotas[1];
    auto lang = pref.lang;
    auto render = [](Quota q, const wchar_t *file) {
        quotas[1] = q;
        ui::draw();
        glassTest::example(ui::screen, file);
    };
    pref.lang = 2;
    quotas[1] = third;
    check(ui::status(1) == L"此帳號目前未回報 5 小時額度", "Claude 14 persistent status message");
    render(c, L"claude-missing.png");
    auto caption = ui::periodCaption(c.period[0]);
    check(!ui::singleWeek(1, c) && ui::quotaPercent(c.period[0].left) == L"—" &&
              caption.primary == L"未提供" && caption.secondary.empty() &&
              none_of(ui::targets.begin(), ui::targets.end(), [](const auto &t) { return t.id == ui::HelpA; }),
          "Claude 15 missing five-hour caption without setup help");
    render(b, L"claude-idle.png");
    check(ui::quotaPercent(b.period[0].left) == L"100%" &&
              ui::periodCaption(b.period[0]).primary == L"尚未開始計時",
          "Claude 16 idle caption with full quota");
    render(cached, L"claude-cached.png");
    check(ui::periodCaption(cached.period[0]).primary == L"快取 · " + date(prior.at, L"%H:%M") &&
              ui::periodCaption(idle.period[0]).secondary == L"快取 · " + date(now, L"%H:%M") &&
              ui::status(1) == L"連線失敗，稍後會自動重試。",
          "Claude 17 per-period cache label and error footer");
    pref.lang = 1;
    check(ui::periodCaption(c.period[0]).primary == L"Not reported" &&
              ui::periodCaption(b.period[0]).primary == L"Timer not started" &&
              ui::periodCaption(cached.period[0]).primary.starts_with(L"Cached") &&
              ui::periodCaption(accepted.period[0]).primary.starts_with(L"Desktop"), "Claude localized captions");
    pref.lang = lang;
    quotas[1] = saved;
}
#include "gallery_catalog_test.hpp"
#include "gallery_update_test.hpp"
#include "updater_test.hpp"
// Synthetic Claude transcripts only. Covers reply ownership, guidance and mid-turn attach.
void testClaudeTurns(auto &check) {
    auto row = [](S type, S uuid, S parent, S body, S extra = "") {
        static int second = 0;
        char at[40];
        snprintf(at, sizeof at, "2026-12-20T10:%02d:%02dZ", (second / 60) % 60, second % 60);
        ++second;
        return R"({"type":")" + type + R"(","uuid":")" + uuid + R"(","parentUuid":)" +
               (parent.empty() ? S("null") : "\"" + parent + "\"") + R"(,"sessionId":"s","timestamp":")" + at +
               R"(","message":)" + body + extra + "}";
    };
    auto user = [&](S uuid, S parent, S text) { return row("user", uuid, parent, R"({"content":")" + text + R"("})"); };
    auto said = [&](S uuid, S parent, S id, S stop, S text, int in) {
        return row("assistant", uuid, parent,
                   R"({"id":")" + id + R"(","stop_reason":")" + stop + R"(","usage":{"input_tokens":)" + to_string(in) +
                       R"(,"output_tokens":1},"content":[{"type":"text","text":")" + text + R"("}]})");
    };
    auto tool = [&](S uuid, S parent, S id, int in) {
        return row("assistant", uuid, parent,
                   R"({"id":")" + id + R"(","stop_reason":"tool_use","usage":{"input_tokens":)" + to_string(in) +
                       R"(,"output_tokens":1},"content":[{"type":"tool_use","id":"t-)" + uuid + R"(","name":"Read","input":{}}]})");
    };
    auto result = [&](S uuid, S parent) {
        return row("user", uuid, parent, R"({"content":[{"type":"tool_result","tool_use_id":"t-x","content":"ok"}]})",
                   R"(,"toolUseResult":{"stdout":"ok"})");
    };
    // P1-1, P2-2: a failed or stopped turn never shows a neighbour's reply.
    {
        vector<S> log = {user("u1", "", "first"),           said("a1", "u1", "m1", "end_turn", "Answer one", 3),
                         user("u2", "a1", "second"),        said("a2", "u2", "m2", "max_tokens", "cut", 3),
                         user("u3", "a2", "third"),         said("a3", "u3", "m3", "end_turn", "Answer three", 3),
                         user("u4", "a3", "fourth"),
                         row("assistant", "a4", "u4", R"({"content":[{"type":"text","text":"API Error"}]})",
                             R"(,"isApiErrorMessage":true)"),
                         user("u5", "a4", "<local-command-stdout>ok</local-command-stdout>"),
                         said("a5", "u5", "m5", "end_turn", "No response requested.", 0)};
        auto read = [&](S wanted) {
            integrated::Reply reply;
            reply.session = "s";
            for (auto &line : log)
                reply.read(parse(line), true, wanted);
            return reply;
        };
        auto cut = read("cl:s:u2"), failed = read("cl:s:u4"), third = read("cl:s:u3"), latest = read("");
        check(!cut.match && cut.body.empty(), "Claude max_tokens turn does not borrow the next reply");
        check(!failed.match && failed.body.empty(), "Claude API error turn does not borrow another reply");
        check(third.match && third.body == L"Answer three" && third.prompt == L"third", "Claude turn keeps its own reply");
        check(latest.resultId.empty() && latest.prompt.empty(),
              "Local command output never becomes a Claude prompt or result");
        check(integrated::claudeRelevant(user("u9", "", "hello"), "s") &&
                  !integrated::claudeRelevant(result("r9", "a9"), "s") &&
                  !integrated::claudeRelevant(user("u9", "", "hello"), "other-session"),
              "Claude reader skips tool results and foreign sessions before parsing");
    }
    // P1-2: guidance typed during a tool loop stays inside the running turn.
    {
        vector<S> log = {user("g-u1", "", "Build"),       tool("g-a1", "g-u1", "gm1", 10),
                         result("g-r1", "g-a1"),          user("g-g1", "g-r1", "Also add tests"),
                         said("g-a2", "g-g1", "gm2", "end_turn", "Built", 20),
                         user("g-u3", "g-a2", "Next"),    said("g-a3", "g-u3", "gm3", "end_turn", "Next done", 5)};
        logs::Tasks tasks;
        logs::Reader history;
        history.claude = true;
        history.tasks = &tasks;
        logs::Reader live;
        live.claude = live.live = true;
        vector<Event> events;
        live.emit = [&](Event e) { events.push_back(move(e)); };
        for (auto &line : log) {
            history.line(line);
            live.line(line);
        }
        check(tasks.size() == 2 && tasks.contains("g-u1") && tasks.contains("g-u3") && !tasks.contains("g-g1"),
              "Claude guidance does not split the history turn");
        check(tasks.at("g-u1").used.total == 32 && tasks.at("g-u1").end > 0 && tasks.at("g-u3").used.total == 6,
              "Claude guidance usage stays with its turn");
        int begins = 0, guides = 0;
        vector<S> done;
        for (auto &e : events) {
            begins += e.phase == Begin;
            guides += e.phase == Guide;
            if (e.phase == Done)
                done.push_back(e.id);
        }
        check(begins == 2 && guides == 1 && done == vector<S>{"cl:s:g-u1", "cl:s:g-u3"},
              "Live and history agree on Claude guidance boundaries");
    }
    // P2-2: a refused turn clears the live turn too.
    {
        logs::Tasks tasks;
        logs::Reader history;
        history.claude = true;
        history.tasks = &tasks;
        for (auto &line : {user("f-u1", "", "Explain"), said("f-a1", "f-u1", "fm1", "refusal", "no", 2),
                           user("f-u2", "f-a1", "Other")})
            history.line(line);
        check(tasks.size() == 2 && tasks.at("f-u1").failed && tasks.at("f-u1").end > 0,
              "Refusal ends the Claude history turn");
    }
    // P2-1: attaching to a running turn keeps the prompt's turn ID.
    {
        auto attach = [&](vector<S> before, vector<S> after) {
            logs::Reader live;
            live.claude = live.live = true;
            vector<Event> events;
            live.emit = [&](Event e) { events.push_back(move(e)); };
            for (auto &line : before)
                live.primeClaude(line);
            for (auto &line : after)
                live.line(line);
            return events;
        };
        auto seeded = attach({user("m-u1", "", "Refactor"), tool("m-a1", "m-u1", "mm1", 4), result("m-r1", "m-a1")},
                             {tool("m-a2", "m-r1", "mm2", 6), result("m-r2", "m-a2"),
                              said("m-a3", "m-r2", "mm3", "end_turn", "Refactored", 2)});
        check(!seeded.empty() && seeded.front().phase == Begin && seeded.front().id == "cl:s:m-u1" &&
                  seeded.front().task == L"Refactor" && seeded.back().phase == Done &&
                  seeded.back().id == "cl:s:m-u1",
              "Mid-turn attach keeps the Claude prompt ID");
        check(seeded.back().reported.total == 15, "Mid-turn attach keeps the turn's earlier usage");
        auto tail = vector<S>{user("u", "", "Build"),tool("a","u","m",4),result("r","a")};
        auto last = attach(tail,{said("b","r","n","end_turn","Done",2)});
        check(last.size()>=2 && last.front().id=="cl:s:u" && last.back().phase==Done &&
              last.back().reported.total==8,"First record after attach can be the final Claude answer");
        auto guide = attach(tail,{user("g","r","Check it"),said("b","g","n","end_turn","Done",2)});
        check(guide.size()>=3 && guide[1].phase==Guide && guide.back().id=="cl:s:u" &&
              guide.back().reported.total==8,"First guidance after attach keeps the original prompt and costs");
        auto failure = attach(tail,{row("assistant","b","r",R"({"id":"n","model":"<synthetic>","stop_reason":"refusal","content":[{"type":"text","text":"API Error"}]})",
                                        R"(,"isApiErrorMessage":true)")});
        check(failure.size()>=2 && failure.back().id=="cl:s:u" && failure.back().phase==Fail,
              "First failure after attach ends only the seeded turn");
        auto unseen = attach({tool("n-a1", "n-u1", "nm1", 4), result("n-r1", "n-a1")},
                             {tool("n-a2", "n-r1", "nm2", 6)});
        check(!unseen.empty() && unseen.front().id == "cl:s:n-a2",
              "Mid-turn attach without the prompt in the tail keeps the fallback ID");
        auto ended = attach({user("e-u1", "", "Done task"), said("e-a1", "e-u1", "em1", "end_turn", "ok", 1)},
                            {user("e-u2", "e-a1", "New task"), said("e-a2", "e-u2", "em2", "end_turn", "fine", 1)});
        check(!ended.empty() && ended.front().id == "cl:s:e-u2", "A finished seeded turn never resumes");
    }
}
void testClaudeDesktopDetection(auto &check) {
    using chat::Page;
    using chat::documentPage;
    check(documentPage(L"https://claude.ai/epitaxy/local_123?x=1")==Page::Other &&
          documentPage(L"https://claude.ai/epitaxy")==Page::Other &&
          documentPage(L"https://claude.ai/code/example")==Page::Other &&
          documentPage(L"https://claude.ai/cowork")==Page::Other,"Claude Code and Cowork do not start a UIA chat");
    check(documentPage(L"https://claude.ai/chat/example")==Page::Chat &&
          documentPage(L"https://claude.ai/new?mode=test")==Page::Chat &&
          documentPage(L"https://claude.ai.example/chat/example")==Page::Unknown &&
          documentPage(L"https://claude.ai/chats")==Page::Unknown,"Claude desktop route requires host and path boundaries");
    chat::ClaudePage selected;
    selected.selected(L"聊天");
    check(selected.mode()==Page::Chat,"Selected Chat works without a document URL");
    selected.button(L"執行位置：本機");
    check(selected.mode()==Page::Other,"Local Code controls override stale Chat markers");
    chat::ClaudePage mixed;
    mixed.observe(Page::Chat);
    mixed.selected(L"code");
    check(mixed.mode()==Page::Other,"Selected Code overrides stale Chat document");
    for(bool first:{true,false}) {
        chat::State code,regular;
        vector<Event> events;
        auto emit=[&](Event e){events.push_back(move(e));};
        logs::Reader reader;
        reader.claude=reader.live=true;
        reader.emit=emit;
        auto task=[&]{reader.line(R"({"sessionId":"desk","uuid":"p","type":"user","entrypoint":"claude-desktop","message":{"content":"Build"}})");};
        if(first) task();
        code.observe(nullptr,1,Page::Unknown,true,true,false,100,emit);
        code.observe(nullptr,1,mixed.mode(),true,true,false,450,emit);
        if(!first) task();
        code.observe(nullptr,1,Page::Other,true,false,true,800,emit);
        check(events.size()==1 && events.front().id=="cl:desk:p" && events.front().target.kind==nav::Kind::ClaudeCode,
              first?"Transcript before UIA creates one Code companion":"UIA before transcript creates one Code companion");
        regular.observe(nullptr,1,Page::Chat,false,true,false,1200,emit);
        regular.observe(nullptr,1,Page::Unknown,false,true,false,1550,emit);
        regular.observe(nullptr,1,Page::Chat,false,true,false,1900,emit);
        check(events.size()==2 && events.back().target.kind==nav::Kind::ClaudeChat,
              "Concurrent ordinary chat remains independent of Code");
        regular.observe(nullptr,1,Page::Chat,false,false,true,2250,emit);
        regular.observe(nullptr,1,Page::Chat,false,false,true,2600,emit);
        check(events.size()==3 && events.back().phase==ChatEnd && events.back().duration==1050,
              "Ordinary Claude chat finishes exactly once");
        regular.observe(nullptr,1,Page::Chat,false,true,false,3000,emit);
        regular.observe(nullptr,1,Page::Other,false,true,false,3350,emit);
        regular.observe(nullptr,1,Page::Other,false,true,false,3700,emit);
        check(events.size()==5 && events.back().phase==Detach && events.back().id==events[3].id &&
              regular.id.empty(),"Switching to Code retires only the chat observer without completion");
        chat::State gpt;
        gpt.observe(nullptr,0,Page::Unknown,true,true,false,4000,emit);
        check(events.size()==6 && events.back().target.kind==nav::Kind::ChatGPT,"ChatGPT needs no Claude route");
    }
    {
        // #4: one stale or flickering Code marker must not split one chat into two companions.
        chat::State flicker;
        vector<Event> events;
        auto emit=[&](Event e){events.push_back(move(e));};
        flicker.observe(nullptr,1,Page::Chat,false,true,false,100,emit);
        flicker.observe(nullptr,1,Page::Other,false,true,false,450,emit);
        flicker.observe(nullptr,1,Page::Chat,false,true,false,800,emit);
        flicker.observe(nullptr,1,Page::Other,false,true,false,1150,emit);
        flicker.observe(nullptr,1,Page::Chat,false,false,true,1500,emit);
        flicker.observe(nullptr,1,Page::Chat,false,false,true,1850,emit);
        check(events.size()==2 && events[0].phase==Begin && events[1].phase==ChatEnd && events[1].id==events[0].id &&
              events[1].duration==1400,"A single Code marker does not retire or restart a Claude chat");
        chat::State unknown;
        unknown.observe(nullptr,1,Page::Unknown,false,true,false,100,emit);
        unknown.observe(nullptr,1,Page::Unknown,false,true,false,450,emit);
        check(events.size()==2,"Claude waits for a Chat signal before starting a UIA companion");
        chat::ClaudePage korean, simplified;
        korean.selected(L"채팅");
        simplified.selected(L"对话");
        chat::ClaudePage code;
        code.selected(L"코드");
        check(korean.mode()==Page::Chat && simplified.mode()==Page::Chat && code.mode()==Page::Other,
              "Claude tab names in Korean and Simplified Chinese");
    }
}
// #12-4 and #12-5, synthetic transcripts only.
void testClaudeReplyText(auto &check) {
    auto said = [](S uuid, S id, S stop, S text) {
        J row{{"type", "assistant"}, {"uuid", uuid}, {"sessionId", "t"},
              {"message", {{"id", id}, {"content", J::array({{{"type", "text"}, {"text", text}}})}}}};
        row["message"]["stop_reason"] = stop.empty() ? J(nullptr) : J(stop);
        return row;
    };
    auto asked = [](S uuid, J content) {
        return J{{"type", "user"}, {"uuid", uuid}, {"sessionId", "t"}, {"message", {{"content", content}}}};
    };
    auto tool = J{{"type", "assistant"}, {"uuid", "a0"}, {"sessionId", "t"},
                  {"message", {{"id", "m0"}, {"stop_reason", "tool_use"},
                               {"content", J::array({{{"type", "text"}, {"text", "Checking files"}},
                                                     {{"type", "tool_use"}, {"id", "x"}, {"name", "Read"}}})}}}};
    integrated::Reply split;
    split.session = "t";
    for (auto &row : {asked("u1", "Summarize"), tool, said("a1", "m1", "", "Part one."), said("a1", "m1", "", "Part one."),
                      said("a2", "m1", "", "Part two."), said("a3", "m1", "end_turn", "Part three.")})
        split.read(row, true, "cl:t:u1");
    check(split.match && split.body == L"Part one.\nPart two.\nPart three.",
          "Claude answer keeps every line of the final message once, without tool-loop text");
    integrated::Reply growing;
    growing.session = "t";
    for (auto &row : {asked("u1", "Go"), said("b1", "m2", "", "Hello"), said("b2", "m2", "end_turn", "Hello world")})
        growing.read(row, true, "cl:t:u1");
    check(growing.body == L"Hello world", "Claude cumulative message lines are not repeated");
    check(growing.trail.rows.empty() && growing.trail.chars==0,"Final prefix excluded from progress even when it was the only entry");
    check(split.trail.rows.size()==1 && split.trail.rows[0].text==L"Checking files" &&
          split.trail.chars==W(L"Checking files").size(),"Keep the preceding tool message, not final fragments");
    check(logs::commandPrompt(L"<command-name>/review</command-name>\n<command-message>review</command-message>\n"
                              L"<command-args>PR 13</command-args>") == L"/review PR 13" &&
              logs::commandPrompt(L"<command-message>init</command-message>") == L"/init" &&
              logs::commandPrompt(L"<command-name></command-name>") == L"/…" &&
              logs::commandPrompt(L"Plain request") == L"Plain request",
          "Slash command markup becomes a readable prompt");
    S command = "<command-name>/review</command-name><command-message>review</command-message><command-args>13</command-args>";
    integrated::Reply slash;
    slash.session = "t";
    for (auto &row : {asked("c1", command), said("d1", "m3", "end_turn", "Reviewed")})
        slash.read(row, true, "cl:t:c1");
    check(slash.match && slash.prompt == L"/review 13", "Result window shows the slash command, not its markup");
    logs::Tasks tasks;
    logs::Reader history, live;
    history.claude = true;
    history.tasks = &tasks;
    live.claude = live.live = true;
    vector<Event> events;
    live.emit = [&](Event e) { events.push_back(move(e)); };
    for (auto &row : {asked("c1", command), said("d1", "m3", "end_turn", "Reviewed")}) {
        history.line(row.dump());
        live.line(row.dump());
    }
    check(tasks.size() == 1 && tasks.begin()->second.prompt == L"/review 13" && !events.empty() &&
              events.front().phase == Begin && events.front().id == "cl:t:c1" && events.front().task == L"/review 13",
          "History and live companions name a slash command turn the same way");
}
// Preview 6.1: final message lines, background agents, Desktop chat completion
// and mid-turn attach. Synthetic records only; thinking blocks are empty.
void testClaudePreview61(auto &check) {
    LL clock = epoch(); // The watcher takes records older than their file for copies.
    auto rec = [&](S session, S type, S uuid, S parent, J message, J extra = J::object()) {
        J r{{"type", type}, {"uuid", uuid}, {"sessionId", session}, {"timestamp", iso(clock++)}, {"message", move(message)}};
        r["parentUuid"] = parent.empty() ? J(nullptr) : J(parent);
        for (auto &[k, v] : extra.items())
            r[k] = v;
        return r;
    };
    auto msg = [](S id, S stop, J content, int in) {
        J m{{"role", "assistant"}, {"content", move(content)}, {"usage", {{"input_tokens", in}, {"output_tokens", 0}}}};
        m["stop_reason"] = stop.empty() ? J(nullptr) : J(stop);
        if (!id.empty())
            m["id"] = id;
        return m;
    };
    auto text = [](S t) { return J::array({{{"type", "text"}, {"text", t}}}); };
    auto thinking = J::array({{{"type", "thinking"}, {"thinking", ""}}});
    auto ask = [&](S s, S uuid, S parent, S t) { return rec(s, "user", uuid, parent, {{"role", "user"}, {"content", t}}); };
    struct Run {
        logs::Reader reader;
        vector<Event> events;
        Run(const Run &) = delete;
        Run() {
            reader.claude = reader.live = true;
            reader.emit = [this](Event e) { events.push_back(move(e)); };
        }
        void feed(const vector<J> &rows) {
            for (auto &r : rows)
                reader.line(r.dump());
        }
        int count(Phase p) const {
            return int(count_if(events.begin(), events.end(), [&](auto &e) { return e.phase == p; }));
        }
        const Event *last(Phase p) const {
            for (auto it = events.rbegin(); it != events.rend(); ++it)
                if (it->phase == p)
                    return &*it;
            return nullptr;
        }
    };
    auto reply = [](S session, const vector<J> &rows, S wanted) {
        integrated::Reply r;
        r.session = session;
        for (auto &row : rows)
            if (integrated::claudeRelevant(row.dump(), session))
                r.read(row, true, wanted);
        return r;
    };
    auto finalText = [](const Run &run, const wchar_t *want) {
        auto done = run.last(Done);
        return done && done->summary == want;
    };

    // P1-A: one message logged as a thinking line and a text line, both end_turn.
    {
        vector<J> b = {ask("B", "uB", "", "Case B"), rec("B", "assistant", "b1", "uB", msg("msgB", "end_turn", thinking, 67113)),
                       rec("B", "assistant", "b2", "b1", msg("msgB", "end_turn", text("FINAL-B"), 67113))};
        auto full = reply("B", b, "cl:B:uB");
        check(full.match && full.body == L"FINAL-B" && full.resultId == "cl:B:uB",
              "Result keeps the text line after a thinking end_turn line of the same message");
        auto early = reply("B", {b[0], b[1]}, "cl:B:uB");
        check(early.match && early.body.empty(), "Result read before the text line arrives is empty, not borrowed");
        Run live;
        live.feed({b[0], b[1]});
        bool firstEmpty = live.count(Done) == 1 && live.last(Done)->summary.empty();
        live.feed({b[2]});
        check(firstEmpty && live.count(Begin) == 1 && finalText(live, L"FINAL-B") && live.last(Done)->tokens == 67113 &&
                  live.last(Done)->id == "cl:B:uB",
              "Live turn revises its result when the text line arrives in a later notification");
        live.feed({b[2]});
        check(live.count(Done) == 2 && live.last(Done)->tokens == 67113, "A replayed line of the final message changes nothing");
        check(live.last(Done)->revision && count_if(live.events.begin(),live.events.end(),[](auto &e){
            return e.phase==Done && !e.revision;
        })==1,"Only the initial Claude completion may trigger alerts");
        logs::Tasks tasks;
        logs::Reader history;
        history.claude = true;
        history.tasks = &tasks;
        for (auto &r : b)
            history.line(r.dump());
        check(tasks.size() == 1 && tasks.at("uB").used.total == 67113, "History counts one message's usage once");
    }
    {
        vector<J> s = {ask("S", "u", "", "Stop"), rec("S", "assistant", "s1", "u", msg("ms", "stop_sequence", thinking, 5)),
                       rec("S", "assistant", "s2", "s1", msg("ms", "stop_sequence", text("Halted"), 5))};
        Run live;
        live.feed(s);
        check(reply("S", s, "cl:S:u").body == L"Halted" && finalText(live, L"Halted"),
              "stop_sequence lines of one message form one result");
        vector<J> parts = {ask("P", "u", "", "Parts"), rec("P", "assistant", "p1", "u", msg("mp", "end_turn", text("One"), 2)),
                           rec("P", "assistant", "p2", "p1", msg("mp", "end_turn", text("Two"), 2))};
        Run many;
        many.feed(parts);
        check(reply("P", parts, "cl:P:u").body == L"One\nTwo" && finalText(many, L"One Two"),
              "Several text lines of the final message are all kept");
        vector<J> grow = {ask("G", "u", "", "Grow"), rec("G", "assistant", "g1", "u", msg("mg", "end_turn", text("Hello"), 2)),
                          rec("G", "assistant", "g2", "g1", msg("mg", "end_turn", text("Hello world"), 2))};
        Run growing;
        growing.feed(grow);
        check(reply("G", grow, "cl:G:u").body == L"Hello world" && finalText(growing, L"Hello world"),
              "A cumulative line replaces its prefix in live and result views");
        vector<J> one = {ask("O", "u", "", "One"), rec("O", "assistant", "o1", "u", msg("mo", "end_turn", text("Only"), 2))};
        Run single;
        single.feed(one);
        check(single.count(Done) == 1 && finalText(single, L"Only") && reply("O", one, "cl:O:u").body == L"Only",
              "A single plain final line still completes once");
        auto request = J{{"requestId", "req-1"}};
        vector<J> byRequest = {ask("R", "u", "", "Req"), rec("R", "assistant", "r1", "u", msg("", "end_turn", thinking, 3), request),
                               rec("R", "assistant", "r2", "r1", msg("", "end_turn", text("Via request"), 3), request)};
        Run req;
        req.feed(byRequest);
        check(reply("R", byRequest, "cl:R:u").body == L"Via request" && finalText(req, L"Via request") &&
                  req.last(Done)->tokens == 3,
              "requestId stands in for a missing message ID");
        vector<J> keyless = {ask("K", "u", "", "Keyless"), rec("K", "assistant", "k1", "u", msg("", "end_turn", thinking, 3)),
                             rec("K", "assistant", "k2", "k1", msg("", "end_turn", text("Unlinked"), 3))};
        Run none;
        none.feed(keyless);
        check(none.count(Done) == 1 && none.last(Done)->summary.empty() && reply("K", keyless, "cl:K:u").body.empty(),
              "Without a message or request ID a later line is not attached");
        vector<J> two = {ask("T", "u1", "", "first"), rec("T", "assistant", "t1", "u1", msg("m1", "end_turn", text("FINAL-1"), 2)),
                         ask("T", "u2", "t1", "second"), rec("T", "assistant", "t2", "u2", msg("m2", "end_turn", thinking, 2))};
        Run turns;
        turns.feed(two);
        auto later = reply("T", two, "cl:T:u2");
        check(later.match && later.body.empty() && later.prompt == L"second" && turns.last(Done)->id == "cl:T:u2" &&
                  turns.last(Done)->summary.empty(),
              "A turn without a public answer never borrows the previous turn's answer");
    }

    // P1-B: a background agent reports back through a meta notification.
    S agent = "abc123def456";
    auto launch = [&](S s, S call, S id) {
        return rec(s, "user", "r-" + call, "a-" + call,
                   {{"role", "user"}, {"content", J::array({{{"type", "tool_result"}, {"tool_use_id", call}}})}},
                   {{"toolUseResult", {{"isAsync", true}, {"status", "async_launched"}, {"agentId", id}}}});
    };
    auto calls = [&](S s, S uuid, S parent, S id, vector<S> tools, int in) {
        J content = text("PROGRESS");
        for (auto &t : tools)
            content.push_back({{"type", "tool_use"}, {"id", t}, {"name", "Agent"}, {"input", J::object()}});
        return rec(s, "assistant", uuid, parent, msg(id, "tool_use", content, in));
    };
    auto notice = [&](S s, S uuid, S parent, S id) {
        return rec(s, "user", uuid, parent,
                   {{"role", "user"}, {"content", "<task-notification><task-id>" + id + "</task-id><status>completed</status></task-notification>"}},
                   {{"isMeta", true}});
    };
    vector<J> a = {ask("A", "uA", "", "Case A"),
                   calls("A", "a-call", "uA", "msg1", {"call"}, 67214),
                   launch("A", "call", agent),
                   rec("A", "assistant", "a2", "r-call", msg("msg2", "end_turn", text("WAITING"), 66792)),
                   notice("A", "n1", "a2", agent),
                   rec("A", "assistant", "a3", "n1", msg("msg3", "end_turn", thinking, 68012)),
                   rec("A", "assistant", "a4", "a3", msg("msg3", "end_turn", text("FINAL-A"), 68012))};
    {
        auto pretty = a[2];
        auto earlyNotice = a;
        earlyNotice[4]["message"]["content"] = "Agent reference (" + agent + ") sent a message from subagent";
        earlyNotice.push_back(a[4]);
        Run earlyReturn;
        earlyReturn.feed(earlyNotice);
        check(finalText(earlyReturn,L"FINAL-A") && reply("A",earlyNotice,"cl:A:uA").body==L"FINAL-A" &&
              !logs::mentionsAgent(earlyNotice[4]["message"]["content"],agent) &&
              !logs::mentionsAgent(J("Subagent (" + agent + "X) sent a message"),agent,true),
              "An exact meta handback before the XML notice releases only its own agent");
        pretty["toolUseResult"].erase("status");
        auto unrelated = pretty;
        unrelated["toolUseResult"]["isAsync"] = false;
        unrelated["toolUseResult"]["nested"] = {{"isAsync",true}};
        check(integrated::claudeRelevant(pretty.dump(2),"A") &&
              !integrated::claudeRelevant(unrelated.dump(),"A"),
              "Launch filter accepts spaced JSON but rejects nested async markers");
        Run exact;
        exact.feed({a[0],a[1],a[2],a[3],notice("A","prefix","a2",agent+"x")});
        check(exact.reader.waitingAgents.contains(agent) && !logs::mentionsAgent(text(agent),agent),
              "Partial IDs and plain text cannot complete an agent");
        exact.feed({a[4]});
        exact.reader.expire(ms()+logs::Reader::holdLimit,0);
        check(exact.count(Done)==0,"Reported agent cannot expire during the follow-up");
        Run attached;
        attached.reader.primeClaude(a[0].dump());
        attached.reader.primeClaude(a[1].dump());
        attached.feed({a[2],a[3]});
        check(attached.count(Begin)==1 && !attached.count(Done) && attached.reader.holding,
              "Mid-turn attach preserves the originating Agent call ID");
        auto split=a;
        split.insert(split.begin()+4,rec("A","assistant","a2x","a2",msg("msg2","end_turn",text("WAITING NOW"),66792)));
        auto splitResult=reply("A",split,"cl:A:uA");
        check(splitResult.body==L"FINAL-A" &&
              none_of(splitResult.trail.rows.begin(),splitResult.trail.rows.end(),[](auto &r){return r.text==L"WAITING";}),
              "Cumulative interim text does not duplicate its prefix in the timeline");
        auto interrupted = vector<J>{a[0],a[1],a[2],a[3],ask("A","stop","a2","[Request interrupted by user]")};
        check(!reply("A",interrupted,"cl:A:uA").match,"Interrupted interim text is not a completed answer");
    }
    {
        Run live;
        live.feed({a.begin(), a.begin() + 4});
        bool held = live.count(Done) == 0 && !live.events.empty() && live.events.back().phase == Work &&
                    live.events.back().summary == L"WAITING";
        live.feed({a.begin() + 4, a.end()});
        check(held && live.count(Begin) == 1 && live.count(Fail) == 0 && live.count(Detach) == 0 &&
                  finalText(live, L"FINAL-A") && live.last(Done)->id == "cl:A:uA" && live.last(Done)->tokens == 202018,
              "A turn waiting for its background agent finishes with the reply after the agent's notice");
        auto result = reply("A", a, "cl:A:uA");
        bool waited = any_of(result.trail.rows.begin(), result.trail.rows.end(),
                             [](auto &row) { return row.text == L"WAITING"; });
        check(result.match && result.body == L"FINAL-A" && result.resultId == "cl:A:uA" && waited,
              "Result window shows the final answer and keeps the interim reply as progress");
        live.feed({notice("A", "n2", "a4", agent)});
        check(live.count(Begin) == 1 && live.count(Done) == 2, "A repeated agent notice adds nothing");
    }
    {
        auto plain = a;
        plain[2].erase("toolUseResult");
        plain[2]["toolUseResult"] = {{"status", "completed"}};
        Run live;
        live.feed(plain);
        check(live.count(Begin) == 1 && live.count(Done) == 1 && finalText(live, L"WAITING") &&
                  reply("A", plain, "cl:A:uA").body == L"WAITING",
              "Without an async launch record the notice and later reply are not attributed");
        Run other;
        other.feed({a[0], a[1], a[2], a[3], notice("A", "n9", "a2", "zzz999zzz999")});
        bool stillHeld = other.count(Done) == 0;
        other.feed({ask("A", "uC", "n9", "Next request"),
                    rec("A", "assistant", "c1", "uC", msg("msgC", "end_turn", text("FINAL-C"), 10))});
        check(stillHeld && other.count(Begin) == 2 && other.events.size() >= 2 &&
                  any_of(other.events.begin(), other.events.end(),
                         [](auto &e) { return e.phase == Done && e.id == "cl:A:uA" && e.summary == L"WAITING"; }) &&
                  other.last(Done)->id == "cl:A:uC" && other.last(Done)->summary == L"FINAL-C",
              "An unrelated notice keeps waiting; a new request closes the held turn and starts its own");
        Run late;
        late.feed({a[0], a[1], a[2], a[3], ask("A", "uC", "a2", "Next request"), notice("A", "n1", "uC", agent),
                   rec("A", "assistant", "c1", "n1", msg("msgC", "end_turn", text("FINAL-C"), 10))});
        check(late.count(Begin) == 2 && late.last(Done)->id == "cl:A:uC" &&
                  any_of(late.events.begin(), late.events.end(),
                         [](auto &e) { return e.phase == Done && e.id == "cl:A:uA" && e.summary == L"WAITING"; }),
              "An old agent's notice after a new request never reopens the old turn");
    }
    {
        Run live;
        live.feed({ask("M", "u", "", "Two agents"), calls("M", "a-x", "u", "m1", {"x", "y"}, 1), launch("M", "x", "agentone111"),
                   launch("M", "y", "agenttwo222"), rec("M", "assistant", "w1", "r-y", msg("m2", "end_turn", text("WAIT"), 1)),
                   notice("M", "n2", "w1", "agenttwo222"),
                   rec("M", "assistant", "w2", "n2", msg("m3", "end_turn", text("ONE LEFT"), 1))});
        bool partial = live.count(Done) == 0;
        live.feed({notice("M", "n1", "w2", "agentone111"),
                   rec("M", "assistant", "w3", "n1", msg("m4", "end_turn", text("BOTH DONE"), 1))});
        check(partial && live.count(Begin) == 1 && live.count(Done) == 1 && finalText(live, L"BOTH DONE") &&
                  live.last(Done)->tokens == 4,
              "Agents finishing out of order keep the turn open until the last reports");
        Run stalled;
        stalled.feed({a[0], a[1], a[2], a[3]});
        stalled.reader.expire(ms(), 0);
        bool notYet = stalled.count(Done) == 0;
        stalled.reader.expire(ms() + logs::Reader::holdLimit, 0);
        check(notYet && stalled.count(Done) == 1 && finalText(stalled, L"WAITING"),
              "A background agent that never reports ends the turn after the hold limit");
        Run stopped;
        stopped.feed({a[0], a[1], a[2], a[3], ask("A", "x", "a2", "[Request interrupted by user]")});
        check(stopped.count(Abort) == 1 && stopped.count(Done) == 0, "Interrupting a waiting turn stops it");
    }

    // P1-C: Claude Desktop chat completion with Dictate in the idle composer.
    {
        RECT none{}, attachRow{10, 500, 40, 530}, dictateRow{600, 505, 630, 535}, above{600, 100, 630, 130};
        check(!chat::idleComposer(RECT{600,550,630,580}, attachRow),
              "Dictate on an adjacent row cannot signal completion");
        check(!chat::idleComposer(none, attachRow) && !chat::idleComposer(dictateRow, none) &&
                  !chat::idleComposer(above, attachRow) && chat::idleComposer(dictateRow, attachRow),
              "Dictate counts as an idle composer only beside the attach button");
        using chat::Page;
        auto play = [](vector<tuple<Page, bool, bool>> steps) {
            chat::State state;
            vector<Event> out;
            LL at = 1000;
            for (auto [mode, stop, idle] : steps) {
                state.observe(nullptr, 1, mode, false, stop, idle, at, [&](Event e) { out.push_back(move(e)); });
                at += 350;
            }
            return out;
        };
        auto phases = [](const vector<Event> &out) {
            vector<Phase> p;
            for (auto &e : out)
                p.push_back(e.phase);
            return p;
        };
        auto c = play({{Page::Chat, false, true}, {Page::Chat, true, false}, {Page::Chat, true, false},
                       {Page::Unknown, false, false}, {Page::Chat, false, true}, {Page::Chat, false, true},
                       {Page::Chat, false, true}});
        check(phases(c) == vector<Phase>{Begin, ChatEnd} && c[0].id == c[1].id && c[1].duration >= 0,
              "Desktop chat ends once when the stop button gives way to an idle composer");
        check(play({{Page::Chat, false, true}, {Page::Chat, false, true}, {Page::Chat, false, false}}).empty(),
              "A blank new chat with an idle composer starts nothing");
        auto blink = play({{Page::Chat, true, false}, {Page::Chat, false, true}, {Page::Chat, false, false},
                           {Page::Chat, true, false}, {Page::Chat, false, true}, {Page::Chat, false, true}});
        check(phases(blink) == vector<Phase>{Begin, ChatEnd}, "One idle glimpse between stop buttons does not end the chat");
        check(phases(play({{Page::Chat, true, false}, {Page::Chat, true, true}, {Page::Chat, true, true}})) ==
                  vector<Phase>{Begin},
              "An idle control next to a visible stop button does not end the chat");
        check(phases(play({{Page::Chat, true, false}, {Page::Other, false, true}, {Page::Other, false, true}})) ==
                  vector<Phase>{Begin, Detach},
              "Switching to Code still retires the chat without a completion");
        vector<tuple<Page, bool, bool>> gone = {{Page::Chat, true, false}};
        for (int i = 0; i < 50; ++i)
            gone.push_back({Page::Unknown, false, false});
        check(phases(play(gone)) == vector<Phase>{Begin, Detach}, "A chat that cannot be observed retires without a completion");
    }

    // P1-D: attach while a turn is running.
    {
        auto attach = [&](Run &run, vector<J> before, vector<J> after) {
            for (auto &r : before)
                run.reader.primeClaude(r.dump());
            run.feed(after);
        };
        vector<J> seed = {ask("D", "u", "", "Build"),
                          rec("D", "assistant", "a", "u",
                              msg("m1", "tool_use", J::array({{{"type", "tool_use"}, {"id", "t1"}, {"name", "Read"}}}), 4))};
        auto result = rec("D", "user", "r", "a",
                          {{"role", "user"}, {"content", J::array({{{"type", "tool_result"}, {"tool_use_id", "t1"}}})}},
                          {{"toolUseResult", {{"stdout", "ok"}}}});
        {
            J guide=rec("D","attachment","g","r",J::object(),{{"attachment",{
                {"type","queued_command"},{"commandMode","prompt"},{"rowSource","local"},
                {"delivery_id","01234567-0000-4000-8000-000000000001"},
                {"source_uuid","01234567-0000-4000-8000-000000000002"}}}});
            Run delivered;
            attach(delivered,seed,{result,guide,guide});
            check(delivered.count(Begin)==1 && delivered.count(Guide)==1 &&
                  delivered.last(Guide)->id=="cl:D:u" && delivered.last(Guide)->summary.empty(),
                  "Attached CLI receives a single local delivery signal without forwarding content");
            guide["attachment"]["rowSource"]="system";
            Run ignored;
            ignored.feed(seed); ignored.feed({result,guide});
            check(!ignored.count(Guide),"Nonlocal queued commands never generate guidance");
        }
        Run run;
        attach(run, seed, {result, rec("D", "assistant", "b", "r", msg("m2", "end_turn", text("Built"), 2))});
        check(run.count(Begin) == 1 && run.events.front().id == "cl:D:u" && run.events.front().task == L"Build" &&
                  finalText(run, L"Built") && run.last(Done)->tokens == 6,
              "First record after attach can be a tool result; the final answer still completes the turn");

        auto dir = fs::temp_directory_path() / ("aim-p61-" + to_string(GetCurrentProcessId()) + "-" + to_string(ms()));
        fs::create_directories(dir);
        auto write = [](const fs::path &p, const S &bytes) {
            ofstream f(p, ios::binary | ios::app);
            f << bytes;
        };
        auto lines = [](const vector<J> &rows) {
            S out;
            for (auto &r : rows)
                out += r.dump() + "\n";
            return out;
        };
        {
            auto file = dir / "terminal-blocks.jsonl";
            logs::Watch watch(dir,true);
            vector<Event> got;
            watch.notify = [&](Event e){ got.push_back(move(e)); };
            watch.since=0;
            write(file,lines({ask("B","u","","Case B"),rec("B","assistant","b1","u",msg("mb","end_turn",thinking,1)),
                              rec("B","assistant","b2","b1",msg("mb","end_turn",text("FINAL-B"),7))}));
            watch.tail(file);
            check(got.size()==2 && got.back().phase==Done && !got.back().revision &&
                  got.back().summary==L"FINAL-B" && got.back().tokens==7,
                  "Terminal blocks from one read yield a single completion with text");
        }
        {
            auto file = dir / "split.jsonl";
            write(file, lines(seed));
            logs::Watch watch(dir, true);
            vector<Event> got;
            watch.notify = [&](Event e) { got.push_back(move(e)); };
            watch.since = 0;
            auto finalLine = rec("D", "assistant", "b", "r", msg("m2", "end_turn", text("Built"), 2)).dump();
            write(file, result.dump() + "\n" + finalLine.substr(0, finalLine.size() / 2));
            watch.tail(file);
            bool begun = got.size() == 2 && got[0].phase == Begin && got[0].id == "cl:D:u";
            write(file, finalLine.substr(finalLine.size() / 2) + "\n");
            watch.tail(file);
            check(begun && !got.empty() && got.back().phase == Done && got.back().id == "cl:D:u" &&
                      got.back().summary == L"Built",
                  "Watcher resumes a running turn across split appends and a partial last line");
        }
        {
            auto sub=dir/"resume";
            fs::create_directory(sub);
            logs::Watch watch(sub,true);
            vector<Event> got;
            watch.notify=[&](Event e){got.push_back(move(e));};
            watch.since=0;
            auto path=sub/"wake.jsonl";
            write(path,lines({ask("W","u","","Wake")}));
            watch.poll();
            ++logs::resumeGeneration;
            write(path,lines({rec("W","assistant","m","u",msg("wm","end_turn",text("Finished"),5))}));
            watch.poll();
            for(int i=0;i<12;++i){++logs::resumeGeneration;watch.poll();}
            check(got.size()==2 && got[0].phase==Begin && got[1].phase==Done && got[0].id==got[1].id &&
                  got[1].tokens==5 && watch.armed,"Resume re-arms watchers without duplicate turns or token loss");
        }
        {
            auto file = dir / "large.jsonl";
            vector<J> old = {ask("L", "o", "", S(4200000, 'x')), rec("L", "assistant", "oa", "o", msg("om", "end_turn", text("Old"), 1)),
                             ask("L", "u", "oa", "Build"),
                             rec("L", "assistant", "a", "u",
                                 msg("m1", "tool_use", J::array({{{"type", "tool_use"}, {"id", "t1"}, {"name", "Read"}}}), 4))};
            write(file, lines(old));
            logs::Watch watch(dir, true);
            vector<Event> got;
            watch.notify = [&](Event e) { got.push_back(move(e)); };
            watch.since = 0;
            watch.tail(file);
            bool quiet = got.empty();
            write(file, lines({rec("L", "user", "r", "a",
                                   {{"role", "user"}, {"content", J::array({{{"type", "tool_result"}, {"tool_use_id", "t1"}}})}},
                                   {{"toolUseResult", {{"stdout", "ok"}}}}),
                               rec("L", "assistant", "b", "r", msg("m2", "end_turn", text("Built"), 2))}));
            watch.tail(file);
            check(quiet && !got.empty() && got.front().id == "cl:L:u" && got.back().phase == Done &&
                      none_of(got.begin(), got.end(), [](auto &e) { return e.id == "cl:L:o"; }),
                  "Watcher seeds from the last 4 MB and never replays a turn finished before it started");
        }
        error_code ec;
        fs::remove_all(dir, ec);
    }
}
void testTide(auto &check) {
    const Quota weekly[2] = { {{{-1},{78}}}, {{{-1},{46}}} };
    const Quota dual[2] = { {{{35},{78}}}, {{{62},{46}}} };
    const Quota blocked[2] = { {{{35},{0}}}, dual[1] };
    const Quota disconnected[2] = { {}, weekly[1] };
    const Quota mixed[2] = { weekly[0], dual[1] };
    const Quota low[2] = { {{{0},{12}}}, {{{100},{20}}} };
    const Quota warning[2] = { {{{35},{12}}}, dual[1] };
    auto tip=tide::tooltip(0,blocked);
    check(tip.find(L"35%")==W::npos && tip.find(L"0%")!=W::npos && tip.find(L"62%")!=W::npos,
          "Tide tooltip suppresses only the blocked provider's tick");
    check(tide::tooltip(1,mixed).find(L"Claude")==W::npos && tide::tooltip(2,mixed).find(L"Codex")==W::npos &&
          tide::tooltip(1,mixed).find(L"5h")==W::npos, "Tide tooltip respects the selected provider and weekly-only mode");
    for(int n : {16,20,24,32}) {
        Surface img;
        auto countColor=[&](int side,DWORD color) {
            int total=0;
            for(int y=0;y<n;++y)
                total+=int(count(img.row(y)+side*n/2,img.row(y)+(side+1)*n/2,color));
            return total;
        };
        auto render=[&](const wchar_t *name, int view, const Quota (&data)[2]) {
            tide::draw(img,n,view,data);
            saveFile(format(L"tide-{}-{}.png",name,n),img.png());
        };
        render(L"weekly",0,weekly);
        check(tide::pixelsForScale(n/16.f)==n && !countColor(0,0xffffffff) && !countColor(1,0xffffffff) &&
              img.row(n/2)[n/4]!=img.row(n/2)[3*n/4], "Tide weekly levels do not reserve space for ticks");
        render(L"mixed",0,mixed);
        check(!countColor(0,0xffffffff) && countColor(1,0xffffffff)>0,"Tide mixed mode shows one tick");
        render(L"dual",0,dual);
        check(countColor(0,0xffffffff)>0 && countColor(1,0xffffffff)>0,"Tide shows both ticks at native size");
        auto h=tide::makeIcon(img);
        ICONINFO ic{};
        BITMAP bm{};
        bool valid=h && GetIconInfo(h,&ic) && GetObjectW(ic.hbmColor,sizeof(bm),&bm) &&
                   bm.bmWidth==n && bm.bmHeight==n;
        if(h) DestroyIcon(h);
        if(ic.hbmMask) DeleteObject(ic.hbmMask);
        if(ic.hbmColor) DeleteObject(ic.hbmColor);
        check(valid,"Tide Win32 icon has the expected pixel dimensions");
        render(L"blocked",0,blocked);
        check(!countColor(0,0xffffffff) && countColor(0,0xffff6f69)>0 && countColor(1,0xffffffff)>0,
              "Tide weekly stop hides the affected tick only");
        render(L"offline",0,disconnected);
        check(countColor(0,0xff98a7bd)>0 && !countColor(1,0xff98a7bd),"Tide disconnected provider keeps its slot");
        render(L"low",0,warning);
        check(countColor(0,0xff793140)>0 && !countColor(1,0xff793140),
              "Tide low tint stays local to the provider below 20 percent");
        render(L"edges",0,low);
        check(!countColor(1,0xff793140) && (img.row(0)[n/2]>>24) < 128 && (img.row(n-1)[n/2-1]>>24) < 128,
              "Tide keeps the 20 percent boundary normal and extreme corners rounded");
        bool red=false;
        for(int y=n/2;y<n;++y) for(int x=0;x<n/2;++x) {
            auto p=img.row(y)[x];
            red |= ((p>>16)&255)>165 && ((p>>16)&255)>((p>>8)&255)+35;
        }
        check(countColor(0,0xffffffff)>0 && countColor(1,0xffffffff)>0 && red,
              "Tide low week warning and both extreme ticks remain visible");
        render(L"codex",1,weekly);
        check(img.row(n/2)[n/4]==img.row(n/2)[3*n/4] && img.row(n/2)[n/2]==img.row(n/2)[n/4],
              "Tide single Codex tank spans the full width");
        render(L"claude",2,dual);
        check(countColor(0,0xffffffff)>0 && countColor(1,0xffffffff)==0,
              "Tide single Claude tank uses its own tick");
    }
}
#include "claude_continuation_test.hpp"
#include "claude_boundaries_test.hpp"
#include "claude_registry_test.hpp"
#include "claude_branches_test.hpp"
#include "claude_statusline_test.hpp"
#include "context_claude_test.hpp"
int selfTest() {
    ofstream report("selftest.txt");
    auto check = [&](bool valid, const char *test) {
        report << test << " " << (valid ? "OK" : "FAIL") << endl;
        if (!valid)
            throw runtime_error(test);
    };
    cloud::testClient(check);
    {
        check(taskElapsed(-1)==L"—" && taskElapsed(0)==L"<1s" && taskElapsed(999)==L"<1s",
              "Unknown and subsecond task durations stay distinct");
        check(taskElapsed(1000)==L"1s" && taskElapsed(45000)==L"45s" && taskElapsed(59999)==L"59s",
              "Task duration uses whole seconds without rounding up");
        check(taskElapsed(60000)==L"1m 0s" && taskElapsed(512000)==L"8m 32s" &&
              taskElapsed(3599999)==L"59m 59s","Minute boundaries retain remaining seconds");
        check(taskElapsed(3600000)==L"1h 0m 0s" && taskElapsed(5025000)==L"1h 23m 45s" &&
              taskElapsed(90061000)==L"25h 1m 1s","Task hours do not wrap at midnight");
        TaskRow row{};
        row.end=500;
        check(row.durationMs()==-1,"Missing history start is unknown");
        row.began=501;
        check(row.durationMs()==-1,"Reversed history interval is unknown");
        row.began=500;
        check(row.durationMs()==0 && taskElapsed(row.durationMs())==L"<1s","Same-second history task");
        row.end=LLONG_MAX;
        check(row.durationMs()==-1,"History duration rejects millisecond overflow");
        pins::Live live{};
        check(live.elapsedMs(999999)==-1,"Missing live start never shows system uptime");
        live.started=100;
        check(taskElapsed(live.elapsedMs(512100))==L"8m 32s","Live bar uses milliseconds");
        live.ended=45100;
        check(live.elapsedMs(900000)==45000,"Finalizing task stops counting elapsed time");
        live.finalDurationMs=5025000;
        check(taskElapsed(live.elapsedMs(900000))==L"1h 23m 45s","Finalizing bar prefers provider duration");
    }
    {
        QuotaRetry retry;
        check(claudeUsageResponse("").error == 4 && claudeUsageResponse("{").error == 4 &&
              claudeUsageResponse("unavailable").error == 4 && claudeUsageResponse("{}").error == 4 &&
              !claudeUsageResponse(R"({"five_hour":null,"seven_day":null})").error,
              "Claude broken responses are transient while explicit null windows are authoritative");
        check(codexQuota(parse("")).error == 4 && codexQuota(parse("{")).error == 4 &&
              codexQuota(parse("{}")).error == 4, "Malformed Codex quota results do not replace a valid reading");
        check(codexRpcFailure(parse(R"({"code":-32603,"message":"Request timed out"})")) == 4 &&
              codexRpcFailure(parse(R"({"code":-32603,"message":"HTTP 503"})")) == 4,
              "Codex transport failures use the bounded retry schedule");
        check(codexRpcFailure(parse(R"({"data":{"statusCode":429}})")) == 3 &&
              codexRpcFailure(parse(R"({"message":"Too Many Requests"})")) == 3 &&
              codexRpcFailure(parse(R"({"message":"Unauthorized"})")) == 2 &&
              codexRpcFailure(parse(R"({"data":{"status":403}})")) == 2 &&
              codexRpcFailure(parse(R"({"code":-32601})")) == 1,
              "Codex sign-in, unsupported RPC and throttling failures skip retries");
        for (int who : {0, 1}) {
            using tokenbar::selectDial;
            using tokenbar::Dial;
            constexpr LL t = 1900000000;
            Quota prior{};
            prior.period[0] = {0, t + 600, LimitState::Value, t, LimitSource::Api};
            prior.period[1] = {69, t + 90000, LimitState::Value, t, LimitSource::Api};
            auto fail = [&](const Quota &old, LL now, int error = 4) {
                Quota out{};
                out.error = error;
                mergeQuota(who, old, out, false, now);
                return out;
            };
            auto first = fail(prior, t + 300);
            auto again = fail(first, t + 315);
            check(selectDial(first, t + 300) == Dial{1, 69, true, 0, true} && again.period[0].at == t &&
                  selectDial(again, t + 599) == Dial{1, 69, true, 0, true}, "Transient failure preserves zero and original time");
            check(selectDial(again, t + 600) == Dial{1, 69, true} && selectDial(again, t + 1799).cached &&
                  selectDial(again, t + 1800) == Dial{} && selectDial(again, t - 1) == Dial{},
                  "Rail drops the expired window and hides old or future-dated caches");
            check(selectDial(fail({}, t), t) == Dial{} && selectDial(fail(again, t + 320, 2), t + 320) == Dial{} &&
                  selectDial(fail(again, t + 320, 3), t + 320) == Dial{}, "No offline dial for setup, auth or rate limiting");
            auto recovered = prior;
            mergeQuota(who, again, recovered, false, t + 340);
            check(selectDial(recovered, t + 340) == Dial{1, 69, false, 0}, "Same live reading immediately clears dimming");
            auto shortOnly = first;
            shortOnly.period[1] = {};
            check(selectDial(shortOnly, t + 300) == Dial{0, 0, true, 0, true}, "Five-hour cache never fills the weekly slot");
            prior.period[0] = {};
            prior.period[1].reset = 0;
            auto untimed = fail(prior, t + 300);
            check(selectDial(untimed, t + 300) == Dial{1, 69, true} && selectDial(untimed, t + 1800) == Dial{},
                  "Untimed weekly API reading can bridge a short outage");
            prior.period[0] = {76, t + 9000, LimitState::Value, t, LimitSource::Api};
            auto mixed = fail(prior, t + 345);
            mixed.period[1] = {42, t + 9000, LimitState::Value, t + 350, LimitSource::Desktop};
            check(selectDial(mixed, t + 355) == Dial{1, 42, false, 76, true}, "Live weekly value and dimmed outer ring are independent");
        }
        retry.result(4,100);
        check(!retry.ready(15099) && retry.ready(15100),"Transport retry waits for initial backoff");
        retry.result(4,15100);bool second=retry.due==60100;
        retry.result(4,60100);bool third=retry.due==180100;
        retry.result(4,180100);
        check(second && third && !retry.due,"Transport retries are bounded");
        for(int error:{0,1,2,3}){
            retry.result(4,1);retry.result(error,2);
            check(!retry.due && !retry.attempt,"No network retry on success, missing setup, login or rate limit");
        }
        S input=S(180000,'x')+"\n中間\n"+S(134000,'y')+"\nlast";
        istringstream stream(input);
        vector<S> lines;
        bool ok=integrated::suffixLines(stream,input.size(),true,[]{},[&](const S &s){lines.push_back(s);});
        check(ok && lines==vector<S>{"中間",S(134000,'y'),"last"},"Block reader skips partial prefix and keeps split and unterminated lines");
        istringstream shortRead("short");
        check(!integrated::suffixLines(shortRead,100,false,[]{},[](const S &){}),"Block reader detects a file truncated while reading");
        int chunks=0;
        istringstream interrupted(input);
        try {integrated::suffixLines(interrupted,input.size(),false,[&]{if(++chunks==2)throw 1;},[](const S &){});}
        catch(int){}
        check(chunks==2,"Superseded reads stop between blocks");
        auto old=codexRoot;
        codexRoot=fs::absolute(L"title-fixture");
        fs::create_directories(codexRoot);
        Event e{};e.conversation="aaaa0000-1111-2222-3333-444444444444";e.id="rest:sample";
        S row=J{{"id",e.conversation},{"thread_name","one"}}.dump();
        S rename=J{{"id",e.conversation},{"thread_name","renamed"}}.dump();
        rename.replace(rename.find("aaaa"),4,"\\u0061\\u0061\\u0061\\u0061");
        check(saveFile(codexRoot/"session_index.jsonl",row+"\n"+rename+"\n"+
              J{{"id","other"},{"thread_name",e.conversation}}.dump()) &&
              integrated::fetch(e,{e.conversation},integrated::ticket.load()).name==L"renamed",
              "Index lookup keeps the last rename and verifies escaped and unrelated IDs");
        codexRoot=old;
        pets::Pet tinyPet;
        tinyPet.dirty=false;tinyPet.last=200;
        pets::boundTo(tinyPet,{-350,320},{-200,-100,-30,40},2);
        check(tinyPet.at.x==-115 && tinyPet.at.y<=36 && tinyPet.dirty && tinyPet.last==0,
              "Tiny negative-origin work area and DPI transition invalidate the card");
    }
    check(packs::displaySize(0) == L"0 B" && packs::displaySize(1023) == L"1023 B", "Byte-sized files");
    check(packs::displaySize(1024) == L"1.0 KiB" && packs::displaySize(packs::MiB - 1).ends_with(L" KiB"),
          "KiB display boundaries");
    check(packs::displaySize(packs::MiB) == L"1.0 MiB" && packs::displaySize(3 * packs::MiB / 2) == L"1.5 MiB",
          "MiB display boundaries");
    {
        gallery::Item samplePack{};
        samplePack.size = 11430;
        check(manager::gallerySize(samplePack) == L"11.2 KiB", "Small gallery download size");
    }
    ui::layout({-1920, -150, 0, 890}, 1.25f);
    check(ui::panelOrigin().x == -700 && ui::panelOrigin().y == 501, "Compact panel at 125% on second display");
    ui::details = ui::Tasks;
    check(ui::panelOrigin().x == -700 && ui::panelOrigin().y == 172, "Expanded panel at 125% on second display");
    {
        auto old = move(rows[0]);
        vector<TaskRow> sample;
        for (int i = 0; i < 12; ++i) {
            TaskRow t{to_string(i), {}, L"same prompt"};
            t.session = "first";
            sample.push_back(t);
        }
        rows[0] = sample;
        ui::which = 0;
        ui::selected[0] = ui::hoverRow = 5;
        ui::offset[0] = 2;
        auto unrelated = sample[5];
        unrelated.session = "different";
        sample.insert(sample.begin(), unrelated);
        ui::replaceTasks(0, sample);
        check(ui::selected[0] == 6 && ui::offset[0] == 3 && ui::hoverRow == 6,
              "An inserted result preserves the scrolled task and selected conversation");
        sample.erase(sample.begin() + 6);
        ui::replaceTasks(0, sample);
        check(ui::selected[0] < 0 && ui::hoverRow < 0, "A removed selection never jumps to a matching title or foreign ID");
        ui::offset[0] = 0;
        for (int i = 0; i < 4; ++i)
            ui::scrollTasks(-10);
        check(ui::offset[0] == 1 && !ui::taskWheel[0], "Small task panel wheel deltas accumulate");
        ui::scrollTasks(WHEEL_DELTA);
        check(ui::offset[0] == 0, "The task panel wheel clamps at the first row");
        rows[0] = move(old);
        TaskRow incomplete{};
        incomplete.child.total = 17;
        check(incomplete.measured() == 17 && incomplete.lowerBound() && !incomplete.child.hasBreakdown(),
              "A known child and missing parent are a lower bound, not zero input and output");
    }
    testClaudePins();
    check(true, "Claude Code stars, scope, damaged metadata and empty pin validation");
    testCodexPins();
    testPartialCodexSync(check);
    check(true, "Codex Pinned sections, pagination and validation");
    check(true, "Desktop sidebar add, reorder, remove, archive, deduplicate and reject incomplete snapshots");
    bool consistent = true;
    auto audit = [&](bool valid, const char *test) {
        report << test << " " << (valid ? "OK" : "FAIL") << endl;
        consistent &= valid;
    };
    testTurnConsistency(audit);
    check(consistent, "Live and history task consistency");
    testTranscriptWatcher(check);
    testPinsUsage();
    check(true, "Token bar task, alias, message and subagent deduplication");
    logs::testHistoryIndex();
    check(true, "Incremental history index");
    ui::layout({0, 0, 1024, 768}, 2.f);
    check(ui::panelOrigin().y == 16 && ui::panelOrigin().x > 0, "Panel fits small work area");
    ui::details = ui::None;
    check(ui::panelOrigin().y + lround(ui::panelHeight() * ui::scale) == 752, "Compact panel keeps bottom margin");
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
    check(nav::cl::desktopImage(L"C:\\Local\\Claude\\app-1\\Claude.exe",L"",L"C:\\Local") &&
          !nav::cl::desktopImage(L"C:\\Other\\Claude\\app-1\\Claude.exe",L"",L"C:\\Local") &&
          nav::cl::desktopImage(L"C:\\App\\Claude.exe",L"Claude_pzs8sxrjxfjjc",L"") &&
          !nav::cl::desktopImage(L"C:\\App\\Claude.exe",L"Other",L""),
          "Desktop foreground handoff requires the expected installation root or package family");
    testClaudeDesktopDetection(check);
    testClaudeReplyText(check);
    testClaudePreview61(check);
    testClaudeContext(check);
    testClaudeContinuation(check);
    testClaudeBoundaries(check);
    testClaudeRegistry(check);
    testClaudeBranches(check);
    testStatusLine(check);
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
        check(stub.sleeping() && !stub.exitAt, "Opening a finished chat puts the companion to sleep");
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
    check(disabled.sleeping() && !disabled.exitAt && !disabled.request, "Opt out sleeps without navigation");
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
    const auto [releaseMajor, releaseMinor, releasePatch] = packs::appVersion;
    const auto currentTag = format("v{}.{}.{}", releaseMajor, releaseMinor, releasePatch);
    const auto futureTag = format("v{}.{}.{}", releaseMajor, releaseMinor, releasePatch + 1);
    J current = {{"tag_name", currentTag}, {"assets", J::array({asset})}};
    check(updates::decode(current).tag.empty(), "Ignore current release");
    J future = {{"tag_name", futureTag}, {"assets", J::array({asset})}};
    check(updates::decode(future).tag == futureTag, "Accept next Windows x64 release");
    future["assets"][0].erase("digest");
    check(updates::decode(future).tag.empty(), "Ignore release without checksum");
    demoData();
    {
        int saved=pref.lang;
        for(int lang:{1,2}) for(float scale:{1.f,1.25f,2.f}) {
            pref.lang=lang;
            petMenu::Menu popup;
            popup.setup(lang==1?1:0,"codex:01234567-1234-5678-9123-0123456789ab");
            check(popup.items.size()==2 && popup.items.front().id==3 && popup.items.back().id==1,
                  "Companion menu preserves put away and pin actions");
            popup.items.push_back({2,tr(L"Hide in AI Monitor",L"僅在 AI Monitor 隱藏")});
            RECT area{-850,30,0,690};
            for(POINT pt:{POINT{-849,30},POINT{-1,689}}) {
                popup.place(pt,area,scale);
                check(popup.at.x>=area.left && popup.at.y>=area.top &&
                      popup.at.x+ceil(popup.width*scale)<=area.right &&
                      popup.at.y+ceil(popup.height()*scale)<=area.bottom,"Glass menu fits work area");
            }
            check(popup.hit(30,26)==0 && popup.hit(30,49)==-1 &&
                  popup.hit(30,73)==1 && popup.hit(30,115)==2,"Glass menu ignores divider");
            popup.hot=1;
            popup.keyboard=scale==1.25f;
            petMenu::draw(popup);
            check(!glassTest::alphaAt(petMenu::pane,0,0) && glassTest::median(petMenu::pane)<255,
                  "Companion menu keeps transparent corners and glass");
            if(lang==2 && scale==1.f) glassTest::example(petMenu::pane,L"pet-menu.png");
            if(lang==2 && scale==1.25f) glassTest::example(petMenu::pane,L"pet-menu-focus.png",1);
            if(lang==1 && scale==2.f) glassTest::example(petMenu::pane,L"pet-menu-en.png",-1);
            namespace rail=tokenbar::railMenu;
            rail::Menu menu;
            menu.provider=lang==1?1:0;
            menu.pin=menu.provider?"claude-cli:01234567-1234-5678-9123-0123456789ab":
                                   "codex:01234567-1234-5678-9123-0123456789ab";
            menu.root();menu.place({-1,689},area,scale);
            menu.hot=menu.split;menu.keyboard=scale==1.25f;
            check(menu.hit(28,menu.top(menu.split)+10)==menu.split &&
                  menu.hit(28,menu.top(menu.split)-3)==-1 && menu.at.y>=area.top &&
                  menu.at.x+ceil(menu.width*menu.scale)<=area.right,"Rail glass menu fits DPI and ignores separator");
            rail::draw(menu);
            check(!glassTest::alphaAt(rail::pane,0,0) && glassTest::median(rail::pane)<255,
                  "Rail glass popup preserves translucent corners and surface");
            if(scale==2.f && lang==2)glassTest::example(rail::pane,L"bar-popup.png");
            if(scale==1.25f && lang==2)glassTest::example(rail::pane,L"bar-popup-focus.png",1);
            if(scale==2.f && lang==1)glassTest::example(rail::pane,L"bar-popup-en.png",-1);
            rail::Menu list;
            list.page=0;
            for(int i=0;i<20;++i) list.rows.push_back({rail::Recent,W(48,L'W'),false,menu.pin});
            list.place({-10,655},area,scale);
            list.focus(19);
            check(list.offset+list.count==20 && list.hit(25,list.top(19)+4)==19 &&
                  list.hit(20,17)==-2 && list.height()*list.scale<=660,"Recent pin list scrolls to last entry and keeps Back");
        }
        pref.lang=saved;
    }
    testClaudeQuota(check);
    testTide(check);
    pref.light = false;
    pref.lang = 2;
    pref.alpha = 75;
    auto visible = [](ui::Action id) {
        return any_of(ui::targets.begin(), ui::targets.end(), [=](auto &t) { return t.id == id; });
    };
    auto dual = quotas[0];
    auto weekly = codexQuota(parse(R"({"rateLimits":{"primary":{"windowDurationMins":10080,"usedPercent":27}}})"));
    auto trayBoth = codexQuota(parse(R"({"rateLimits":{"primary":{"windowDurationMins":10080,"usedPercent":27},"secondary":{"windowDurationMins":300,"usedPercent":82}}})"));
    check(tide::gauge(trayBoth) == tide::Gauge{73,18} && tide::gauge(weekly) == tide::Gauge{73,-1},
          "Codex tray reads both periods regardless of API order and supports weekly only");
    trayBoth.period[0].left = 0;
    check(tide::gauge(trayBoth) == tide::Gauge{73,0}, "Codex tray keeps an exhausted five-hour window");
    auto blockedWeek = codexQuota(parse(R"({"rateLimits":{"primary":{"windowDurationMins":300,"usedPercent":12},"secondary":{"windowDurationMins":10080,"usedPercent":100,"resetsAt":1234567890}}})"));
    check(tide::gauge(blockedWeek)==tide::Gauge{0,-1} && blockedWeek.period[1].reset==1234567890 &&
          blockedWeek.period[0].left==88, "Codex tray shows exhausted week and its reset over remaining five hours");
    blockedWeek.period[1].left=1;
    check(tide::gauge(blockedWeek)==tide::Gauge{1,88}, "Tray restores tick as soon as weekly quota recovers");
    check(ui::singleWeek(0, weekly) && !ui::singleWeek(1, weekly) && !ui::singleWeek(0, dual),
          "Only weekly Codex data triggers the single gauge");
    weekly.period[1].reset = epoch() + 274000;
    quotas[0] = weekly;
    ui::draw();
    glassTest::example(ui::screen, L"usage-weekly.png");
    {
        logs::Reader reader, agent;
        reader.live=agent.live=agent.claude=true;
        Event last{};
        reader.emit=agent.emit=[&](Event e){last=move(e);};
        reader.line(R"({"type":"session_meta","payload":{"id":"one","originator":"Codex Desktop"}})");
        reader.line(R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"a"}})");
        reader.line(R"({"type":"event_msg","payload":{"type":"request_user_input","turn_id":"a","call_id":"call","questions":[{"question":"使用哪一種格式？","options":[{"label":"Markdown"}]}]}})");
        check(last.phase==Wait && last.summary.find(L"Markdown")!=W::npos, "Codex question and choices");
        reader.line(R"({"type":"event_msg","payload":{"type":"item_completed","turn_id":"a"}})");
        check(last.phase==Wait, "Work pulses do not hide a question");
        reader.line(R"({"type":"event_msg","payload":{"type":"user_input_response","turn_id":"a","call_id":"call"}})");
        check(last.phase==Work && last.summary.empty(), "Codex answer clears question");
        reader.line(R"({"type":"response_item","payload":{"type":"function_call","name":"request_user_input","call_id":"b","arguments":"{\"questions\":[{\"question\":\"Choice\"}]}"}})");
        check(last.phase==Wait && last.summary==L"Choice","Codex tool question");
        reader.line(R"({"type":"response_item","payload":{"type":"function_call_output","call_id":"b"}})");
        check(last.phase==Work,"Codex tool answer");
        reader.line(R"({"type":"turn_context","payload":{"turn_id":"a","model":"gpt-6.3-astra"}})");
        reader.line(R"({"type":"event_msg","payload":{"type":"token_count","info":{"last_token_usage":{"total_tokens":24776},"total_token_usage":{"total_tokens":900000},"model_context_window":258400}}})");
        check(last.context.model==L"gpt-6.3-astra" && last.context.used==24776 && last.context.capacity==258400 &&
              last.context.display().ends_with(L"10%"),"Context uses last request, not cumulative usage");
        check(ContextInfo{}.display().ends_with(L"—"),"No invented context percentage");
        integrated::context=last.context;
        reader.line(R"({"type":"turn_context","payload":{"turn_id":"other","model":"foreign"}})");
        check(reader.context.model==L"gpt-6.3-astra","Foreign model change does not override the active turn");
        reader.line(R"({"type":"response_item","payload":{"type":"function_call","name":"request_user_input_async","call_id":"c","arguments":"{\"questions\":[{\"title\":\"Which sample colour?\",\"options\":[\"Mint\",\"Amber\"]}]}"}})");
        check(last.phase==Wait && last.query.id=="c" && last.query.options==vector<W>{L"Mint",L"Amber"},"Codex asynchronous choices");
        reader.line(R"({"type":"response_item","payload":{"type":"function_call_output","call_id":"c","output":"{\"accepted\":true}"}})");
        check(reader.waiting && last.query.id=="c","Tool acceptance is not a user answer");
        reader.line(R"({"type":"event_msg","payload":{"type":"item_completed","turn_id":"a","item":{"type":"AgentMessage","delivery":"async","id":"c","questions":[{"title":"Which sample colour?","options":["Mint","Amber"]}]}}})");
        integrated::who=0;
        integrated::session="01234567-1234-5678-9123-0123456789ab";
        integrated::live=integrated::waiting=integrated::external=true;
        integrated::title=L"AI Monitor";
        integrated::pendingQuestion=last.query;
        integrated::reply.body=last.summary;
        integrated::prepare();
        integrated::draw(1);
        glassTest::example(integrated::surface,L"codex-answer.png");
        auto headerTint=[](bool mint) {
            auto &surface=integrated::surface;
            for(int y=16;y<40;y++) for(int x=28;x<130;x++) {
                DWORD rgb=surface.row(y)[x];
                int r=(rgb>>16)&255,g=(rgb>>8)&255,b=rgb&255;
                if(mint ? g>210 && g-r>75 && b>160 : r>210 && r-b>75) return true;
            }
            return false;
        };
        check(headerTint(true),"Waiting Codex keeps its mint provider label");
        check(integrated::hit(650,565)==2 && integrated::hit(420,565)==3,"Waiting prompts open original app or copy only");
        check(integrated::imagePath(L"https://example.com/x.png").empty() &&
              integrated::imagePath(L"//server/share/demo.png").empty() &&
              integrated::imagePath(L"C:/tmp/demo.png:stream.jpg").empty(),"No network or stream targets");
        check(integrated::imagePath(L"C:/tmp/demo%20(2).png")==L"C:\\tmp\\demo (2).png","Image path supports spaces and parentheses");
        integrated::Document md;
        md.markdown(L"## Title\n**Bold** and `inline`\n- 42");
        check(md.text==L"Title\nBold and inline\n•  42\n" && md.spans.size()==3,"Markdown formatted for reading");
        reader.line(R"({"type":"event_msg","payload":{"type":"item_completed","turn_id":"a","item":{"type":"UserMessage","content":[{"type":"text","text":"<send_user_message_question_reply>\n[{\"questionItemId\":\"[\\\"request_user_input_async\\\",\\\"c\\\"]\",\"answer\":\"Mint\"}]\n</send_user_message_question_reply>"}]}}})");
        check(last.phase==Work && !reader.waiting && last.query.title.empty(),"Matching async reply resumes Codex");
        reader.line(R"({"type":"event_msg","payload":{"type":"request_user_input","call_id":"many","questions":[{"title":"A"},{"title":"B"}]}})");
        check(last.phase==Wait && last.query.title.empty(),"Multi-question forms require the original application");
        integrated::pendingQuestion={};
        reader.line(R"({"type":"event_msg","payload":{"type":"exec_approval_request","turn_id":"a","command":"PRIVATE"}})");
        check(last.phase==Wait && last.summary.empty() && last.query.title.empty(),"Approval request excludes command");
        reader.line(R"({"type":"event_msg","payload":{"type":"task_complete","turn_id":"a"}})");
        check(last.phase==Done && !reader.waiting,"Completion clears approval");
        agent.line(R"({"sessionId":"one","uuid":"u","type":"user","message":{"content":"Ask"}})");
        agent.line(R"({"sessionId":"one","uuid":"a","type":"assistant","message":{"content":[{"type":"tool_use","name":"AskUserQuestion","id":"q","input":{"questions":[{"question":"希望用哪種格式整理報告？","options":[{"label":"Summary"},{"label":"Report"}]}]}}],"stop_reason":"tool_use"}})");
        check(last.phase==Wait && last.summary.find(L"Summary")!=W::npos,"Claude question with options");
        integrated::context={};
        integrated::who=1;
        integrated::live=integrated::waiting=integrated::external=true;
        integrated::title=L"AI Monitor";
        integrated::reply.body=last.summary;
        integrated::prepare();
        integrated::draw(1);
        glassTest::example(integrated::surface,L"integrated-question.png");
        check(headerTint(false),"Waiting Claude keeps its apricot provider label");
        integrated::who=0;
        integrated::live=integrated::waiting=integrated::external=false;
        agent.line(R"({"sessionId":"one","uuid":"u2","type":"user","message":{"content":[{"type":"tool_result","tool_use_id":"other"}]}})");
        check(last.phase==Wait, "Unrelated tool result keeps Claude waiting");
        agent.line(R"({"sessionId":"one","uuid":"u3","type":"user","message":{"content":[{"type":"tool_result","tool_use_id":"q"}]}})");
        check(last.phase==Work && last.summary.empty(), "Matching tool result clears Claude question");
        agent.line(R"({"sessionId":"one","uuid":"end","type":"assistant","message":{"content":"done","stop_reason":"end_turn"}})");
        {
            const S id="11111111-1111-4111-8111-111111111111", segment="22222222-2222-4222-8222-222222222222";
            const W base=L"rollout-2026-12-07T11-34-03-"+wide(id)+L".jsonl";
            const W continuation=L"rollout-2026-12-12T09-57-51-"+wide(id)+L"_"+wide(segment)+L".jsonl";
            check(integrated::codexFile(base+L".zst",id) && integrated::codexFile(continuation,id) &&
                  integrated::codexFile(continuation+L".zst",id) && !integrated::codexFile(continuation,segment),
                  "Codex segment suffix is not the conversation ID");
            auto previous=codexRoot;
            codexRoot=fs::current_path()/(L"recall-"+to_wstring(ms()));
            auto dir=codexRoot/L"sessions";
            fs::create_directories(dir);
            auto header=[&](const S &thread) {return J{{"type","session_meta"},{"payload",{{"id",thread}}}}.dump()+"\n";};
            auto terminal=[](const S &answer) {
                return J{{"type","event_msg"},{"payload",{{"type","task_complete"},{"turn_id",answer},{"last_agent_message",answer}}}}.dump()+"\n";
            };
            auto newer=header(id)+S(1100000,' ')+"\n"+terminal("latest")+
                R"({"type":"turn_context","payload":{"model":"current"}})" "\n"
                R"({"type":"event_msg","payload":{"type":"token_count","info":{"last_token_usage":{"total_tokens":23},"model_context_window":100}}})" "\n";
            check(saveFile(dir/continuation,newer) && saveFile(dir/base,header(id)+terminal("old")),
                  "Older rollout copied after continuation");
            check(saveFile(dir/(L"rollout-2026-12-20T01-00-00-"+wide(id)+L".jsonl"),header(segment)+terminal("foreign")),
                  "Fixture with misleading filename");
            pins::Item pin{};
            pin.key="codex:"+id;
            Event recall{};
            recall.id="rest:"+pin.key;
            recall.target=pins::target(pin);
            recall.conversation=recall.target.session;
            auto result=integrated::fetch(recall,pins::store.sessions(pin.key),integrated::ticket.load());
            check(result.match && result.body==L"latest" && result.context.model==L"current" && result.context.used==23,
                  "Sleeping companion reads latest continuation with matching header and context");
            recall.phase=Done;
            recall.id="cx:old";
            result=integrated::fetch(recall,{id},integrated::ticket.load());
            check(result.body==L"old","Explicit completed turn still reads its own segment");
            codexRoot=previous;
        }
        {
            logs::Tasks tasks;
            logs::Reader history;
            history.tasks=&tasks;
            integrated::Reply receiver;
            receiver.session="receiver";
            for (S line:{
                 R"({"type":"session_meta","payload":{"originator":"Codex Desktop","id":"receiver","source":"desktop"}})",
                 R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"handoff","root_turn_id":"sender","turn_attribution":{"turn_trigger":"app_tool_send_message","parent_turn_id":"sender","root_turn_id":"sender"}}})",
                 R"({"type":"token_usage_record","payload":{"turn_id":"handoff","root_turn_id":"sender","turn_token_usage":{"input_tokens":21,"output_tokens":4}}})",
                 R"({"type":"event_msg","payload":{"type":"task_complete","turn_id":"handoff","root_turn_id":"sender","last_agent_message":"receiver reply"}})"}) {
                history.line(line);
                receiver.read(parse(line),false,"cx:handoff");
            }
            check(tasks.contains("handoff") && tasks.at("handoff").parent.empty() && tasks.at("handoff").delegated &&
                  tasks.at("handoff").used.total==25 && !history.nested.contains("handoff"),
                  "Cross-thread handoff bills the receiver once even without a user message");
            check(receiver.match && receiver.body==L"receiver reply","Handoff displays receiver reply");
        }
        {
            logs::Timeline timeline;
            logs::Reader liveReader;
            liveReader.live=true;
            liveReader.emit=[&](Event event){ timeline.add(event.updateAt,event.update); };
            integrated::Reply replay;
            replay.session="alpha";
            auto feed=[&](S line){
                liveReader.line(line);
                replay.read(parse(line),false,"cx:a");
            };
            feed(R"({"type":"session_meta","payload":{"id":"alpha","originator":"Codex Desktop"}})");
            feed(R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"a"}})");
            feed(R"({"timestamp":"2026-12-20T12:00:01Z","type":"event_msg","payload":{"type":"agent_message","turn_id":"a","phase":"commentary","message":"First"}})");
            check(timeline.rows.size()==1 && timeline.rows[0].at>0,"Timestamped public Codex commentary");
            feed(R"({"type":"response_item","payload":{"type":"message","role":"assistant","phase":"commentary","content":[{"type":"output_text","text":"First"}]}})");
            feed(R"({"type":"event_msg","payload":{"type":"agent_message","turn_id":"b","phase":"commentary","message":"foreign"}})");
            feed(R"({"type":"event_msg","payload":{"type":"agent_reasoning","phase":"commentary","message":"hidden"}})");
            feed(R"({"type":"event_msg","payload":{"type":"item_completed","turn_id":"a","item":{"type":"AgentMessage","phase":"commentary","content":[{"type":"text","text":"Second"}]}}})");
            feed(R"({"type":"response_item","payload":{"type":"message","role":"assistant","phase":"commentary","content":[{"type":"output_text","text":"Third"}]}})");
            feed(R"({"type":"event_msg","payload":{"type":"task_complete","turn_id":"a","last_agent_message":"Done"}})");
            check(timeline.rows.size()==3 && timeline.rows.back().text==L"Third","Live commentary only once across event formats");
            check(replay.trail.rows.size()==3 && replay.trail.rows[1].text==L"Second" && replay.body==L"Done","Completed timeline separate from answer");
            feed(R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"b"}})");
            feed(R"({"type":"event_msg","payload":{"type":"agent_message","phase":"commentary","message":"not a"}})");
            check(replay.trail.rows.size()==3,"Another task does not overwrite requested history");
            logs::Reader bot;
            bot.live=bot.claude=true;
            timeline={};
            bot.emit=liveReader.emit;
            integrated::Reply history;
            history.session="test";
            for(auto line:{
                R"({"type":"user","uuid":"u","sessionId":"test","message":{"content":"test"}})",
                R"({"type":"assistant","uuid":"a","sessionId":"test","message":{"stop_reason":"tool_use","content":[{"type":"thinking","text":"hidden"},{"type":"text","text":"Visible"},{"type":"tool_use","text":"hidden"}]}})",
                R"({"type":"assistant","uuid":"child","sessionId":"test","isSidechain":true,"message":{"content":"hidden"}})",
                R"({"type":"assistant","uuid":"b","sessionId":"test","message":{"stop_reason":"end_turn","content":"Result"}})"}) {
                bot.line(line);
                history.read(parse(line),true,"cl:test:u");
            }
            check(timeline.rows.size()==1 && timeline.rows.front().text==L"Visible","Claude public progress excludes thinking, tools, children and result");
            check(history.trail.rows.size()==1 && history.trail.rows.front().text==L"Visible" && history.body==L"Result","Claude replay matches live narration");
        }
        testClaudeTurns(check);
        integrated::Reply r;
        r.session="one";
        r.read(parse(R"({"type":"session_meta","payload":{"id":"one"}})"),false,"cx:a");
        r.read(parse(R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"a"}})"),false,"cx:a");
        r.read(parse(R"({"type":"event_msg","payload":{"type":"item_completed","turn_id":"a","item":{"type":"UserMessage","content":[{"type":"text","text":"First prompt"}]}}})"),false,"cx:a");
        W full(320,L'字');
        J row={{"type","event_msg"},{"payload",{{"type","task_complete"},{"turn_id","a"},{"last_agent_message",utf(full)}}}};
        r.read(row,false,"cx:a");
        check(r.prompt==L"First prompt" && r.resultId=="cx:a","Codex result keeps its original prompt");
        check(r.body==full,"Full Unicode reply without excerpt truncation");
        row["payload"]["turn_id"]="b";
        row["payload"]["last_agent_message"]="wrong";
        r.read(row,false,"cx:a");
        check(r.body==full,"Other Codex turns excluded");
        r.read(parse(R"({"sessionId":"one","type":"assistant","message":{"content":[{"type":"thinking","text":"hidden"},{"type":"text","text":"OK"}],"stop_reason":"end_turn"}})"),true,"");
        check(r.body==L"OK","Only public Claude assistant text");
        r.read(parse(R"({"sessionId":"one","isSidechain":true,"type":"assistant","message":{"content":"hidden","stop_reason":"end_turn"}})"),true,"");
        check(r.body==L"OK","Sidechain cannot replace main reply");
        r.read(parse(R"({"sessionId":"one","type":"user","uuid":"ask","message":{"content":[{"type":"image"}]}})"),true,"cl:one:ask");
        r.read(parse(R"({"sessionId":"one","type":"assistant","message":{"content":[{"type":"text","text":"A"},{"type":"tool_use","text":"hidden"},{"type":"text","text":"B"}],"stop_reason":"end_turn"}})"),true,"cl:one:ask");
        check(r.body==L"A\nB","Claude image prompt and multi-block answer");
        r.read(parse(R"({"type":"event_msg","payload":{"type":"task_complete","root_turn_id":"a","turn_id":"helper","last_agent_message":"hidden"}})"),false,"");
        check(r.body==L"A\nB","Codex helper cannot replace the parent answer");
        r.read(parse(R"({"sessionId":"one","type":"user","uuid":"older","message":{"content":"Original"}})"),true,"cl:one:older");
        r.read(parse(R"({"sessionId":"one","type":"assistant","message":{"content":"Answer","stop_reason":"end_turn"}})"),true,"cl:one:older");
        check(r.prompt==L"Original" && r.body==L"Answer" && r.resultId=="cl:one:older","Claude result keeps its original prompt");
        integrated::external=true;
        integrated::context={L"GPT-6.3 Astra",24776,258400};
        check(integrated::hit(650,565)==2,"Open original app is the only primary action");
        {

            integrated::reply={};integrated::live=true;
            integrated::title=L"AI Monitor 工作區";
            integrated::reply.prompt=L"Compare the changes.";
            integrated::reply.trail.add(1797813240,L"已比對兩次建置結果，新版多了 30 項測試。");
            integrated::reply.trail.add(1797813256,L"測試已通過，接著檢查不同視窗大小下的畫面配置。");
            integrated::reply.trail.add(1797813280,L"我正在整理比較表，並準備介面預覽圖。");
            integrated::subtitle=integrated::stats(43000,2460);
            integrated::prepare();integrated::draw(1);
            glassTest::example(integrated::surface,L"result-live.png");
            check(integrated::document.text.find(L"比較表")!=W::npos && integrated::pulseY>0,"Live timeline layout");
            integrated::live=false;
            integrated::reply.body=L"Complete";
            integrated::prepare();
            check(integrated::document.text.find(L"比較表")==W::npos && integrated::hit(integrated::width-120,117)==integrated::trailButton,"Progress collapsed above result");
            integrated::showTrail=true;
            integrated::prepare();
            check(integrated::document.text.find(L"比較表")<integrated::document.text.find(L"Complete"),"Progress disclosed before final reply");
            integrated::resetTrail();integrated::reply={};
        }
        integrated::example();
        integrated::subtitle=integrated::stats(9000,2800);
        integrated::prepare();
        integrated::draw(1);
        glassTest::example(integrated::surface,L"integrated-chat.png");
        {
            auto &doc=integrated::document;
            check(doc.blocks.size()==1 && doc.blocks[0].source.starts_with(L"def report(count):\n    return") &&
                doc.blocks[0].source.ends_with(L"print(report(727))\n"),"Code preserves spaces and final newline");
            check(doc.grids.size()==3 && doc.grids[0].header && doc.grids[1].cells.size()==3 &&
                doc.selection(0,UINT32(doc.text.size())).find(L"Preview 3\t697")!=W::npos,"Table cells copy as TSV");
            check(integrated::splitCells(L"|a\\|b|c|")[0]==L"a|b","Table escaped pipes");
            check(doc.links.size()==1 && !doc.links.front().web &&
                integrated::localPath(L"/D:/work/a%20b.cpp#L24")==L"D:\\work\\a b.cpp","Local link with line number");
            check(integrated::webAddress(L"https://example.com/docs") &&
                !integrated::webAddress(L"file://server/x") && !integrated::webAddress(L"javascript:alert()") &&
                !integrated::webAddress(L"https://user:pass@example.com/"),"Only direct web links accepted");
            check(integrated::contentHit(613,integrated::contentY+doc.blocks[0].y+10)==integrated::copyBase,"Copy code hit region");
            check(doc.images.size()==2,"Multiple pictures in result");
            integrated::viewer.show(0);
            integrated::viewer.magnify(20);
            check(integrated::viewer.zoom==8,"Image zoom cap");
            integrated::viewer.magnify(.001f);
            check(integrated::viewer.zoom==1 && !integrated::viewer.x,"Image fit reset");
            integrated::viewer.show(1);
            integrated::draw(1);
            glassTest::example(integrated::surface,L"task-zoom.png");
            integrated::viewer={};
            integrated::offset=integrated::photos.front().y-70;
            integrated::draw(1);
            glassTest::example(integrated::surface,L"task-links.png");
        }
        {
            using namespace integrated;
            auto lang=pref.lang;
            auto pinned=pref.resultPinned;
            pref.resultPinned=true;
            integrated::hover=pinButton;
            integrated::draw(1);
            glassTest::example(integrated::surface,L"result-pinned.png");
            pref.resultPinned=false;
            pref.lang=1;
            integrated::width=minW;integrated::height=minH;
            integrated::prepare();
            integrated::draw(1.25f);
            glassTest::example(integrated::surface,L"result-compact.png",1);
            check(integrated::hit(pinX()+16,32)==pinButton && integrated::hit(continueX()+30,minH-40)==2 &&
                  integrated::hit(copyX()+18,minH-40)==3,"Narrow preview controls stay separate");
            check(integrated::layout->GetMaxWidth()==minW-84 && integrated::limit>0,"Compact result reflows with scrolling");
            check(edgesAt(3,50)==LeftEdge && edgesAt(minW-4,50)==RightEdge && edgesAt(100,3)==TopEdge &&
                  edgesAt(100,minH-4)==BottomEdge && edgesAt(13,15)==5 && edgesAt(minW-13,14)==6 &&
                  edgesAt(13,minH-15)==9 && edgesAt(minW-13,minH-15)==10,"All eight result resize zones");
            for(float scale:{1.f,1.25f,2.f}) {
                Sizing drag{LeftEdge|TopEdge,{-1500,150,-300,1100},{-1920,0,0,1200},{-1500,150},{-100,1180}};
                auto shrunk=resizeRect(drag,scale);
                check(shrunk.right==-300 && shrunk.bottom==1100 && shrunk.right-shrunk.left==ceil(minW*scale) &&
                      shrunk.bottom-shrunk.top==ceil(minH*scale),"Top left resize respects minimum at DPI");
                drag.latest={-2222,-120};
                auto large=resizeRect(drag,scale);
                check(large.left==-1920 && large.top==0,"Drag stays in negative monitor work area");
            }
            pref.lang=lang;pref.resultPinned=pinned;
            integrated::width=930;integrated::height=720;
            integrated::prepare();
            integrated::draw(1);
            glassTest::example(integrated::surface,L"result-wide.png",-1);
            check(integrated::layout->GetMaxWidth()==846 && bodyWidth()>662,"Wide preview uses extra space");
            integrated::viewer.show(0);
            integrated::viewer.magnify(2);
            integrated::width=defaultW;integrated::height=defaultH;
            reflow();
            check(integrated::viewer.active() && integrated::viewer.zoom==2,"Zoom survives window resize");
            integrated::viewer={};
        }
        {
            auto png=fs::absolute(L"usage-weekly.png").wstring();
            W body=L"## "+tr(L"Quota overview",L"額度總覽")+L"\n!["+tr(L"Usage panel",L"用量面板")+L"]("+png+L")";
            vector<integrated::Photo> photos;
            thread([&]{ photos=integrated::pictures(body,integrated::ticket.load()); }).join();
            check(photos.size()==1 && !photos[0].image.pixels.empty(),"Decode linked PNG off UI thread");
            integrated::Reply withPhoto;
            withPhoto.body=body;
            withPhoto.prompt=tr(L"Show me the new panel.",L"請展示新版用量面板。");
            integrated::applyPage(move(withPhoto),move(photos),false);
            check(integrated::document.images.size()==1 && integrated::photos[0].h>0,"Reserve space for image");
            for(float scale:{1.25f,2.f,1.f}) {
                integrated::draw(scale);
                check(integrated::surface.w==int(ceil(integrated::width*scale)),"Result viewer DPI");
            }
            glassTest::example(integrated::surface,L"task-image.png",1);
            integrated::photos.clear();
            for(int provider : {0,1}) {
                namespace r=integrated;
                auto previous=move(rows[provider]);
                auto oldSubtitle=r::subtitle;
                auto oldReply=move(r::reply);
                TaskRow current{};
                current.session="alpha";current.id="job";current.began=1800000000;current.end=current.began+512;
                current.known=true;current.used.total=12208850;
                auto older=current;older.id="older";older.began=0;older.known=false;
                rows[provider]={current,older};
                Event event{provider,Done,provider?"cl:alpha:job":"cx:job",{},"alpha"};
                event.duration=512750;
                r::buildPages(event,{"alpha"});
                r::Reply result;result.match=true;result.session="alpha";result.resultId=event.id;result.body=L"Done";
                r::subtitle=r::stats(event.duration,-1);
                r::applyPage(move(result),{},true);
                check(r::subtitle==L"8m 32s   ·   12,208,850 tokens" && r::pages.size()==2 &&
                      r::pages[1].stats==L"—",provider?"Claude history backfill preserves duration and tokens":
                      "Codex history backfill preserves duration and tokens");
                rows[provider][0].began=0;
                r::buildPages(event,{"alpha"});
                check(r::pages.front().stats==r::subtitle,"Missing start keeps matching live duration");
                event.conversation="beta";
                r::buildPages(event,{"alpha"});
                check(r::pages.front().stats==L"—   ·   12,208,850 tokens","No timing borrowed across conversations");
                rows[provider]=move(previous);r::subtitle=oldSubtitle;r::reply=move(oldReply);
            }
            auto saved=move(rows[0]);
            TaskRow first{};first.id="1";first.session="alpha";first.end=20;
            auto second=first;second.id="2";second.end=10;
            auto foreign=first;foreign.session="beta";foreign.id="3";
            rows[0]={first,foreign,first,second};
            integrated::buildPages(Event{0},{"alpha"});
            check(integrated::pages.size()==2 && integrated::pages[0].id=="cx:1" &&
                  integrated::pages[1].id=="cx:2","History isolates the thread and deduplicates turns");
            integrated::Reply incoming;
            incoming.session="alpha";incoming.resultId="cx:2";
            integrated::locatePage(incoming);
            check(integrated::indexNow==1 && integrated::pages.size()==2,"Existing reply keeps its history position");
            incoming.resultId="cx:4";
            integrated::locatePage(incoming);
            check(integrated::indexNow==0 && integrated::pages.front().id=="cx:4","New reply selects its own prompt and statistics");
            integrated::pages.erase(integrated::pages.begin());
            integrated::PageReads queue;
            vector<int> seen;
            bool one=true;
            queue.enqueue([&]{
                seen.push_back(0);
                for(int i=1;i<=10000;++i)
                    if(queue.enqueue([&,i]{seen.push_back(i);})) one=false;
            });
            thread([&]{queue.drain();}).join();
            check(one && seen==vector<int>{0,10000},"Ten thousand rapid page changes keep only the last pending read");
            bool restarted=queue.enqueue([&]{seen.push_back(10001);});
            queue.drain();
            check(restarted && seen.back()==10001 && !queue.active,"Idle page reader restarts without losing work");
            rows[0]=move(saved);
        }
        integrated::external=false;
        integrated::session.clear();
        integrated::context={};
        integrated::reply.body=W(6000,L'文');
        integrated::prepare();
        check(integrated::limit>0,"Long replies scroll");
        {
            namespace findUI = integrated::search;
            auto &s=findUI::state;
            auto &r=integrated::reply;
            integrated::resetTrail();
            integrated::live=integrated::waiting=false;
            r={};r.prompt=L"Build prompt";
            r.trail.add(1797813280,L"Build started · 建置開始");
            r.body=L"## Build report\n| Step | Result |\n|---|---|\n| Build | Passed |\n"
                   L"```cpp\nvoid BUILD() {}\n```\n建置成功。\n";
            integrated::expanded=true;
            integrated::prepare();
            check(integrated::hit(findUI::buttonX()+19,30)==findUI::toggle,"Find button opens separately from page tools");
            s.open=true;s.query=L"build";
            integrated::prepare();
            check(s.matches.size()==4 && s.matches.front().pos<findUI::bodyStart &&
                  s.matches[2].row==1 && s.matches[2].cell==0,
                  "Find indexes collapsed progress, reply, table and code in order without prompt");
            findUI::jump(2);
            integrated::draw(1);
            glassTest::example(integrated::surface,L"result-find.png");
            check(integrated::hit(findUI::controlsX()+15,116)==findUI::previous &&
                  integrated::hit(findUI::controlsX()+52,116)==findUI::next &&
                  integrated::hit(findUI::controlsX()+95,116)==findUI::dismiss,"Find bar controls");
            s.query=L"建置";s.current=0;findUI::indexText();
            check(s.matches.size()==2,"Chinese search spans progress and reply");
            findUI::jump(-1);
            check(s.current==1,"Previous match wraps to last");
            findUI::jump(1);
            check(s.current==0,"Next match wraps to first");
            r.body=L"first 建置\n"+W(6000,L'文')+L"\nlast 建置";
            integrated::prepare();findUI::jump(-1);
            check(s.current==2 && integrated::offset>0 && integrated::offset==integrated::limit,"Find scrolls to last line");
            integrated::width=integrated::minW;integrated::height=integrated::minH;
            integrated::reflow();integrated::draw(1.25f);
            glassTest::example(integrated::surface,L"result-find-compact.png",1);
            check(s.current==2 && integrated::offset==integrated::limit && findUI::countX()>180,
                  "Find keeps current match on compact reflow");
            integrated::width=integrated::defaultW;integrated::height=integrated::defaultH;
            s.query=L"absent";findUI::indexText();findUI::jump(-1);
            check(s.matches.empty() && !s.current,"No match safely ignores navigation");
            s.query.clear();findUI::indexText();
            check(s.matches.empty(),"Empty search clears hits");
            integrated::live=true;
            s.query=L"建置";integrated::prepare();findUI::jump();
            Event update{};update.update=L"建置進度";update.updateAt=1797813290;
            integrated::appendUpdate(update);
            check(!integrated::following && integrated::offset==0 && s.matches.size()==4,"New progress updates search without jumping");
            findUI::clear();
            integrated::live=integrated::expanded=false;integrated::resetTrail();
        }
        {
            namespace result=integrated;
            namespace act=integrated::actions;
            namespace book=integrated::reading;
            auto &r=result::reply;
            r={};
            r.body=L"## 成果報告\n已完成 **資料整理**，共 32 筆。\n```cpp\n  int n = 32;\n```\n"
                   L"[報告](C:/Example/report.md)\n";
            result::prepare();
            check(act::copyValue()==r.body,"Unselected copy preserves original Markdown");
            auto start=UINT32(result::document.text.find(L"資料整理"));
            result::anchor=start+4;result::caret=start;
            check(act::copyValue()==L"資料整理","Reverse selection copies only selected Unicode text");
            check(result::document.blocks.size()==1 && result::document.blocks.front().source==L"  int n = 32;\n",
                  "Code copy keeps indentation independent of selection");
            result::hover=act::exportButton;
            result::draw(1);
            glassTest::example(result::surface,L"result-actions.png");
            check(result::hit(act::folderX()+18,result::height-42)==act::folderButton &&
                  result::hit(act::exportX()+18,result::height-42)==act::exportButton,
                  "Export and reveal actions are distinct");
            result::width=result::minW;result::height=result::minH;
            result::prepare();result::draw(1.25f);
            glassTest::example(result::surface,L"result-actions-compact.png",1);
            check(result::hit(act::exportX()+18,result::height-42)==act::exportButton &&
                  result::hit(result::copyX()+18,result::height-42)==3,"Compact footer preserves copy and export");
            result::live=true;
            check(!act::canExport(),"No partial reply export during live work");
            result::live=false;
            auto folder=fs::temp_directory_path()/("reader-"+to_string(GetCurrentProcessId())+"-"+to_string(ms()));
            fs::create_directory(folder);
            auto output=folder/L"output.md",marks=folder/L"positions.json";
            check(act::writeMarkdown(output,r.body) && readFile(output)==utf(r.body),
                  "UTF-8 Markdown export contains only the reply");
            check(!act::writeMarkdown(folder/L"file.exe",r.body) && !act::writeMarkdown(output,L"") &&
                  readFile(output)==utf(r.body),"Invalid export leaves existing file untouched");
            r.body=L"[web](https://example.com/)\n[missing](C:/missing-aip8/no.md)\n[output]("+output.wstring()+L")";
            result::prepare();
            check(act::firstFile()==output.wstring(),"Reveal skips URLs and missing files");
            r.body=L"[web](https://example.com/)";result::prepare();
            check(!act::hasFiles() && act::firstFile().empty(),"No local folder for web-only reply");
            act::exported=output.wstring();
            check(act::hasFiles() && act::firstFile()==output.wstring(),"Saved Markdown can be located");
            act::exported.clear();
            r.body=W(3000,L'甲')+L"\n閱讀標記\n"+W(3000,L'乙');
            result::prepare();
            result::offset=result::textY(UINT32(result::document.text.find(L"閱讀標記")))+4;
            auto mark=book::capture();
            result::width=result::defaultW;result::height=result::defaultH;
            result::reflow();
            check(abs(result::offset-result::textY(3001)-4)<1,"Reading position tracks text after reflow");
            auto id=book::identity(1,"private-conversation","task-a");
            check(!id.empty() && id!=book::identity(0,"private-conversation","task-a") &&
                  id!=book::identity(1,"private-conversation","task-b") && book::identity(1,"foo","rest:bar").empty(),
                  "Reading positions isolate providers and turns");
            check(book::store(marks,id,&mark) && book::loadMarks(marks).size()==1 &&
                  readFile(marks).find("private-conversation")==S::npos && readFile(marks).find("task-a")==S::npos,
                  "Saved position omits raw identifiers");
            check(book::store(marks,id,nullptr) && book::loadMarks(marks).empty(),"Back at top forgets saved position");
            saveFile(marks,"broken");
            check(book::loadMarks(marks).empty(),"Invalid reading cache is ignored");
            fs::remove(output);fs::remove(marks);fs::remove(folder);
        }
        #include "work_navigator_test.hpp"
        #include "work_ai_test.hpp"
        #include "review_flow_test.hpp"
        integrated::reply={};integrated::pages.clear();
        integrated::prepare();
    }
    check(ui::screen.h == ui::compactHeight && visible(ui::Tasks) && visible(ui::History) &&
              !visible(ui::TaskList) && !visible(ui::Scroll) && !visible(ui::All) && !visible(ui::Copy) &&
              !visible(ui::CSV),
          "Compact overview exposes both switches without hidden controls");
    ui::key(VK_END);
    check(ui::selected[0] == -1 && ui::offset[0] == 0, "Compact mode ignores task navigation keys");
    ui::key(VK_RIGHT);
    check(ui::focus == ui::History && ui::details == ui::None, "Keyboard can focus a closed detail");
    ui::key(VK_RETURN);
    ui::draw();
    check(visible(ui::CSV) && !visible(ui::TaskList) && ui::screen.h == ui::expandedHeight,
          "History expands without task controls");
    ui::key(VK_RETURN);
    ui::draw();
    check(ui::details == ui::None && !visible(ui::Copy), "Enter again folds the same detail");
    ui::act(ui::HelpC);
    ui::draw();
    check(visible(ui::Confirm) && !visible(ui::Tasks) && ui::screen.h == ui::expandedHeight,
          "Setup help uses the full height and blocks the overview");
    ui::key(VK_ESCAPE);
    ui::draw();
    check(ui::screen.h == ui::compactHeight && !ui::dialog, "Dismiss help into compact mode");
    ui::keyboard = false;
    pref.light = true;
    pref.lang = 1;
    ui::draw();
    glassTest::example(ui::screen, L"usage-weekly-light.png");
    pref.light = false;
    pref.lang = 2;
    quotas[0] = dual;
    ui::draw();
    glassTest::example(ui::screen, L"usage-compact.png");
    pref.lang=1;
    ui::draw();
    glassTest::example(ui::screen,L"usage-compact-en.png");
    pref.lang=2;
    ui::act(ui::Tasks);
    ui::draw();
    check(visible(ui::TaskList) && visible(ui::Scroll) && !visible(ui::Copy), "Opening tasks enables its list");
    saveFile(L"tasks.png", ui::screen.png());
    glassTest::example(ui::screen, L"usage-glass.png");
    int normal = glassTest::median(ui::screen);
    int plain = glassTest::alphaAt(ui::screen, 242, 375);
    int fixed = glassTest::alphaAt(ui::screen, 130, 88);
    check(ui::reading.move(198, 302) && !ui::reading.move(215, 330), "Reading tint updates once per pane");
    ui::draw();
    check((ui::contrast || glassTest::alphaAt(ui::screen, 242, 375) > plain + 30) &&
              glassTest::alphaAt(ui::screen, 130, 88) == fixed,
          "Reading tint is local to the task list");
    glassTest::example(ui::screen, L"usage-document.png", 1);
    ui::reading.move();
    auto panelAlpha = [&](int percent) {
        pref.alpha = percent;
        ui::draw();
        return glassTest::median(ui::screen);
    };
    int clear = panelAlpha(20);
    check(!glassTest::alphaAt(ui::screen, 0, 0) && glassTest::alphaAt(ui::screen, 80, 86) > 240,
          "Transparent corners and solid quota ring");
    check(ui::fileVersion().starts_with(wide(currentTag) + L".") &&
              count(ui::fileVersion().begin(), ui::fileVersion().end(), L'.') == 3,
          "Usage footer displays the build number for the current release");
    check(ui::quotaPercent(-1) == L"—" && ui::quotaPercent(0) == L"0%" && ui::quotaPercent(100) == L"100%",
          "Missing quota is distinct from depleted or full");
    auto savedQuota = quotas[0];
    quotas[0] = {{{0, 0}, {100, 0}}, epoch()};
    ui::draw();
    check(!ui::singleWeek(0, quotas[0]) && (ui::contrast || (glassTest::alphaAt(ui::screen, 111, 117) < 240 &&
                                                             glassTest::alphaAt(ui::screen, 172, 117) > 240)),
          "Empty and full quota rings");
    quotas[0] = {{{-1, 0}, {50, epoch() + 120}}, epoch()};
    ui::draw();
    check(!visible(ui::HelpC) && (ui::contrast || (glassTest::alphaAt(ui::screen, 120, 133) > 240 &&
                                                   glassTest::alphaAt(ui::screen, 38, 133) < 240)),
          "Single weekly gauge draws half clockwise when five-hour quota is missing");
    quotas[0].period[1] = {0, 0};
    ui::draw();
    check(ui::singleWeek(0, quotas[0]) && !visible(ui::HelpC), "Weekly zero without reset is valid");
    quotas[0] = {{}, epoch(), 1};
    ui::draw();
    check(!ui::singleWeek(0, quotas[0]) && visible(ui::HelpC), "Missing both periods still offers setup help");
    quotas[0] = savedQuota;
    ui::draw();
    for (auto &b : ui::targets) {
        auto r = b.rect;
        check(glassTest::alphaAt(ui::screen, int((r.left + r.right) / 2), int((r.top + r.bottom) / 2)) > 0,
              "Every usage target stays clickable at minimum opacity");
    }
    int solid = panelAlpha(100);
    check((ui::contrast || (clear < normal && normal < 212)) && solid == 255,
          "Usage controls support clear, reading and opaque materials");
    saveFile(L"glass-alpha.txt", format("Usage: 20% {} / 75% {} / 100% {}\n", clear, normal, solid));
    pref.alpha = 75;
    ui::act(ui::History);
    ui::draw();
    glassTest::example(ui::screen, L"history-glass.png");
    pref.light = true;
    pref.lang = 1;
    ui::draw();
    saveFile(L"history.png", ui::screen.png());
    glassTest::example(ui::screen, L"usage-light.png", -1);
    check(glassui::opaque(0, 0x14273a) == 0xff14273a && glassui::opaque(0xff884422, 0x254799) == 0xff884422,
          "Chart export uses an opaque independent background");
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
    check(updates::testRetirement(), "Update retirement removes only a verified previous build");
    testPackReplacement();
    check(true, "Pack updates preserve active companions and keep official, community and local sources separate");
    gallery::testCatalog();
    check(true, "Gallery validation, compatibility, thumbnails and cache");
    auto settingsPreview = [&](bool english) {
        manager::init();
        bool enabled = pref.tokenBar, fixedQuota = pref.barQuota;
        pref.tokenBar = true;
        pref.barQuota = true;
        for (auto section : {manager::Section::General, manager::Section::Bar, manager::Section::Modules}) {
            manager::navigate(section);
            for (auto [w, h] : {pair{720, 500}, pair{1500, 1050}, pair{1000, 700}}) {
                manager::render(w, h, w == 1500 ? 1.5f : 1.f);
                bool ok = true;
                for (auto &btn : manager::buttons) {
                    auto b = btn.area;
                    ok &= b.left >= 0 && b.top >= 0 && b.right * manager::zoom <= w + 1 &&
                          b.bottom * manager::zoom <= h + 1 &&
                          manager::target((b.left + b.right) / 2, (b.top + b.bottom) / 2) == btn.code;
                }
                check(ok && manager::buttons.size() >= 5 && manager::buttons[0].code == manager::TabGeneral &&
                          manager::buttons[1].code == manager::TabBar &&
                          manager::buttons[2].code == manager::TabModules &&
                          manager::buttons[3].code == manager::TabCreate &&
                          manager::target(w / manager::zoom - 37, 32) == manager::CloseSettings,
                      "Shared navigation and interactive areas fit both languages and DPI");
            }
            auto file = section == manager::Section::General ? (english ? L"settings-en.png" : L"settings.png")
                        : section == manager::Section::Bar
                            ? (english ? L"bar-settings-en.png" : L"bar-settings.png")
                            : (english ? L"packs.png" : L"packs-zh.png");
            saveFile(file, manager::screen.png());
            if (section == manager::Section::Bar) {
                auto previous = move(pins::store);
                auto state = pins::state[0];
                pins::store = {};
                pins::store.cached[0].resize(5);
                pins::store.waitingCodex = 1;
                pins::state[0] = pins::State::Ready;
                manager::render(1000,700,1);
                saveFile(english ? L"bar-sync-en.png" : L"bar-sync.png",manager::screen.png());
                pins::store = move(previous);
                pins::state[0] = state;
                manager::render(1000,700,1);
            }
            if (section == manager::Section::General) {
                if (!ui::contrast) {
                    int alpha = glassTest::median(manager::screen);
                    check(alpha > 60 && alpha < 215 && glassTest::alphaAt(manager::screen, 0, 0) == 0,
                          "Settings keeps per-pixel transparency and rounded corners");
                }
                glassTest::example(manager::screen, english ? L"settings-light.png" : L"settings-glass.png");
                int alpha = glassTest::alphaAt(manager::screen, 354, 404);
                manager::reading.move(240, 140);
                manager::render(1000, 700, 1);
                check(ui::contrast || glassTest::alphaAt(manager::screen, 354, 404) > alpha + 30,
                      "Settings deepens the hovered group");
                manager::reading.move();
                glassTest::example(manager::screen, english ? L"settings-editor.png" : L"settings-document.png",
                                   english ? -1 : 1);
                manager::aiPage::visible=true;
                manager::render(920,640,1);
                glassTest::example(manager::screen,english?L"ai-general-en.png":L"ai-general.png",english?-1:0);
                manager::aiPage::visible=false;
            } else if (!english)
                glassTest::example(manager::screen, section == manager::Section::Bar ? L"settings-bar-glass.png"
                                                                                     : L"modules-glass.png");
        }
        {
            auto &st=pins::store;
            const auto savedSection=manager::current;
            const auto savedDirty=st.dirty;
            const auto savedSync=pref.syncClaudeCodePins;
            const auto savedState=pins::state[1];
            const auto savedGen=pins::generation;
            const auto pending=st.scopePending;
            auto options=move(st.scopeOptions);
            auto savedScope=move(st.claudeScope);
            auto selected=move(st.selectedScope);
            pref.syncClaudeCodePins=true;
            st.claudeScope.clear();
            st.scopeOptions={{updates::hash("alpha"),L"…023186 / …design"},{updates::hash("beta"),L"…041357 / …studio"}};
            st.selectedScope=st.scopeOptions.back().tag;
            manager::navigate(manager::Section::Bar);
            manager::change(manager::option(ui::ScopeNext));
            check(st.claudeScope.empty() && manager::scopeDraft==st.scopeOptions[0].tag,"Scope browsing does not switch workspaces");
            for(auto [w,h]:{pair{720,500},pair{1250,875},pair{2000,1400},pair{1000,700}}) {
                manager::render(w,h,max(1.f,w/1000.f));
                int hits=0;
                for(auto &b:manager::buttons) {
                    if(b.code<manager::option(ui::ScopePrev) || b.code>manager::option(ui::ScopeApply)) continue;
                    auto r=b.area;
                    if(manager::target((r.left+r.right)/2,(r.top+r.bottom)/2)==b.code &&
                       r.right*manager::zoom<=w+1 && r.bottom*manager::zoom<=h+1) ++hits;
                }
                check(hits==3,"Three workspace controls fit the language and scale");
            }
            glassTest::example(manager::screen,english?L"claude-scope-en.png":L"claude-scope.png");
            manager::change(manager::option(ui::ScopeApply));
            check(st.claudeScope==st.scopeOptions[0].tag && st.scopePending &&
                  st.localJson().dump().find("023186")==S::npos,"Apply stores only the tag and waits for matching data");
            pins::chooseClaudeScope("unknown");
            check(st.claudeScope==st.scopeOptions[0].tag,"Unknown workspace ignored");
            manager::change(manager::option(ui::ScopePrev));
            manager::change(manager::option(ui::ScopeApply));
            check(st.claudeScope.empty(),"Automatic mode clears the workspace preference");
            st.scopeOptions=move(options); st.claudeScope=move(savedScope);st.selectedScope=move(selected);
            pref.syncClaudeCodePins=savedSync;
            pins::state[1]=savedState;pins::generation=savedGen;st.scopePending=pending;
            st.dirty=savedDirty;
            manager::navigate(savedSection);
        }
        pref.tokenBar = enabled;
        pref.barQuota = fixedQuota;
    };
    settingsPreview(true);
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
        auto dialog = CreateDialogParamW(inst, MAKEINTRESOURCEW(300), parent, creator::dialog, 0);
        check(dialog && GetDlgItem(dialog, 321) && IsDlgButtonChecked(dialog, 302), "Creator controls");
        check(!GetDlgItem(dialog, 312) && !GetDlgItem(dialog, 317) && !GetDlgItem(dialog, 348),
              "No duplicate header or return button in the editor body");
        manager::navigate(manager::Section::Create);
        creator::page = dialog;
        ShowWindow(dialog, SW_SHOWNA);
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
            check(GetLayeredWindowAttributes(dialog, nullptr, &alpha, &flags) && (flags & LWA_ALPHA) &&
                      alpha == manager::editorOpacity(),
                  "Creator opacity");
            GdiFlush();
            for (int i = 0; i < shot.w * shot.h; i++)
                shot.bits[i] |= 0xff000000;
            RECT frame{}, body{};
            GetClientRect(parent, &frame);
            GetWindowRect(dialog, &body);
            MapWindowPoints(nullptr, parent, reinterpret_cast<POINT *>(&body), 2);
            manager::render(frame.right, frame.bottom, GetDpiForWindow(parent) / 96.f);
            // Composite just the editor body onto the unchanged glass frame.
            for (int y = 0; y < shot.h; ++y)
                for (int x = 0; x < shot.w; ++x) {
                    auto &dst = manager::screen.bits[(body.top + y) * manager::screen.w + body.left + x];
                    auto src = shot.bits[y * shot.w + x];
                    auto mix = [&](int bit) {
                        return ((((src >> bit) & 255) * alpha + ((dst >> bit) & 255) * (255 - alpha) + 127) / 255)
                               << bit;
                    };
                    dst = mix(0) | mix(8) | mix(16) | mix(24);
                }
            if (!light && !image && !extra)
                glassTest::example(manager::screen,L"creator-glass.png");
            check(saveFile(extra   ? extra
                           : image ? (light ? L"reference-light.png" : L"reference-dark.png")
                           : light ? L"creator-light.png"
                                   : L"creator-dark.png",
                           manager::screen.png()),
                  "Creator preview");
        };
        capture(false);
        auto hasScroll = [&](int id) {
            auto edit = GetDlgItem(dialog, id);
            check(!(GetWindowLongPtrW(edit, GWL_STYLE) & WS_VSCROLL), "No system scrollbar on creator fields");
            return editRail::measure(edit, creator::view(dialog)->scale).limit > 0;
        };
        wchar_t shortDraft[128]{};
        GetDlgItemTextW(dialog, 320, shortDraft, 128);
        check(!hasScroll(320), "Short creator draft has no empty scroll track");
        W longDraft;
        for (int i = 0; i < 80; ++i)
            longDraft += L"Pet idea\r\n";
        SetDlgItemTextW(dialog, 320, longDraft.c_str());
        SendDlgItemMessageW(dialog, 320, EM_LINESCROLL, 0, 6);
        check(hasScroll(320) && SendDlgItemMessageW(dialog, 320, EM_GETFIRSTVISIBLELINE, 0, 0) > 0,
              "Long creator draft can scroll");
        SetDlgItemTextW(dialog, 320, shortDraft);
        check(!hasScroll(320), "Removing excess text hides scroll track");
        auto click = [&](int id) {
            if (id == creator::guideCommand)
                manager::change(manager::Guide);
            else
                SendDlgItemMessageW(dialog, id, BM_CLICK, 0, 0);
        };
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
        check(expanded() && v.detail == 1 && hasScroll(321) && GetWindowTextLengthW(GetDlgItem(dialog, 321)) > 2000,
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
            auto indexedTicket = ticket;
            auto indexed = one;
            indexed.prompt.clear();
            indexed.deferred = make_shared<PromptRef>();
            indexed.creationId = utf(ticket.id);
            indexedTicket.total = -1;
            check(cj::reconcile(indexedTicket, {indexed, other, outside, after}, 0) &&
                      indexedTicket.total == 686 && indexedTicket.turns == 2,
                  "Restored index matches creation ticket before text is loaded");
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
        auto bulbPixels = [&] {
            manager::render(1000, 700, 1);
            auto b = manager::guideSlot(1000);
            return manager::screen.png({LONG(b.left), LONG(b.top), LONG(b.right), LONG(b.bottom)});
        };
        auto rest = bulbPixels();
        manager::hover = manager::Guide;
        check(rest != bulbPixels(), "Guide bulb lights on hover");
        capture(true, light ? L"hover-light.png" : L"hover-dark.png");
        manager::hover = 0;
        check(rest == bulbPixels(), "Guide bulb restores on leave");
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
            float z = manager::centerZoom(width, height, GetDpiForWindow(parent) / 96.f);
            auto body = manager::editorRect(width, height, z);
            auto help = manager::guideSlot(width / z), tool = manager::toolSlot(width / z);
            manager::render(width, height, GetDpiForWindow(parent) / 96.f);
            check(help.right - help.left == help.bottom - help.top && help.right < tool.left &&
                      manager::target(help.left + 18, 32) == manager::Guide &&
                      manager::target(tool.left + 60, 32) == manager::Advanced &&
                      tool.right < manager::closeSlot(width / z).left,
                  "Guide, advanced menu and close stay separate");
            check(slot(320).right - slot(320).left > preview.right - preview.left &&
                      slot(320).right < preview.left && preview.bottom < slot(347).top &&
                      slot(347).bottom < slot(344).top,
                  "Creator prioritizes editor");
            click(331);
            creator::Layout guideLayout((body.right - body.left) / z, (body.bottom - body.top) / z);
            check(abs(guideLayout.editor(true).bottom - guideLayout.edit - guideLayout.preview) < .01f,
                  "Image notes and preview share baseline");
            bool clear = true;
            for (int i = 0; i < creator::tour::Count; i++) {
                auto scene = creator::tour::scene(guideLayout, i);
                auto a = scene.focus, b = scene.card;
                clear &= (a.right + 5 < b.left || b.right + 5 < a.left) && b.left >= 0 &&
                         b.right <= (body.right - body.left) / z && b.top > 0 &&
                         b.bottom < (body.bottom - body.top) / z && scene.pointer.x > a.left &&
                         scene.pointer.x < a.right && scene.pointer.y > a.top && scene.pointer.y < a.bottom;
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
            bool ok = client.right == body.right - body.left && client.bottom == body.bottom - body.top;
            for (HWND child = GetWindow(dialog, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
                RECT r{};
                if (!(GetWindowLongPtrW(child, GWL_STYLE) & WS_VISIBLE))
                    continue;
                GetWindowRect(child, &r);
                MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT *>(&r), 2);
                ok &= r.left >= 0 && r.top >= 0 && r.right <= client.right && r.bottom <= client.bottom;
            }
            RECT position{};
            GetWindowRect(dialog, &position);
            MapWindowPoints(nullptr, parent, reinterpret_cast<POINT *>(&position), 2);
            check(v.scale == z && EqualRect(&position, &body) &&
                      position.top > manager::closeSlot(width / z).bottom * z && position.left > 0 &&
                      position.right < width && position.bottom < height,
                  "Editor clears navigation and sizing edges");
            check(ok && creator::compose(dialog, true) == full, "Creator resize preserves draft and layout");
        }
        DestroyWindow(parent);
    }
    pref.lang = 2;
    pref.light = false;
    ui::theme();
    ui::dialog = 0;
    settingsPreview(false);
    manager::selected.reset();
    testTokenBar();
    check(true, "Token bar identity, lifecycle, workflow, scaling and layout");
    {
        auto saved = pref;
        pref.tokenBar = pref.pets = true;
        pref.limit = 2;
        const S sid = "20000000-1000-0000-0000-000000000001", other = "20000000-1000-0000-0000-000000000002";
        const S hostId = "local_" + sid, codex = pins::rawKey(0, sid), claude = "claude-code:" + hostId;
        auto &store = pins::store;
        store = {};
        store.add(codex);
        store.add(claude);
        store.update();
        POINT center{300, 100};
        auto cx = pets::recall(store.items[0], center);
        auto cl = pets::recall(store.items[1], center);
        check(cx && cl && cl != cx && cl->sleeping() && cx->sleeping() && cl->e.conversation.empty() &&
                  !cx->finished && !cl->finished && store.live.empty(),
              "Sleeping Codex and host-only Claude are separate from live usage");
        check(pets::recall(store.items[0], center) == cx && pets::pool.size() == 2,
              "Repeated recall reuses a sleeping pet");
        Surface sleep;
        sleep.begin(800, 440, 2);
        rect(0, 0, 400, 220, 0, 0x21354b);
        for (int i : {0, 1}) {
            auto pet = i ? cl : cx;
            float x = i ? 296.f : 104.f;
            dot(x, 195, 49, 0x0f2138, .6f, 7);
            pets::animate(*pet, pet->born + 4200, x, 194, 140, i == 1, false, false);
        }
        sleep.finish();
        saveFile(L"bar-sleep.png", sleep.png());
        auto originalArt = cx->art;
        cx->born = ms() - 4200;
        auto originalJob = cx->job;
        activity({0, Begin, "wake-cx", {}, sid});
        check(pets::findId("wake-cx") == cx && !cx->sleeping() && cx->art == originalArt && cl->sleeping(),
              "Same conversation wakes in place without stealing a different provider");
        check(cx->guide && !cx->hello && cx->e.phase == Begin && cx->job == originalJob,
              "Sleeping Codex wakes with guidance animation without changing task phase or job");
        const auto wakeAt = cx->guide;
        check(cx->wakeCuePending, "Waking a sleeping pet schedules the guidance sound");
        Surface wakePreview;
        wakePreview.begin(1080, 460, 2);
        rect(0, 0, 540, 230, 0, 0x21354b);
        for (int i = 0; i < 3; ++i) {
            float x = 90.f + 180 * i;
            dot(x, 199, 48, 0x0f2138, .6f, 7);
            pets::animate(*cx, wakeAt + (i == 0 ? 125 : i == 1 ? 830 : 2400), x, 198, 134, false, false, true);
            if (!i) check(!cx->wakeCuePending, "First paper plane frame consumes the wake sound");
        }
        wakePreview.finish();
        saveFile(L"pet-wake.png", wakePreview.png());
        activity({0, Begin, "wake-cx", {}, sid});
        activity({0, Work, "wake-cx", {}, sid});
        check(cx->guide == wakeAt && cx->e.phase == Work && !cx->wakeCuePending,
              "Duplicate start and progress do not restart wake animation or sound");
        activity({0, Begin, "wake-mini", "wake-cx", sid});
        auto child = pets::findId("wake-mini");
        check(child && child->mini && child->pinKey().empty(), "Helper does not receive or own a pin");
        activity({0, Done, "wake-mini", "wake-cx", sid, {}, 12});
        activity({0, Done, "wake-cx", {}, sid, L"Result", 123, 700});
        check(cx->finished && cx->child == 12 && cx->nextAlarm, "Awakened pet completes as a regular job");
        check(!cx->guide, "Quick completion interrupts the wake animation");
        cx->leave();
        check(store.items[0].lastCompanion == originalArt->id, "Pin remembers the returning pack without holding its textures");
        auto rest = pets::recall(store.items[0], center);
        check(rest && rest->sleeping() && rest != cx && !rest->nextAlarm && !rest->finished,
              "A recent completed turn does not replay a result");
        pets::greet(*rest);
        check(rest->hello && rest->sleeping() && !rest->exitAt && !rest->request, "Single click keeps a recalled sleeper");
        rest->leave();
        store.link(hostId, sid);
        store.link(hostId, other);
        store.reconcile();
        store.update();
        cl->born = ms();
        const auto arrival = cl->born + 1310;
        activity({1, Begin, "wake-cl", {}, sid});
        check(pets::findId("wake-cl") == cl && !cl->sleeping(), "Claude host wakes on its linked CLI session");
        check(cl->guide == arrival && !cl->hello, "Claude wake paper plane waits for the recall flight");
        auto soundBeforeWake = pref.sound;
        pref.sound = false;
        pets::frame(*cl, arrival - 1);
        check(cl->wakeCuePending, "Recall flight does not consume the wake sound early");
        pets::frame(*cl, arrival);
        check(!cl->wakeCuePending, "Muted wake consumes its cue without scheduling a replay");
        pref.sound = soundBeforeWake;
        activity({1, Wait, "wake-cl", {}, sid});
        cl->leave();
        auto &live = store.live.at(pins::rawKey(1, sid));
        live.started = max(1LL, ms() - 60000);
        auto started = live.started;
        store.live[pins::rawKey(1, other)] = {"other", Done, 50, started + 1, started + 2};
        auto waiting = pets::recall(store.items[1], center);
        check(waiting && waiting != cl && waiting->e.id == "wake-cl" && waiting->e.phase == Wait &&
                  waiting->e.conversation == sid && !waiting->sleeping() && live.started == started,
              "Recall follows a running alias over newer finished history without restarting accounting");
        activity({1, Done, "wake-cl", {}, other, L"Wrong", 123});
        check(!waiting->finished, "A different Claude alias cannot complete the restored turn");
        activity({1, Done, "wake-cl", {}, sid, L"OK", 234});
        check(waiting->finished && waiting->e.tokens == 234, "Recalled live pet receives real completion");
        check(waiting->taskStarted == started && waiting->e.duration == waiting->finished - started,
              "Recall duration includes time before the pet was visible");
        pref.limit = 1;
        rest = pets::recall(store.items[0], center);
        check(rest && rest->sleeping() && waiting->exitAt, "Sleeping pets count towards the idle limit");
        pref.pets = false;
        check(!pets::recall(store.items[1], center), "Recall respects disabled companions");
        pets::pool.clear();
        store = {};
        pref.pets = true;
        store.add(claude);
        store.update();
        auto waitingForLink = pets::recall(store.items.front(), center);
        const S upper = "ABCDEFFF-1000-0000-0000-000000000001";
        pins::event({1, Begin, "linked-late", {}, upper});
        store.link(hostId, upper);
        store.reconcile();
        store.update();
        pets::reconcileSleepers();
        check(waitingForLink && pets::findId("linked-late") == waitingForLink && !waitingForLink->sleeping(),
              "A late Claude host link wakes a sleeping pet for an existing live task");
        activity({1, Done, "linked-late", {}, upper, L"OK", 21});
        check(waitingForLink->finished && waitingForLink->e.tokens == 21,
              "Recall preserves the original session case for completion events");
        pets::pool.clear();
        store = {};
        store.add(codex);
        store.update();
        auto midTurn = pets::recall(store.items.front(), center);
        activity({0, Work, "joined", {}, sid, {}, 87});
        check(midTurn && !midTurn->sleeping() && pets::findId("joined") == midTurn &&
                  midTurn->e.target.session == sid, "Mid-turn Work wakes the correct sleeping companion");
        pref.tokenBar = false;
        store.live.clear();
        Event progress{0, Work, "joined", {}, sid, {}, 91};
        progress.task = L"fixture";
        progress.reported = {80, 0, 11, 0, 91};
        activity(progress);
        activity({0, Wait, "joined", {}, sid});
        pref.tokenBar = true;
        pins::event(midTurn->e);
        const auto &resumed = store.live.at(codex);
        check(resumed.phase == Wait && resumed.tokens == 91 && resumed.reported.out == 11 && resumed.task == L"fixture",
              "Turning the rail on mid-turn restores measured counts and the task while waiting");
        activity({0, Done, "joined", {}, sid, {}, 93, 4717});
        check(midTurn->e.duration == 4717, "Provider duration takes precedence over the local clock");
        pets::pool.clear();
        store = {};
        pins::dueScan = 0;
        pref = saved;
    }
    check(true, "Codex trend cache privacy, restoration and replacement");
    check(true, "Local reading contrast, transparent hit testing and restoration");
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
        {
            auto deep=scratch;
            while(deep.native().size()<145) deep/=L"depth";
            auto key=packs::fingerprint(files);
            packs::storeSnapshot(deep,key,files);
            check(packs::collect(deep/L"Packs"/wide(key))==files,
                  "Deep library stages atomic writes and preserves the full snapshot digest");
        }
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
        {
            auto savedPins = move(pins::store);
            pins::store = {};
            auto &pinsNow = pins::store;
            S key="codex:01234567-1234-5678-9123-0123456789ab";
            pinsNow.add(key);
            auto id=packs::defaults[0]->id;
            check(pets::assignCompanion(key,id),"Pin accepts non-favorite companion");
            pins::Store loaded;
            loaded.load(pinsNow.localJson(),J(),J());
            check(loaded.assigned(key)==id && loaded.assigned("other").empty(),"Pinned companion survives reload");
            auto pet=pets::spawn(0,nullptr,nullptr,{},key);
            pet->restKey=key;
            check(pet->art==packs::defaults[0] && packs::forTask(0)==original,"Pin overrides random without altering defaults");
            check(!pets::assignCompanion(key,"missing.pack") && pinsNow.assigned(key)==id,"Missing style cannot overwrite pin");
            tokenbar::railMenu::Menu styles;
            styles.pin=key; styles.provider=0; styles.styles();
            check(count_if(styles.rows.begin(),styles.rows.end(),[](auto &e){return e.checked;})==1 &&
                none_of(styles.rows.begin(),styles.rows.end(),[](auto &e){return e.key==packs::defaults[1]->id;}),
                "Style menu checks one compatible companion");
            check(pets::assignCompanion(key,"test.pet") && pet->art==original,"Change recalled companion immediately");
            check(pets::assignCompanion(key,{}) && pinsNow.assigned(key).empty(),"Return pin to provider selection");
            loaded.remove(key);
            check(loaded.companions.empty(),"Unpin clears companion");
            pets::pool.pop_back();
            pins::store=move(savedPins);
        }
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
        check(packs::library.entries.at("test.pet").versions.size() == 1 &&
                  !fs::exists(scratch / L"Packs" / wide(snapshot)) &&
                  packs::collect(output) == files,
              "Manual upgrade replaces the managed version and keeps the user's import file");
        // Older libraries may contain rollback history. Seed one deliberately,
        // independently of the one-version update path tested above.
        auto old = packs::library;
        old.add(files, a);
        auto &history = old.entries.at("test.pet").versions;
        swap(history.front(), history.back());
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
    {
        auto language = pref.lang;
        bool high = glassui::contrast;
        glassui::contrast = false;
        pets::Pet sample;
        {
            pets::Pet shared;
            shared.art=packs::defaults[0];
            auto role=shared.art->role;
            shared.art->role="any";
            shared.born=1000;
            shared.e.phase=Wait;
            auto badge=[&](int provider) {
                shared.e.who=provider;
                shared.img.begin(244,252);
                pets::animate(shared,5000,122,242,128,false,false,true);
                shared.img.finish();
                return shared.img.row(227)[82]&0xffffff;
            };
            check(badge(0)==0x27ab9e && badge(1)==0xe68551,"Shared waiting pose keeps both provider badges");
            shared.resting=true;
            check(badge(0)==0x27ab9e,"Sleeping Codex keeps its provider badge");
            shared.art->role=role;
        }
        sample.finished = ms();
        for (float scale : {1.f, 1.25f, 2.f}) {
            sample.z = scale;
            sample.e = {0, Done, "demo", {}, {}, L"已更新浮窗與精靈結果卡。\n所有介面測試均已通過。", 128476, 156000};
            pref.lang = 2;
            sample.readingCard = sample.overClose = false;
            pets::result(sample);
            auto &note = sample.note;
            auto alpha = glassTest::median(note);
            check(note.w == sample.px(244) && note.h == sample.px(113) && !glassTest::alphaAt(note, 0, 0) &&
                      glassTest::alphaAt(note, sample.px(219), sample.px(21)) && alpha > 60 && alpha < 128,
                  "Glass result preserves clear corners, translucent body and close hit area");
            if (scale == 2) {
                glassTest::example(note, L"pet-codex.png");
                glassTest::example(note, L"pet-document.png", 1);
                saveFile(L"pet-raw.png", note.png());
            }
            sample.readingCard = sample.overClose = true;
            pets::result(sample);
            check(glassTest::median(note) > alpha + 60, "Reading a result locally deepens glass");
            if (scale == 2) glassTest::example(note, L"pet-reading.png", 1);
            sample.readingCard = sample.overClose = false;
            pets::result(sample);
            check(glassTest::median(note) == alpha, "Leaving the result restores clear glass");
            pref.lang = 1;
            sample.e = {1, Done, "demo", {}, {}, L"Updated both pin headers and verified the new layout.", 12745902, 3785000};
            pets::result(sample);
            if (scale == 2) {
                glassTest::example(note, L"pet-claude.png");
                glassTest::example(note, L"pet-editor.png", -1);
                saveFile(L"pet-claude-raw.png", note.png());
                sample.e = {1, Fail, "demo", {}, {}, L"Unable to finish this task. Check the build log for details and retry after restoring the missing file.", -1, 91000};
                pets::result(sample);
                glassTest::example(note, L"pet-failed.png");
            } else if (scale == 1.25f)
                glassTest::example(note, L"pet-125.png");
            else
                glassTest::example(note, L"pet-100.png");
        }
        glassui::contrast = true;
        pets::result(sample);
        check(glassTest::median(sample.note) == 255, "High contrast result uses opaque system colors");
        glassui::contrast = high;
        pref.lang = language;
    }
    activity({0, Done, "b", "a", {}, {}, 127});
    activity({0, Done, "b", "a", {}, {}, 127});
    check(p->child == 127 && p->finished && p->dirty, "Late helper corrections replace one contribution once");
    activity({0, Begin, "c", {}, "session"});
    check(pets::findId("c") == p && !p->finished && p->job == job && p->art == prior, "Reuse");
    check(!p->guide && p->hello && !p->wakeCuePending, "An awake pet waves without scheduling a wake sound");
    activity({0, Done, "b", "a", {}, {}, 149});
    check(!p->child && p->helperCosts.empty(), "A reused pet never inherits or accepts the last turn's children");
    activity({0, Begin, "d", "c", "helper"});
    activity({0, Done, "d", "c", "copy", {}, 750});
    check(!p->child && pets::findId("d"), "A copied helper ID from another session cannot settle a real helper");
    activity({0, Done, "d", "c", "helper"});
    activity({0, Done, "d", "c", "helper", {}, 33});
    check(p->child == 33 && !pets::findId("d"), "A late report after an unmeasured mini retires is counted once");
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
        if(n==30) {
            auto handles=[] {return GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);};
            auto before=handles();
            for(int i=0;i<120;++i)
                for(auto &v:group) pets::frame(*v,start+i*50);
            check(before && handles()<=before+2,"GDI objects stay bounded over 3600 companion renders");
            for(auto &v:group) {
                v->finished=start;v->dirty=false;v->note.w=244;v->note.h=113;
            }
            group.swap(pets::pool);
            pets::notes();
            auto scene=pets::noteCache.scene,coords=pets::noteCache.positions;
            for(int i=0;i<300;++i)pets::notes();
            auto &pos=pets::noteCache.positions;
            check(coords.size()==30 && pets::noteCache.same(scene) && equal(coords.begin(),coords.end(),
                  pos.begin(),pos.end(),[](auto a,auto b){return EqualRect(&a,&b);}),"Repeated placement keeps all 30 cards stable");
            pets::pool.front()->at.x+=20;
            pets::notes();
            check(!pets::noteCache.same(scene),"Moving one companion invalidates the layout");
            auto area=tokenbar::reserve(workArea(cursor()));
            if(area.right-area.left>600 && area.bottom-area.top>450){
                auto &a=*pets::pool[0],&b=*pets::pool[1];
                a.z=b.z=1;a.at={area.left+275,area.top+350};b.at={a.at.x+110,a.at.y};
                pets::notes();
                check(pos[0].bottom==a.at.y-132 && pos[1].bottom==b.at.y-132 && intersects(pos[0],pos[1]),"Notes overlap directly above nearby pets");
                a.at={area.left+62,area.top+140};pets::notes();
                check(pos[0].left==area.left && pos[0].top==area.top && intersects(pos[0],a.bounds(a.at)),"Top corner note overlaps its owner without displacement");
            }
            group.swap(pets::pool);
            pets::noteCache={};
        }
    }
    // English release screenshots use only the synthetic reader and local fixtures.
    {
        namespace r=integrated;
        pref.lang=1;
        pref.resultPinned=true;
        r::width=790;r::height=680;
        r::who=0;r::external=true;r::waiting=r::loading=r::expanded=r::live=false;
        r::resetTrail();r::search::clear();
        r::reply={};r::example();
        r::title=L"Release readiness";
        r::subtitle=r::stats(5025000,12208850);
        r::context={L"GPT-6.3 Astra",24776,258400};
        r::reply.body=L"## Build report\nAll checks passed on Windows x64.\n"
            L"| Build | Checks | Result |\n|---|---|---|\n| Preview 9 | 927 | Passed |\n| RC1 | 931 | Passed |\n"
            L"```python\ndef report(count):\n    return f\"{count} checks passed\"\n\nprint(report(931))\n```\n"
            L"[Build notes](C:/Example/notes.md)";
        auto &trail=r::reply.trail;
        trail.add(1797813240,L"I compared the two Windows builds. Both passed every check.");
        trail.add(1797813256,L"The new build includes four more checks. I’m reviewing the results by category.");
        trail.add(1797813280,L"I’m preparing a comparison table and the reporting script.");
        r::prepare();r::draw(1.25f);
        glassTest::example(r::surface,L"result-actions-en.png");
        r::search::state.open=true;r::search::state.query=L"passed";
        r::prepare();r::search::jump(1);r::draw(1.25f);
        glassTest::example(r::surface,L"result-find-en.png");
        r::search::clear();r::resetTrail();
        r::live=true;r::who=1;r::context={};r::height=515;
        r::reply.body.clear();r::prepare();r::draw(1.25f);
        glassTest::example(r::surface,L"result-live-en.png");
    }
    report << "PASS" << endl;
    return 0;
}
