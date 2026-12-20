#pragma once
#include "submission_pack.hpp"

namespace submission {
// The outer ZIP adds only a small review document and a thumbnail to a pack.
constexpr size_t MaxEnvelopeBytes = 35 * packs::MiB;
struct Duplicate : runtime_error {
    Duplicate() : runtime_error("This submission ID and version already exist") {}
};

namespace handoff {
using packs::require;
constexpr size_t MaxDocument = 32 * 1024;
constexpr size_t MaxPreview = 2 * packs::MiB;
constexpr size_t MaxPack = 32 * packs::MiB;

// The payloads are already compressed. Store them verbatim so validating a
// second layer of ZIP cannot multiply the pack's decompression budget.
S wrap(const S &document, const S &preview, const S &archive) {
    require(!document.empty() && document.size() <= MaxDocument && !preview.empty() && preview.size() <= MaxPreview &&
                !archive.empty() && archive.size() <= MaxPack,
            "Invalid submission size");
    struct Writer {
        mz_zip_archive z{};
        ~Writer() { mz_zip_writer_end(&z); }
    } writer;
    auto *z = &writer.z;
    require(mz_zip_writer_init_heap(z, 0, document.size() + preview.size() + archive.size() + 512) &&
                mz_zip_writer_add_mem(z, "submission.json", document.data(), document.size(), 0) &&
                mz_zip_writer_add_mem(z, "preview.png", preview.data(), preview.size(), 0) &&
                mz_zip_writer_add_mem(z, "companion.aimon-pet", archive.data(), archive.size(), 0),
            "Cannot package submission");
    void *ptr = nullptr;
    size_t size = 0;
    require(mz_zip_writer_finalize_heap_archive(z, &ptr, &size) != 0, "Cannot finish submission");
    unique_ptr<void, decltype(&mz_free)> guard(ptr, mz_free);
    require(size <= MaxEnvelopeBytes, "Submission too large");
    return S(static_cast<const char *>(ptr), size);
}

packs::Files unpack(const S &bytes) {
    // Only a flat, single-disk ZIP32 with no extras, comments, gaps or
    // hidden members is accepted. Nothing is extracted onto the filesystem.
    constexpr size_t localHeader = 30, descriptor = 16, centralHeader = 46, endRecord = 22;
    constexpr unsigned utf8Flag = 0x800, descriptorFlag = 8;
    // Cap the central directory before miniz allocates space for its index.
    require(bytes.size() >= endRecord + 20 && bytes.size() <= MaxEnvelopeBytes, "Invalid submission ZIP size");
    const size_t end = bytes.size() - endRecord;
    require(packs::u32(bytes, end) == 0x06054b50 && packs::u32(bytes, end + 4) == 0 &&
                packs::u32(bytes, end + 8, 2) == 3 && packs::u32(bytes, end + 10, 2) == 3 &&
                packs::u32(bytes, end + 12) <= 256 && !packs::u32(bytes, end + 20, 2) &&
                packs::u32(bytes, end - 20) != 0x07064b50,
            "Invalid submission ZIP");
    struct Reader {
        mz_zip_archive z{};
        ~Reader() { mz_zip_reader_end(&z); }
    } reader;
    auto *z = &reader.z;
    require(mz_zip_reader_init_mem(z, bytes.data(), bytes.size(), MZ_ZIP_FLAG_DO_NOT_SORT_CENTRAL_DIRECTORY) &&
                !mz_zip_is_zip64(z) && mz_zip_reader_get_num_files(z) == 3 &&
                mz_zip_validate_archive(z, MZ_ZIP_FLAG_VALIDATE_HEADERS_ONLY),
            "Invalid submission ZIP headers");
    packs::Files files;
    size_t next = 0, central = 0;
    for (unsigned i = 0; i < 3; ++i) {
        mz_zip_archive_file_stat info{};
        require(mz_zip_reader_file_stat(z, i, &info) && info.m_is_supported && !info.m_is_encrypted &&
                    !info.m_is_directory && !info.m_comment_size && info.m_method == 0 &&
                    !(info.m_bit_flag & ~(utf8Flag | descriptorFlag)) && info.m_comp_size == info.m_uncomp_size,
                "Unsupported submission entry");
        S name = info.m_filename;
        auto kind = (info.m_external_attr >> 16) & 0170000;
        size_t limit = name == "submission.json" ? MaxDocument
                       : name == "preview.png"   ? MaxPreview
                       : name == "companion.aimon-pet" ? MaxPack : 0;
        require((kind == 0 || kind == 0100000) && !(info.m_external_attr & FILE_ATTRIBUTE_REPARSE_POINT) &&
                    mz_zip_reader_get_filename(z, i, nullptr, 0) == name.size() + 1 &&
                    info.m_uncomp_size && info.m_uncomp_size <= limit && !files.contains(name),
                "Unexpected or duplicate submission file");
        require(info.m_local_header_ofs == next && packs::u32(bytes, next + 6, 2) == info.m_bit_flag &&
                    !packs::u32(bytes, next + 8, 2) && !packs::u32(bytes, next + 28, 2),
                "Unexpected submission ZIP layout");
        if (info.m_bit_flag & descriptorFlag)
            require(!packs::u32(bytes, next + 14) && !packs::u32(bytes, next + 18) && !packs::u32(bytes, next + 22),
                    "Ambiguous submission CRC or size");
        central += centralHeader + name.size();
        next += localHeader + name.size() + info.m_comp_size;
        if (info.m_bit_flag & descriptorFlag) {
            require(packs::u32(bytes, next) == 0x08074b50, "Invalid submission data descriptor");
            next += descriptor;
        }
        auto &data = files[name];
        data.resize(info.m_uncomp_size);
        require(mz_zip_reader_extract_to_mem(z, i, data.data(), data.size(), 0) != 0, "Submission CRC error");
    }
    require(next == z->m_central_directory_file_ofs && central == mz_zip_get_central_dir_size(z) &&
                next + central + endRecord == bytes.size(),
            "Unexpected submission data");
    return files;
}

void checkPending(const J &listing) {
    require(!flag(listing, "approved", true) && !flag(listing, "featured", true) &&
                !flag(listing, "official", true) && !flag(listing, "builtin", true),
            "Expected a pending community submission");
}

J readDocument(const S &document) {
    require(document.find('\0') == S::npos, "Invalid submission JSON");
    vector<set<S>> keys;
    auto doc = J::parse(document, [&](int depth, J::parse_event_t event, J &value) {
        require(depth < 12, "Submission nesting limit");
        if (event == J::parse_event_t::object_start)
            keys.emplace_back();
        if (event == J::parse_event_t::key)
            require(keys.back().insert(value.get<S>()).second, "Duplicate submission field");
        if (event == J::parse_event_t::object_end)
            keys.pop_back();
        return true;
    });
    require(doc.is_object() && doc.size() == 4 && doc.at("schemaVersion").is_number_integer() &&
                doc.at("schemaVersion") == 1 && doc.at("status") == "pending" && flag(doc, "rightsConfirmed"),
            "Invalid submission or missing rights confirmation");
    checkPending(doc.at("listing"));
    return doc;
}
} // namespace handoff

S envelope(const Prepared &p, bool rightsConfirmed) {
    packs::require(rightsConfirmed, "Confirm distribution rights first");
    handoff::checkPending(p.listing);
    J doc{{"schemaVersion", 1}, {"status", "pending"}, {"rightsConfirmed", true}, {"listing", p.listing}};
    return handoff::wrap(doc.dump(2), p.preview, p.archive);
}

J inspect(const S &zipBytes) {
    auto files = handoff::unpack(zipBytes);
    auto doc = handoff::readDocument(files.at("submission.json"));
    verify(doc.at("listing"), files.at("companion.aimon-pet"), files.at("preview.png"));
    return doc;
}

fs::path deliver(const fs::path &directory, const S &zipBytes) {
    // Validate exactly what will be delivered. The filename comes exclusively
    // from the verified community ID and semantic version, never user prose.
    auto doc = inspect(zipBytes);
    const auto &listing = doc.at("listing");
    auto target = directory / wide(str(listing, "id") + "-v" + str(listing, "version") + ".zip");
    packs::require(fs::is_directory(directory), "Select an existing private folder");
    if (fs::exists(target))
        throw Duplicate();
    ULONGLONG nonce{};
    packs::require(BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&nonce), sizeof nonce,
                                  BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0, "Cannot stage submission");
    auto stage = directory / format(L".aimonitor-{:016x}.tmp", nonce);
    HANDLE h = CreateFileW(stage.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    packs::require(h != INVALID_HANDLE_VALUE, "Cannot create submission file");
    DWORD written = 0;
    bool ok = WriteFile(h, zipBytes.data(), DWORD(zipBytes.size()), &written, nullptr) && written == zipBytes.size() &&
              FlushFileBuffers(h);
    // No REPLACE_EXISTING or COPY_ALLOWED. If another writer wins the race,
    // the existing file remains intact and only our staged copy is removed.
    ok = CloseHandle(h) && ok;
    if (ok && MoveFileExW(stage.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH))
        return target;
    DWORD error = GetLastError();
    DeleteFileW(stage.c_str());
    if (ok && (error == ERROR_FILE_EXISTS || error == ERROR_ALREADY_EXISTS))
        throw Duplicate();
    throw runtime_error("Cannot save submission");
}
} // namespace submission
