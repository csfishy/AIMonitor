#pragma once
#include "gallery.hpp"

// A submission is always a derived copy. Never change the local companion or
// relax the public catalog parser to let an unreviewed entry through.
namespace submission {
struct Fields {
    S slug, author, license, minimum, en, zh;
};
struct Prepared {
    gallery::Item item;
    J listing;
    S archive, preview;
    // Only names from the sanitized copy, never the source directory.
    vector<S> publicFiles;
};

namespace pack {
using packs::require;
constexpr string_view prefix = "community.";

J manifest(const packs::Files &source) {
    // A submitted manifest must have the same meaning for every reviewer.
    const auto &raw = source.at("manifest.json");
    require(raw.size() <= packs::MiB && raw.find('\0') == S::npos, "Invalid submission manifest");
    vector<set<S>> keys;
    auto j = J::parse(raw, [&](int depth, J::parse_event_t event, J &value) {
        require(depth < 24, "Manifest nesting too deep");
        if (event == J::parse_event_t::object_start)
            keys.emplace_back();
        if (event == J::parse_event_t::key)
            require(keys.back().insert(value.get<S>()).second, "Duplicate manifest key");
        if (event == J::parse_event_t::object_end)
            keys.pop_back();
        return true;
    });
    packs::number(j.at("schemaVersion"), 1, 1);
    return j;
}

bool validSlug(const S &slug, const S &version) {
    // Gallery path components, including the release tag, are at most 80 bytes.
    if (slug.empty() || slug.size() + version.size() > 68 ||
        slug.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-") != S::npos ||
        slug.front() == '-' || slug.front() == '.' || slug.find("..") != S::npos)
        return false;
    try {
        packs::safeName(slug);
        return true;
    } catch (const runtime_error &) {
        return false;
    }
}

void checkText(const S &value, size_t limit, const char *error) {
    try {
        gallery::detail::text(J{{"text", value}}, "text", limit);
        gallery::detail::checkCommunityText(value);
        require(utf(wide(value)) == value, error);
    } catch (const runtime_error &) {
        throw runtime_error(error);
    }
}

void validateFields(const Fields &fields, const J &m) {
    auto id = str(m, "id");
    require(validSlug(fields.slug, str(m, "version")) &&
                (!id.starts_with(prefix) || id == "community." + fields.slug),
            "Invalid submission slug");
    checkText(fields.author, 256, "Invalid submission author");
    checkText(fields.license, 128, "Invalid submission license");
    try {
        auto minimum = packs::version(fields.minimum);
        require(minimum >= packs::version(m.value("minAppVersion", "0.0.0")) && minimum <= packs::appVersion,
                "Invalid submission minimum");
    } catch (const runtime_error &) {
        throw runtime_error("Invalid submission minimum");
    }
    if (!fields.en.empty() || fields.zh.empty())
        checkText(fields.en, 1024, "Invalid submission description");
    if (!fields.zh.empty())
        checkText(fields.zh, 1024, "Invalid submission description");
}

// Preserve compressed pixels and transparency. Do not carry the source editor's
// arbitrary text, author notes, EXIF or other private PNG chunks into a release.
S publicPng(const S &data, size_t limit) {
    constexpr auto error = "Invalid submission PNG";
    require(data.size() > 33 && data.size() <= limit && data.starts_with("\x89PNG\r\n\x1a\n") &&
                data.compare(12, 4, "IHDR") == 0 && _byteswap_ulong(packs::u32(data, 8)) == 13, error);
    S result = data.substr(0, 8);
    for (size_t pos = 8; pos + 12 <= data.size();) {
        size_t n = _byteswap_ulong(packs::u32(data, pos));
        auto type = string_view(data).substr(pos + 4, 4);
        require(n <= data.size() - pos - 12 &&
                    mz_crc32(MZ_CRC32_INIT, (const mz_uint8 *)data.data() + pos + 4, n + 4) ==
                        _byteswap_ulong(packs::u32(data, pos + 8 + n)), error);
        if (type == "IHDR" || type == "PLTE" || type == "tRNS" || type == "sRGB" || type == "gAMA" ||
            type == "cHRM" || type == "IDAT" || type == "IEND")
            result.append(data, pos, n + 12);
        else
            require(type.front() >= 'a' && type.front() <= 'z', error);
        pos += n + 12;
        if (type == "IEND") {
            require(!n && pos == data.size(), error);
            return result;
        }
    }
    throw runtime_error(error);
}

// Both the authoring tool and the independent reviewer must be able to read
// exactly the same text. Preserve valid bytes (including an optional UTF-8 BOM).
void checkLicense(const S &data) {
    constexpr auto error = "Invalid LICENSE text";
    require(!data.empty() && data.size() <= packs::MiB &&
                none_of(data.begin(), data.end(), [](unsigned char c) {
                    return (c < 32 && c != '\r' && c != '\n' && c != '\t') || c == 127;
                }) && utf(wide(data)) == data, error);
    try {
        gallery::detail::checkCommunityText(data.starts_with("\xef\xbb\xbf") ? data.substr(3) : data);
    } catch (const runtime_error &) {
        throw runtime_error(error);
    }
}

// A renderer is allowed to ignore extra data. A public copy isn't. Project
// each record, then check every remaining leaf, even for dormant settings
// (e.g. per-action eyes overridden on all frames, or an unused emitter).
constexpr auto badMetadata = "Invalid public metadata";
void keep(J &obj, initializer_list<string_view> names) {
    require(obj.is_object(), badMetadata);
    J result = J::object();
    for (auto name : names) {
        auto it = obj.find(name);
        if (it != obj.end())
            result[it.key()] = move(*it);
    }
    obj = move(result);
}
void publicString(const J &v, size_t limit = 80) {
    require(v.is_string(), badMetadata);
    checkText(v.get_ref<const S &>(), limit, badMetadata);
}
void publicAnchors(const J &obj) {
    if (!obj.contains("anchors"))
        return;
    auto &anchors = obj.at("anchors");
    require(anchors.is_object() && anchors.size() <= 256, badMetadata);
    for (auto &[name, point] : anchors.items()) {
        checkText(name, 80, badMetadata);
        packs::point(point);
    }
}
void publicPose(const J &obj) {
    if (obj.contains("offset"))
        packs::point(obj.at("offset"), 4096);
    if (obj.contains("eyes")) {
        auto &eyes = obj.at("eyes");
        require(eyes.is_array() && eyes.size() == 2, badMetadata);
        for (auto &eye : eyes)
            packs::point(eye);
    }
}
void publicParticles(J &particles) {
    if (particles.is_string()) {
        require(particles == "desktop" || particles == "write" || particles == "machine" ||
                    particles == "sweep" || particles == "water" || particles == "bake", badMetadata);
        return;
    }
    require(particles.is_array() && particles.size() <= 8, badMetadata);
    for (auto &e : particles) {
        keep(e, {"type", "anchor", "intervalMs", "lifetimeMs", "size", "count", "color"});
        auto type = str(e, "type");
        require(type == "star" || type == "heart" || type == "steam" || type == "waterDrop" ||
                    type == "dust", badMetadata);
        publicString(e.at("anchor"));
        if (e.contains("intervalMs")) packs::number(e.at("intervalMs"), 50, 60000);
        if (e.contains("lifetimeMs")) packs::number(e.at("lifetimeMs"), 50, 5000);
        if (e.contains("size")) packs::real(e.at("size"), .5f, 16);
        if (e.contains("count")) packs::number(e.at("count"), 1, 16);
        if (e.contains("color")) packs::number(e.at("color"), 0, 16777215);
    }
}
void publicFrame(J &f, set<S> &sprites) {
    keep(f, {"file", "closedFile", "rect", "upright", "anchor", "pickup", "offset", "eyes",
             "focused", "durationMs"});
    publicPose(f);
    for (auto key : {"anchor", "pickup"})
        if (f.contains(key))
            packs::point(f.at(key));
    for (auto key : {"rect", "upright"})
        if (f.contains(key))
            packs::crop(f.at(key), 4096, 4096);
    if (f.contains("focused")) require(f.at("focused").is_boolean(), badMetadata);
    if (f.contains("durationMs")) packs::number(f.at("durationMs"), 1, 60000);
    auto add = [&](const S &path) {
        require(path.starts_with("sprites/") && path.ends_with(".png"), badMetadata);
        packs::safeName(path);
        sprites.insert(path);
    };
    add(str(f, "file"));
    if (f.contains("closedFile"))
        add(str(f, "closedFile"));
}

packs::Files publicFiles(const packs::Files &source, J m, const Fields &fields) {
    validateFields(fields, m);
    require(!source.contains("LICENSE") || str(m,"license").empty() || fields.license == str(m,"license"),
            "Submission license conflict");
    keep(m, {"schemaVersion", "name", "version", "role", "canvas", "anchors", "useBlinkPose",
             "useMiniPose", "blinkPixels", "actions", "sounds"});
    m["id"] = "community." + fields.slug;
    m["author"] = fields.author;
    m["license"] = fields.license;
    m["minAppVersion"] = fields.minimum;
    m["description"] = {{"en", fields.en.empty() ? fields.zh : fields.en},
                        {"zh-TW", fields.zh.empty() ? fields.en : fields.zh}};
    publicString(m.at("name"), 128);
    packs::version(str(m, "version"));
    if (m.contains("role"))
        require(m.at("role") == "codex" || m.at("role") == "claude" || m.at("role") == "any", badMetadata);
    for (auto key : {"useBlinkPose", "useMiniPose"})
        if (m.contains(key))
            require(m.at(key).is_boolean(), badMetadata);
    if (m.contains("canvas")) {
        auto &c = m.at("canvas");
        keep(c, {"width", "height", "scale", "mirror", "anchor"});
        packs::number(c.at("width"), 1, 4096);
        packs::number(c.at("height"), 1, 4096);
        if (c.contains("scale")) packs::real(c.at("scale"), .25f, 1.5f);
        if (c.contains("mirror")) require(c.at("mirror").is_boolean(), badMetadata);
        if (c.contains("anchor")) packs::point(c.at("anchor"));
    }
    if (m.contains("blinkPixels")) {
        auto &eyes = m.at("blinkPixels");
        require(eyes.is_array() && eyes.size() == 2, badMetadata);
        for (auto &pair : eyes) {
            require(pair.is_array() && pair.size() == 2, badMetadata);
            for (auto &v : pair)
                packs::number(v, 0, 4095);
        }
    }
    publicAnchors(m);
    set<S> sprites;
    auto &actions = m.at("actions");
    require(actions.is_object() && actions.contains("idle") && actions.size() <= 128, badMetadata);
    size_t frameCount = 0;
    for (auto &[name, a] : actions.items()) {
        checkText(name, 80, badMetadata);
        keep(a, {"loop", "fallback", "displayName", "particles", "blink", "anchors", "markers", "sound",
                 "frames", "frameDurationMs", "offset", "eyes"});
        publicAnchors(a);
        publicPose(a);
        if (a.contains("loop")) require(a.at("loop").is_boolean(), badMetadata);
        if (a.contains("fallback")) publicString(a.at("fallback"));
        if (a.contains("sound")) publicString(a.at("sound"));
        if (a.contains("frameDurationMs")) packs::number(a.at("frameDurationMs"), 1, 60000);
        if (a.contains("blink")) {
            auto &b = a.at("blink");
            require(b.is_array() && b.size() == 3, badMetadata);
            int period = packs::number(b.at(0), 100, 60000);
            int start = packs::number(b.at(1), 0, period - 1);
            packs::number(b.at(2), 1, period - start);
        }
        if (a.contains("displayName")) {
            auto &names = a.at("displayName");
            keep(names, {"en", "zh-TW"});
            for (auto &value : names)
                publicString(value, 256);
        }
        if (a.contains("markers")) {
            auto &marks = a.at("markers");
            require(marks.is_array() && marks.size() <= 64, badMetadata);
            for (auto &mark : marks) {
                keep(mark, {"atMs", "sound"});
                packs::number(mark.at("atMs"), 0, 61440000);
                publicString(mark.at("sound"));
            }
        }
        if (a.contains("particles"))
            publicParticles(a.at("particles"));
        if (a.contains("frames")) {
            auto &frames = a.at("frames");
            require(frames.is_array() && !frames.empty() && (frameCount += frames.size()) <= 1024, badMetadata);
            for (auto &f : frames)
                publicFrame(f, sprites);
        }
    }
    packs::Files files;
    files["manifest.json"] = m.dump();
    require(files.at("manifest.json").size() <= packs::MiB, badMetadata);
    if (source.contains("LICENSE")) {
        checkLicense(source.at("LICENSE"));
        files["LICENSE"] = source.at("LICENSE");
    }
    for (auto &key : sprites)
        files[key] = publicPng(source.at(key), 16 * packs::MiB);
    if (m.contains("sounds")) {
        auto &sounds = m.at("sounds");
        require(sounds.is_object() && sounds.size() <= 256, badMetadata);
        for (auto &[name, sound] : sounds.items()) {
            checkText(name, 80, badMetadata);
            if (sound == "mute")
                continue;
            require(sound.is_string(), badMetadata);
            auto &path = sound.get_ref<const S &>();
            require(path.starts_with("sounds/") && path.ends_with(".wav"), badMetadata);
            packs::safeName(path);
            if (!files.contains(path)) {
                packs::validateWave(source.at(path));
                files.emplace(path, source.at(path));
            }
        }
    }
    return files;
}

J pending(const packs::Art &art, const J &m, const S &archive, const S &preview) {
    auto slug = art.id.substr(prefix.size());
    J providers = J::array();
    if (art.supports(0))
        providers.push_back("codex");
    if (art.supports(1))
        providers.push_back("claude");
    return {{"id", art.id}, {"name", art.name}, {"version", art.ver}, {"author", art.author},
            {"license", art.license}, {"minAppVersion", m.at("minAppVersion")}, {"description", m.at("description")},
            {"approved", false}, {"official", false}, {"featured", false}, {"builtin", false},
            {"providers", providers}, {"actions", art.actions.size()}, {"sounds", art.sounds.size()},
            {"size", archive.size()}, {"file", slug + ".aimon-pet"}, {"sha256", updates::hash(archive).substr(7)},
            {"preview", "community/" + slug + "/preview.png"}, {"previewSha256", updates::hash(preview).substr(7)},
            {"release", "community-" + slug + "-v" + art.ver}};
}

gallery::Item checkListing(J row, const packs::Art &art, const S &preview) {
    // Check a throwaway projection against the published schema. Nothing with
    // approved=true ever leaves this function or enters either catalog.
    require(row.at("approved") == false, "Pending submission required");
    row["approved"] = true;
    auto item = gallery::detail::parseItem(row, true);
    gallery::verifyPack(item, art);
    gallery::verifyPreview(item, preview);
    Sprite image;
    image.loadBytes({(BYTE *)preview.data(), DWORD(preview.size())});
    require(any_of(image.pixels.begin(), image.pixels.end(), [](DWORD p) { return p >> 24; }),
            "Empty submission preview");
    return item;
}

// The review pack must have exactly the ZIP32 layout emitted by packs::zip.
// collect() enforces the regular install limits and CRCs, but local imports
// allow directory entries, file comments and other unused ZIP metadata.
void checkLayout(const S &archive, size_t count) {
    constexpr auto error = "Unexpected submission ZIP layout";
    struct Reader {
        mz_zip_archive z{};
        ~Reader() { mz_zip_reader_end(&z); }
    } reader;
    auto *z = &reader.z;
    require(mz_zip_reader_init_mem(z, archive.data(), archive.size(), MZ_ZIP_FLAG_DO_NOT_SORT_CENTRAL_DIRECTORY) &&
                !mz_zip_is_zip64(z) && mz_zip_reader_get_num_files(z) == count &&
                mz_zip_validate_archive(z, MZ_ZIP_FLAG_VALIDATE_HEADERS_ONLY), error);
    size_t offset = 0, central = 0;
    for (unsigned i = 0; i < count; ++i) {
        mz_zip_archive_file_stat stat{};
        require(mz_zip_reader_file_stat(z, i, &stat) && stat.m_local_header_ofs == offset &&
                    packs::u32(archive, offset + 6, 2) == stat.m_bit_flag &&
                    packs::u32(archive, offset + 8, 2) == stat.m_method &&
                    !packs::u32(archive, offset + 28, 2), error);
        auto length = strlen(stat.m_filename);
        offset += 30 + length + stat.m_comp_size;
        if (stat.m_bit_flag & 8) {
            require(packs::u32(archive, offset) == 0x08074b50, error);
            offset += 16;
        }
        central += 46 + length;
    }
    require(offset == z->m_central_directory_file_ofs && central == mz_zip_get_central_dir_size(z) &&
                offset + central + 22 == archive.size() && !packs::u32(archive, archive.size() - 2, 2), error);
}
} // namespace pack

Fields defaults(const packs::Files &source) {
    auto m = pack::manifest(source);
    auto id = str(m, "id"), slug = id;
    if (id.starts_with(pack::prefix))
        slug.erase(0, pack::prefix.size());
    else {
        slug = utf(lower(wide(id)));
        if (slug.starts_with("local."))
            slug.erase(0, 6);
        replace(slug.begin(), slug.end(), '_', '-');
        if (!pack::validSlug(slug, str(m, "version")))
            slug = "pet-" + updates::hash(id).substr(7, 12);
    }
    auto [a, b, c] = packs::appVersion;
    auto &desc = field(m, "description");
    return {slug, str(m, "author"), str(m, "license"), str(m, "minAppVersion", format("{}.{}.{}", a, b, c)),
            str(desc, "en", str(m, "description")), str(desc, "zh-TW")};
}

Prepared prepare(const packs::Files &source, const Fields &fields, const S &previewPng) {
    auto m = pack::manifest(source);
    pack::validateFields(fields, m);
    // Source came through collect(). Validate it before stripping optional files
    // so a broken local action cannot silently change during submission.
    {
        auto original = source;
        packs::decode(original, -1);
    }
    auto files = pack::publicFiles(source, move(m), fields);
    Prepared result;
    for (const auto &file : files)
        result.publicFiles.push_back(file.first);
    result.archive = packs::zip(files);
    result.preview = pack::publicPng(previewPng, 2 * packs::MiB);
    auto art = packs::decode(files, -1);
    result.listing = pack::pending(*art, pack::manifest(files), result.archive, result.preview);
    result.item = pack::checkListing(result.listing, *art, result.preview);
    return result;
}

void verify(const J &listing, const S &archive, const S &preview) {
    using packs::require;
    require(listing.is_object() && listing.at("approved") == false && !archive.empty() &&
                archive.size() <= 32 * packs::MiB && preview.size() <= 2 * packs::MiB &&
                listing.at("size") == archive.size() &&
                "sha256:" + str(listing, "sha256") == updates::hash(archive) &&
                "sha256:" + str(listing, "previewSha256") == updates::hash(preview),
            "Submission integrity mismatch");
    auto files = packs::collect({}, &archive);
    pack::checkLayout(archive, files.size());
    auto m = pack::manifest(files);
    require(str(m, "id").starts_with(pack::prefix) && pack::publicFiles(files, m, defaults(files)) == files &&
                pack::publicPng(preview, 2 * packs::MiB) == preview, "Unexpected submission content");
    auto art = packs::decode(files, -1);
    pack::checkListing(listing, *art, preview);
    require(listing == pack::pending(*art, m, archive, preview), "Submission metadata mismatch");
}
} // namespace submission
