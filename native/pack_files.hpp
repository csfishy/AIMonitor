#pragma once
#define MINIZ_NO_ZLIB_APIS
#define MINIZ_NO_STDIO
#include "vendor/miniz.h"

namespace packs {
using Files = map<S, S>;
constexpr size_t MiB = 1024 * 1024;
W displaySize(size_t bytes) {
    if (bytes < 1024)
        return format(L"{} B", bytes);
    if (bytes < MiB)
        return format(L"{:.1f} KiB", double(bytes) / 1024);
    return format(L"{:.1f} MiB", double(bytes) / MiB);
}
// 96 MiB of RGBA pixels per pack, including previews and character references.
constexpr size_t MaxPackPixels = 24 * MiB;
void require(bool ok, const S &why) {
    if (!ok)
        throw runtime_error(why);
}
void safeName(const S &s) {
    require(!s.empty() && s.size() <= 160 &&
                s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-/") ==
                    S::npos,
            "Unsafe name: " + s);
    istringstream stream(s);
    S part;
    while (getline(stream, part, '/')) {
        require(!part.empty() && part.front() != '.' && part.back() != '.' && part.size() <= 80, "Unsafe path");
        S stem = utf(lower(wide(part.substr(0, part.find('.')))));
        require(stem != "aux" && stem != "nul" && stem != "prn" && stem != "con" &&
                    !(stem.size() == 4 && (stem.starts_with("com") || stem.starts_with("lpt")) &&
                      isdigit(stem.back())),
                "Reserved name");
    }
}
struct PackReadError : runtime_error {
    using runtime_error::runtime_error;
};
S bytes(const fs::path &path, size_t maxBytes) {
    ifstream file(path, ios::binary | ios::ate);
    auto size = file.tellg();
    if (size < 0)
        throw PackReadError("Inaccessible file");
    require(size_t(size) <= maxBytes, "File too large or inaccessible");
    S value(size_t(size), '\0');
    if (!file.seekg(0).read(value.data(), value.size()))
        throw PackReadError("Read failed");
    return value;
}
unsigned u32(const S &s, size_t p, int n = 4) {
    require(p + n <= s.size(), "Truncated data");
    unsigned r = 0;
    memcpy(&r, s.data() + p, n);
    return r;
}
void validateWave(const S &s) {
    require(s.size() > 44 && s.starts_with("RIFF") && u32(s, 4) == s.size() - 8 &&
                s.compare(8, 8, "WAVEfmt ") == 0 && u32(s, 16) == 16 && u32(s, 20) == 65537 &&
                u32(s, 24) == 24000 && u32(s, 28) == 48000 && u32(s, 32) == 0x100002 &&
                s.compare(36, 4, "data") == 0 && u32(s, 40) == s.size() - 44 && s.size() % 2 == 0 &&
                s.size() <= 44 + 48000 * 5,
            "WAV: PCM 24 kHz, mono, 16-bit, 5 s max");
}
Files collect(fs::path source, const S *archiveBytes = nullptr) {
    Files files;
    set<W> names;
    size_t total = 0, pixels = 0;
    auto accept = [&](const S &name, size_t size) {
        safeName(name);
        require(names.insert(lower(wide(name))).second && names.size() <= 256, "Duplicate name or too many files");
        require((name.ends_with(".png") &&
                 (name.starts_with("sprites/") || name == "preview.png" || name == "character/reference.png")) ||
                    (name.starts_with("sounds/") && name.ends_with(".wav")) || name == "manifest.json" ||
                    name == "character/identity.json" || name == "LICENSE" || name == "README.md",
                "Unsupported file: " + name);
        require(size > 0 && size <= (name.ends_with(".png") ? 16 * MiB : MiB) && (total += size) <= 48 * MiB,
                "File budget exceeded");
    };
    if (lower(source.filename().wstring()) == L"manifest.json" && !fs::is_directory(source))
        source = source.parent_path();
    if (!archiveBytes && fs::is_directory(source)) {
        require(!(GetFileAttributesW(source.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT), "Invalid folder");
        size_t entries = 0;
        for (auto &entry : fs::recursive_directory_iterator(source)) {
            auto &p = entry.path();
            require(++entries <= 300 && !(GetFileAttributesW(p.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT),
                    "Link or too many files");
            S name = utf(p.lexically_relative(source).generic_wstring());
            safeName(name);
            if (entry.is_directory())
                continue;
            auto size = entry.file_size();
            accept(name, size);
            files.emplace(name, bytes(p, size));
        }
    } else {
        S buffer = archiveBytes ? S() : bytes(source, 32 * MiB);
        const S &raw = archiveBytes ? *archiveBytes : buffer;
        struct Archive {
            mz_zip_archive z{};
            ~Archive() { mz_zip_reader_end(&z); }
        } archive;
        auto *z = &archive.z;
        require(mz_zip_reader_init_mem(z, raw.data(), raw.size(), 0) != 0 && mz_zip_reader_get_num_files(z) <= 300,
                "Invalid ZIP or file count");
        for (unsigned i = 0; i < mz_zip_reader_get_num_files(z); ++i) {
            mz_zip_archive_file_stat info{};
            require(mz_zip_reader_file_stat(z, i, &info) && info.m_is_supported && !info.m_is_encrypted &&
                        ((info.m_external_attr >> 16) & 0170000) != 0120000,
                    "Unsupported ZIP entry");
            S name = info.m_filename;
            require(mz_zip_reader_get_filename(z, i, nullptr, 0) == name.size() + 1, "Invalid filename");
            safeName(name);
            if (info.m_is_directory)
                continue;
            require(info.m_uncomp_size <= info.m_comp_size * 250 + 65536, "Compression ratio");
            accept(name, info.m_uncomp_size);
            S s(info.m_uncomp_size, '\0');
            require(mz_zip_reader_extract_to_mem(z, i, s.data(), s.size(), 0) != 0,
                    "ZIP extraction or CRC failed");
            files.emplace(name, move(s));
        }
    }
    for (auto &[name, s] : files) {
        if (name.ends_with(".wav"))
            validateWave(s);
        if (name.ends_with(".png")) {
            require(s.size() > 33 && s.starts_with("\x89PNG\r\n\x1a\n") && s.compare(12, 4, "IHDR") == 0,
                    "PNG header");
            auto w = _byteswap_ulong(u32(s, 16)), h = _byteswap_ulong(u32(s, 20));
            require(w && h && w <= 4096 && h <= 4096, "PNG dimensions (1-4096): " + name);
            pixels += size_t(w) * h;
        }
    }
    require(pixels <= MaxPackPixels, format("PNG pixel budget: {} > {}", pixels, MaxPackPixels));
    require(files.contains("manifest.json"), "Missing manifest.json");
    return files;
}
J manifest(const S &data) {
    auto j = J::parse(data, [](int depth, J::parse_event_t, J &) {
        require(depth < 24, "Manifest nesting too deep");
        return true;
    });
    require(j.is_object() && j.at("schemaVersion") == 1, "Unsupported schemaVersion");
    return j;
}
array<int, 3> version(S s) {
    int a = 0, b = 0, c = 0;
    require(s.size() < 24 && sscanf_s(s.c_str(), "%6d.%6d.%6d", &a, &b, &c) == 3 && a >= 0 && b >= 0 && c >= 0 &&
                s == format("{}.{}.{}", a, b, c),
            "Expected x.y.z version");
    return {a, b, c};
}
int number(const J &value, int lo, int hi) {
    require(value.is_number_integer() && value >= lo && value <= hi, "Integer out of range");
    return value.get<int>();
}
float real(const J &v, float lo = 0, float hi = 1) {
    require(v.is_number() && v >= lo && v <= hi, "Coordinate out of range");
    return v.get<float>();
}
P point(const J &v, float limit = 1) {
    require(v.is_array() && v.size() == 2, "Expected [x,y]");
    return {real(v.at(0), limit == 1 ? 0 : -limit, limit), real(v.at(1), limit == 1 ? 0 : -limit, limit)};
}
BoxF crop(const J &v, int w, int h) {
    require(v.is_array() && v.size() == 4, "Expected [x,y,w,h]");
    auto area = box(float(number(v[0], 0, w)), float(number(v[1], 0, h)), float(number(v[2], 1, w)),
                    float(number(v[3], 1, h)));
    require(area.right <= w && area.bottom <= h, "Frame outside sprite");
    return area;
}
} // namespace packs
