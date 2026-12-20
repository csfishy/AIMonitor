#pragma once
#include "moderation_store.hpp"

namespace moderation {
// Keep historical verification independent of authorization. A later rejection
// of a different submission is not a revocation of the current edition.
bool currentDecision(const Inbox &db, size_t n) {
    const J &selected = db.history.at(n-1);
    if (selected.at("action") == "reject") return false;
    for (auto i=n; i<db.history.size(); ++i) {
        auto &d=db.history.at(i);
        if (d.at("id")==selected.at("id") && d.at("action")!="reject") return false;
    }
    return true;
}

// A private history is immutable. Publish only one still-current decision on
// top of the verified public state. Never copy a prior cancelled item from a
// later private catalog. Public versions can therefore skip cancelled numbers.
J project(const Inbox &db, size_t n, const S &liveBytes) {
    using namespace store;
    require(currentDecision(db,n),"Decision superseded");
    auto selected = db.history.at(n-1);
    const auto id = str(selected,"id");
    const auto version = val(selected,"catalogVersion");
    auto live = liveBytes=="null" ? emptyCatalog() : parseCatalog(liveBytes,false);
    auto actual = val(live,"catalogVersion");
    auto seedBytes = load(revision(db,0)/L"private"/L"catalog.json");
    auto seed = parseCatalog(seedBytes);
    require(actual >= val(seed,"catalogVersion") && actual <= val(db.catalog,"catalogVersion"), "Stale remote catalog");

    map<S,size_t> last, lastAtLive;
    map<pair<S,S>,size_t> approved;
    for (size_t i=1; i<=db.history.size(); ++i) {
        const auto &d=db.history.at(i-1);
        if (d.at("action")=="reject") continue;
        auto key=str(d,"id");
        last[key]=i;
        if (val(d,"catalogVersion")<=actual) {
            lastAtLive[key]=i;
            if (d.at("action")=="approve") approved[{key,str(d,"version")}]=i;
        }
    }
    auto snapshot = [&](size_t i) {
        auto bytes=load(revision(db,i)/L"private"/L"catalog.json");
        require(hashOf(bytes)==str(db.history.at(i-1),"catalogSha256"),invalid);
        return parseCatalog(bytes,false);
    };
    // Every live row must belong to the imported catalog or a checked edition
    // in this desk. An unrelated remote edit is never silently overwritten.
    for (const auto &row : live.at("companions")) {
        auto key=str(row,"id");
        if (auto prior=findRow(seed,key); prior && *prior==row) continue;
        auto index=approved.find({key,str(row,"version")});
        require(index!=approved.end(), "Unrecognized remote edition");
        auto previous=snapshot(index->second);
        auto prior=findRow(previous,key);
        require(prior && *prior==row,"Changed remote edition");
    }
    for (const auto &row : seed.at("companions")) {
        auto key=str(row,"id");
        if (!lastAtLive.contains(key)) {
            auto current=findRow(live,key);
            require(current && *current==row, "Changed imported listing");
        }
    }
    for (auto &[key,i]:last) {
        auto &d=db.history.at(i-1);
        auto existing=findRow(live,key);
        if (val(d,"catalogVersion")<=actual) {
            if (d.at("action")=="withdraw")
                require(!existing,"Remote withdrawal missing");
            else
                require(existing && existing->at("version")==d.at("version"),"Missing public edition");
        } else if (i<n) {
            // A delisting for an item which never reached GitHub needs no commit.
            require(d.at("action")=="withdraw" && !existing,"Publish earlier current decisions first");
        }
    }
    // A catalog commit may have succeeded while the draft promotion failed.
    // Allow a retry even after a later independent publication, but never
    // rewrite that newer catalog or revive a superseded decision.
    if (actual>=version)
        return {{"state","done"},{"catalog",live}};
    if (selected.at("action")=="withdraw" && !findRow(live,id))
        return {{"state","cancelled"}};
    auto after=snapshot(n);
    auto item=findRow(after,id);
    require((item!=nullptr)==(selected.at("action")=="approve"),invalid);
    auto result=changed(live,id,item);
    result["catalogVersion"]=version;
    parseCatalog(encode(result),false);
    return {{"state","apply"},{"catalog",result}};
}
} // namespace moderation
