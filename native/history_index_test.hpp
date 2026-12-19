#pragma once
void testHistoryIndex() {
    testBillingCache();
    auto check = [](bool ok, const char *why) {
        if (!ok)
            throw runtime_error(why);
    };
    auto root = fs::current_path() / format(L"index-test-{}-{}", GetCurrentProcessId(), ms());
    check(fs::create_directory(root), "Create isolated history index test");
    auto plain = root / L"one.jsonl", zipped = root / L"two.jsonl.zst", added = root / L"three.jsonl";
    const S id = "20000000-0000-0000-0000-000000000001";
    auto claude = root / wide(id + ".jsonl");
    auto rollout = [&](int amount) {
        return J{{"type", "session_meta"}, {"payload", {{"id", id}, {"originator", "Codex Desktop"}}}}.dump() +
               "\r\n" +
               R"({"type":"event_msg","payload":{"type":"task_started","turn_id":"a"}})"
               "\r\n"
               R"({"type":"event_msg","payload":{"type":"user_message","message":"[AIMonitor-0123456789abcdef] private-test-data"}})"
               "\r\n" +
               J{{"type", "token_usage_record"},
                 {"payload",
                  {{"turn_id", "a"},
                   {"turn_token_usage",
                    {{"input_tokens", amount}, {"output_tokens", 5}, {"total_tokens", amount + 5}}}}}}
                   .dump() +
               "\n" +
               R"({"type":"event_msg","payload":{"type":"task_complete","turn_id":"a","completed_at":1735202000}})";
    };
    auto rawZstd = [](const S &s) {
        // A single raw Zstandard block, including the 32-bit content length.
        S frame("\x28\xb5\x2f\xfd\xa0", 5);
        for (int i = 0; i < 4; i++)
            frame += char(s.size() >> (8 * i));
        for (int i = 0; i < 3; i++)
            frame += char(((s.size() << 3) | 1) >> (8 * i));
        return frame + s;
    };
    S cl =
        J{{"type", "user"},      {"uuid", "user1"},   {"sessionId", id},
          {"entrypoint", "cli"}, {"cwd", "C:\\Demo"}, {"message", {{"content", "private-claude-test-data"}}}}
            .dump() +
        "\n" +
        J{{"type", "assistant"},
          {"uuid", "reply"},
          {"sessionId", id},
          {"parentUuid", "user1"},
          {"timestamp", "2025-01-01T00:00:00Z"},
          {"message",
           {{"id", "m1"}, {"stop_reason", "end_turn"}, {"usage", {{"input_tokens", 100}, {"output_tokens", 5}}}}}}
            .dump();
    check(saveFile(plain, rollout(10)) && saveFile(zipped, rawZstd(rollout(20))) && saveFile(claude, cl),
          "Write simulated logs");
    auto read = [&](HistoryIndex &idx, const fs::path &p) -> Cached & {
        int who = p == claude;
        auto entry = idx.get(p, who, [&](Cached &data) { return parseHistoryFile(p, who, false, data); });
        check(entry != nullptr, "Read a history contribution");
        return *entry;
    };
    HistoryIndex cold(root);
    cold.begin();
    auto prompt = read(cold, plain).tasks.at("a").prompt;
    read(cold, zipped);
    read(cold, claude);
    cold.finish(true);
    auto raw = readFile(cold.path);
    check(cold.stats[0].parsed == 2 && cold.stats[1].parsed == 1 && !raw.empty() &&
              raw.find("private-test-data") == S::npos && raw.find("private-claude-test-data") == S::npos &&
              raw.find("[AIMonitor-") == S::npos && raw.find(utf(root.wstring())) == S::npos,
          "Index excludes source paths and prompt content");
    auto stamp = fs::last_write_time(cold.path);
    HistoryIndex warm(root);
    warm.begin();
    auto &a = read(warm, plain).tasks.at("a"), &b = read(warm, zipped).tasks.at("a");
    auto &c = read(warm, claude);
    warm.finish(true);
    check(warm.stats[0].disk == 2 && warm.stats[1].disk == 1 && !warm.stats[0].parsed && !warm.stats[1].parsed &&
              stamp == fs::last_write_time(warm.path) && a.prompt.empty() && a.used.total == 15 &&
              b.used.total == 25 && a.creationId == "0123456789abcdef" && a.deferred && b.deferred &&
              readPrompt(*a.deferred) == prompt && readPrompt(*b.deferred) == prompt &&
              c.tasks.at("user1").deferred &&
              readPrompt(*c.tasks.at("user1").deferred) == L"private-claude-test-data" &&
              c.tasks.at("user1").used.total == 105 && c.billing.messages.at("m1").total == 105,
          "Warm start reuses both providers, preserving billing and lazy excerpts");
    auto wrong = *a.deferred;
    wrong.digest = "wrong";
    check(readPrompt(wrong).empty(), "Unexpected prompt digest never displays text");
    warm.begin();
    read(warm, plain);
    read(warm, zipped);
    read(warm, claude);
    warm.finish(true);
    check(warm.stats[0].memory == 2 && warm.stats[1].memory == 1 && !warm.stats[0].parsed && !warm.stats[1].parsed,
          "Same process reuses the parsed index without any I/O for transcript content");
    auto active = root / L"append.jsonl";
    auto ref = *a.deferred;
    check(saveFile(active, rollout(10)), "Create append-only log fixture");
    auto origin = make_shared<PromptSource>(*ref.source);
    origin->path = active;
    origin->size = fs::file_size(active);
    origin->modified = fs::last_write_time(active);
    ref.source = origin;
    ofstream(active, ios::binary | ios::app) << "\n{}\n";
    check(readPrompt(ref) == prompt, "A growing transcript preserves verified old excerpts");
    auto different = rollout(10);
    different.replace(different.find("private-test-data"), 17, "changed-test-data");
    check(saveFile(active, different + "\n{}\n") && readPrompt(ref).empty(),
          "An appended file cannot substitute another task at a cached offset");
    auto savedTime = fs::last_write_time(plain);
    auto savedSize = fs::file_size(plain);
    check(saveFile(plain, rollout(80)) && saveFile(added, rollout(33)), "Replace and add");
    fs::last_write_time(plain, savedTime);
    check(fs::file_size(plain) == savedSize, "Replacement must have the same byte count");
    HistoryIndex changed(root);
    changed.begin();
    auto &updated = read(changed, plain);
    read(changed, added);
    read(changed, claude);
    // Simulate a deleted or archived file by omitting its old path from enumeration.
    changed.finish(true);
    check(changed.stats[0].parsed == 2 && changed.stats[1].disk == 1 && updated.tasks.at("a").used.total == 85 &&
              changed.records.size() == 3,
          "File identity detects same-length replacements with preserved timestamps");
    auto stale = *a.deferred;
    check(readPrompt(stale) == prompt, "An identical, verified prompt can be reused after a cost correction");
    check(saveFile(added, rollout(88) + "\n{}\n"), "Grow the transcript");
    changed.begin();
    auto &grown = read(changed, added);
    read(changed, plain);
    read(changed, claude);
    changed.finish(true);
    check(changed.stats[0].parsed == 1 && changed.stats[0].memory == 1 && grown.tasks.at("a").used.total == 93,
          "Changing a single file rereads only that file");
    HistoryIndex moved(root);
    moved.begin();
    read(moved, zipped);
    check(moved.stats[0].parsed == 1, "Removed files cannot be resurrected from stale cache entries");
    moved.finish(false);
    check(moved.records.size() == 4, "An incomplete directory walk does not prune absent entries");
    check(saveFile(cold.path, "corrupt index"), "Corrupt isolated index");
    HistoryIndex rebuilt(root);
    rebuilt.begin();
    read(rebuilt, plain);
    check(rebuilt.stats[0].parsed == 1 && rebuilt.stats[0].disk == 0, "Corrupt index triggers a source read");
}
