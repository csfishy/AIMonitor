#pragma once
#include "moderation_inbox.hpp"

namespace moderation {
void testInbox(auto &check, const fs::path &freshTestDir, const Inbox &db, const S &zip) {
    auto rejects = [](auto fn) {
        try {
            fn();
        } catch (const exception &) {
            return true;
        }
        return false;
    };
    auto inbox = freshTestDir / L"review-inbox";
    packs::require(fs::create_directory(inbox), "Cannot prepare isolated inbox");
    check(scan(inbox, db).empty(), "An empty inbox returns an empty list");
    auto valid = inbox / L"01-待審.ZIP";
    auto corrupt = inbox / L"02-broken.zip";
    auto tooBig = inbox / L"03-large.zip";
    auto duplicate = inbox / L"04-copy.zip";
    auto nested = inbox / L"folder.zip";
    packs::require(fs::create_directory(nested) && saveFile(nested / L"nested.zip", "invalid") &&
                       saveFile(inbox / L"not-a-submission.txt", zip) && saveFile(valid, zip) &&
                       saveFile(corrupt, "broken") && saveFile(tooBig, "size") && saveFile(duplicate, zip),
                   "Cannot write inbox fixtures");
    fs::resize_file(tooBig, submission::MaxEnvelopeBytes + 1);
    size_t ticks = 0, listed = 0;
    bool ordered = true;
    auto rows = scan(inbox, db, [&](size_t done, size_t total) {
        if (!total) {
            ordered &= done == 0 && !ticks;
            ++listed;
        } else if (ticks == 0 || done != ticks - 1) {
            ordered &= total == 4 && done == ticks;
            ++ticks;
        }
        return true;
    });
    check(ordered && listed >= 7 && ticks == 5, "Inbox polls during enumeration and reports progress for root ZIPs");
    check(rows.size() == 3 && rows[0].path == valid && rows[0].error.empty() &&
              "sha256:" + rows[0].hash == updates::hash(zip) && rows[1].path == corrupt && rows[2].path == tooBig,
          "Inbox sorts mixed-case ZIPs, skips subfolders and deduplicates identical bytes");
    check(!rows[1].error.empty() && !rows[2].error.empty() && rejects([&] { reload(rows[1]); }) &&
              reload(rows[0]).doc.at("listing") == rows[0].listing,
          "Invalid and oversized ZIPs cannot hide or invalidate a good submission");
    auto completed = db;
    completed.history.push_back(J{{"action", "reject"}, {"sha256", rows[0].hash}});
    auto outstanding = scan(inbox, completed);
    check(outstanding.size() == 2 && outstanding[0].path == corrupt && outstanding[1].path == tooBig,
          "Decided ZIPs stay out of the inbox even when copied under another name");
    auto other = rows[0];
    other.listing["author"] = "Different credit";
    check(rejects([&] { reload(other); }), "A stale listing cannot be reloaded for review");
    bool cancelled = false;
    size_t walks = 0;
    try {
        scan(inbox, db, [&](size_t, size_t total) { return total != 0 || ++walks < 3; });
    } catch (const ScanCancelled &) {
        cancelled = true;
    }
    check(cancelled && walks == 3 && readFile(valid) == zip && readFile(corrupt) == "broken" && readFile(duplicate) == zip &&
              fs::file_size(tooBig) == submission::MaxEnvelopeBytes + 1,
          "Cancelling while listing the folder leaves all submissions intact");
    auto old = rows[0];
    auto replacement = zip;
    replacement.back() ^= 1;
    packs::require(saveFile(valid, replacement), "Cannot change inbox fixture");
    check(rejects([&] { reload(old); }), "A same-size replacement blocks the previous decision");
    fs::rename(valid, inbox / L"changed.dat");
    check(rejects([&] { reload(old); }), "A removed submission cannot be reviewed by its earlier name");
    auto original = inbox / L"not-a-submission.txt";
    if (CreateHardLinkW(valid.c_str(), original.c_str(), nullptr)) {
        auto after = scan(inbox, db);
        check(rejects([&] { reload(old); }) && after.size() == 3 && after.back().path == duplicate,
              "Ignore linked files even when their content matches an earlier selection");
    }
    check(rejects([&] { scan({}, db); }) && rejects([&] { scan(original, db); }),
          "Inbox requires an explicitly selected directory");

    auto group = freshTestDir / L"bounded-inbox";
    auto a = group / L"a.zip", b = group / L"b.zip";
    packs::require(fs::create_directory(group) && saveFile(a,"X") && saveFile(b,"X"),
                   "Cannot prepare bounded inbox");
    set<S> failed;
    auto limits = [&](incoming::Batch batch) {
        try {
            scan(group, db, {}, &failed, batch);
        } catch (const ScanLimit &) {
            return true;
        }
        return false;
    };
    check(limits({1,2,2}) && limits({2,1,2}) && limits({2,2,1}) && failed.empty(),
          "Stop oversized directory, ZIP count and aggregate bytes before media validation");
    auto bad = scan(group, db, {}, &failed, {2,2,2});
    check(bad.size() == 1 && bad[0].path == a && bad[0].hash.empty() && !bad[0].error.empty() &&
              failed == set<S>{store::hashOf("X")},
          "Duplicate invalid ZIPs share one unselectable row and one cached digest at exact batch limits");
    auto retry = scan(group, db, {}, &failed);
    check(retry.size() == 1 && retry[0].hash.empty() && !retry[0].error.empty() && failed.size() == 1,
          "Refresh keeps failed digests visible without allowing a decision");
    bool larger = false;
    try {
        scan(group, db, [&](size_t done,size_t total) {
            if (!done && total)
                packs::require(saveFile(b,"YY"),"Cannot replace budget fixture");
            return true;
        }, &failed, {2,2,2});
    } catch (const ScanLimit &) {
        larger = true;
    }
    check(larger && failed == set<S>{store::hashOf("X")},
          "Enforce actual open-file byte budget after enumeration without caching a partial result");
    packs::require(saveFile(a,zip) && saveFile(b,zip), "Cannot replace invalid ZIPs");
    auto fixed = scan(group, db, {}, &failed);
    check(fixed.size() == 1 && fixed[0].error.empty() && reload(fixed[0]).rawHash == fixed[0].hash && failed.empty(),
          "Corrected files are revalidated and stale failures expire");
    packs::require(saveFile(a,S(packs::MiB+1,'A')), "Cannot prepare chunked read");
    size_t polls = 0;
    cancelled = false;
    try {
        scan(group, db, [&](size_t, size_t total) { return !total || ++polls < 2; }, &failed);
    } catch (const ScanCancelled &) {
        cancelled = true;
    }
    check(cancelled && polls == 2 && failed.empty(),"Read cancellation is honored between chunks");
}
} // namespace moderation
