#pragma once

namespace gallery {
enum class State { Builtin, Missing, Current, Update, Local, Newer, NeedsApp, NeedsRepair, InUse, Conflict };
map<S, Item> known;
S demoKey;

// v0.5.1, v0.6.0 and v0.6.1 shipped one optional pack before receipts
// existed. Match the fingerprint of its unpacked files, never its display name.
bool tracked(const S &id, const packs::Edition &edition) {
    if (edition.community != id.starts_with("community."))
        return false;
    return detail::digest(edition.galleryDigest) ||
           (id == "org.aimonitor.luna" && edition.ver == "1.0.0" &&
            edition.key == "5dbe395df5ea9a1c8897b069a64d01f18d301b97f70f123dd759e48aec380161") ||
           (demo && packs::library.transient() && !demoKey.empty() && edition.key == demoKey);
}
State stateOf(const Item &item, const packs::Catalog &lib = packs::library) {
    if (item.builtin)
        return State::Builtin;
    auto local = lib.entries.find(item.id);
    if (local == lib.entries.end())
        return item.compatible() ? State::Missing : State::NeedsApp;
    const auto &entry = local->second;
    if (entry.versions.empty() || entry.versions.front().failed)
        return State::NeedsRepair;
    const auto &v = entry.versions.front();
    if (v.community != item.community || !tracked(item.id, v))
        return State::Local;
    if (item.community && (v.author.empty() || v.author != item.author))
        return State::Conflict;
    auto from = packs::version(v.ver), to = packs::version(item.version);
    if (to < from)
        return State::Newer;
    if (to == from) {
        const S original = v.galleryDigest.empty()
            ? "0c192448d29a4635febcfeb63b6aedc01a41bb926f5eee409ffa0065c364adba" : v.galleryDigest;
        return original != item.sha256 ? State::Conflict : State::Current;
    }
    if (!item.compatible())
        return State::NeedsApp;
    // A provider must not silently lose its assigned companion or a favorite.
    for (int who = 0; who < 2; ++who)
        if (!(item.mask & (1 << who)) && ((entry.mask & (1 << who)) || lib.selected(who) == item.id))
            return State::InUse;
    return State::Update;
}
bool hasUpdate(const S &id) {
    auto it = known.find(id);
    return it != known.end() && stateOf(it->second) == State::Update;
}
int updateCount(bool community) {
    return int(count_if(known.begin(), known.end(), [community](const auto &row) {
        return row.second.community == community && stateOf(row.second) == State::Update;
    }));
}
int updateCount() {
    return updateCount(false) + updateCount(true);
}
// Each feed has its own refresh schedule. A valid empty community catalog
// withdraws its own listings without losing official update notifications.
void remember(const vector<Item> &items, bool community = false) {
    map<S, Item> latest;
    for (const auto &item : items)
        if (!item.builtin && item.community == community)
            latest.emplace(item.id, item);
    erase_if(known, [community](const auto &row) { return row.second.community == community; });
    known.merge(latest);
}

// Only the explicitly started update demo uses this tiny local stand-in.
// The real archive always comes from the catalog and follows normal validation.
packs::Files exampleFiles(const Item &item, const S &png) {
    verifyPreview(item, png);
    J m = {{"schemaVersion", 1}, {"id", item.id}, {"version", "0.9.0"}, {"name", "Luna"},
           {"author", "Demo"}, {"role", "any"}, {"license", "Demo"}};
    m["actions"]["idle"]["frames"] = J::array({{{"file", "sprites/idle.png"}}});
    return {{"manifest.json", m.dump()}, {"sprites/idle.png", png}};
}
void seedExample(const Item &item, const S &png) {
    packs::require(demo && packs::library.transient() && demoKey.empty() &&
                       item.id == "org.aimonitor.luna" && !packs::library.entries.contains(item.id),
                   "Update demo requires an empty temporary library");
    auto files = exampleFiles(item, png);
    auto art = packs::decode(files, -1);
    auto key = packs::fingerprint(files);
    packs::library.add(files, art, false, key);
    demoKey = key;
}
} // namespace gallery
