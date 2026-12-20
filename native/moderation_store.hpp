#pragma once
#include "submission_queue.hpp"

// The reviewer folder is private and distinct from the incoming ZIP folder.
// Each decision adds one immutable directory. Only public/ and the single
// release asset of an approved revision are candidates for distribution.
namespace moderation {
using packs::require;
struct Inbox {
    fs::path root;
    J catalog, history = J::array();
    S head;
};

namespace store {
constexpr wchar_t index[] = L".aimonitor-review";
constexpr auto invalid = "Invalid review history";
S hashOf(const S &bytes) {
    auto hash = updates::hash(bytes);
    require(hash.starts_with("sha256:") && hash.size() == 71, "Review digest error");
    return hash.substr(7);
}
S encode(const J &j) { return j.dump(); }
J emptyCatalog() {
    return J{{"collection","community"}, {"schemaVersion",1}, {"catalogVersion",0}, {"companions",J::array()}};
}
J parseCatalog(const S &raw, bool allowZero = true) {
    if (allowZero && raw == encode(emptyCatalog()))
        return emptyCatalog();
    require(raw.find('\0') == S::npos, invalid);
    gallery::parseCatalogDocument(raw, true);
    return J::parse(raw);
}
fs::path location(const fs::path &root, size_t n) {
    require(n <= 99999999, invalid);
    return root / index / format(L"{:08}", n);
}
void plain(const fs::path &p) {
    require(packs::plainPackDir(p), "Missing or linked review directory");
}
void only(const fs::path &dir, set<W> expected) {
    plain(dir);
    for (auto &entry : fs::directory_iterator(dir))
        require(expected.erase(entry.path().filename().wstring()) == 1, "Unexpected file in distribution");
    require(expected.empty(), "Missing file in distribution");
}
S load(const fs::path &p, size_t limit = packs::MiB) {
    auto attr = GetFileAttributesW(p.c_str());
    require(attr != INVALID_FILE_ATTRIBUTES && !(attr & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)),
            "Missing or linked review file");
    return packs::bytes(p,limit);
}
void validReason(const S &reason) {
    submission::pack::checkText(reason,1024,"A short private review reason is required");
}
const J *findRow(const J &catalog, const S &id) {
    for (auto &row : catalog.at("companions"))
        if (row.at("id") == id)
            return &row;
    return nullptr;
}
J changed(J catalog, const S &id, const J *replacement) {
    auto &items = catalog.at("companions");
    auto it = find_if(items.begin(), items.end(), [&](auto &row) { return row.at("id") == id; });
    if (!replacement) {
        require(it != items.end(), "Companion is not listed");
        items.erase(it);
    } else if (it == items.end())
        items.push_back(*replacement);
    else
        *it = *replacement;
    catalog.at("catalogVersion") = packs::number(catalog.at("catalogVersion"), 0, INT_MAX - 1) + 1;
    return catalog;
}
} // namespace store

struct Candidate {
    J doc;
    S rawHash, archive, preview;

    void check() const {
        require(!seal.empty() && seal == store::hashOf(rawHash + doc.dump()), "Review data changed");
        submission::verify(doc.at("listing"), archive, preview);
    }
private:
    S seal;
    friend Candidate read(const S &);
};
Candidate read(const S &zipBytes) {
    auto files = submission::handoff::unpack(zipBytes);
    Candidate c;
    c.doc = submission::handoff::readDocument(files.at("submission.json"));
    c.rawHash = store::hashOf(zipBytes);
    c.archive = move(files.at("companion.aimon-pet"));
    c.preview = move(files.at("preview.png"));
    c.seal = store::hashOf(c.rawHash + c.doc.dump());
    c.check();
    return c;
}
fs::path revision(const Inbox &db, size_t decisionNumber) {
    require(decisionNumber <= db.history.size(), store::invalid);
    return store::location(db.root,decisionNumber);
}
fs::path revision(const Inbox &db) { return revision(db,db.history.size()); }
bool decided(const Inbox &db, const S &rawHash) {
    return !rawHash.empty() && any_of(db.history.begin(), db.history.end(),
        [&](const J &d) { return d.at("sha256") == rawHash; });
}
// A matching display credit is necessary, but the human reviewer must
// independently establish who controls the creator identity.
S problem(const Inbox &db, const Candidate &candidate) {
    if (decided(db, candidate.rawHash))
        return "already-decided";
    auto &row = candidate.doc.at("listing");
    auto id = str(row,"id");
    auto *previous = store::findRow(db.catalog,id);
    bool listed = previous != nullptr;
    // A withdrawal is a tombstone, including for an imported first edition.
    if (!previous)
        for (auto it = db.history.rbegin(); it != db.history.rend(); ++it)
            if (it->at("id") == id && it->at("action") != "reject") {
                previous = &*it;
                break;
            }
    if (previous && previous->at("author") != row.at("author"))
        return "author-mismatch";
    if (previous && packs::version(str(row,"version")) <= packs::version(str(*previous,"version")))
        return "version-conflict";
    if (!listed && db.catalog.at("companions").size() >= 512)
        return "catalog-full";
    if (id == "community.catalog-v1.json" || val(db.catalog,"catalogVersion") == INT_MAX)
        return "catalog-limit";
    return {};
}

