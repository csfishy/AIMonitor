// The optional status line source. Reports have the format that the script
// writes, with invented numbers.
void testStatusLine(auto &check) {
    const LL now = 1800000000, minute = 60;
    auto window = [](double used, LL reset) { return J{{"used_percentage", used}, {"resets_at", reset}}; };
    auto report = [](LL at, J limits) { return J{{"at", at}, {"rate_limits", move(limits)}, {"replies", {4700, 1200}}}; };
    const J both{{"five_hour", window(23.5, now + 3600)}, {"seven_day", window(41.2, now + 86400)}};
    const auto live = statusLine::quota(report(now - minute, both), now);
    check(!live.error && live.at == now - minute && live.period[0].left == 76 && live.period[0].reset == now + 3600 &&
              live.period[1].left == 58 && live.period[1].source == LimitSource::StatusLine && freshPeriod(live.period[0], now),
          "Status line limits are current");
    {
        auto q = statusLine::quota(report(now, {{"five_hour", window(99.6, now + 60)}, {"seven_day", window(100, now + 60)}}), now);
        check(q.period[0].left == 0 && q.period[0].roundedToZero && q.period[1].left == 0 && q.weeklyExhausted(),
              "A nearly used up window differs from an exhausted one");
    }
    {
        // A window that ended or was left out is not reported. It is not full or empty.
        auto ended = statusLine::quota(report(now, {{"five_hour", window(80, now - 5)}, {"seven_day", window(41, now + 60)}}), now);
        auto absent = statusLine::quota(report(now, {{"seven_day", window(41, now + 60)}}), now);
        for (auto &q : {ended, absent})
            check(!q.error && q.period[0].left < 0 && q.period[0].state == LimitState::NotReported && q.period[1].left == 59,
                  "A missing status line window is shown as not reported");
    }
    {
        const LL later = now + statusLine::current;
        const Quota stale = statusLine::quota(report(now - minute, both), later); // MSVC 19.50 cannot deduce auto here.
        check(stale.error == 5 && stale.period[0].state == LimitState::Cached && stale.period[0].at == now - minute &&
                  stale.period[0].left == 76 && !freshPeriod(stale.period[0], later),
              "An old status line report is shown as cached");
        auto merged = [&](const Quota &old, Quota q, bool fallback = false) {
            mergeQuota(1, old, q, fallback, later);
            return q;
        };
        auto kept = merged(live, stale);
        check(kept.period[0].state == LimitState::Cached && kept.period[0].source == LimitSource::StatusLine && kept.period[1].left == 58,
              "A cached status line report survives the next refresh");
        Quota seen;
        seen.period[0] = {30, now + 3600, LimitState::Unknown, 0};
        auto desktop = merged(stale, seen, true);
        check(desktop.period[0].left == 30 && desktop.period[0].source == LimitSource::Desktop && desktop.period[1].left == 58,
              "Claude Desktop can fill in for an old report");
        check(merged(desktop, stale).period[0].left == 30, "An old report does not replace a newer reading from Claude Desktop");
    }
    for (const J &bad : {J(), J("text"), J::object(), report(0, both), report(now + 3600, both), report(now, J::array()),
                         report(now, {{"five_hour", {{"used_percentage", "23"}, {"resets_at", now + 60}}}})}) {
        auto q = statusLine::quota(bad, now);
        check(q.error == 5 && q.period[0].left < 0 && q.period[1].left < 0, "An unusable status line report gives no limits");
    }
    {
        struct Restore {
            fs::path before = storage;
            ~Restore() { storage = before; }
        } restore;
        storage = fs::absolute(L"status line 額度");
        error_code ec;
        fs::remove_all(storage, ec);
        fs::create_directories(storage);
        check(statusLine::read(now).error == 5 && !statusLine::changed(), "A missing report gives no limits");
        check(statusLine::install() && readFile(statusLine::scriptFile()) == statusLine::script &&
                  all_of(begin(statusLine::script), end(statusLine::script) - 1, [](char c) { return c == '\n' || (c >= ' ' && c < 127); }),
              "The status line script is saved as plain ASCII");
        saveFile(statusLine::reportFile(), R"({"at":1799999990,"rate_limits":{"five_hour":{"used_percentage":23.5,"resets_at":1800003600},"seven_day":{"used_percentage":41.2,"resets_at":1800086400}},"replies":["00000001-0000-4000-8000-000000000000:4700"]})");
        const bool once = statusLine::changed();
        auto q = statusLine::read(now);
        check(once && !statusLine::changed() && !q.error && q.period[0].left == 76 && q.period[1].left == 58, "Each new report is read once");
        const auto pasted = parse("{" + utf(statusLine::setting(statusLine::scriptFile())) + "}");
        const auto line = wide(str(field(pasted, "statusLine"), "command"));
        check(str(field(pasted, "statusLine"), "type") == "command" && line == statusLine::command(statusLine::scriptFile()) &&
                  line.find(L'\\') == W::npos && line.ends_with(L"/status line 額度/claude-statusline.ps1\""),
              "The copied setting names the script with slashes and quotes");
        fs::remove_all(storage, ec);
    }
}
