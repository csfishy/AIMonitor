#pragma once
#include "moderation_store.hpp"

namespace moderation {
void testStore(auto &check, const fs::path &freshTestDir, const Candidate &valid) {
    auto fails = [](auto f) {
        try {
            f();
        } catch (const exception &) {
            return true;
        }
        return false;
    };
    auto root = freshTestDir / L"review";
    const auto &listing = valid.doc.at("listing");
    S id = str(listing,"id"), author = str(listing,"author");
    auto edition = [&](int major, const S &credit) {
        auto files = packs::collect({},&valid.archive);
        auto m = submission::pack::manifest(files);
        m["version"] = to_string(major) + ".0.0";
        m["author"] = credit;
        files["manifest.json"] = m.dump();
        auto prepared = submission::prepare(files,submission::defaults(files),valid.preview);
        return moderation::read(submission::envelope(prepared,true));
    };
    check(fails([&]{ initialize(root,"{}"); }) && !fs::exists(root), "Invalid seed cannot create a review store");
    initialize(root,"");
    auto db = moderation::open(root);
    check(db.history.empty() && db.catalog == store::emptyCatalog() &&
          !fs::exists(revision(db)/L"public") && fails([&]{ validateRevision(revision(db)); }),
          "Explicit empty seed is private and unpublishable");
    check(fails([&]{ initialize(root,""); }), "Initializing an existing review folder never replaces it");

    auto stale = db;
    auto modified = valid;
    modified.doc["listing"]["author"] = "different";
    check(fails([&]{ approve(db,modified); }), "Changed review data cannot be approved");
    modified = valid;
    modified.archive.back() ^= 1;
    check(fails([&]{ approve(db,modified); }) && db.history.empty(), "Changed review bytes cannot be approved");
    modified = valid;
    modified.rawHash[0] = modified.rawHash[0] == 'a' ? 'b' : 'a';
    check(fails([&]{ reject(db,modified,"wrong bytes"); }), "A different ZIP cannot inherit a decision");

    approve(db,valid);
    auto first = revision(db);
    auto row = listing;
    row["approved"] = true;
    auto publicCatalog = fs::path(L"public/community/catalog-v1.json");
    auto release = first / L"release" / wide(str(row,"release")) / wide(str(row,"file"));
    auto thumbnail = first / L"public" / wide(str(row,"preview"));
    check(db.history.size()==1 && db.catalog.at("catalogVersion")==1 &&
          db.catalog.at("companions")==J::array({row}) && listing.at("approved")==false,
          "Only the approved catalog copy changes review state");
    check(packs::bytes(release,submission::handoff::MaxPack)==valid.archive &&
          packs::bytes(thumbnail,submission::handoff::MaxPreview)==valid.preview &&
          store::parseCatalog(readFile(first/publicCatalog),false)==db.catalog,
          "Approved revision contains the exact reviewed pack and preview");
    check(store::parseCatalog(readFile(first/L"private/base.json"))==stale.catalog &&
          !fs::exists(first/L"public/submission.json") && !fs::exists(first/L"public/decision.json"),
          "Public sources stay separate from the private review record");
    validateRevision(first);
    check(fails([&]{ reject(stale,valid,"Stale"); }) && stale.history.empty() &&
          moderation::open(root).history==db.history,"A second reviewer cannot overwrite an existing decision");
    check(decided(db,valid.rawHash) && problem(db,valid)=="already-decided" &&
          fails([&]{ approve(db,valid); }) && fails([&]{ reject(db,valid,"Duplicate"); }),
          "No duplicate or contradictory decision for the same ZIP");

    auto nextMajor = packs::version(str(listing,"version"))[0] + 1;
    auto other = edition(nextMajor,author=="Other" ? "Someone" : "Other");
    check(problem(db,other)=="author-mismatch" && fails([&]{ approve(db,other); }),
          "A different creator cannot claim a listed ID");
    check(fails([&]{ reject(db,other,"  "); }) && fails([&]{ reject(db,other,S(1025,'x')); }),
          "A private reason is required and bounded");
    auto previous = db.catalog;
    reject(db,other,"署名需確認");
    auto rejected = revision(db);
    check(previous==db.catalog && decided(db,other.rawHash) && !fs::exists(rejected/L"public") &&
          !fs::exists(rejected/L"release") && fails([&]{ validateRevision(rejected); }),
          "Rejection stays private and advances no public version");
    db = moderation::open(root);
    check(db.history.back().at("reason")=="署名需確認" && db.history.size()==2,
          "Reopen restores private notes and review order");

    check(fails([&]{ withdraw(db,id,""); }) && fails([&]{ withdraw(db,id+".not-listed","missing"); }),
          "Withdrawal needs an existing listing and a reason");
    withdraw(db,id,"Creator request");
    auto removed = revision(db);
    check(db.catalog.at("catalogVersion")==2 && db.catalog.at("companions").empty() &&
          !fs::exists(removed/L"release") && !fs::exists(removed/L"public"/wide(str(row,"preview"))) &&
          readFile(first/publicCatalog)==store::encode(previous) && readFile(removed/L"private/base.json")==store::encode(previous),
          "Withdrawal changes one listing and keeps the prior release intact");
    validateRevision(removed);
    check(fails([&]{ withdraw(db,id,"Already gone"); }),"Cannot withdraw twice");
    auto alt = edition(nextMajor+1,author=="Else" ? "Another" : "Else");
    check(problem(db,alt)=="author-mismatch","A withdrawn ID retains its original author");
    auto newer = edition(nextMajor+8,author);
    approve(db,newer);
    auto second = revision(db);
    auto lowerVersion = edition(nextMajor,author);
    check(problem(db,lowerVersion)=="version-conflict" && fails([&]{ approve(db,lowerVersion); }),
          "A relisted pack cannot regress to an older version");
    auto update = edition(nextMajor+9,author);
    approve(db,update);
    check(db.catalog.at("companions").size()==1 && db.catalog.at("catalogVersion")==4 &&
          db.catalog.at("companions").at(0).at("version")==update.doc.at("listing").at("version"),
          "An update replaces one listing and advances exactly one catalog version");
    validateRevision(first);
    validateRevision(second);
    validateRevision(revision(db));
    check(revision(db,1)==first && revision(db,3)==removed,"Historical public revisions can be independently validated");

    auto imported = freshTestDir/L"imported";
    initialize(imported,store::encode(previous));
    auto seeded = moderation::open(imported);
    check(problem(seeded,valid)=="version-conflict" && problem(seeded,other)=="author-mismatch",
          "Imported catalog protects existing versions and credits");
    withdraw(seeded,id,"Retire imported listing");
    seeded = moderation::open(imported);
    check(problem(seeded,valid)=="version-conflict" && problem(seeded,other)=="author-mismatch",
          "Imported listing remains protected after withdrawal and restart");
    check(fails([&]{ validateRevision(first/L"public"); }),"Loose public folder is not a review revision");

    auto altered = [&](const fs::path &path) {
        auto original = readFile(path);
        require(saveFile(path,original + "X"),"Cannot change isolated fixture");
        bool blocked = fails([&]{ validateRevision(first); });
        require(saveFile(path,original),"Cannot restore isolated fixture");
        return blocked;
    };
    check(altered(release) && altered(thumbnail), "Reject changed staged assets");
    check(altered(first/publicCatalog) && altered(first/L"private/base.json") &&
          altered(first/L"private/catalog.json"), "Reject changed base, candidate or public catalogs");
    check(altered(rejected/L"private/decision.json"), "Corrupt review chain fails closed");
    validateRevision(first);
    require(saveFile(first/L"public/reviewer-notes.txt","private"),"Cannot stage isolated private file");
    check(fails([&]{ validateRevision(first); }),"Extra files cannot leak into a published revision");
    auto badDecision = seeded.history.back();
    badDecision["author"] = "Reassigned " + str(badDecision,"author");
    require(saveFile(revision(seeded)/L"private/decision.json",store::encode(badDecision)),
            "Cannot change isolated decision");
    check(fails([&]{ moderation::open(imported); }),"Changed withdrawal ownership invalidates the private ledger");
}
} // namespace moderation
