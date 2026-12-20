#pragma once
#include "submission_pack.hpp"

namespace submission {
void testPack(auto &check, const packs::Files &source, const S &previewPng) {
    auto rejects = [](auto fn) {
        try {
            fn();
        } catch (const exception &) {
            return true;
        }
        return false;
    };
    auto files = source;
    auto m = pack::manifest(files);
    m["id"] = "local.My_Friend";
    m["role"] = "claude";
    for (auto key : {"author", "license", "minAppVersion", "description"})
        m.erase(key);
    m["privateNotes"] = "hidden";
    m["actions"]["idle"]["frames"][0]["prompt"] = "hidden";
    m["actions"]["idle"]["displayName"] = {{"en","Idle"},{"zh-TW","待機"},{"notes","hidden"}};
    m["actions"]["idle"]["blink"] = {4200,2000,200};
    m["actions"]["idle"]["markers"] = J::array({J{{"sound","mute"},{"atMs",0},{"notes","hidden"}}});
    m["actions"]["success"]["particles"][0]["notes"] = "hidden";
    m["blinkPixels"] = {{128,128},{190,128}};
    files["manifest.json"] = m.dump();
    files["character/reference.png"] = files["sprites/unused.png"] = previewPng;
    files["character/identity.json"] = files["README.md"] = "hidden";
    files["LICENSE"] = "Example terms";
    auto original = files;
    auto fields = defaults(files);
    check(fields.slug == "my-friend" && fields.author.empty() && fields.license.empty() &&
              packs::version(fields.minimum) == packs::appVersion && packs::decode(files, -1)->supports(1),
          "Old local packs still open without inventing author or license");
    auto invalid = [&] { return rejects([&] { prepare(files, fields, previewPng); }); };
    check(invalid(), "Require author");
    fields.author = "Creator";
    check(invalid(), "Require distribution license");
    fields.license = "Example";
    check(invalid(), "Require a description in at least one language");
    fields.zh = "一隻陪我工作的精靈";
    auto valid = fields;
    fields.author = "A\xE2\x80\xAE";
    check(invalid(), "Reject direction override in author");
    fields = valid;
    fields.minimum = "1000.0.0";
    check(invalid(), "Reject incompatible minimum version");
    fields = valid;
    bool blocked = true;
    for (S slug : {"../x", "aux", "x..y", "UPPER", ".test"}) {
        fields.slug = slug;
        blocked &= rejects([&] { pack::validateFields(fields, m); });
    }
    check(blocked, "Reject unsafe names and reserved file paths");
    fields = valid;
    auto preview = previewPng;
    S chunk("tEXtAuthor\0hidden", 17);
    unsigned length = _byteswap_ulong(unsigned(chunk.size() - 4));
    auto crc = _byteswap_ulong(mz_crc32(MZ_CRC32_INIT, (const mz_uint8 *)chunk.data(), chunk.size()));
    preview.insert(33, S((char *)&length, 4) + chunk + S((char *)&crc, 4));
    auto prepared = prepare(files, fields, preview);
    check(prepared.preview == pack::publicPng(previewPng, 2 * packs::MiB), "Strip PNG editor and EXIF metadata");
    verify(prepared.listing, prepared.archive, prepared.preview);
    auto copy = packs::collect({}, &prepared.archive);
    auto pub = pack::manifest(copy);
    vector<S> actual;
    for (const auto &file : copy)
        actual.push_back(file.first);
    check(prepared.publicFiles == actual && pub.at("actions").at("idle").at("displayName").at("zh-TW")=="待機" &&
              pub.at("blinkPixels") == m.at("blinkPixels") && pub.at("actions").at("idle").at("blink").size() == 3,
          "Public inventory matches the generated archive and preserves typed animation settings");
    check(files == original && prepared.item.id == "community.my-friend" && prepared.item.mask == 2 &&
              prepared.item.descriptionEn == fields.zh && prepared.item.descriptionZh == fields.zh &&
              prepared.item.minimum == fields.minimum && prepared.listing.at("approved") == false,
          "Submission is a pending copy with actual provider support and single-language fallback");
    check(copy.at("LICENSE") == files.at("LICENSE") && !copy.contains("README.md") &&
              !copy.contains("character/reference.png") && !copy.contains("character/identity.json") &&
              !copy.contains("sprites/unused.png") && copy.at("manifest.json").find("hidden") == S::npos,
          "Keep license but strip private notes, source images and unused files");
    auto altered = prepared.listing;
    altered["minAppVersion"] = "0.0.0";
    check(rejects([&] { verify(altered, prepared.archive, prepared.preview); }),
          "Check declared minimum against manifest");
    altered = prepared.listing;
    altered["providers"] = J::array({"codex"});
    check(rejects([&] { verify(altered, prepared.archive, prepared.preview); }),
          "Check provider support against decoded actions");
    altered = prepared.listing;
    altered["release"] = "community-someone-else";
    check(rejects([&] { verify(altered, prepared.archive, prepared.preview); }),
          "Reject mismatched release path");
    auto appended = prepared.archive + "unused";
    altered = prepared.listing;
    altered["size"] = appended.size();
    altered["sha256"] = updates::hash(appended).substr(7);
    check(rejects([&] { verify(altered, appended, prepared.preview); }), "Reject hidden bytes after pack EOCD");
    auto otherTerms = defaults(copy);
    otherTerms.license = "Different terms";
    check(rejects([&] { prepare(copy, otherTerms, prepared.preview); }),
          "Do not silently relabel a pack with an existing LICENSE");
    auto bad = defaults(copy);
    bad.slug = "changed";
    check(rejects([&] { pack::validateFields(bad, pub); }), "Keep community ID for updates");
    bad = defaults(copy);
    bad.minimum = "0.0.0";
    check(rejects([&] { pack::validateFields(bad, pub); }), "Cannot lower original compatibility requirement");
    auto rehashed = [&] {
        auto raw = packs::zip(copy);
        auto row = prepared.listing;
        row["size"] = raw.size();
        row["sha256"] = updates::hash(raw).substr(7);
        return rejects([&] { verify(row, raw, prepared.preview); });
    };
    auto rejectedByBoth = [&](auto change) {
        auto doc = pub;
        change(doc);
        copy.at("manifest.json") = doc.dump();
        const bool result = rejects([&] { prepare(copy, defaults(copy), prepared.preview); }) && rehashed();
        copy.at("manifest.json") = pub.dump();
        return result;
    };
    check(rejectedByBoth([](J &doc){ doc["actions"]["idle"]["blink"].push_back("note"); }),
          "Extra blink values are rejected on export and receipt, including rehashed submissions");
    check(rejectedByBoth([](J &doc){ doc["blinkPixels"][1].push_back("note"); }) &&
              rejectedByBoth([](J &doc){ doc["blinkPixels"][0][0] = {{"note","text"}}; }),
          "Blink pixel coordinates must be exactly two integer pairs even in a dormant pose");
    check(rejectedByBoth([](J &doc){ doc["actions"]["idle"]["displayName"]["en"] = {{"text","note"}}; }) &&
              rejectedByBoth([](J &doc){ doc["actions"]["idle"]["displayName"]["zh-TW"] = S(257,'a'); }),
          "Localized public names must be bounded text");
    check(rejectedByBoth([](J &doc){
              auto &e = doc["actions"]["success"]["particles"][0];
              e["anchor"] = "unused";
              e["color"] = {{"note","text"}};
          }) && rejectedByBoth([](J &doc){ doc["actions"]["idle"]["particles"] = "private note"; }),
          "Inactive emitters and preset names cannot carry unrelated data");
    check(rejectedByBoth([](J &doc){ doc["actions"]["idle"]["frames"][0]["focused"] = {{"prompt","text"}}; }) &&
              rejectedByBoth([](J &doc){ doc["actions"]["idle"]["frameDurationMs"] = {{"note","text"}}; }),
          "Validate masked frame and action fields even when the renderer ignores them");
    check(rejectedByBoth([](J &doc){ doc["sounds"]["bad\nkey"] = "mute"; }) &&
              rejectedByBoth([](J &doc){ doc["anchors"][S(81,'x')] = {0,0}; }),
          "Reject control characters and oversized dynamic map keys");
    auto badLicense = [&](const S &data) {
        copy["LICENSE"] = data;
        bool warned = false;
        try {
            prepare(copy, defaults(copy), prepared.preview);
        } catch (const runtime_error &e) {
            warned = S(e.what())=="Invalid LICENSE text";
        }
        return warned && rehashed();
    };
    check(badLicense(S("\xff\xfeM\0I\0T\0",8)) && badLicense(S("MIT\0note",8)) &&
              badLicense("MIT\xff") && badLicense("MIT\xE2\x80\xAE"),
          "Both export and receipt reject UTF-16, hidden NUL, invalid UTF-8 and directional controls in LICENSE");
    copy["LICENSE"] = "\xef\xbb\xbf" "MIT\r\n\t測試條款";
    auto licensed = prepare(copy, defaults(copy), prepared.preview);
    verify(licensed.listing, licensed.archive, licensed.preview);
    check(packs::collect({}, &licensed.archive).at("LICENSE")==copy.at("LICENSE"),
          "UTF-8 license terms survive intact including a BOM and line breaks");
    copy["LICENSE"] = files.at("LICENSE");
    copy["README.md"] = "extra";
    check(rehashed(), "Reject repackaged private files even with a matching hash");
    copy.erase("README.md");
    copy["manifest.json"].insert(1, "\"id\":\"other\",");
    check(rehashed(), "Reject ambiguous duplicate manifest keys");
    auto damaged = prepared.preview;
    damaged.back() ^= 1;
    altered = prepared.listing;
    altered["previewSha256"] = updates::hash(damaged).substr(7);
    check(rejects([&] { verify(altered, prepared.archive, damaged); }), "Reject malformed PNG with updated hash");
}
} // namespace submission
