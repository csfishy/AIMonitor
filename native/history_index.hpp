#pragma once
// Included inside namespace logs. Index raw per-file contributions only. Cross-file
// winners, subagent amounts and alias deductions must be computed after enumeration.
struct FileStamp {
    uint64_t size{}, identity{};
    LL created{}, modified{}, change{};
    DWORD volume{};
    bool operator==(const FileStamp &) const = default;
    J key() const { return J::array({size, identity, created, modified, change, volume}); }
};
bool fileStamp(const fs::path &path, FileStamp &s, bool noFollow = false) {
    Handle file(CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                            noFollow ? FILE_FLAG_OPEN_REPARSE_POINT : FILE_ATTRIBUTE_NORMAL, nullptr));
    BY_HANDLE_FILE_INFORMATION info{};
    FILE_BASIC_INFO times{};
    if (file.h == INVALID_HANDLE_VALUE || !GetFileInformationByHandle(file.h, &info) ||
        (noFollow && (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) ||
        !GetFileInformationByHandleEx(file.h, FileBasicInfo, &times, sizeof(times)))
        return false;
    s = {(uint64_t(info.nFileSizeHigh) << 32) | info.nFileSizeLow,
         (uint64_t(info.nFileIndexHigh) << 32) | info.nFileIndexLow,
         times.CreationTime.QuadPart,
         times.LastWriteTime.QuadPart,
         times.ChangeTime.QuadPart,
         info.dwVolumeSerialNumber};
    return true;
}
struct Cached {
    FileStamp stamp;
    Tasks tasks;
    Billing billing;
    S indexKey; // Process-only, derived from this enumeration's provider and path.
    int provider=-1;
};
J encodeTokens(const Tokens &t) {
    return J::array({t.in, t.cache, t.out, t.reason, t.total, t.write});
}
bool decodeTokens(const J &j, Tokens &t) {
    if (!j.is_array() || j.size() != 6)
        return false;
    for (auto &n : j)
        if (!n.is_number_integer() || n.get<LL>() < 0 || n.get<LL>() > 1000000000000000LL)
            return false;
    t = {j[0].get<LL>(), j[1].get<LL>(), j[2].get<LL>(), j[3].get<LL>(), j[4].get<LL>(), j[5].get<LL>()};
    return true;
}
#include "history_billing.hpp"

bool indexId(const S &id) {
    return id.size() <= 128 &&
           id.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_.:") == S::npos;
}
J encodeFile(const Cached &file, bool claude) {
    J tasks = J::array();
    for (const auto &[key, t] : file.tasks) {
        if (!indexId(key) || !indexId(t.id) || !indexId(t.parent) || !indexId(t.session))
            return nullptr;
        const auto tag = creationMarker(t.prompt);
        S digest;
        if (!t.prompt.empty()) {
            digest = updates::hash(utf(t.prompt));
            if (digest.empty())
                return nullptr;
        }
        tasks.push_back(J::array({key, t.id, t.parent, t.session, t.began, t.end, t.sequence, t.known, t.failed,
                                  t.waiting, t.partialUsage, encodeTokens(t.used), t.promptOffset, digest,
                                  tag.empty() ? S{} : utf(tag.substr(11, 16)),t.delegated}));
    }
    J record = {{"stamp", file.stamp.key()}, {"tasks", move(tasks)}};
    if (claude) {
        auto billing = encodeBilling(file.billing);
        if (billing.is_null())
            return nullptr;
        record["billing"] = move(billing);
    }
    return record;
}
bool decodeFile(const J &record, const fs::path &path, bool claude, Cached &file) {
    const auto &tasks = field(record, "tasks");
    if (field(record, "stamp") != file.stamp.key() || !tasks.is_array() || tasks.size() > 1000000)
        return false;
    error_code ec;
    auto modified = fs::last_write_time(path, ec);
    if (ec)
        return false;
    // Path is always from this enumeration, never an instruction to open a file from disk cache.
    auto source = make_shared<const PromptSource>(PromptSource{path, file.stamp.size, modified, claude});
    for (const auto &j : tasks) {
        if (!j.is_array() || (j.size() != 15 && j.size()!=16))
            return false;
        for (int i : {0, 1, 2, 3, 13, 14})
            if (!j[i].is_string() || !indexId(j[i].get_ref<const S &>()))
                return false;
        for (int i : {4, 5, 6, 12})
            if (!j[i].is_number_unsigned() || j[i].get<uint64_t>() > (1ULL << 50))
                return false;
        for (int i : {7, 8, 9, 10})
            if (!j[i].is_boolean())
                return false;
        TaskRow t;
        t.id = j[1].get<S>();
        t.parent = j[2].get<S>();
        // Only old Codex files containing possible children need reclassification.
        if (j.size()==15 && !claude && !t.parent.empty()) return false;
        if (j.size()==16) {
            if (!j[15].is_boolean()) return false;
            t.delegated=!claude && j[15].get<bool>();
        }
        t.session = j[3].get<S>();
        t.began = j[4].get<LL>();
        t.end = j[5].get<LL>();
        t.sequence = j[6].get<size_t>();
        t.known = j[7].get<bool>();
        t.failed = j[8].get<bool>();
        t.waiting = j[9].get<bool>();
        t.partialUsage = j[10].get<bool>();
        if (!decodeTokens(j[11], t.used))
            return false;
        t.promptOffset = j[12].get<uint64_t>();
        auto digest = j[13].get<S>();
        t.creationId = j[14].get<S>();
        if (!t.creationId.empty() &&
            (t.creationId.size() != 16 || t.creationId.find_first_not_of("0123456789abcdef") != S::npos ||
             digest.empty()))
            return false;
        if (!digest.empty()) {
            if (!digest.starts_with("sha256:") || digest.size() != 71 ||
                (path.extension() != L".zst" && t.promptOffset >= source->size))
                return false;
            t.deferred = make_shared<PromptRef>(PromptRef{source, t.promptOffset, move(digest)});
        }
        if (!file.tasks.emplace(j[0].get<S>(), move(t)).second)
            return false;
    }
    return !claude || decodeBilling(field(record, "billing"), file.billing);
}

