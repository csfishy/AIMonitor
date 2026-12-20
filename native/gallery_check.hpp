#pragma once
#include "gallery_trial_test.hpp"
// Explicit network integration check. Never read or modify a real pack library.
int galleryCheck() {
    using namespace manager;
    auto &b = gallery::browser;
    ofstream log("gallery-check.log");
    auto expect = [&](bool ok, const char *description) {
        log << description << (ok ? " OK" : " FAIL") << endl;
        packs::require(ok, description);
    };
    auto tmp = fs::temp_directory_path() / format(L"AIMonitor-GalleryCheck-{}-{}", GetCurrentProcessId(), ms());
    expect(fs::create_directory(tmp), "Isolated library");
    struct Scope {
        fs::path path;
        ~Scope() {
            gallery::browser.leave();
            error_code ec;
            fs::remove_all(path, ec);
        }
    } guard{tmp};
    packs::restore(tmp);
    init();
    navigate(Section::Modules);
    auto tickUntil = [&](auto done) {
        LL deadline = ms() + 270000;
        while (!done()) {
            galleryTick();
            packs::require(ms() < deadline, "Gallery check timed out");
            Sleep(25);
        }
    };
    change(Explore);
    tickUntil([&] { return !b.catalog.active() && !b.picture.active(); });
    expect(b.source == gallery::Source::Fresh && b.items.size() >= 3, "Download official catalog");
    auto chooseLuna = [&] {
        auto it = find_if(b.items.begin(), b.items.end(), [](const auto &row) {
            return row.id == "org.aimonitor.luna";
        });
        require(it != b.items.end(), "Luna missing from official catalog");
        b.choose(int(it - b.items.begin()));
    };
    chooseLuna();
    galleryTick();
    tickUntil([&] { return !b.picture.active(); });
    auto luna = b.items.at(b.index);
    expect(luna.id == "org.aimonitor.luna" && b.previews.contains(luna.previewSha256), "Verify Luna thumbnail");
    for (int lang : {1, 2}) {
        pref.lang = lang;
        pref.light = lang == 1;
        ui::theme();
        for (auto [w, h] : {pair{720, 500}, pair{1500, 1050}, pair{1016, 742}}) {
            render(w, h, w == 1500 ? 1.5f : 1.f);
            for (auto &btn : buttons) {
                auto r = btn.area;
                packs::require(r.left >= 0 && r.right * zoom <= w + 1 && r.top >= 0 && r.bottom * zoom <= h + 1 &&
                                   target((r.left + r.right) / 2, (r.top + r.bottom) / 2) == btn.code,
                               "Gallery control bounds");
            }
        }
        glassTest::example(screen, lang == 1 ? L"gallery-en.png" : L"gallery-zh.png");
    }
    expect(true, "Gallery controls at small, normal and high DPI in both languages");
    b.download.start([](auto &) { return S("corrupted"); });
    tickUntil([&] { return !b.download.active(); });
    expect(!b.notice.empty() && !library.entries.contains(luna.id), "Reject corrupted archive");
    b.download.start([size = luna.size](auto &) { return S(size, 'x'); });
    tickUntil([&] { return !b.download.active(); });
    expect(!b.notice.empty() && !library.entries.contains(luna.id), "Reject equal-length SHA-256 mismatch");
    change(GalleryGet);
    change(GalleryCancel);
    expect(!b.download.active() && library.entries.size() == 2, "Cancel leaves library unchanged");
    auto initial = library.config();
    change(DesktopTry);
    expect(b.download.active() && b.purpose == gallery::Purpose::Trial, "Request trial of a remote pack");
    change(GalleryCancel);
    expect(!gallery::trial::active() && !b.sample && !b.player.actor, "Canceled trial does not create a window");
    change(GalleryPlay);
    tickUntil([&] { return !b.download.active(); });
    expect(b.visible && b.hasSample() && b.player.art() == b.sample->art && library.config() == initial &&
               !fs::exists(tmp / L"Packs") && !fs::exists(tmp / L"PackSettings.json"),
           "Verified preview uses only memory and never installs a pack");
    auto &player = b.player;
    auto checkFrame = [&]() {
        render(1016, 742, 1.f);
        vector<DWORD> pixels;
        for (int y = 256; y < 515; ++y)
            pixels.insert(pixels.end(), screen.row(y) + 160, screen.row(y) + 355);
        return pixels;
    };
    auto initialFrame = checkFrame();
    for (int i = 0; i < 6; ++i)
        player.advance(player.last + 110, true);
    expect(player.elapsed == 660 && initialFrame != checkFrame(), "Real animated artwork on the gallery stage");
    change(GalleryPlay);
    auto paused = checkFrame();
    player.advance(player.last + 500, true);
    expect(player.paused && player.elapsed == 660 && paused == checkFrame(), "Pause freezes preview frames");
    change(GalleryPlay);
    player.advance(player.last + 500, false);
    expect(!player.paused && player.elapsed == 660, "Minimized preview consumes no animation time");
    for (int lang : {1, 2}) {
        pref.lang = lang;
        pref.light = lang == 1;
        ui::theme();
        for (auto [w, h] : {pair{720, 500}, pair{1500, 1050}, pair{1016, 742}}) {
            render(w, h, w == 1500 ? 1.5f : 1.f);
            for (auto &btn : buttons) {
                auto r = btn.area;
                packs::require(r.left >= 0 && r.right * zoom <= w + 1 && r.top >= 0 && r.bottom * zoom <= h + 1 &&
                                   target((r.left + r.right) / 2, (r.top + r.bottom) / 2) == btn.code,
                               "Animated gallery control bounds");
            }
        }
        glassTest::example(screen, lang == 1 ? L"motion-en.png" : L"motion-zh.png");
    }
    change(GalleryBack);
    expect(player.index == int(player.scenes.size()) - 1, "Previous scene wraps to the last");
    for (int i = 0; i < int(player.scenes.size()); ++i) {
        change(GalleryForward);
        player.elapsed = 810;
        checkFrame();
        packs::require(player.index == i && !sceneTitle(player).empty(), "Missing gallery scene");
    }
    player.elapsed = player.scene().duration - 10;
    expect(player.advance(player.last + 50, true) && player.index == 0, "Auto-play wraps after all jobs and events");
    testGalleryTrial(player.art(), log);
    change(DesktopTry);
    expect(gallery::trial::active() && !b.download.active() && library.config() == initial,
           "Launch temporary Luna from the gallery without another download");
    change(DesktopTry);
    expect(!gallery::trial::active(), "End trial in the gallery");
    auto selectedIndex = b.index;
    change(DesktopTry);
    b.choose((selectedIndex + 1) % int(b.items.size()));
    expect(!gallery::trial::active(), "Changing the companion dismisses its trial");
    b.choose(selectedIndex);
    expect(b.hasSample() && player.actor && !b.download.active(), "Reselect preview in memory");
    {
        // Test catalog withdrawal using the same verified textures, without cloning the pack.
        gallery::Browser stale;
        stale.sample = gallery::Prepared{{}, player.art(), {}, false};
        stale.sampleDigest = luna.sha256;
        auto incompatible = luna;
        incompatible.minimum = "999.0.0";
        stale.assign({incompatible});
        expect(!stale.sample && !stale.player.actor, "Catalog refresh invalidates incompatible previews");
    }
    change(GalleryGet);
    expect(!b.download.active() && !b.sample && !player.actor, "Install from verified memory and release preview");
    expect(!b.visible && selected && selected->id == luna.id && library.entries.contains(luna.id),
           "Download, verify, install and select Luna");
    expect(library.selected(0) == "builtin.moku" && library.selected(1) == "builtin.poka",
           "Download does not apply to either provider");
    change(DesktopTry);
    expect(gallery::trial::active() && library.config().at("codex") == initial.at("codex"),
           "My packs trial does not apply the pack");
    change(DesktopTry);
    change(Apply0);
    expect(library.selected(0) == luna.id && library.selected(1) == "builtin.poka", "Apply only to Codex");
    selected.reset();
    packs::restore(tmp);
    expect(packs::active[0]->id == luna.id && packs::active[1]->id == "builtin.poka", "Persist selection on reload");
    change(Explore);
    expect(!b.catalog.active() && b.source == gallery::Source::Cached, "Reopen without a catalog request");
    // The featured slot can change independently of the application.
    auto reordered = b.items;
    for (auto &item : reordered)
        item.featured = item.builtin;
    b.assign(move(reordered));
    chooseLuna();
    expect(b.items.front().builtin && b.items.at(b.index).id == luna.id,
           "Find installed Luna by ID when featured order changes");
    b.catalog.start([](auto &) -> S { throw runtime_error("offline"); });
    tickUntil([&] { return !b.catalog.active() && !b.picture.active(); });
    expect(b.source == gallery::Source::Offline && b.previews.contains(luna.previewSha256), "Offline with thumbnail");
    change(DesktopTry);
    expect(gallery::trial::active() && !b.download.active(), "Offline installed trial");
    change(GalleryGet);
    expect(!gallery::trial::active() && !b.visible && library.entries.size() == 3 && id == luna.id, "Open installed pack without duplicates");
    change(Explore);
    b.choose(0);
    for (int i = 0; i < 4; ++i)
        b.wheel(-WHEEL_DELTA / 4);
    expect(b.index == 1, "Accumulate precision wheel input");
    for (int i = 0; i < int(b.items.size()); ++i)
        if (b.items[i].builtin) {
            b.choose(i);
            break;
        }
    expect(b.items.at(b.index).builtin, "Select built-in companion");
    auto builtin = b.items.at(b.index).id;
    expect(b.player.actor && !b.download.active(), "Built-in preview is ready without downloading");
    change(DesktopTry);
    expect(gallery::trial::active(), "Built-in trial opens");
    navigate(Section::General);
    expect(!gallery::trial::active() && !b.player.actor && !b.visible, "Changing sections ends the trial and preview");
    navigate(Section::Modules);
    change(Explore);
    for (int i = 0; i < int(b.items.size()); ++i)
        if (b.items[i].id == builtin)
            b.choose(i);
    change(GalleryGet);
    expect(!b.visible && id == builtin && library.entries.size() == 3, "Built-in opens without download");
    change(Explore);
    change(RefreshGallery);
    navigate(Section::General);
    expect(!b.visible && !b.catalog.active() && b.items.empty(), "Leaving cancels refresh");
    // Exercise a real public upgrade without publishing a fabricated older release.
    using gallery::State;
    auto saved = library;
    expect(saved.entries.at(luna.id).effective().galleryDigest == luna.sha256 &&
               gallery::stateOf(luna) == State::Current, "Persist gallery receipt");
    auto &original = saved.entries.at(luna.id).versions.front();
    original.galleryDigest.clear();
    if (luna.version == "1.0.0")
        expect(gallery::stateOf(luna, saved) == State::Current, "Recognize exact pre-receipt Luna snapshot");
    original.key = S(64, 'a');
    expect(gallery::stateOf(luna, saved) == State::Local, "Do not overwrite a custom pack with the same ID");
    original.galleryDigest = S(64, 'b');
    expect(gallery::stateOf(luna, saved) == State::Conflict, "Reject republished bytes at the same version");
    original.ver = "1.9.9";
    auto future = luna;
    future.version = "1.10.0";
    expect(gallery::stateOf(future, saved) == State::Update, "Compare numeric version components");
    future.version = "1.9.8";
    expect(gallery::stateOf(future, saved) == State::Newer, "Never downgrade a newer local pack");
    future.version = "1.10.0";
    future.mask = 2;
    expect(gallery::stateOf(future, saved) == State::InUse, "Block removal of assigned provider");
    future.minimum = "999.1.0";
    expect(gallery::stateOf(future, saved) == State::NeedsApp, "Block incompatible updates");
    auto oldRoot = tmp / L"Gallery";
    auto file = wide(luna.previewSha256 + ".png");
    auto png = gallery::cached(oldRoot / L"thumbnails" / file, 2 * MiB);
    auto upgrade = tmp / L"Upgrade";
    gallery::putCache(upgrade / L"Gallery" / L"catalog.json", gallery::cached(oldRoot / L"catalog.json", MiB));
    gallery::putCache(upgrade / L"Gallery" / L"thumbnails" / file, png);
    restore(upgrade);
    auto data = gallery::exampleFiles(luna, png);
    auto old = decode(data, -1);
    S oldKey = fingerprint(data);
    auto before = library;
    before.add(data, old);
    auto &entry = before.entries.at(luna.id);
    entry.favorite = true;
    entry.mask = 3;
    entry.versions.front().galleryDigest = S(64, 'a');
    before.use(luna.id, 0);
    before.shuffle[1] = true;
    commit(move(before));
    auto oldConfig = library.config();
    init();
    navigate(Section::Modules);
    expect(id == luna.id && gallery::hasUpdate(id) && gallery::updateCount() == 1, "Available update in My packs");
    b.demoUpdate = true;
    change(CheckGallery);
    galleryTick();
    tickUntil([&] { return !b.catalog.active() && !b.picture.active(); });
    expect(b.visible && b.items.at(b.index).id == luna.id && !b.player.actor,
           "Open the new gallery version without mislabeling old art");
    auto checkUI = [&](const wchar_t *en, const wchar_t *zhFile) {
        for (int lang : {1, 2}) {
            pref.lang = lang;
            pref.light = lang == 1;
            ui::theme();
            for (auto [w, h] : {pair{720, 500}, pair{1500, 1050}, pair{1016, 742}}) {
                render(w, h, w == 1500 ? 1.5f : 1.f);
                for (auto &btn : buttons) {
                    auto r = btn.area;
                    require(r.left >= 0 && r.right * zoom <= w + 1 && r.top >= 0 && r.bottom * zoom <= h + 1 &&
                                target((r.left + r.right) / 2, (r.top + r.bottom) / 2) == btn.code,
                            "Gallery update control bounds");
                }
            }
            glassTest::example(screen, lang == 1 ? en : zhFile);
        }
    };
    auto control = [&](int code) -> BoxF {
        auto it = find_if(buttons.begin(), buttons.end(), [&](const auto &btn) { return btn.code == code; });
        require(it != buttons.end(), "Expected gallery button");
        return it->area;
    };
    auto fullList = b.items;
    auto withdrawn = fullList;
    erase_if(withdrawn, [&](const auto &row) { return row.id == luna.id; });
    b.assign(withdrawn);
    checkUI(L"unlisted-en.png", L"unlisted-zh.png");
    expect(b.unlisted() && b.wanted == luna.id && !b.player.actor &&
               none_of(buttons.begin(), buttons.end(), [](const auto &btn) {
                   return btn.code == GalleryGet || btn.code == GalleryPlay || btn.code == DesktopTry ||
                          btn.code == ConfirmUpdate;
               }), "Withdrawn item keeps its own panel and cannot install another pack");
    change(GalleryGet);
    change(DesktopTry);
    change(GalleryPlay);
    expect(!b.download.active() && !gallery::trial::active() && !b.player.actor && b.unlisted(),
           "Ignore stale action commands for withdrawn listing");
    control(OpenUnlisted);
    change(OpenUnlisted);
    expect(!b.visible && id == luna.id && selected && selected->ver == old->ver &&
               library.config() == oldConfig, "Withdrawn listing opens the original installed copy");
    gallery::remember(fullList);
    change(CheckGallery);
    galleryTick();
    tickUntil([&] { return !b.catalog.active() && !b.picture.active(); });
    b.assign(withdrawn);
    change(GallerySlot);
    expect(!b.unlisted() && b.index == 0, "First card can be explicitly selected after withdrawal");
    b.assign(fullList);
    chooseLuna();
    galleryTick();
    tickUntil([&] { return !b.picture.active(); });
    for (auto [w, h] : {pair{720, 500}, pair{1500, 1050}, pair{1016, 742}}) {
        auto dpi = w == 1500 ? 1.5f : 1.f;
        render(w, h, dpi);
        auto trial = control(DesktopTry), update = control(GalleryGet);
        require(abs((trial.right - trial.left) - (update.right - update.left)) < .001f,
                "Trial and Update must have equal widths");
        auto x = (update.left + update.right) / 2, y = (update.top + update.bottom) / 2;
        change(target(x, y));
        render(w, h, dpi);
        auto confirm = control(ConfirmUpdate), cancel = control(CancelUpdate);
        require(confirm.left == trial.left && confirm.right == trial.right &&
                    cancel.left == update.left && cancel.right == update.right,
                "Confirmation must reuse both original button bounds");
        require(b.reviewing && confirm.right < update.left && target(x, y) == CancelUpdate,
                "Update click overlaps confirmation");
        change(target(x, y));
        require(!b.reviewing && !b.download.active() && library.config() == oldConfig,
                "Repeated click replaced the pack");
    }
    expect(true, "Equal-width update buttons keep their positions before and during confirmation");
    expect(true, "Two clicks at the same location never confirm an update at any tested DPI");
    checkUI(L"update-en.png", L"update-zh.png");
    change(GalleryGet);
    expect(b.matchesReview() && b.reviewing && !b.download.active(), "Review must precede update");
    checkUI(L"confirm-en.png", L"confirm-zh.png");
    change(CancelUpdate);
    expect(!b.reviewing && !b.download.active() && library.config() == oldConfig,
           "Cancel confirmation without downloading");
    change(GalleryGet);
    b.replacing = S(64, 'e');
    change(ConfirmUpdate);
    expect(!b.download.active(), "Reject stale confirmation");
    change(CancelUpdate);
    change(GalleryGet);
    change(ConfirmUpdate);
    expect(b.purpose == gallery::Purpose::Update && b.download.active(), "Start confirmed transfer");
    change(GalleryCancel);
    expect(!b.download.active() && packs::active[0] == old, "Cancel update preserves active pack");
    change(GalleryGet);
    b.reviewing = false;
    b.purpose = gallery::Purpose::Update;
    b.download.start([](auto &) { return S("bad archive"); });
    tickUntil([&] { return !b.download.active(); });
    expect(!b.notice.empty() && packs::active[0] == old && fs::exists(upgrade / L"Packs" / wide(oldKey)),
           "Failed update keeps old snapshot");
    change(GalleryPlay);
    tickUntil([&] { return !b.download.active(); });
    expect(b.hasSample() && b.player.art()->ver == luna.version && packs::active[0] == old,
           "Preview update before replacing a pack");
    change(GalleryGet);
    change(ConfirmUpdate);
    expect(!b.visible && !b.download.active() && selected && selected->ver == luna.version &&
               old->ver == "0.9.0" && packs::active[0] != old, "Promote preview without downloading again");
    expect(!fs::exists(upgrade / L"Packs" / wide(oldKey)) && !fs::exists(upgrade / L"PackSettings.bak.json") &&
               library.entries.at(luna.id).versions.size() == 1, "Replaced version leaves no backup");
    restore(upgrade);
    expect(library.entries.at(luna.id).favorite && library.entries.at(luna.id).mask == 3 && library.shuffle[1] &&
               library.selected(0) == luna.id && gallery::updateCount() == 0 && gallery::stateOf(luna) == State::Current,
           "Restart preserves assignments, favorites and update status");
    log << "PASS" << endl;
    return 0;
}