namespace store {
J decision(const Inbox &db, const S &action, const J &row, const S &zip, const S &reason, const J &after) {
    return {{"action",action},{"id",str(row,"id")},{"version",str(row,"version")},{"author",str(row,"author")},
            {"sha256",zip},{"reason",reason},{"at",epoch()},{"catalogVersion",after.at("catalogVersion")},
            {"previousSha256",db.head},{"baseSha256",hashOf(encode(db.catalog))},{"catalogSha256",hashOf(encode(after))}};
}
void writeFresh(const fs::path &file, const S &contents) {
    Handle h(CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
    DWORD n{};
    require(h.h != INVALID_HANDLE_VALUE && WriteFile(h.h,contents.data(),DWORD(contents.size()),&n,nullptr) &&
            n == contents.size() && FlushFileBuffers(h.h), "Cannot stage review file");
}
// No mutable current pointer. Concurrent writers race for the exact same
// next directory and only one atomic same-volume rename can succeed.
void install(const fs::path &target, const packs::Files &files) {
    auto parent = target.parent_path();
    plain(parent.parent_path());
    plain(parent);
    ULONGLONG salt{};
    require(BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&salt),sizeof salt,
                            BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0, "Cannot stage review");
    auto stage = parent / format(L".stage-{:016x}", salt);
    packs::SnapshotWrite cleanup;
    require(fs::create_directory(stage), "Cannot create review stage");
    cleanup.source = &files;
    cleanup.dir = stage;
    for (auto &[key,bytes] : files) {
        auto relative = fs::path(wide(key));
        require(!relative.has_root_path(),invalid);
        auto file = stage / relative;
        auto dir = stage;
        plain(dir);
        for (auto &part : relative.parent_path()) {
            require(part != L"." && part != L"..", invalid);
            dir /= part;
            fs::create_directory(dir);
            plain(dir);
        }
        writeFresh(file, bytes);
        require(load(file,bytes.size()) == bytes, "Review stage verification failed");
    }
    require(MoveFileExW(stage.c_str(),target.c_str(),MOVEFILE_WRITE_THROUGH) != 0, "Review folder changed or locked");
    cleanup.finish();
}
} // namespace store

void initialize(const fs::path &privateRoot, const S &baseCatalogRaw) {
    require(!privateRoot.empty(), "Choose a private review folder");
    Inbox db;
    db.root = fs::absolute(privateRoot).lexically_normal();
    db.catalog = baseCatalogRaw.empty() ? store::emptyCatalog() : store::parseCatalog(baseCatalogRaw,false);
    auto catalog = store::encode(db.catalog);
    require(catalog.size() <= packs::MiB, "Community catalog too large");
    auto init = store::decision(db, "init", J{}, "", "", db.catalog);
    fs::create_directories(db.root);
    store::plain(db.root);
    auto dir = db.root / store::index;
    bool created = fs::create_directory(dir);
    store::plain(dir);
    require(fs::is_empty(dir), "Review history already exists");
    try {
        store::install(revision(db), {{"private/base.json",catalog},{"private/catalog.json",catalog},
                                     {"private/decision.json",store::encode(init)}});
    } catch (...) {
        // The launcher offers setup only for new folders. Remove our empty
        // marker on failure, never another reviewer's committed directory.
        if (created && packs::plainPackDir(dir))
            RemoveDirectoryW(dir.c_str());
        throw;
    }
}

