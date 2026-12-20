#pragma once
#include "gallery.hpp"

namespace gallery {
// Reuse a valid downloadable official row so both contracts get the same
// archive, provider and version checks. This fixture never contacts GitHub.
void testCommunityContract(J row) {
    using packs::require;
    row["id"] = "community.tw.moon-fox";
    row["official"] = false;
    row["approved"] = true;
    row["license"] = "CC BY 4.0";
    row["author"] = "月兔工房";
    row["release"] = "community-tw-moon-fox-v1.0.0";
    row["preview"] = "community/tw.moon-fox/preview.png";
    J doc = {{"schemaVersion", 1}, {"collection", "community"}, {"catalogVersion", 12},
             {"companions", J::array({row})}};
    auto parsed = parseCatalogDocument(doc.dump(), true);
    require(parsed.version == 12 && parsed.items.size() == 1 && parsed.items.front().community &&
                parsed.items.front().author == "月兔工房" && parsed.items.front().license == "CC BY 4.0",
            "Community credits and license");
    auto reject = [](const S &raw, bool community = true) {
        try {
            parseCatalog(raw, community);
        } catch (const exception &) {
            return;
        }
        throw runtime_error("Invalid community fixture accepted");
    };
    reject(doc.dump(), false);
    J edited = doc;
    edited["companions"] = J::array();
    require(parseCatalog(edited.dump(), true).empty(), "Empty approved collection");
    edited["companions"] = J::array({row, row});
    reject(edited.dump());
    edited = doc;
    edited.erase("collection");
    reject(edited.dump());
    edited["collection"] = "official";
    reject(edited.dump());
    reject("{\"collection\":\"community\"," + doc.dump().substr(1));
    auto invalidRow = [&](const S &key, const J &value) {
        J copy = doc;
        copy["companions"][0][key] = value;
        reject(copy.dump());
    };
    for (auto key : {"approved", "official", "license", "author", "minAppVersion"}) {
        J copy = doc;
        copy["companions"][0].erase(key);
        reject(copy.dump());
    }
    invalidRow("approved", false);
    invalidRow("approved", 1);
    invalidRow("official", true);
    invalidRow("official", 0);
    invalidRow("builtin", true);
    invalidRow("url", "https://example.org/file");
    invalidRow("license", "　");
    invalidRow("license", S(129, 'x'));
    invalidRow("license", "CC\nBY");
    invalidRow("author", "name\xc2\x85more"); // U+0085 next line
    invalidRow("name", "bad\xe2\x80\xaetitle"); // U+202E right-to-left override
    invalidRow("description", J{{"en", "a\xe2\x81\xa8" "b"}, {"zh-TW", "範例"}}); // U+2068 first strong isolate
    invalidRow("preview", "companions/tw.moon-fox/preview.png");
    invalidRow("preview", "community/another/preview.png");
    invalidRow("release", "community-");
    invalidRow("release", "luna-v1.0.0");
    for (S slug : {"-x", "A", "x..y", "x.", ".x", "x_y", "x/y"}) {
        J copy = doc;
        copy["companions"][0]["id"] = "community." + slug;
        copy["companions"][0]["preview"] = "community/" + slug + "/preview.png";
        reject(copy.dump());
    }
    const auto &item = parsed.items.front();
    packs::Art art;
    art.role = "any";
    art.id = item.id;
    art.name = item.name;
    art.ver = item.version;
    art.author = item.author;
    art.license = item.license;
    art.actions["idle"];
    verifyPack(item, art);
    art.license = "Different license";
    try {
        verifyPack(item, art);
    } catch (const exception &) {
        return;
    }
    throw runtime_error("Accepted community pack with mismatched license");
}

// Exercise cache, background and visible refresh paths without any HTTP calls.
void testCatalogRefresh(const fs::path &folder, J listing) {
    using packs::require;
    auto previous = move(known);
    const auto file = folder / L"catalog.json";
    const auto old = listing.dump();
    listing["companions"].erase(1); // Only built-in Moku remains.
    listing["catalogVersion"] = 4;
    const auto current = listing.dump();
    const S id = "org.aimonitor.luna";
    auto respond = [](Browser &b, const S &raw) {
        promise<S> response;
        b.catalog.result = response.get_future();
        response.set_value(raw);
        require(b.poll(), "Refresh must invalidate the gallery");
    };

    putCache(file, old);
    Browser b;
    b.dir = folder;
    b.visible = true;
    b.wanted = id;
    require(b.loadSaved() && b.items.at(b.index).id == id && !b.unlisted(), "Cached update target");
    respond(b, current);
    require(b.source == Source::Fresh && b.unlisted() && b.wanted == id && !b.notice.empty() &&
                !b.player.actor && !known.contains(id), "Withdrawal cannot silently select a different companion");
    respond(b, old);
    require(b.source == Source::Older && b.unlisted() && b.latest.version == 4 && !known.contains(id) &&
                cached(file, packs::MiB) == current, "Stale catalog must not restore a withdrawn companion");
    b.choose(0);
    require(!b.unlisted() && b.notice.empty() && b.player.actor && b.items.at(b.index).id == "builtin.moku",
            "First card can be explicitly selected after a withdrawal");
    b.leave();

    Browser background;
    background.dir = folder;
    require(background.loadSaved() && background.latest.version == 4, "Read catalog version on restart");
    respond(background, old);
    require(background.source == Source::Older && !known.contains(id) && cached(file, packs::MiB) == current,
            "Background checks must preserve newer cached listings");
    putCache(file, old); // Simulate an old file remaining after a failed cache write.
    require(!background.loadSaved() && !known.contains(id), "An old file cannot lower the in-memory version");
    respond(background, "{");
    require(background.latest.version == 4 && !known.contains(id), "Ignore invalid catalog responses");
    respond(background, current);
    require(background.source == Source::Fresh && cached(file, packs::MiB) == current,
            "Revalidating the current version repairs the saved catalog");
    known = move(previous);
}

void testCatalog() {
    using packs::require;
    J luna = {{"id", "org.aimonitor.luna"}, {"name", "Luna"}, {"version", "1.0.0"}, {"author", "csFishy"},
              {"official", true}, {"featured", true}, {"builtin", false}, {"minAppVersion", "0.5.0"},
              {"description", {{"en", "Moon fox"}, {"zh-TW", "月狐"}}}, {"providers", {"codex", "claude"}},
              {"actions", 1}, {"sounds", 0}, {"size", 32 * packs::MiB},
              {"preview", "companions/luna/preview.png"}, {"previewSha256", S(64, 'a')},
              {"file", "Luna.aimon-pet"}, {"release", "luna-v1.0.0"}, {"sha256", S(64, 'b')}};
    J moku = luna;
    moku["id"] = "builtin.moku";
    moku["name"] = "Moku";
    moku["builtin"] = true;
    moku["providers"] = J::array({"codex"});
    for (auto k : {"size", "preview", "previewSha256", "release", "file", "sha256"})
        moku.erase(k);
    J doc = {{"schemaVersion", 1}, {"catalogVersion", 3}, {"companions", J::array({moku, luna})}};
    testCommunityContract(luna);
    auto entries = parseCatalog(doc.dump());
    require(entries.size() == 2 && entries[0].builtin && entries[0].mask == 1 &&
                entries[1].descriptionZh == "月狐" && entries[1].mask == 3 && entries[1].compatible(),
            "Gallery parses official and built-in rows");
    auto reject = [](auto test) {
        try {
            test();
        } catch (const exception &) {
            return;
        }
        throw runtime_error("Gallery accepted an invalid fixture");
    };
    using transport::target;
    require(target(L"https://raw.githubusercontent.com/csfishy/AIMonitor-Gallery/main/catalog.json", false).path ==
                L"/csfishy/AIMonitor-Gallery/main/catalog.json", "Gallery origin");
    require(target(L"https://release-assets.githubusercontent.com/download?signature=abc", true).server ==
                L"release-assets.githubusercontent.com", "Gallery release redirect");
    for (auto path : {L"http://raw.githubusercontent.com/csfishy/AIMonitor-Gallery/main/catalog.json",
                      L"https://github.com.example.org/csfishy/AIMonitor-Gallery/releases/download/1/pack",
                      L"https://github.com/other/project/releases/download/1/pack",
                      L"https://raw.githubusercontent.com/csfishy/AIMonitor-Gallery/../other/preview.png",
                      L"https://raw.githubusercontent.com/csfishy/AIMonitor-Gallery/%2e%2e/preview.png",
                      L"https://outside.example/preview.png"})
        reject([&] { target(path, true); });
    reject([&] { target(L"https://release-assets.githubusercontent.com/file", false); });
    auto row = [&](const S &field, J value) {
        J changed = doc;
        changed["companions"][1][field] = move(value);
        return parseCatalog(changed.dump());
    };
    auto [major, minor, patch] = packs::appVersion;
    require(row("minAppVersion", format("{}.{}.{}", major, minor, patch)).back().compatible(),
            "Current pack version gate");
    require(!row("minAppVersion", format("{}.{}.{}", major, minor, patch + 1)).back().compatible(),
            "Future pack version gate");
    reject([&] { parseCatalog("{\"schemaVersion\":1," + doc.dump().substr(1)); });
    reject([&] { parseCatalog(S(packs::MiB, ' ') + doc.dump()); });
    reject([&] {
        J duplicate = doc;
        duplicate["companions"].push_back(luna);
        parseCatalog(duplicate.dump());
    });
    reject([&] { row("official", false); });
    reject([&] { row("builtin", true); });
    reject([&] { row("id", "Builtin.Moku"); });
    reject([&] { row("id", "Community.example"); });
    reject([&] { parseCatalog(doc.dump(), true); });
    reject([&] { row("version", "1.02.3"); });
    reject([&] { row("size", 32 * packs::MiB + 1); });
    reject([&] { row("preview", "companions/../preview.png"); });
    reject([&] { row("file", "other/Luna.aimon-pet"); });
    reject([&] { row("release", "%2E%2E"); });
    reject([&] { row("sha256", S(64, 'z')); });
    reject([&] { row("providers", J::array({"claude", "claude"})); });

    auto item = entries[1];
    packs::Art art;
    art.role = "any";
    art.id = item.id;
    art.name = item.name;
    art.ver = item.version;
    art.author = item.author;
    art.actions["idle"];
    verifyPack(item, art);
    art.author = "Different";
    reject([&] { verifyPack(item, art); });
    art.author = item.author;
    art.role = "claude";
    reject([&] { verifyPack(item, art); });

    // The worker checks the digest and IHDR limits before handing bytes to WIC.
    S png(64, '\0');
    png.replace(0, 8, "\x89PNG\r\n\x1a\n");
    png.replace(12, 4, "IHDR");
    png[11] = 13;
    png[18] = png[22] = 2; // 512 by 512
    item.previewSha256 = updates::hash(png).substr(7);
    verifyPreview(item, png);
    png[32] = 1;
    reject([&] { verifyPreview(item, png); });
    png[19] = 1;
    item.previewSha256 = updates::hash(png).substr(7);
    reject([&] { verifyPreview(item, png); });

    auto root = fs::temp_directory_path() / format(L"AIMonitor-gallery-{}-{}", GetCurrentProcessId(), ms());
    require(fs::create_directory(root), "Gallery fixture directory");
    auto file = root / L"catalog.json";
    auto old = root / L"thumbnails" / (W(64, L'a') + L".png");
    auto recent = root / L"thumbnails" / (W(64, L'b') + L".png");
    auto extra = root / L"thumbnails" / L"unrelated.png";
    require(cached(file, 4).empty() && !fresh(file), "Gallery empty cache");
    putCache(file, "a");
    putCache(file, "next");
    require(fresh(file) && cached(file, 4) == "next" && cached(file, 3).empty(), "Bounded gallery reads");
    auto now = fs::file_time_type::clock::now();
    fs::last_write_time(file, now - 7h);
    require(!fresh(file) && cached(file, 4) == "next", "Stale gallery remains browsable offline");
    fs::last_write_time(file, now + 1h);
    require(!fresh(file), "Future gallery timestamp");
    putCache(old, "old");
    putCache(recent, "new");
    putCache(extra, "other");
    fs::last_write_time(old, now - 1h);
    detail::prune(root, 7);
    require(!fs::exists(old) && cached(recent, 3) == "new" && cached(file, 4) == "next" &&
                cached(extra, 5) == "other", "Gallery evicts only its oldest thumbnails");
    testCatalogRefresh(root, doc);
    for (auto &path : {file, recent, extra, root / L"thumbnails", root})
        fs::remove(path);
}
} // namespace gallery
