#pragma once

// This header depends on the existing pack model and updates::hash. It does
// not touch the live library, UI or network and can run on a worker thread.
namespace gallery {
struct Item {
    S id, name, version, author, minimum, descriptionEn, descriptionZh;
    S preview, previewSha256, release, file, sha256;
    bool builtin = false, featured = false;
    int actions = 0, sounds = 0;
    size_t size = 0;
    int mask = 0; // 1 = Codex, 2 = Claude
    bool community = false;
    S license;
    bool compatible() const { return packs::version(minimum) <= packs::appVersion; }
};

namespace detail {
using packs::require;
bool digest(string_view s) {
    return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == string_view::npos;
}
S text(const J &obj, const char *key, size_t limit) {
    auto s = obj.at(key).get<S>();
    require(!s.empty() && s.size() <= limit && s.find_first_not_of(' ') != S::npos &&
                none_of(s.begin(), s.end(), [](unsigned char c) { return c < 32 || c == 127; }),
            "Invalid gallery text");
    return s;
}
// Community credits are rendered alongside trusted UI. Keep normal Unicode
// (including emoji sequences), but reject control and direction overrides.
void checkCommunityText(const S &value) {
    bool visible = false;
    for (wchar_t c : wide(value)) {
        if ((c >= 0x80 && c <= 0x9f) || c == 0x061c || c == 0x200b || c == 0x200e || c == 0x200f ||
            (c >= 0x2028 && c <= 0x202e) || (c >= 0x2060 && c <= 0x206f) || c == 0xfeff)
            throw runtime_error("Invalid community display text");
        if (!iswspace(c) && c != 0xa0 && c != 0x1680 && !(c >= 0x2000 && c <= 0x200d) &&
            c != 0x202f && c != 0x205f && c != 0x3000)
            visible = true;
    }
    require(visible, "Missing community display text");
}
// Download URLs are built from a fixed repository and these components.
// Do not accept complete URLs, escaped delimiters or relative path segments.
void component(const S &value) {
    packs::safeName(value);
    require(value.find('/') == S::npos, "Invalid gallery path component");
}
Item parseItem(const J &row, bool community) {
    require(row.is_object() && row.at("official").get<bool>() == !community, "Companion source mismatch");
    Item v;
    v.community = community;
    v.id = text(row, "id", 80);
    component(v.id);
    constexpr string_view prefix = "community.";
    if (community) {
        require(v.id.starts_with(prefix) && v.id.size() > prefix.size(), "Expected community ID");
        auto slug = string_view(v.id).substr(prefix.size());
        require(slug.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-") == string_view::npos &&
                    slug.front() != '-' && slug.front() != '.' && slug.find("..") == string_view::npos,
                "Invalid community ID");
    } else {
        require(!lower(wide(v.id)).starts_with(L"community."), "Reserved community ID");
    }
    v.name = text(row, "name", 128);
    v.author = text(row, "author", 256);
    v.version = text(row, "version", 23);
    v.minimum = text(row, "minAppVersion", 23);
    packs::version(v.version);
    packs::version(v.minimum);
    v.descriptionEn = text(row.at("description"), "en", 1024);
    v.descriptionZh = text(row.at("description"), "zh-TW", 1024);
    v.builtin = row.at("builtin").get<bool>();
    v.featured = row.at("featured").get<bool>();
    if (community) {
        require(!v.builtin && flag(row, "approved"), "Expected approved community companion");
        // Every v1 field is required and read below or above. Do not accept
        // extra sources such as an alternate download URL or author alias.
        require(row.size() == 20 && row.at("description").size() == 2, "Unexpected community fields");
        v.license = text(row, "license", 128);
        for (auto s : {&v.name, &v.author, &v.license, &v.descriptionEn, &v.descriptionZh})
            checkCommunityText(*s);
    }
    v.actions = packs::number(row.at("actions"), 1, 128);
    v.sounds = packs::number(row.at("sounds"), 0, 256);
    auto &providers = row.at("providers");
    require(providers.is_array() && !providers.empty() && providers.size() <= 2, "Invalid providers");
    for (auto &provider : providers) {
        int bit = provider == "codex" ? 1 : provider == "claude" ? 2 : 0;
        require(bit && !(bit & v.mask), "Unknown or duplicate provider");
        v.mask |= bit;
    }
    if (v.builtin) {
        require((v.id == "builtin.moku" && v.name == "Moku" && v.mask == 1) ||
                    (v.id == "builtin.poka" && v.name == "Poka" && v.mask == 2),
                "Unknown built-in companion");
        for (auto key : {"size", "sha256", "file", "release", "preview", "previewSha256"})
            require(!row.contains(key), "Built-in companion cannot be downloaded");
        return v;
    }
    require(!lower(wide(v.id)).starts_with(L"builtin."), "Reserved companion ID");
    v.size = packs::number(row.at("size"), 1, 32 * packs::MiB);
    v.sha256 = text(row, "sha256", 64);
    v.previewSha256 = text(row, "previewSha256", 64);
    require(digest(v.sha256) && digest(v.previewSha256), "Invalid gallery digest");
    v.release = text(row, "release", 80);
    v.file = text(row, "file", 80);
    component(v.release);
    component(v.file);
    require(v.file.ends_with(".aimon-pet"), "Expected a companion archive");
    v.preview = text(row, "preview", 160);
    packs::safeName(v.preview);
    if (community) {
        constexpr string_view tag = "community-";
        require(v.release.starts_with(tag) && v.release.size() > tag.size(), "Invalid community release");
        require(v.preview == "community/" + v.id.substr(prefix.size()) + "/preview.png",
                "Invalid community thumbnail path");
    } else {
        require(v.preview.starts_with("companions/") && v.preview.ends_with("/preview.png") &&
                    count(v.preview.begin(), v.preview.end(), '/') == 2,
                "Invalid gallery thumbnail path");
    }
    return v;
}
} // namespace detail

struct CatalogDocument {
    int version = 0;
    vector<Item> items;
};
CatalogDocument parseCatalogDocument(const S &raw, bool community = false) {
    using packs::require;
    require(!raw.empty() && raw.size() <= packs::MiB, "Gallery size limit");
    // Reject ambiguous duplicate keys instead of accepting the last value.
    vector<set<S>> keys;
    auto doc = J::parse(raw, [&](int depth, J::parse_event_t event, J &value) {
        require(depth < 16, "Gallery nesting limit");
        if (event == J::parse_event_t::object_start)
            keys.emplace_back();
        if (event == J::parse_event_t::key)
            require(keys.back().insert(value.get<S>()).second, "Duplicate gallery key");
        if (event == J::parse_event_t::object_end)
            keys.pop_back();
        return true;
    });
    // The caller selects the feed. A document cannot grant its own entries official status.
    if (community)
        require(doc.size() == 4 && doc.at("collection") == "community", "Expected community catalog");
    else
        require(str(doc, "collection") != "community", "Unexpected community catalog");
    packs::number(doc.at("schemaVersion"), 1, 1);
    int version = packs::number(doc.at("catalogVersion"), 1, INT_MAX);
    auto &rows = doc.at("companions");
    require(rows.is_array() && (community || !rows.empty()) && rows.size() <= 512, "Invalid gallery size");
    vector<Item> items;
    set<W> ids;
    for (auto &row : rows) {
        auto item = detail::parseItem(row, community);
        require(ids.insert(lower(wide(item.id))).second, "Duplicate companion ID");
        items.push_back(move(item));
    }
    return {version, move(items)};
}

vector<Item> parseCatalog(const S &raw, bool community = false) {
    return parseCatalogDocument(raw, community).items;
}

void verifyPack(const Item &item, const packs::Art &art) {
    int mask = (art.supports(0) ? 1 : 0) | (art.supports(1) ? 2 : 0);
    packs::require(!item.builtin && item.compatible() && art.id == item.id && art.name == item.name &&
                       art.ver == item.version && art.author == item.author && mask == item.mask &&
                       (!item.community || (!item.license.empty() && art.license == item.license)) &&
                       art.actions.size() == size_t(item.actions) && art.sounds.size() == size_t(item.sounds),
                   "Downloaded companion differs from the catalog");
}

void verifyPreview(const Item &item, const S &png) {
    packs::require(!item.builtin && png.size() > 33 && png.size() <= 2 * packs::MiB &&
                       png.starts_with("\x89PNG\r\n\x1a\n") && _byteswap_ulong(packs::u32(png, 8)) == 13 &&
                       png.compare(12, 4, "IHDR") == 0 && detail::digest(item.previewSha256) &&
                       updates::hash(png) == "sha256:" + item.previewSha256,
                   "Invalid gallery preview");
    for (size_t pos : {16, 20}) {
        auto n = _byteswap_ulong(packs::u32(png, pos));
        packs::require(n && n <= 512, "Gallery preview dimensions");
    }
}

namespace detail {
bool plain(const fs::path &path, bool directory) {
    auto attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_REPARSE_POINT) &&
           bool(attrs & FILE_ATTRIBUTE_DIRECTORY) == directory;
}
bool cacheParent(const fs::path &path, bool create) {
    auto dir = path.parent_path();
    if (dir.empty())
        return false;
    if (dir.filename() == L"thumbnails" && !cacheParent(dir, create))
        return false;
    if (create) {
        error_code ec;
        fs::create_directories(dir, ec);
        if (ec)
            return false;
    }
    return plain(dir, true);
}
} // namespace detail

