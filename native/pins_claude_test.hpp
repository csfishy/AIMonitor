#pragma once
// Only synthetic metadata under the self-test working directory. Never touch a Desktop profile.
void testClaudePins() {
    using namespace claudePins;
    auto check = [](bool ok, const char *why) {
        if (!ok)
            throw runtime_error(why);
    };
    const S uuidA = "11111111-1234-5678-9abc-123456789abc", uuidB = "22222222-1234-5678-9abc-123456789abc";
    const S a = "local_" + uuidA, b = "local_" + uuidB;
    J first{{"sessionId", a},      {"cliSessionId", uuidA}, {"lastAssistantCliSessionId", uuidB},
            {"title", "測試標題"}, {"isStarred", true},     {"createdAt", 1797673800123LL}};
    J second{{"sessionId", b}, {"title", "測試標題"}, {"createdAt", 1797673800122LL}};
    auto m = metadata(parse(first.dump()), a, "one");
    check(m.local == a && m.cli == uuidA && m.last == uuidB && m.title == L"測試標題" && m.starred &&
              !m.archived && m.createdAt == 1797673800123LL,
          "Claude UTF-8 title, session aliases, star and millisecond timestamp");
    check(!metadata(second, b, "one").starred, "Claude missing star is unpinned");
    for (J value : {J(false), J("true"), J(1), J(nullptr)}) {
        second["isStarred"] = value;
        check(!metadata(second, b, "one").starred, "Claude requires a boolean true star");
    }
    second["isStarred"] = true;
    second["isArchived"] = true;
    Snapshot s;
    s.version = "v1";
    s.meta = {m, metadata(second, b, "one")};
    Validation guard;
    check(guard.validate(s, 0) && s.ordered == vector<S>{a}, "Claude archived star excluded");
    s.meta.back().archived = false;
    check(guard.validate(s, 0) && s.ordered == vector<S>{b, a}, "Claude simultaneous pins by creation time");
    s.meta.back().createdAt = m.createdAt;
    reverse(s.meta.begin(), s.meta.end());
    check(guard.validate(s, 0) && s.ordered == vector<S>{a, b}, "Claude deterministic tie independent of title");
    s.meta.back().scope = "two";
    check(!guard.validate(s, 0) && s.ordered.empty(), "Claude multiple scopes paused");
    s.meta = {m, m};
    check(!guard.validate(s, 0), "Claude duplicate desktop IDs rejected");

    s.meta = {m};
    s.meta[0].starred = false;
    check(!guard.validate(s, 1) && !guard.validate(s, 10000) && guard.validate(s, 10001) && s.ordered.empty(),
          "Claude empty set requires two reads at least ten seconds apart");
    s.version = "v2";
    check(!guard.validate(s, 20002), "Claude version change rechecks empty set");
    s.meta[0].scope = "two";
    check(!guard.validate(s, 30002), "Claude scope change restarts empty streak");
    Snapshot invalid;
    check(!guard.validate(invalid, 30003) && !guard.validate(s, 40003), "No readable scope breaks empty streak");
    s.meta[0].starred = true;
    check(guard.validate(s, 40004), "A new pin immediately cancels empty confirmation");
    s.meta[0].starred = false;
    check(!guard.validate(s, 50004) && guard.validate(s, 60004), "Recheck after a nonempty scan");

    s.skipped = {b};
    check(guard.validate(s, 61000, {b}) && guard.firstEmpty < 0,
          "A skipped cached pin cannot count as an empty scan");
    check(!guard.validate(s, 72000, {a}) && guard.validate(s, 82000, {a}),
          "An unrelated broken file does not block a confirmed empty set");

    auto root = fs::current_path() / format(L"pin-fixture-{}-{}", GetCurrentProcessId(), ms());
    auto dir = root / L"account/workspace";
    check(fs::create_directory(root) && fs::create_directories(dir), "Create isolated metadata fixture");
    auto fileA = dir / (a + ".json"), fileB = dir / (b + ".json");
    Cache cache;
    second.erase("isArchived");
    check(saveFile(fileA, first.dump()) && saveFile(fileB, "{"), "Write partial JSON fixture");
    Snapshot partial;
    check(cache.scan(root, partial) && guard.validate(partial, 0) && partial.ordered == vector<S>{a} &&
              partial.skipped == set<S>{b} && partial.meta.size() == 1,
          "One broken Claude file does not block a valid sibling");
    check(saveFile(fileA, second.dump()) && saveFile(fileB, second.dump()),
          "Repair one file and mismatch another");
    Snapshot repaired;
    check(cache.scan(root, repaired) && guard.validate(repaired, 0) && repaired.ordered == vector<S>{b} &&
              repaired.skipped == set<S>{a},
          "Repaired metadata recovered and wrong filename ID ignored");
    auto sameTime = fs::last_write_time(fileB);
    auto sameSize = fs::file_size(fileB);
    second["title"] = "INVALID_UTF8";
    auto bytes = second.dump();
    bytes[bytes.find("INVALID_UTF8")] = char(0xff);
    check(saveFile(fileB, bytes), "Create malformed UTF-8 fixture");
    fs::last_write_time(fileB, sameTime);
    check(fs::file_size(fileB) == sameSize, "Same-size Claude file replaced without a timestamp change");
    Snapshot none;
    check(!cache.scan(root, none) && none.meta.empty(), "All damaged files cannot authorize clearing pins");
    auto another = root / L"account/another";
    check(saveFile(fileA, first.dump()) && fs::create_directory(another) && saveFile(another / (b + ".json"), "{"),
          "Create second scope fixture");
    Snapshot ambiguous;
    check(!cache.scan(root, ambiguous) && ambiguous.meta.empty(), "Even a damaged second scope pauses the scan");
    check(ambiguous.ambiguous && ambiguous.scopes == 2, "Claude reports why two scopes cannot be read");

    // #9: one scope per scan, chosen by live Desktop evidence or the user's choice.
    const S workspace = "account\\workspace", other = "account\\another";
    check(ambiguous.options.size()==2 && ambiguous.options[0].tag==updates::hash(other) &&
          ambiguous.options[1].tag==updates::hash(workspace) && ambiguous.selected.empty(),
          "Ambiguous snapshot offers hashed fallback choices without reading metadata");
    Snapshot proven;
    check(cache.scan(root, proven, {canonical(a)}) && !proven.ambiguous && proven.scopes == 2 &&
              proven.meta.size() == 1 && proven.meta[0].local == a && proven.meta[0].scope == workspace,
          "A live Desktop session selects its own scope among several");
    Snapshot both;
    check(!cache.scan(root, both, {canonical(b)}) && both.ambiguous && both.meta.empty(),
          "Evidence present in two scopes stays ambiguous");
    Snapshot unrelated;
    check(!cache.scan(root, unrelated, {"local_33333333-1234-5678-9abc-123456789abc"}) && unrelated.ambiguous,
          "Evidence for no listed session proves nothing");
    second["title"] = "Other account";
    check(saveFile(another / (b + ".json"), second.dump()), "Repair the second scope fixture");
    Snapshot chosen;
    check(cache.scan(root, chosen, {}, updates::hash(other)) && chosen.meta.size() == 1 &&
              chosen.meta[0].scope == other && chosen.meta[0].title == L"Other account",
          "The user's chosen scope is read without evidence");
    Snapshot evidenceWins;
    check(cache.scan(root, evidenceWins, {canonical(a)}, updates::hash(other)) &&
              evidenceWins.meta.size() == 1 && evidenceWins.meta[0].scope == workspace,
          "Live evidence outranks an older choice");
    check(cache.records.size() == 1 && cache.records.begin()->first.parent_path().filename() == L"workspace",
          "Only the selected scope's metadata stays cached");
    for(int i=0;i<32;++i) {
        Snapshot s;
        const auto &owner=i%2?workspace:other;
        check(cache.scan(root,s,{},updates::hash(owner)) && s.selected==updates::hash(owner) &&
              s.meta.size()==1 && s.meta[0].scope==owner && cache.records.size()==1,
              "Repeated account changes do not retain previous metadata");
    }
    Snapshot missingChoice;
    check(!cache.scan(root, missingChoice, {}, updates::hash("account\\gone")) && missingChoice.ambiguous &&
              cache.records.empty(),
          "A choice that no longer exists is not a fallback and keeps no metadata");
    Snapshot switched;
    check(cache.scan(root, switched, {canonical(b)}, updates::hash(other)) == false && switched.ambiguous,
          "Ambiguous evidence is not settled by a stored choice");
    fs::remove_all(root / L"account/workspace");
    Snapshot single;
    check(cache.scan(root, single) && single.meta.size() == 1 && single.meta[0].scope == other && single.scopes == 1,
          "A single remaining scope needs no evidence");
}