// Reopen checks the small linked decision records, and just the initial and
// latest snapshots. No released art or archived pack is decoded on this path.
Inbox open(const fs::path &privateRoot) {
    using namespace store;
    require(!privateRoot.empty(), "Choose a private review folder");
    Inbox db;
    db.root = fs::absolute(privateRoot).lexically_normal();
    plain(db.root);
    auto dir = db.root / store::index;
    plain(dir);
    size_t count = 0;
    for (auto &entry : fs::directory_iterator(dir)) {
        auto name = entry.path().filename().wstring();
        if (name.starts_with(L".stage-"))
            continue;
        require(name.size() == 8 && name.find_first_not_of(L"0123456789") == W::npos, invalid);
        ++count;
    }
    require(count, "Review history not initialized");
    LL version = 0;
    S catalogHash;
    set<S> seen;
    // Reconstruct ownership from metadata even across withdrawals. This is
    // cheaper than parsing every historic catalog, each up to 1 MiB.
    map<S, pair<S,S>> owners;
    set<S> listed;
    for (size_t n = 0; n < count; ++n) {
        auto root = location(db.root,n);
        plain(root);
        auto priv = root / L"private";
        plain(priv);
        auto bytes = load(priv / L"decision.json",8192);
        auto d = J::parse(bytes);
        auto before = str(d,"baseSha256"), after = str(d,"catalogSha256");
        require(d.is_object() && d.size() == 11 && encode(d) == bytes && d.at("previousSha256") == db.head &&
                gallery::detail::digest(after) && d.at("at").is_number_integer() && val(d,"at") > 0, invalid);
        auto action = str(d,"action");
        if (!n) {
            auto base = load(priv / L"base.json");
            require(before == after && after == hashOf(base) && load(priv / L"catalog.json") == base &&
                    action == "init", invalid);
            auto seed = parseCatalog(base);
            version = val(seed,"catalogVersion");
            for (auto &row : seed.at("companions")) {
                auto id = str(row,"id");
                owners[id] = {str(row,"author"),str(row,"version")};
                listed.insert(id);
            }
        } else {
            auto id = str(d,"id"), zip = str(d,"sha256");
            require(before == catalogHash && id.starts_with("community.") && !str(d,"author").empty(),invalid);
            packs::version(str(d,"version"));
            if (action == "withdraw")
                require(zip.empty(),invalid);
            else
                require((action == "reject" || action == "approve") &&
                        gallery::detail::digest(zip) && seen.insert(zip).second,invalid);
            if (action == "approve")
                require(d.at("reason") == "",invalid);
            else
                validReason(str(d,"reason"));
            if (action != "reject") {
                auto owner = owners.find(id);
                pair<S,S> credit{str(d,"author"),str(d,"version")};
                if (action == "approve") {
                    require(owner == owners.end() || (owner->second.first == credit.first &&
                            packs::version(credit.second) > packs::version(owner->second.second)),invalid);
                    owners[id] = move(credit);
                    listed.insert(id);
                } else
                    require(owner != owners.end() && credit == owner->second && listed.erase(id) == 1,invalid);
                ++version;
            }
            require((action == "reject") == (before == after),invalid);
            db.history.push_back(d);
        }
        require(packs::number(d.at("catalogVersion"),0,INT_MAX) == version,invalid);
        catalogHash = after;
        db.head = hashOf(bytes);
    }
    auto priv = revision(db) / L"private";
    auto latest = load(priv / L"catalog.json");
    require(hashOf(latest) == catalogHash && (db.history.empty() ||
            hashOf(load(priv / L"base.json")) == str(db.history.back(),"baseSha256")),invalid);
    db.catalog = parseCatalog(latest);
    require(val(db.catalog,"catalogVersion") == version && encode(db.catalog) == latest,invalid);
    for (auto &row : db.catalog.at("companions")) {
        auto id = str(row,"id");
        require(listed.erase(id) == 1 && owners.at(id) == pair{str(row,"author"),str(row,"version")}, invalid);
    }
    require(listed.empty(),invalid);
    return db;
}

