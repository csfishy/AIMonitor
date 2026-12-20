#pragma once

namespace submission {
void testQueue(auto &check, const Prepared &valid, const fs::path &tempDir) {
    auto rejects = [](auto &&fn) {
        try {
            fn();
        } catch (const exception &) {
            return true;
        }
        return false;
    };
    check(rejects([&] { envelope(valid, false); }), "Submission requires explicit rights confirmation");
    auto bytes = envelope(valid, true);
    auto doc = inspect(bytes);
    check(doc.size() == 4 && doc.at("status") == "pending" && doc.at("listing") == valid.listing &&
              flag(doc, "rightsConfirmed") && !flag(doc.at("listing"), "approved", true),
          "Submission carries only pending metadata");
    auto files = handoff::unpack(bytes);
    check(files.size() == 3 && files.at("preview.png") == valid.preview &&
              files.at("companion.aimon-pet") == valid.archive,
          "Review ZIP includes exact pack and preview bytes");
    auto badDocument = [&](S s) {
        return rejects([&] { inspect(handoff::wrap(s, valid.preview, valid.archive)); });
    };
    auto changed = doc;
    changed["rightsConfirmed"] = false;
    check(badDocument(changed.dump()), "Reject missing distribution rights");
    changed = doc;
    changed["status"] = "approved";
    check(badDocument(changed.dump()), "Reject review status set by creator");
    changed = doc;
    changed["listing"]["approved"] = true;
    check(badDocument(changed.dump()), "Reject approved listing in submission");
    changed = doc;
    changed["listing"]["official"] = true;
    check(badDocument(changed.dump()), "Reject official source in submission");
    changed = doc;
    changed["path"] = "private";
    check(badDocument(changed.dump()), "Reject unexpected submission field");
    S duplicate = doc.dump();
    duplicate.insert(duplicate.find("\"approved\":"), "\"approved\":true,");
    check(badDocument(duplicate), "Reject duplicate nested key");
    check(badDocument(doc.dump() + '\0' + "hidden"), "Reject NUL suffix in review JSON");
    check(badDocument(S(handoff::MaxDocument + 1, ' ')), "Limit review JSON bytes");
    auto preview = valid.preview;
    preview.back() ^= 1;
    check(rejects([&] { inspect(handoff::wrap(doc.dump(), preview, valid.archive)); }),
          "Reject changed thumbnail under a valid ZIP CRC");
    auto archive = valid.archive;
    archive.back() ^= 1;
    check(rejects([&] { inspect(handoff::wrap(doc.dump(), valid.preview, archive)); }),
          "Reject changed companion under a valid ZIP CRC");
    auto corrupt = bytes;
    corrupt.at(corrupt.find("submission.json")) = '/';
    check(rejects([&] { inspect(corrupt); }), "Reject mismatched local ZIP header filename");
    auto crcError = bytes;
    crcError.at(crcError.find("pending")) ^= 1;
    check(rejects([&] { handoff::unpack(crcError); }), "Reject invalid submission CRC before JSON parsing");
    check(rejects([&] { inspect(bytes + "hidden"); }), "Reject trailing submission data");
    check(rejects([&] { inspect(packs::compressFiles(files, {})); }),
          "Reject compressed outer ZIP members");
    files["secret.txt"] = "private";
    check(rejects([&] { inspect(packs::compressFiles(files, {"submission.json", "companion.aimon-pet",
                                                            "preview.png", "secret.txt"})); }),
          "Reject extra ZIP member");

    auto folder = tempDir / L"submission-queue";
    packs::require(fs::create_directory(folder), "Cannot create isolated review inbox");
    check(rejects([&] { deliver(folder, corrupt); }) && fs::is_empty(folder),
          "Nothing written before complete validation");
    auto target = deliver(folder, bytes);
    check(target.parent_path() == folder && target.filename() == wide(valid.item.id + "-v" + valid.item.version + ".zip") &&
              packs::bytes(target, MaxEnvelopeBytes) == bytes,
          "Delivery uses validated community ID and version");
    packs::require(saveFile(target, "existing"), "Cannot stage conflicting submission");
    bool duplicateBlocked = false;
    try {
        deliver(folder, bytes);
    } catch (const Duplicate &) {
        duplicateBlocked = true;
    }
    check(duplicateBlocked && readFile(target) == "existing" &&
              distance(fs::directory_iterator(folder), fs::directory_iterator()) == 1,
          "Duplicate cannot replace the original or leave partial files");
}
} // namespace submission
