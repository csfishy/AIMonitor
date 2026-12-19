
#pragma once
namespace updates {
S hash(const S &bytes);
}
namespace packs {
shared_ptr<Art> defaults[2], active[2];
S installed[2], error[2];
void loadDefaults() {
    for (int i = 0; i < 2; i++)
        if (!defaults[i]) {
            auto r = res(108 + i);
            auto art = make_shared<Art>();
            art->init(manifest(S((char *)r.data, r.size)), nullptr, i);
            defaults[i] = art;
            if (!active[i])
                active[i] = art;
        }
}
shared_ptr<Art> decode(Files &files, int who) {
    auto art = make_shared<Art>();
    art->init(manifest(files.at("manifest.json")), &files);
    require(who < 0 || art->supports(who), "Incompatible Codex / Claude role");
    return art;
}
S fingerprint(const Files &files) {
    S digest;
    for (auto &[file, data] : files) {
        auto hash = updates::hash(data);
        require(!hash.empty(), "Hash failure");
        digest += file + ":" + hash + "\n";
    }
    S key = updates::hash(digest);
    require(key.starts_with("sha256:"), "Snapshot hash failure");
    key = key.substr(7);
    return key;
}

S compressFiles(const Files &files, const set<S> &stored) {
    struct Writer {
        mz_zip_archive z{};
        ~Writer() { mz_zip_writer_end(&z); }
    } writer;
    auto z = &writer.z;
    require(mz_zip_writer_init_heap(z, 0, 0) != 0, "ZIP writer");
    for (auto &[name, data] : files)
        require(mz_zip_writer_add_mem(z, name.c_str(), data.data(), data.size(), stored.contains(name) ? 0 : 6) !=
                    0,
                "ZIP entry");
    void *ptr = nullptr;
    size_t size = 0;
    require(mz_zip_writer_finalize_heap_archive(z, &ptr, &size) != 0, "ZIP finalization");
    unique_ptr<void, decltype(&mz_free)> guard(ptr, mz_free);
    require(size <= 32 * MiB, "Export exceeds 32 MiB");
    return S((char *)ptr, size);
}

S zip(const Files &files) {
    S result = compressFiles(files, {});
    mz_zip_archive z{};
    require(mz_zip_reader_init_mem(&z, result.data(), result.size(), 0) != 0, "Cannot check export");
    set<S> stored;
    for (unsigned i = 0; i < mz_zip_reader_get_num_files(&z); ++i) {
        mz_zip_archive_file_stat stat{};
        if (mz_zip_reader_file_stat(&z, i, &stat) && stat.m_uncomp_size > stat.m_comp_size * 250 + 65536)
            stored.insert(stat.m_filename);
    }
    mz_zip_reader_end(&z);
    if (!stored.empty())
        result = compressFiles(files, stored);
    require(collect({}, &result) == files, "ZIP round trip failed");
    return result;
}
void storeSnapshot(const fs::path &root, const S &key, const Files &data) {
    if (root.empty())
        return;
    auto base = root / L"Packs";
    fs::create_directories(base);
    auto dir = base / wide(key);
    if (fs::exists(dir))
        try {
            if (collect(dir) == data)
                return;
        } catch (...) {
        }
    auto suffix = wide(key + "-" + to_string(GetCurrentProcessId()) + "-" + to_string(ms()));
    auto temp = base / suffix;
    require(fs::create_directory(temp), "Cannot create snapshot");
    for (auto &[file, content] : data) {
        auto path = temp / wide(file);
        fs::create_directories(path.parent_path());
        require(saveFile(path, content), "Cannot save pack");
    }
    require(fingerprint(collect(temp)) == key, "Staged pack invalid");
    auto quarantine = root / L"Quarantine" / suffix;
    bool replacing = fs::exists(dir);
    if (replacing) {
        fs::create_directories(quarantine.parent_path());
        fs::rename(dir, quarantine);
    }
    try {
        fs::rename(temp, dir);
    } catch (...) {
        if (replacing)
            fs::rename(quarantine, dir);
        throw;
    }
}
struct Edition {
    S key, ver, minimum;
    size_t bytes = 0;
    weak_ptr<Art> texture;
    shared_ptr<Files> memory;
    bool failed = false;
    W name;
};
struct Entry {
    W title;
    vector<Edition> versions; // Newest selection first, prior versions remain available.
    bool favorite = false;
    int mask = 0;
    bool broken() const {
        return any_of(versions.begin(), versions.end(), [](auto &e) { return e.failed; });
    }
    const Edition &effective() const {
        for (auto &v : versions)
            if (!v.failed)
                return v;
        return versions.front();
    }
    bool builtin() const { return versions.front().key.empty(); }
};
struct Catalog {
    map<S, Entry> entries;
    S fixed[2];
    bool shuffle[2]{};
    fs::path root;
    bool transient() const { return root.empty(); }
    Files files(const Edition &e) const {
        require(!e.key.empty(), "Built-in pack");
        if (e.memory)
            return *e.memory;
        auto data = collect(root / L"Packs" / wide(e.key));
        require(fingerprint(data) == e.key, "Pack integrity check failed");
        return data;
    }
    shared_ptr<Art> load(Edition &e) {
        if (auto a = e.texture.lock())
            return a;
        auto f = files(e);
        auto a = decode(f, -1);
        e.texture = a;
        return a;
    }
    shared_ptr<Art> current(const S &id) {
        auto &item = entries.at(id);
        for (auto &v : item.versions) {
            if (v.failed)
                continue;
            try {
                auto a = load(v);
                require(a->id == id, "Unexpected pack ID");
                v.ver = a->ver;
                v.name = clean(wide(a->name));
                item.title = v.name;
                return a;
            } catch (...) {
                v.failed = true;
            }
        }
        throw runtime_error("Pack unavailable. Reimport the original file.");
    }
    S selected(int who) const { return fixed[who].empty() ? defaults[who]->id : fixed[who]; }
    void add(const Files &data, shared_ptr<Art> a, bool persist = true, S key = {}) {
        if (key.empty())
            key = fingerprint(data);
        auto missing = entries.find("missing." + key);
        if (missing != entries.end() && missing->first != a->id && missing->second.versions.front().key == key) {
            for (auto &choice : fixed)
                if (choice == missing->first)
                    choice = a->id;
            entries.erase(missing);
        }
        auto &entry = entries[a->id];
        for (auto &v : entry.versions) {
            if (v.key == key) {
                if (persist && !transient())
                    storeSnapshot(root, key, data);
                v.failed = false;
                v.texture = a;
                v.ver = a->ver;
                v.name = clean(wide(a->name));
                if (&v == &entry.versions.front())
                    entry.title = v.name;
                return;
            }
            require(v.ver != a->ver, "Same ID and version with different content. Increase version.");
        }
        auto m = manifest(data.at("manifest.json"));
        Edition e{key, a->ver, m.value("minAppVersion", "0.0.0"), 0, a};
        for (auto &[file, content] : data)
            e.bytes += content.size();
        if (transient())
            e.memory = make_shared<Files>(data);
        else if (persist)
            storeSnapshot(root, key, data);
        e.name = clean(wide(a->name));
        entry.mask &= (a->supports(0) ? 1 : 0) | (a->supports(1) ? 2 : 0);
        entry.title = clean(wide(a->name));
        entry.versions.insert(entry.versions.begin(), e);
    }
    void use(const S &id, int who) {
        require(current(id)->supports(who), "Incompatible provider");
        fixed[who] = id;
        shuffle[who] = false;
    }
    void rollback(const S &id, size_t n) {
        auto &versions = entries.at(id).versions;
        require(n > 0 && n < versions.size(), "Version unavailable");
        auto data = files(versions[n]);
        auto a = decode(data, -1);
        require(a->id == id, "Different pack ID");
        entries.at(id).mask &= (a->supports(0) ? 1 : 0) | (a->supports(1) ? 2 : 0);
        entries.at(id).title = clean(wide(a->name));
        versions[n].failed = false;
        versions[n].texture = a;
        rotate(versions.begin(), versions.begin() + n, versions.begin() + n + 1);
    }
    void remove(const S &id) {
        require(!entries.at(id).builtin(), "Built-in pack");
        entries.erase(id);
        for (int i = 0; i < 2; i++)
            if (fixed[i] == id)
                fixed[i].clear();
    }
    J config() const {
        J settings = {
            {"schema", 2}, {"items", J::array()}, {"randomCodex", shuffle[0]}, {"randomClaude", shuffle[1]}};
        for (int i = 0; i < 2; i++)
            settings[i ? "claude" : "codex"] = entries.at(selected(i)).versions.front().key;
        for (auto &[id, item] : entries) {
            J keys = J::array(), meta = J::object();
            for (auto &v : item.versions)
                if (!v.key.empty()) {
                    keys.push_back(v.key);
                    meta[v.key] = {{"name", utf(v.name.empty() ? item.title : v.name)},
                                   {"version", v.ver},
                                   {"minimum", v.minimum},
                                   {"bytes", v.bytes}};
                }
            settings["items"].push_back(
                {{"id", id}, {"favorite", item.favorite}, {"mask", item.mask}, {"keys", keys}, {"meta", meta}});
        }
        return settings;
    }
};
Catalog library;

bool digestKey(const S &key) {
    return key.size() == 64 && key.find_first_not_of("0123456789abcdef") == S::npos;
}
W warning;
using Pending = map<S, weak_ptr<Art>>;
Pending retiring;
bool validIndex(const J &cfg) {
    if (!cfg.is_object() || !field(cfg, "codex").is_string() || !field(cfg, "claude").is_string())
        return false;
    if (!cfg.contains("items"))
        return !cfg.contains("schema");
    if (!cfg.at("items").is_array())
        return false;
    set<S> ids, keys;
    for (auto &j : cfg.at("items")) {
        auto key = str(j, "id");
        if (key.empty() || !ids.insert(key).second || !field(j, "keys").is_array())
            return false;
        for (auto &v : j.at("keys"))
            if (!v.is_string() || !digestKey(v.get<S>()) || !keys.insert(v.get<S>()).second)
                return false;
    }
    return true;
}
void persist(const Catalog &catalog, const Pending &queue, bool backup) {
    if (catalog.transient())
        return;
    auto root = catalog.root;
    J cfg = catalog.config();
    cfg["pending"] = J::array();
    for (auto &[key, ref] : queue)
        cfg["pending"].push_back(key);
    auto path = root / L"PackSettings.json";
    auto old = loadJson(path);
    if (backup && validIndex(old))
        require(saveFile(root / L"PackSettings.bak.json", old.dump(2)), "Cannot back up settings");
    require(saveFile(path, cfg.dump(2)), "Cannot save settings");
}
void cleanup() {
    if (library.transient() || retiring.empty())
        return;
    bool changed = false;
    for (auto it = retiring.begin(); it != retiring.end();) {
        if (!it->second.expired()) {
            ++it;
            continue;
        }
        auto key = it->first;
        try {
            auto dir = library.root / L"Packs" / wide(key);
            auto trash = library.root / L"Retired" / wide(key);
            // A receipt binds each file to the original snapshot even if a previous
            // run stopped halfway through removal. Never delete unknown files.
            auto receipt = trash.parent_path() / wide(key + ".json");
            if (fs::exists(dir)) {
                auto data = collect(dir);
                if (fingerprint(data) != key) {
                    // Preserve a manually edited snapshot instead of repeatedly trying to erase it.
                    auto dest = library.root / L"Quarantine" / wide(key + "-removed-" + to_string(ms()));
                    fs::create_directories(dest.parent_path());
                    fs::rename(dir, dest);
                    it = retiring.erase(it);
                    changed = true;
                    continue;
                }
                fs::create_directories(trash.parent_path());
                require(!fs::exists(trash), "Previous removal pending");
                J hashes = J::object();
                for (auto &[file, content] : data)
                    hashes[file] = updates::hash(content);
                require(saveFile(receipt, hashes.dump()), "Cannot save cleanup receipt");
                fs::rename(dir, trash);
            }
            if (fs::exists(trash)) {
                require(!(GetFileAttributesW(trash.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT), "Invalid trash");
                auto hashes = loadJson(receipt);
                require(hashes.is_object(), "Missing receipt");
                S digest;
                for (auto &[name, hash] : hashes.items())
                    digest += name + ":" + hash.get<S>() + "\n";
                require(updates::hash(digest) == "sha256:" + key, "Invalid receipt");
                vector<fs::path> paths;
                for (auto &entry : fs::recursive_directory_iterator(trash)) {
                    auto &path = entry.path();
                    require(!(GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT), "Unexpected link");
                    if (!entry.is_directory()) {
                        auto name = utf(path.lexically_relative(trash).generic_wstring());
                        require(hashes.contains(name) &&
                                    updates::hash(bytes(path, 16 * MiB)) == hashes.at(name).get<S>(),
                                "Unexpected file");
                    }
                    paths.push_back(path);
                }
                for (auto p = paths.rbegin(); p != paths.rend(); ++p)
                    fs::remove(*p);
                fs::remove(trash);
            }
            if (fs::exists(receipt))
                fs::remove(receipt);
            it = retiring.erase(it);
            changed = true;
        } catch (...) {
            ++it;
        }
    }
    if (changed)
        try {
            persist(library, retiring, false);
        } catch (...) {
        }
}
void activate(Catalog &next, shared_ptr<Art> (&chosen)[2]) {
    for (int i = 0; i < 2; i++) {
        auto id = next.selected(i);
        if (next.entries.contains(id))
            try {
                auto a = next.current(id);
                if (a->supports(i))
                    chosen[i] = a;
            } catch (...) {
            }
        if (!chosen[i])
            chosen[i] = defaults[i];
    }
}
void commit(Catalog next) {
    shared_ptr<Art> chosen[2];
    activate(next, chosen);
    auto queue = retiring;
    for (auto &[id, entry] : library.entries)
        if (!next.entries.contains(id) && !entry.builtin() && !library.transient())
            for (auto &v : entry.versions)
                queue[v.key] = v.texture;
    for (auto &[id, entry] : next.entries)
        for (auto &v : entry.versions)
            queue.erase(v.key);
    persist(next, queue, true);
    retiring = move(queue);
    library = move(next);
    for (int i = 0; i < 2; i++) {
        active[i] = chosen[i];
        installed[i] = library.entries.at(active[i]->id).effective().key;
        error[i] = active[i]->id == library.selected(i) ? "" : "Unavailable";
    }
    cleanup();
}
shared_ptr<Art> forTask(int who, const S &preferred = {}) {
    if (!library.shuffle[who])
        return active[who];
    vector<S> ids;
    for (auto &[id, item] : library.entries)
        if (item.favorite && (item.mask & (1 << who)))
            ids.push_back(id);
    // A recalled pet keeps its look while that pack is still an eligible favorite.
    auto match = find(ids.begin(), ids.end(), preferred);
    while (!ids.empty()) {
        auto i = match != ids.end() ? int(match - ids.begin()) : rnd(int(ids.size()));
        try {
            auto a = library.current(ids[i]);
            if (a->supports(who))
                return a;
        } catch (...) {
        }
        ids.erase(ids.begin() + i);
        match = ids.end();
    }
    return defaults[who];
}

void restore(const fs::path &location = storage) {
    loadDefaults();
    warning.clear();
    retiring.clear();
    Catalog next;
    next.root = location;
    for (auto &a : defaults) {
        next.entries[a->id].title = wide(a->name);
        next.entries[a->id].versions.push_back({"", a->ver, "0.4.0", 0, a});
    }
    J cfg;
    if (!location.empty()) {
        cfg = loadJson(location / L"PackSettings.json");
        if (!validIndex(cfg)) {
            cfg = loadJson(location / L"PackSettings.bak.json");
            if (validIndex(cfg))
                warning = tr(L"Recovered backup settings.", L"已從備份還原模組設定。");
            else
                cfg = J::object();
        }
    }
    map<S, S> owners;
    auto registerKey = [&](S key, S id, const J &meta) {
        if (!digestKey(key))
            return;
        Edition v;
        v.key = key;
        W title;
        try {
            if (!str(meta, "version").empty() && !str(meta, "name").empty()) {
                v.ver = str(meta, "version");
                v.minimum = str(meta, "minimum");
                title = clean(wide(str(meta, "name")));
                v.bytes = size_t(max(0LL, val(meta, "bytes")));
            } else {
                // Old indexes have only hashes. Read just the manifest, never PNGs.
                auto dir = location / L"Packs" / wide(key);
                auto path = dir / L"manifest.json";
                require(!((GetFileAttributesW(dir.c_str()) | GetFileAttributesW(path.c_str())) &
                          FILE_ATTRIBUTE_REPARSE_POINT),
                        "Missing manifest");
                auto m = manifest(bytes(path, MiB));
                S found = str(m, "id");
                require(!found.empty() && !lower(wide(found)).starts_with(L"builtin.") &&
                            (id.empty() || id == found),
                        "ID mismatch");
                id = found;
                v.ver = str(m, "version");
                v.minimum = str(m, "minAppVersion", "0.0.0");
                title = clean(wide(str(m, "name")));
            }
            version(v.ver);
        } catch (...) {
            v.failed = true;
            warning = tr(L"Some packs need repair.", L"部分模組需要修復。");
        }
        if (id.empty())
            id = "missing." + key;
        if (id.starts_with("builtin."))
            return;
        auto &item = next.entries[id];
        if (item.versions.empty())
            item.title = title.empty() ? wide(id) : title;
        v.name = title;
        item.versions.push_back(move(v));
        owners[key] = id;
    };
    if (field(cfg, "items").is_array()) {
        for (auto &j : cfg.at("items")) {
            auto id = str(j, "id");
            for (auto &key : j.at("keys")) {
                S hash = key.get<S>();
                registerKey(hash, id, field(field(j, "meta"), hash.c_str()));
            }
            if (next.entries.contains(id)) {
                auto &e = next.entries.at(id);
                e.favorite = flag(j, "favorite");
                e.mask = e.favorite ? int(val(j, "mask") & 3) : 0;
            }
        }
        next.shuffle[0] = flag(cfg, "randomCodex");
        next.shuffle[1] = flag(cfg, "randomClaude");
        for (auto &v : field(cfg, "pending"))
            if (v.is_string()) {
                S k = v.get<S>();
                if (digestKey(k) && !owners.contains(k))
                    retiring[k] = {};
            }
    } else if (!location.empty()) {
        error_code ec;
        for (fs::directory_iterator it(location / L"Packs", ec), end; !ec && it != end; it.increment(ec))
            registerKey(utf(it->path().filename().wstring()), "", J());
    }
    for (int i = 0; i < 2; i++) {
        auto key = str(cfg, i ? "claude" : "codex");
        if (key.empty())
            continue;
        if (!owners.contains(key))
            registerKey(key, "", J());
        if (!owners.contains(key))
            continue;
        auto id = owners.at(key);
        auto &versions = next.entries.at(id).versions;
        auto v = find_if(versions.begin(), versions.end(), [&](auto &x) { return x.key == key; });
        if (v != versions.end())
            rotate(versions.begin(), v, v + 1);
        next.fixed[i] = id;
    }
    shared_ptr<Art> chosen[2];
    activate(next, chosen);
    library = move(next);
    for (int i = 0; i < 2; i++) {
        active[i] = chosen[i];
        installed[i] = library.entries.at(chosen[i]->id).effective().key;
        error[i] = chosen[i]->id == library.selected(i) ? "" : "Unavailable";
        if (!error[i].empty() || library.entries.at(chosen[i]->id).broken())
            warning = tr(L"Pack unavailable. Using a fallback.", L"部分模組異常，已使用替代版本。");
    }
    cleanup();
}
void preview(fs::path path) {
    auto files = collect(path);
    auto art = decode(files, -1);
    if (testing) {
        for (int i = 0; i < 2; i++)
            if (art->supports(i))
                active[i] = art;
        return;
    }
    Catalog next = library;
    next.add(files, art);
    for (int i = 0; i < 2; i++)
        if (art->supports(i))
            next.use(art->id, i);
    commit(move(next));
}
} // namespace packs
void loadArt() {
    packs::loadDefaults();
}