namespace store {
void commit(Inbox &db, const S &action, const J &row, const S &reason, const Candidate *candidate) {
    // The publisher holds the same exclusive, auto-deleted lock across its
    // final decision check and public writes. No abandoned lock on a crash.
    Handle writing(CreateFileW((db.root / L".publish.lock").c_str(),GENERIC_WRITE,0,nullptr,
                               CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE,nullptr));
    require(writing.h != INVALID_HANDLE_VALUE, "Review publication in progress");
    auto next = moderation::open(db.root);
    require(next.head == db.head && next.catalog == db.catalog && next.history == db.history, "Stale review snapshot");
    auto id = str(row,"id");
    auto zip = candidate ? candidate->rawHash : S{};
    if (candidate) {
        candidate->check();
        require(!decided(db,zip), "Submission already reviewed");
    }
    if (action != "approve")
        validReason(reason);
    packs::Files files;
    if (action == "approve") {
        auto conflict = problem(db,*candidate);
        require(conflict.empty(), conflict);
        auto item = row;
        item["approved"] = true;
        next.catalog = changed(db.catalog,id,&item);
        files["public/" + str(item,"preview")] = candidate->preview;
        files["release/" + str(item,"release") + "/" + str(item,"file")] = candidate->archive;
    } else if (action == "withdraw")
        next.catalog = changed(db.catalog,id,nullptr);
    auto after = encode(next.catalog);
    if (action != "reject") {
        gallery::parseCatalogDocument(after,true);
        files["public/community/catalog-v1.json"] = after;
    }
    auto d = decision(db,action,row,zip,reason,next.catalog);
    files["private/base.json"] = encode(db.catalog);
    files["private/catalog.json"] = move(after);
    files["private/decision.json"] = encode(d);
    next.head = hashOf(files.at("private/decision.json"));
    next.history.push_back(move(d));
    install(revision(next),files);
    db = move(next);
}
} // namespace store
void approve(Inbox &db, const Candidate &candidate) {
    store::commit(db,"approve",candidate.doc.at("listing"),"", &candidate);
}
void reject(Inbox &db, const Candidate &candidate, const S &reason) {
    store::commit(db,"reject",candidate.doc.at("listing"),reason, &candidate);
}
void withdraw(Inbox &db, const S &id, const S &reason) {
    auto row = store::findRow(db.catalog,id);
    require(row, "Companion is not listed");
    store::commit(db,"withdraw",*row,reason,nullptr);
}

// Recheck a selected historical release before an external publisher uses it.
// Loading another private folder or a standalone copy of public/ is insufficient.
void validateRevision(const fs::path &revisionDir) {
    using namespace store;
    auto dir = fs::absolute(revisionDir).lexically_normal();
    if (dir.filename().empty())
        dir = dir.parent_path();
    auto name = dir.filename().wstring();
    require(name.size() == 8 && name.find_first_not_of(L"0123456789") == W::npos &&
            dir.parent_path().filename() == store::index, invalid);
    auto n = size_t(stoul(name));
    auto db = moderation::open(dir.parent_path().parent_path());
    require(n && dir == revision(db,n),invalid);
    auto d = db.history.at(n-1);
    auto action = str(d,"action"), id = str(d,"id");
    require(action == "approve" || action == "withdraw","This decision has no public revision");
    auto priv = dir / L"private";
    auto base = load(priv / L"base.json"), after = load(priv / L"catalog.json");
    require(load(priv / L"decision.json",8192) == encode(d) && hashOf(base) == str(d,"baseSha256") &&
            hashOf(after) == str(d,"catalogSha256") && load(revision(db,n-1) / L"private" / L"catalog.json") == base,
            invalid);
    db.catalog = parseCatalog(base);
    db.history.erase(db.history.begin() + (n-1),db.history.end());
    auto catalog = parseCatalog(after,false);
    require(val(catalog,"catalogVersion") == val(d,"catalogVersion"),invalid);
    auto *row = findRow(action == "approve" ? catalog : db.catalog,id);
    require(row && row->at("author") == d.at("author") && row->at("version") == d.at("version") &&
            changed(db.catalog,id,action == "approve" ? row : nullptr) == catalog,invalid);
    auto community = dir / L"public" / L"community";
    only(dir / L"public",{L"community"});
    plain(community);
    require(load(community / L"catalog-v1.json") == after, "Changed public catalog");
    if (action == "withdraw") {
        only(community,{L"catalog-v1.json"});
        require(!fs::exists(dir / L"release"),invalid);
        return;
    }

    auto previewPath = dir / L"public" / wide(str(*row,"preview"));
    auto releaseDir = dir / L"release" / wide(str(*row,"release"));
    only(community,{L"catalog-v1.json",previewPath.parent_path().filename().wstring()});
    only(previewPath.parent_path(),{L"preview.png"});
    only(dir / L"release",{releaseDir.filename().wstring()});
    only(releaseDir,{wide(str(*row,"file"))});
    auto pending = *row;
    pending["approved"] = false;
    Candidate check;
    check.doc = {{"listing",pending}};
    check.rawHash = str(d,"sha256");
    require(problem(db,check).empty(),invalid);
    auto archive = load(releaseDir / wide(str(*row,"file")),submission::handoff::MaxPack);
    auto preview = load(previewPath,submission::handoff::MaxPreview);
    submission::verify(pending,archive,preview);
}
} // namespace moderation
