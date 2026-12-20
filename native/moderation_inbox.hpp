#pragma once
#include "moderation_store.hpp"

namespace moderation {
// Only the currently selected submission needs decoded assets or archive bytes.
struct Row {
    fs::path path;
    S hash, error;
    J listing;
};
struct ScanCancelled : runtime_error {
    ScanCancelled() : runtime_error("Inbox scan cancelled") {}
};
struct ScanLimit : runtime_error {
    ScanLimit() : runtime_error("Split the submission inbox into smaller folders") {}
};

namespace incoming {
using packs::require;
constexpr DWORD skip = FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE;
// Refuse the whole batch instead of making an incomplete list look complete.
// Limit the directory walk as well as the ZIPs it returns.
struct Batch {
    size_t entries = 4096, files = 128, bytes = 256 * packs::MiB;

    void charge(size_t count) {
        if (count > bytes)
            throw ScanLimit();
        bytes -= count;
    }
};

fs::path finalPath(HANDLE h) {
    auto length = GetFinalPathNameByHandleW(h, nullptr, 0, FILE_NAME_NORMALIZED);
    require(length && length <= 32768, "Cannot resolve inbox path");
    W name(length, L'\0');
    auto n = GetFinalPathNameByHandleW(h, name.data(), length, FILE_NAME_NORMALIZED);
    require(n && n < length, "Cannot resolve inbox path");
    name.resize(n);
    return fs::path(name);
}

// Pin the selected directory against replacement. A shared folder may change
// while we work. Never use a name or path supplied by the submission JSON.
struct Folder {
    Handle lock;
    fs::path resolved;
    explicit Folder(const fs::path &root) {
        require(root.is_absolute(), "Select an inbox folder");
        lock.h = CreateFileW(root.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                             OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        BY_HANDLE_FILE_INFORMATION info{};
        require(lock.h != INVALID_HANDLE_VALUE && GetFileInformationByHandle(lock.h, &info) &&
                    (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                    !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT),
                "Invalid inbox folder");
        resolved = finalPath(lock.h);
    }

    // nullopt skips links and directories. Other read failures stay visible as
    // individual invalid rows. Limit memory before allocating from file size.
    optional<S> bytes(const fs::path &leaf, Batch *batch = nullptr, const function<void()> &poll = {}) const {
        require(leaf == leaf.filename() && lower(leaf.extension().wstring()) == L".zip" &&
                    leaf.native().find(L':') == W::npos,
                "Invalid inbox filename");
        auto path = resolved / leaf;
        Handle file(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
        BY_HANDLE_FILE_INFORMATION info{};
        require(file.h != INVALID_HANDLE_VALUE && GetFileType(file.h) == FILE_TYPE_DISK &&
                    GetFileInformationByHandle(file.h, &info),
                "Unreadable submission");
        if ((info.dwFileAttributes & skip) || info.nNumberOfLinks != 1)
            return nullopt;
        require(finalPath(file.h).parent_path() == resolved && !info.nFileSizeHigh && info.nFileSizeLow &&
                    info.nFileSizeLow <= submission::MaxEnvelopeBytes,
                "Unexpected submission path or size");
        if (batch)
            batch->charge(info.nFileSizeLow);
        S data(info.nFileSizeLow, '\0');
        for (DWORD offset = 0; offset < info.nFileSizeLow;) {
            if (offset && poll)
                poll();
            DWORD got{}, chunk = min<DWORD>(info.nFileSizeLow - offset, DWORD(packs::MiB));
            require(ReadFile(file.h, data.data() + offset, chunk, &got, nullptr) && got == chunk,
                    "Incomplete submission");
            offset += got;
        }
        return data;
    }
};
} // namespace incoming

vector<Row> scan(const fs::path &inboxFolder, const Inbox &db,
                 const function<bool(size_t done, size_t total)> &progress = {},
                 set<S> *invalid = nullptr, incoming::Batch batch = {}) {
    auto report = [&](size_t done, size_t total) {
        if (progress && !progress(done, total))
            throw ScanCancelled();
    };
    // A total of zero means the list is still being enumerated.
    report(0, 0);
    incoming::Folder folder(inboxFolder);
    vector<fs::path> names;
    auto estimate = batch;
    for (auto &entry : fs::directory_iterator(folder.resolved)) {
        report(0, 0);
        if (!estimate.entries)
            throw ScanLimit();
        --estimate.entries;
        auto &path = entry.path();
        if (lower(path.extension().wstring()) != L".zip")
            continue;
        WIN32_FILE_ATTRIBUTE_DATA attrs{};
        if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &attrs)) {
            if (attrs.dwFileAttributes & incoming::skip)
                continue;
            // Oversize files are reported individually without opening their contents.
            if (!attrs.nFileSizeHigh && attrs.nFileSizeLow <= submission::MaxEnvelopeBytes)
                estimate.charge(attrs.nFileSizeLow);
        }
        if (names.size() >= estimate.files)
            throw ScanLimit();
        names.push_back(path.filename());
    }
    sort(names.begin(), names.end());
    vector<Row> rows;
    set<S> seen, failed;
    for (size_t i = 0; i < names.size(); ++i) {
        auto poll = [&] { report(i, names.size()); };
        poll();
        Row row;
        row.path = inboxFolder / names[i];
        S hash;
        try {
            // Reapply the entire budget to the actual handles before allocation.
            // Files can change between listing the directory and opening them.
            auto bytes = folder.bytes(names[i], &batch, poll);
            if (!bytes)
                continue;
            hash = store::hashOf(*bytes);
            if (!seen.insert(hash).second || decided(db, hash))
                continue;
            if (invalid && invalid->contains(hash)) {
                failed.insert(hash);
                row.error = "Invalid submission";
            } else {
                auto candidate = read(*bytes);
                row.listing = candidate.doc.at("listing");
                row.hash = candidate.rawHash;
            }
        } catch (const ScanLimit &) {
            throw;
        } catch (const ScanCancelled &) {
            throw;
        } catch (const bad_alloc &) {
            throw;
        } catch (const exception &) {
            // Never memoize path, permission, or incomplete-read failures.
            if (!hash.empty())
                failed.insert(hash);
            row.error = "Invalid submission";
        }
        rows.push_back(move(row));
    }
    report(names.size(), names.size());
    // Retain only invalid digests from this complete scan, never media or paths.
    if (invalid)
        *invalid = move(failed);
    return rows;
}

// Reopen by handle and validate the snapshot again immediately before use.
// A changed ZIP, even with identical public metadata, requires a fresh review.
Candidate reload(const Row &row) {
    constexpr auto error = "Submission changed. Refresh the inbox.";
    packs::require(row.error.empty() && !row.hash.empty() && row.listing.is_object(), error);
    incoming::Folder folder(row.path.parent_path());
    auto bytes = folder.bytes(row.path.filename());
    packs::require(bytes && store::hashOf(*bytes) == row.hash, error);
    auto candidate = read(*bytes);
    packs::require(candidate.rawHash == row.hash && candidate.doc.at("listing") == row.listing, error);
    return candidate;
}
} // namespace moderation
