#pragma once

// Use real snapshots so that a restart exercises the on-disk receipt format.
inline void testGallerySources(const fs::path &root, const S &image) {
    using namespace packs;
    using gallery::State;
    restore(root);
    auto seed = library;
    auto add = [&](S id, bool community, bool galleryInstall) {
        J m = {{"schemaVersion", 1}, {"id", id}, {"name", "Fixture"}, {"version", "1.0.0"}, {"role", "any"}};
        m["author"] = "Original";
        m["actions"]["idle"]["frames"] = J::array({J{{"file", "sprites/test.png"}}});
        Files data{{"manifest.json", m.dump()}, {"sprites/test.png", image}};
        seed.add(data, decode(data, -1));
        gallery::Item item;
        item.id = id;
        item.author = "Original";
        item.community = community;
        item.mask = 3;
        item.minimum = "0.7.0";
        item.version = "1.0.0";
        item.sha256 = updates::hash(packs::zip(data)).substr(7);
        if (galleryInstall) {
            auto &installed = seed.entries.at(id).versions.front();
            installed.galleryDigest = item.sha256;
            installed.community = community;
        }
        return item;
    };
    auto official = add("org.test.official", false, true);
    auto shared = add("community.test", true, true);
    auto local = add("community.local", true, false);
    commit(move(seed));
    auto settings = root / L"PackSettings.json";
    auto cfg = loadJson(settings);
    for (auto &entry : cfg.at("items")) {
        auto id = str(entry, "id");
        if (id == official.id)
            entry["meta"][library.entries.at(id).effective().key].erase("community"); // v0.6.x receipt
        if (id == shared.id)
            entry["meta"][library.entries.at(id).effective().key].erase("author"); // legacy 0.7.2
        if (id == local.id)
            entry["meta"][library.entries.at(id).effective().key]["community"] = true; // no digest
    }
    require(saveFile(settings, cfg.dump()), "Cannot stage legacy gallery receipt");
    restore(root);
    require(gallery::stateOf(official) == State::Current && gallery::stateOf(shared) == State::Current &&
                library.entries.at(shared.id).effective().community &&
                gallery::stateOf(local) == State::Local && !library.entries.at(local.id).effective().community,
            "Gallery sources were not restored independently");
    auto mismatch = shared;
    mismatch.version = "3.0.0";
    mismatch.author = "Another creator";
    require(gallery::stateOf(mismatch) == State::Conflict && library.entries.at(shared.id).effective().author == "Original",
            "Legacy community receipt allows another author to update");
    mismatch.community = false;
    mismatch.version = "2.0.0";
    require(gallery::stateOf(mismatch) == State::Local, "Cross-source replacement permitted");
    mismatch = official;
    mismatch.community = true;
    mismatch.version = "2.0.0";
    require(gallery::stateOf(mismatch) == State::Local, "Community pack replaced an official pack");
    auto previous = move(gallery::known);
    gallery::known.clear();
    official.version = shared.version = local.version = "1.1.0";
    gallery::remember({official});
    gallery::remember({shared, local}, true);
    require(gallery::updateCount() == 2 && gallery::updateCount(false) == 1 && gallery::updateCount(true) == 1 &&
                !gallery::hasUpdate(local.id), "Gallery feeds or manual installs were conflated");
    gallery::remember({}, true);
    require(gallery::updateCount() == 1 && gallery::hasUpdate(official.id) && !gallery::known.contains(shared.id),
            "Community withdrawal dropped official updates");
    gallery::remember({shared}, true);
    gallery::remember({});
    require(gallery::updateCount() == 1 && gallery::hasUpdate(shared.id) && !gallery::known.contains(official.id),
            "Official refresh dropped community updates");
    gallery::known = move(previous);
}