// Owned by the single history worker. A new process starts with just the disk
// index. Subsequent scans use the already-decoded in-memory entries.
struct HistoryIndex {
    static constexpr auto name = L"history-index.bin";
    // Rebuild contributions recorded before fork ownership and gap handling (2),
    // before Claude guidance stayed inside its running turn (3), before
    // interrupted, cut and shell-mode turns were told apart (4), and before
    // logs that end on a cut message closed their turn (5).
    static constexpr int version = 5;
    static constexpr size_t maxBytes = 64 * 1024 * 1024;
    fs::path path;
    J records = J::object();
    map<fs::path, Cached> memory;
    set<fs::path> seen;
    set<S> keys;
    bool dirty = false;
    struct Stats {
        size_t parsed = 0, disk = 0, memory = 0;
    };
    Stats stats[2];
    explicit HistoryIndex(fs::path folder) {
        if (folder.empty())
            return;
        path = folder / name;
        try {
            error_code ec;
            auto size = fs::file_size(path, ec);
            if (ec || size <= 71 || size > maxBytes)
                return;
            ifstream f(path, ios::binary);
            S digest(71, '\0'), bytes(size - 71, '\0');
            if (!f.read(digest.data(), digest.size()) || !f.read(bytes.data(), bytes.size()) ||
                updates::hash(bytes) != digest)
                return;
            auto root = J::from_cbor(bytes.begin(), bytes.end(), true, false);
            if (field(root, "version") == version && field(root, "files").is_object())
                records = move(root["files"]);
        } catch (...) {
            // Missing, outdated or unreadable indexes are rebuilt from the original logs.
        }
    }
    void begin() {
        stats[0] = stats[1] = {};
        keys.clear();
        seen.clear();
    }
    template <class Parse> Cached *get(const fs::path &file, int who, Parse parse) {
        seen.insert(file);
        auto it=memory.find(file);
        const S key = path.empty() ? S{} :
            it!=memory.end() && it->second.provider==who && !it->second.indexKey.empty()
            ? it->second.indexKey : updates::hash((who ? "cl:" : "cx:") + utf(file.wstring()));
        if (!key.empty())
            keys.insert(key);
        FileStamp stamp;
        if (!fileStamp(file, stamp)) {
            // Some filesystems expose a readable stream but no stable file identity.
            Cached uncached;
            ++stats[who].parsed;
            if (!parse(uncached))
                return nullptr;
            return &memory.insert_or_assign(file, move(uncached)).first->second;
        }
        if (it != memory.end() && it->second.provider==who && it->second.stamp == stamp) {
            ++stats[who].memory;
            return &it->second;
        }
        Cached next{stamp};
        if (!key.empty() && records.contains(key)) {
            try {
                if (decodeFile(records.at(key), file, who != 0, next)) {
                    next.indexKey=key;next.provider=who;
                    ++stats[who].disk;
                    return &memory.insert_or_assign(file, move(next)).first->second;
                }
            } catch (...) {
            }
            next = Cached{stamp};
        }
        ++stats[who].parsed;
        if (!parse(next))
            return nullptr;
        next.indexKey=key;next.provider=who;
        // Never certify an incomplete read if a writer appended during parsing.
        FileStamp after;
        if (!key.empty() && fileStamp(file, after) && after == stamp) {
            try {
                auto j = encodeFile(next, who != 0);
                if (!j.is_null()) {
                    records[key] = move(j);
                    dirty = true;
                } else if (records.erase(key)) {
                    dirty = true;
                }
            } catch (...) {
                // A cache error must not discard a successfully parsed file.
            }
        }
        return &memory.insert_or_assign(file, move(next)).first->second;
    }
    void finish(bool complete) {
        if (!running)
            return;
        if (complete) {
            erase_if(memory, [&](auto &p) { return !seen.contains(p.first); });
            for (auto it = records.begin(); it != records.end();) {
                if (!keys.contains(it.key())) {
                    it = records.erase(it);
                    dirty = true;
                } else
                    ++it;
            }
        }
        if (!dirty || path.empty())
            return;
        try {
            J root = {{"version", version}};
            root["files"].swap(records);
            S bytes;
            try {
                J::to_cbor(root, bytes);
            } catch (...) {
                root["files"].swap(records);
                return;
            }
            root["files"].swap(records);
            auto digest = updates::hash(bytes);
            if (digest.size() == 71 && bytes.size() + 71 <= maxBytes && saveFile(path, digest + bytes))
                dirty = false;
        } catch (...) {
        }
    }
};