S cached(const fs::path &file, size_t limit) {
    try {
        if (detail::cacheParent(file, false) && detail::plain(file, false))
            return packs::bytes(file, limit);
    } catch (...) {
        // Another instance may have replaced or evicted this file.
    }
    return {};
}
bool fresh(const fs::path &file) {
    if (!detail::cacheParent(file, false) || !detail::plain(file, false))
        return false;
    error_code ec;
    auto modified = fs::last_write_time(file, ec);
    auto now = fs::file_time_type::clock::now();
    return !ec && modified <= now && modified > now - 6h;
}
void putCache(const fs::path &file, const S &data) {
    // A read-only or full cache must never prevent browsing or installation.
    if (data.empty() || data.size() > 2 * packs::MiB || !detail::cacheParent(file, true))
        return;
    saveFile(file, data);
}

namespace detail {
// Only thumbnails managed by this cache may be evicted. Retain the offline
// catalog and never walk user-installed packs, links or other directories.
void prune(const fs::path &root, uintmax_t budget) {
    auto dir = root / L"thumbnails";
    if (!plain(root, true) || !plain(dir, true))
        return;
    auto catalog = root / L"catalog.json";
    error_code ec;
    uintmax_t total = plain(catalog, false) ? fs::file_size(catalog, ec) : 0;
    if (ec)
        return;
    struct Thumb {
        fs::file_time_type modified;
        uintmax_t size;
        fs::path path;
    };
    vector<Thumb> files;
    fs::directory_iterator end;
    for (fs::directory_iterator it(dir, ec); !ec && it != end; it.increment(ec)) {
        auto &p = it->path();
        if (p.extension() != L".png" || !digest(utf(p.stem().wstring())) || !plain(p, false))
            continue;
        error_code err;
        auto size = it->file_size(err);
        if (err)
            continue;
        auto time = it->last_write_time(err);
        if (!err) {
            files.push_back({time, size, p});
            total += size;
        }
    }
    if (total <= budget)
        return;
    sort(files.begin(), files.end(), [](const Thumb &a, const Thumb &b) { return a.modified < b.modified; });
    for (auto &thumb : files) {
        if (total <= budget)
            break;
        if (DeleteFileW(thumb.path.c_str()))
            total -= thumb.size;
    }
}
} // namespace detail
void trimCache(const fs::path &galleryDir) { detail::prune(galleryDir, 100 * packs::MiB); }
} // namespace gallery