// Only --self-test calls this, immediately after restore({}). Never open the user's library.
inline void testPackReplacement() {
    using namespace packs;
    require(testing && library.transient(), "Pack update test needs a transient starting library");
    auto root = fs::temp_directory_path() / format(L"AIMonitor-PackUpdate-{}-{}", GetCurrentProcessId(), ms());
    require(fs::create_directory(root), "Cannot create isolated pack update library");
    struct Fixture {
        fs::path root;
        ~Fixture() {
            error_code ec;
            fs::remove_all(root, ec);
        }
    } folder{root};

    Surface marker;
    marker.begin(32, 32);
    dot(16, 16, 9, 0x52bea9);
    marker.finish();
    const auto image = marker.png();
    const S id = "test.gallery";
    auto makePack = [&](S ver, S role = "any") {
        J m = {{"schemaVersion", 1}, {"id", id}, {"name", "Fixture"}, {"version", ver}, {"role", role}};
        m["actions"]["idle"]["frames"] = J::array({J{{"file", "sprites/test.png"}}});
        return Files{{"manifest.json", m.dump()}, {"sprites/test.png", image}};
    };
    restore(root);
    auto first = makePack("1.0.0"), second = makePack("1.1.0"), newer = makePack("1.2.0");
    auto firstKey = fingerprint(first), secondKey = fingerprint(second), key = fingerprint(newer);
    auto seed = library;
    seed.add(first, decode(first, -1));
    seed.add(second, decode(second, -1)); // Simulate a legacy library with two versions.
    seed.entries.at(id).favorite = true;
    seed.entries.at(id).mask = 3;
    seed.use(id, 0);
    seed.shuffle[1] = true;
    commit(seed);
    commit(library); // Seed the settings backup used for unrelated preference edits.
    auto oldPet = forTask(0);
    auto previous = library.config();
    auto settings = root / L"PackSettings.json";
    auto saved = readFile(settings);

    auto reject = [&](Files data) {
        auto candidate = library;
        auto art = decode(data, -1);
        try {
            candidate.replace(data, art, fingerprint(data));
        } catch (const exception &) {
            return;
        }
        throw runtime_error("Accepted an unsafe pack replacement");
    };
    reject(makePack("1.2.0", "claude")); // Would break the fixed Codex assignment.
    reject(makePack("1.2.0", "codex"));  // Would drop the Claude random-pool membership.
    auto conflict = second;
    conflict["README.md"] = "Different bytes, same version";
    reject(move(conflict));
    // General import must protect the usable fallback, like From file.
    library.entries.at(id).versions.front().failed = true;
    auto older = makePack("0.9.0");
    gallery::Prepared downgrade{older, decode(older, -1), fingerprint(older), false};
    manager::installPack(downgrade, false, false);
    require(library.config() == previous && library.entries.at(id).effective().ver == "1.0.0",
            "A failed preferred version allowed a downgrade");
    library.entries.at(id).versions.front().failed = false;

    auto staged = library;
    auto incoming = decode(newer, -1);
    staged.replace(newer, incoming, key);
    staged.entries.at(id).versions.front().galleryDigest = S(64, 'b');
    auto snapshot = [&](const S &digest) { return root / L"Packs" / wide(digest); };
    {
        // A staging failure before the directory rename must also roll back.
        bool failed = false;
        try {
            storeSnapshot(root, S(64, 'a'), newer);
        } catch (const exception &) {
            failed = true;
        }
        require(failed, "Staging accepted a mismatched fingerprint");
        for (auto &p : fs::directory_iterator(root / L"Packs"))
            require(p.path() == snapshot(firstKey) || p.path() == snapshot(secondKey), "Staging left a directory");
    }
    {
        // Deny renaming the settings file. The old pack must still work if the last write fails.
        Handle lock(CreateFileW(settings.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                FILE_ATTRIBUTE_NORMAL, nullptr));
        require(lock.h != INVALID_HANDLE_VALUE, "Cannot lock disposable settings");
        auto installLocked = [&] {
            gallery::Prepared pack{newer, incoming, key, false};
            try {
                manager::installPack(pack, false, false);
            } catch (const exception &e) {
                require(string_view(e.what()) == "Cannot save settings", "Unexpected snapshot failure");
                return;
            }
            throw runtime_error("Settings lock should prevent commit");
        };
        installLocked();
        require(!fs::exists(snapshot(key)) && !retiring.contains(key), "Failed update left an unindexed pack");
        // Simulate a matching snapshot that already existed before the attempt.
        storeSnapshot(root, key, newer);
        installLocked();
        require(collect(snapshot(key)) == newer, "Failed update removed a pre-existing snapshot");
        for (auto &p : fs::directory_iterator(root))
            require(p.path().filename().wstring().find(L".tmp.") == W::npos, "Failed update left an index temp file");
    }
    require(library.config() == previous && readFile(settings) == saved && active[0] == oldPet &&
                collect(snapshot(firstKey)) == first && collect(snapshot(secondKey)) == second,
            "Failed replacement changed the old library");

    commit(move(staged));
    require(oldPet->ver == "1.1.0" && oldPet->resolve("idle").at(0).image->bitmap.Get() &&
                forTask(0)->ver == "1.2.0" && forTask(1)->ver == "1.2.0",
            "A live companion must keep its original artwork");
    auto backup = readFile(root / L"PackSettings.bak.json");
    for (auto &old : {firstKey, secondKey})
        require(!fs::exists(snapshot(old)) && !fs::exists(root / L"Retired" / wide(old)) &&
                    readFile(settings).find(old) == S::npos && backup.find(old) == S::npos,
                "An obsolete edition or backup survived replacement");
    restore(root);
    auto &entry = library.entries.at(id);
    require(entry.versions.size() == 1 && entry.effective().key == key &&
                entry.effective().galleryDigest == S(64, 'b') && collect(snapshot(key)) == newer &&
                entry.favorite && entry.mask == 3 && !library.shuffle[0] && library.shuffle[1] &&
                library.selected(0) == id && library.selected(1) == defaults[1]->id && installed[0] == key,
            "Replacement did not preserve settings and gallery provenance across restart");
    auto manual = makePack("1.3.0");
    auto local = library;
    auto manualKey = fingerprint(manual);
    auto manualArt = decode(manual, -1);
    local.replace(manual, manualArt, manualKey);
    require(local.entries.at(id).effective().galleryDigest.empty(), "Local file inherited gallery trust");
    // An unknown file must be preserved, but never retried on every host tick.
    require(saveFile(snapshot(key) / L"Thumbs.db", "unrelated"), "Cannot seed altered snapshot");
    SnapshotWrite pending;
    storeSnapshot(root, manualKey, manual, &pending);
    commit(move(local), &pending);
    require(!retiring.contains(key) && !fs::exists(snapshot(key)), "Altered snapshot is still pending");
    bool preserved = false;
    for (auto &p : fs::directory_iterator(root / L"Quarantine"))
        if (readFile(p.path() / L"Thumbs.db") == "unrelated")
            preserved = true;
    require(preserved, "Unexpected file was lost during cleanup");
    restore(root);
    require(retiring.empty() && forTask(0)->ver == "1.3.0", "Quarantined pack was requeued");
    {
        // An exclusive lock is transient. Bound the retries, then resume on restart.
        auto dir = snapshot(manualKey);
        Handle lock(CreateFileW((dir / L"manifest.json").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING,
                                FILE_ATTRIBUTE_NORMAL, nullptr));
        require(lock.h != INVALID_HANDLE_VALUE, "Cannot lock old snapshot");
        auto data = makePack("1.4.0");
        auto art = decode(data, -1);
        auto next = library;
        auto digest = fingerprint(data);
        next.replace(data, art, digest);
        SnapshotWrite write;
        storeSnapshot(root, digest, data, &write);
        commit(move(next), &write);
        for (int i = 0; i < 6; ++i)
            cleanup();
        require(retiring.contains(manualKey) && retiring.at(manualKey).failures == 3 && fs::exists(dir),
                "Locked snapshot was discarded or retried indefinitely");
    }
    restore(root);
    require(retiring.empty() && !fs::exists(snapshot(manualKey)) && forTask(0)->ver == "1.4.0",
            "Unlocked snapshot cleanup did not resume on restart");
    testGallerySources(root / L"Receipts", image);
    restore({});
}
