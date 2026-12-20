#pragma once

// The offline exercise uses the real renderer, download verification and
// install path. Never attach a preview to an actual work conversation.
int testCommunityGallery() {
    using namespace manager;
    ofstream log("community-check.log");
    auto expect = [&](bool ok, const char *text) {
        log << text << (ok ? " OK" : " FAIL") << endl;
        require(ok, text);
    };
    require(testing, "Community check needs isolation");
    auto &b = gallery::browser;
    restore({});
    pref.sound = false;
    init();
    navigate(Section::Modules);
    auto settle = [&] {
        LL deadline = ms() + 15000;
        do {
            galleryTick();
            require(ms() < deadline, "Community check timed out");
            Sleep(4);
        } while (b.picture.active() || b.download.active() || b.catalog.active());
    };
    auto capture = [&](const W &base) {
        for (int language : {1, 2}) {
            pref.lang = language;
            pref.light = language == 1;
            ui::theme();
            for (auto [w,h] : {pair{720,500}, pair{1500,1050}, pair{1016,742}}) {
                render(w,h,w == 1500 ? 1.5f : 1.f);
                for (auto &control : buttons) {
                    auto r = control.area;
                    require(r.left >= 0 && r.top >= 0 && r.bottom * zoom <= h + 1 && r.right * zoom <= w + 1 &&
                                target((r.left + r.right)/2, (r.top + r.bottom)/2) == control.code,
                            "Community control bounds");
                }
            }
            glassTest::example(screen, (base + (language == 1 ? L"-en.png" : L"-zh.png")).c_str());
        }
    };
    b.demoCommunity = true;
    b.enter({}, {}, false, true);
    settle();
    expect(b.examples() && b.items.size() == 3 && b.previews.size() == 3 && library.entries.size() == 2,
           "Load three sample companions without a network or installation");
    auto first = b.items.front();
    expect(first.community && first.id == "community.momo" && first.mask == 3 && first.license == "MIT",
           "Community identity, provider support and license");
    capture(L"community");
    expect(true, "Community layout in two languages at three sizes");
    for (int who : {1, 2}) {
        change(ForAll + who);
        settle();
        expect(b.items.size() == 2 && b.items.at(1).mask == who &&
                   all_of(b.items.begin(), b.items.end(), [&](auto &i) { return i.mask & who; }),
               who == 1 ? "Filter for Codex" : "Filter for Claude");
        change(GallerySlot + 1);
        change(GalleryPlay);
        settle();
        expect(b.hasSample() && b.player.art()->id == b.items.at(1).id && !b.player.art()->supports(2-who),
               "Verify animation and role of a filtered companion");
        capture(who == 1 ? L"community-sora" : L"community-kinako");
    }
    change(ForAll);
    change(GallerySlot);
    settle();
    change(GalleryGet);
    expect(b.reviewing && b.matchesReview() && !b.download.active(), "Review before installing");
    capture(L"community-install");
    change(target(1016.f * .81f, 742.f / 2 + 104.5f));
    expect(!b.reviewing && !b.download.active() && library.entries.size() == 2,
           "Repeat click cancels a community install");
    change(GalleryGet);
    b.expected = S(64, '0');
    change(ConfirmUpdate);
    expect(!b.download.active() && library.entries.size() == 2, "Reject stale community confirmation");
    change(CancelUpdate);
    change(DesktopTry);
    settle();
    expect(gallery::trial::active() && b.hasSample() && library.entries.size() == 2, "Try before installing");
    change(ForCodex);
    expect(!gallery::trial::active(), "Filter change ends trial");
    change(ForAll);
    settle();
    change(GalleryGet);
    change(ConfirmUpdate);
    expect(!b.visible && library.entries.size() == 3 && selected && selected->id == first.id &&
               gallery::stateOf(first) == gallery::State::Current && library.selected(0) == "builtin.moku",
           "Confirm reuses verified preview and leaves assignments intact");
    change(CheckGallery);
    settle();
    expect(b.examples() && b.community && b.items.at(b.index).id == first.id, "Check online routes by origin");
    change(GallerySlot + 1);
    change(GalleryGet);
    change(ConfirmUpdate);
    settle();
    expect(!b.visible && selected && selected->id == "community.sora", "Direct install with no previous preview");

    // Seed a second, disposable disk library as if a reviewed catalog had
    // already been fetched. No network request, even for thumbnails.
    auto root = fs::temp_directory_path() / format(L"AIMonitor-Community-{}-{}", GetCurrentProcessId(), ms());
    require(fs::create_directory(root), "Isolated community folder");
    struct Guard {
        fs::path dir;
        ~Guard() {
            gallery::browser.leave();
            error_code ec;
            fs::remove_all(dir, ec);
        }
    } guard{root};
    {
        gallery::Browser unavailable;
        unavailable.selectFeed(root, true);
        unavailable.visible = true;
        promise<S> response;
        unavailable.catalog.result = response.get_future();
        response.set_exception(make_exception_ptr(gallery::NotPublished{}));
        unavailable.poll();
        expect(unavailable.source == gallery::Source::Unpublished && unavailable.items.empty(),
               "Distinguish an unpublished community catalog from connectivity failures");
    }
    auto feed = root / L"CommunityGallery";
    auto doc = gallery::communityDemo::catalog();
    auto rows = gallery::parseCatalog(doc, true);
    gallery::putCache(feed / L"catalog.json", doc);
    for (auto &item : rows)
        gallery::putCache(feed / L"thumbnails" / wide(item.previewSha256 + ".png"), gallery::communityDemo::preview(item));
    J builtin = {{"id","builtin.moku"},{"name","Moku"},{"author","AIMonitor"},{"version","1.0.0"},
                 {"minAppVersion","0.5.0"},{"builtin",true},{"official",true},{"featured",true},
                 {"description",{{"en","Cloud"},{"zh-TW","雲朵"}}},{"providers",{"codex"}},{"actions",1},{"sounds",0}};
    J official = {{"schemaVersion",1},{"catalogVersion",45},{"companions",J::array({builtin})}};
    gallery::putCache(root / L"Gallery" / L"catalog.json", official.dump());
    b.demoCommunity = false;
    restore(root);
    init();
    b.enter(root);
    expect(!b.community && b.items.size() == 1 && b.items.front().builtin, "Official v1 feed remains separate");
    change(CommunityFeed);
    settle();
    expect(!b.examples() && b.source == gallery::Source::Cached && b.latest.version == 1 && b.previews.size() == 3,
           "Community cache independent of official version 45");
    change(GalleryGet);
    b.catalog.provide(official.dump());
    settle();
    expect(b.source == gallery::Source::Offline && gallery::cached(feed/L"catalog.json", MiB) == doc,
           "Wrong feed cannot overwrite valid community cache");
    change(CancelUpdate);
    auto preview = preparePack({}, first, gallery::communityDemo::archive(first));
    preview.art->uploadPending();
    b.sample = move(preview);
    b.sampleDigest = first.sha256;
    change(GalleryGet);
    change(ConfirmUpdate);
    expect(!b.visible && selected && selected->id == first.id, "Community installation saved to isolated library");
    restore(root);
    expect(gallery::stateOf(first) == gallery::State::Current && library.entries.at(first.id).effective().community,
           "Community source retained across restart");
    init();
    b.enter(root, first.id, false, true);
    change(ForClaude);
    J empty = {{"schemaVersion",1},{"collection","community"},{"catalogVersion",2},{"companions",J::array()}};
    b.catalog.provide(empty.dump());
    settle();
    expect(b.items.empty() && b.unlisted() && !b.player.actor && !gallery::known.contains(first.id),
           "Last community pack withdrawn without selecting a replacement");
    capture(L"community-withdrawn");
    b.catalog.provide(doc);
    settle();
    expect(b.source == gallery::Source::Older && b.items.empty(), "Reject stale community response");
    change(OpenUnlisted);
    expect(!b.visible && selected && selected->id == first.id, "Withdrawn local copy still accessible");
    b.enter(root, {}, false, true);
    capture(L"community-empty");
    change(OfficialFeed);
    expect(!b.community && b.latest.version == 45 && b.items.front().builtin, "Returning to Official preserves catalog");
    b.leave();
    restore({});
    log << "PASS" << endl;
    return 0;
}
