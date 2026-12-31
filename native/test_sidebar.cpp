// Offline test entry point. Never packaged with the tray application.
// Build with build.ps1 -PinProbeOnly after a normal build, then run test_sidebar.py.
#include "main.cpp"

int wmain(int argc, wchar_t **argv) {
    if (argc != 2) return 2;
    testing = true;
    pref.tokenBar = pref.syncCodexPins = true;
    const bool summary = W(argv[1]) == L"--summary";
    const fs::path root = summary ? fs::path(env(L"PIN_CHECK_ROOT")) : fs::path(argv[1]);
    if (!root.is_absolute()) return 2;
    if (summary) {
        const auto cache = fs::path(env(L"PIN_CHECK_CACHE"));
        if (!cache.is_absolute()) return 2;
        pins::store.load(J{},J{},loadJson(cache));
    } else if (root != fs::path(env(L"CODEX_HOME")) || root != fs::path(env(L"USERPROFILE"))) {
        // Only the disposable fixtures return IDs. Real profiles use counts only.
        return 2;
    }
    auto s = codexPins::detail::sidebar(root,pins::store.codexScope).value_or(codexPins::Snapshot{});
    J output{{"valid",s.valid},{"pending",s.missing.size()}};
    vector<S> ids;
    for (const auto &item : s.ordered) ids.push_back(item.id);
    if (!summary) output["ids"] = ids;
    else {
        auto &store = pins::store;
        const auto before = store.cached[0];
        pins::apply(move(s));
        store.update();
        vector<S> cards;
        int added = 0;
        for (const auto &item : store.items) {
            if (item.who) continue;
            cards.push_back(item.key.substr(6));
            added += count(before.begin(),before.end(),item.key)==0;
        }
        output["previous"] = before.size();
        output["resolved"] = ids.size();
        output["added"] = added;
        output["cards"] = cards.size();
        output["sourceOrderMatches"] = cards==ids;
        output["ready"] = pins::state[0]==pins::State::Ready;
    }
    puts(output.dump().c_str());
}
