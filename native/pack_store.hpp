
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

S zip(const Files &files) {
    struct Writer {
        mz_zip_archive z{};
        ~Writer() { mz_zip_writer_end(&z); }
    } writer;
    auto z = &writer.z;
    require(mz_zip_writer_init_heap(z, 0, 0) != 0, "ZIP writer");
    for (auto &[name, data] : files)
        require(mz_zip_writer_add_mem(z, name.c_str(), data.data(), data.size(), 6) != 0, "ZIP entry");
    void *ptr = nullptr;
    size_t size = 0;
    require(mz_zip_writer_finalize_heap_archive(z, &ptr, &size) != 0, "ZIP finalization");
    unique_ptr<void, decltype(&mz_free)> guard(ptr, mz_free);
    require(size <= 32 * MiB, "Export exceeds 32 MiB");
    return S((char *)ptr, size);
}

struct Edition {
    S key, ver, minimum;
    size_t bytes = 0;
    weak_ptr<Art> texture;
    shared_ptr<Files> memory;
};
struct Entry {
    W title;
    vector<Edition> versions; // Newest selection first, prior versions remain available.
    bool favorite = false;
    int mask = 0;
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
    shared_ptr<Art> current(const S &id) { return load(entries.at(id).versions.front()); }
    S selected(int who) const { return fixed[who].empty() ? defaults[who]->id : fixed[who]; }
    void add(const Files &data, shared_ptr<Art> a, bool persist = true) {
        auto key = fingerprint(data);
        auto &entry = entries[a->id];
        for (auto &v : entry.versions) {
            if (v.key == key)
                return;
            require(v.ver != a->ver, "Same ID and version with different content. Increase version.");
        }
        auto m = manifest(data.at("manifest.json"));
        Edition e{key, a->ver, m.value("minAppVersion", "0.0.0"), 0, a};
        for (auto &[file, content] : data)
            e.bytes += content.size();
        if (transient())
            e.memory = make_shared<Files>(data);
        else if (persist) {
            auto base = root / L"Packs";
            fs::create_directories(base);
            auto dir = base / wide(key);
            if (fs::exists(dir))
                require(collect(dir) == data, "Stored copy differs");
            else {
                auto temp = base / wide(key + "-" + to_string(GetCurrentProcessId()) + "-" + to_string(ms()));
                require(fs::create_directory(temp), "Cannot create snapshot");
                for (auto &[file, content] : data) {
                    auto path = temp / wide(file);
                    fs::create_directories(path.parent_path());
                    require(saveFile(path, content), "Cannot save pack");
                }
                fs::rename(temp, dir);
            }
        }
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
            J keys = J::array();
            for (auto &v : item.versions)
                if (!v.key.empty())
                    keys.push_back(v.key);
            settings["items"].push_back(
                {{"id", id}, {"favorite", item.favorite}, {"mask", item.mask}, {"keys", keys}});
        }
        return settings;
    }
};
Catalog library;
map<S, weak_ptr<Art>> retiring;
void cleanup() {
    if (library.transient())
        return;
    for (auto it = retiring.begin(); it != retiring.end();) {
        if (!it->second.expired()) {
            ++it;
            continue;
        }
        auto key = it->first;
        it = retiring.erase(it);
        try {
            auto dir = library.root / L"Packs" / wide(key);
            if (!fs::is_directory(dir))
                continue;
            auto data = collect(dir);
            if (fingerprint(data) != key)
                continue;
            // Only remove verified files owned by this immutable snapshot.
            set<fs::path> parents;
            for (auto &[name, contents] : data) {
                auto path = dir / wide(name);
                fs::remove(path);
                for (auto p = path.parent_path(); p != dir && p.native().size() > dir.native().size();
                     p = p.parent_path())
                    parents.insert(p);
            }
            for (auto p = parents.rbegin(); p != parents.rend(); ++p)
                fs::remove(*p);
            fs::remove(dir);
        } catch (...) { /* Preserve unexpected files and locked folders. */
        }
    }
}
void commit(Catalog next) {
    shared_ptr<Art> chosen[2];
    for (int i = 0; i < 2; i++) {
        auto id = next.selected(i);
        if (next.entries.contains(id))
            chosen[i] = next.current(id);
        if (!chosen[i] || !chosen[i]->supports(i)) {
            next.fixed[i].clear();
            chosen[i] = defaults[i];
        }
    }
    auto cfg = next.config();
    if (!next.transient())
        require(saveFile(next.root / L"PackSettings.json", cfg.dump(2)), "Cannot save settings");
    for (auto &[id, entry] : library.entries)
        if (!next.entries.contains(id) && !entry.builtin() && !library.transient())
            for (auto &v : entry.versions)
                retiring[v.key] = v.texture;
    for (auto &[id, entry] : next.entries)
        for (auto &v : entry.versions)
            retiring.erase(v.key);
    library = move(next);
    for (int i = 0; i < 2; i++) {
        active[i] = chosen[i];
        installed[i] = str(cfg, i ? "claude" : "codex");
    }
    cleanup();
}
shared_ptr<Art> forTask(int who) {
    if (!library.shuffle[who])
        return active[who];
    vector<S> ids;
    for (auto &[id, item] : library.entries)
        if (item.favorite && (item.mask & (1 << who)))
            ids.push_back(id);
    while (!ids.empty()) {
        auto i = rnd(int(ids.size()));
        try {
            auto a = library.current(ids[i]);
            if (a->supports(who))
                return a;
        } catch (...) {
        }
        ids.erase(ids.begin() + i);
    }
    return defaults[who];
}
bool digestKey(const S &key) {
    return key.size() == 64 && key.find_first_not_of("0123456789abcdef") == S::npos;
}
W warning;
void restore(const fs::path &location = storage) {
    loadDefaults();
    warning.clear();
    Catalog next;
    next.root = location;
    for (auto &a : defaults) {
        next.entries[a->id].title = wide(a->name);
        next.entries[a->id].versions.push_back({"", a->ver, "0.4.0", 0, a});
    }
    J cfg = J::object();
    if (!location.empty())
        cfg = loadJson(location / L"PackSettings.json");
    map<S, S> owners;
    S selectedKeys[] = {str(cfg, "codex"), str(cfg, "claude")};
    shared_ptr<Art> pinned[2];
    auto recover = [&](S key, S expected) {
        try {
            require(digestKey(key), "Invalid snapshot");
            auto data = collect(location / L"Packs" / wide(key));
            require(fingerprint(data) == key, "Snapshot changed");
            auto a = decode(data, -1);
            require(expected.empty() || a->id == expected, "Wrong ID");
            next.add(data, a, false);
            owners[key] = a->id;
            for (int i = 0; i < 2; i++)
                if (key == selectedKeys[i])
                    pinned[i] = a;
        } catch (const exception &) {
            warning = tr(L"Some files could not be loaded. Using available versions.",
                         L"部分檔案無法載入，已改用可用版本。");
        }
    };
    if (!location.empty() && field(cfg, "items").is_array()) {
        for (auto &j : cfg.at("items")) {
            S id = str(j, "id");
            if (id.empty())
                continue;
            auto &keys = field(j, "keys");
            if (keys.is_array())
                for (auto it = keys.rbegin(); it != keys.rend(); ++it)
                    if (it->is_string()) {
                        auto key = it->get<S>();
                        recover(key, id);
                        if (!owners.contains(key) && next.entries.contains(id))
                            owners[key] = id;
                    }
            if (next.entries.contains(id)) {
                auto &item = next.entries.at(id);
                item.favorite = flag(j, "favorite");
                item.mask = item.favorite ? int(val(j, "mask") & 3) : 0;
            }
        }
        next.shuffle[0] = flag(cfg, "randomCodex");
        next.shuffle[1] = flag(cfg, "randomClaude");
    } else if (!location.empty()) {
        // v0.4.0 selected hashes and previously imported snapshots.
        error_code ec;
        auto base = location / L"Packs";
        for (fs::directory_iterator it(base, ec), end; !ec && it != end; it.increment(ec)) {
            S key = utf(it->path().filename().wstring());
            if (digestKey(key))
                recover(key, "");
        }
    }
    for (int i = 0; i < 2; i++) {
        active[i] = defaults[i];
        installed[i].clear();
        error[i].clear();
        auto key = selectedKeys[i];
        if (key.empty())
            continue;
        try {
            auto id = owners.at(key);
            auto &versions = next.entries.at(id).versions;
            auto v = find_if(versions.begin(), versions.end(), [&](auto &x) { return x.key == key; });
            if (v != versions.end() && v != versions.begin() && !field(cfg, "items").is_array())
                rotate(versions.begin(), v, v + 1);
            auto a = next.current(id);
            require(a->supports(i), "Incompatible role");
            active[i] = a;
            next.fixed[i] = id;
            installed[i] = versions.front().key;
        } catch (...) {
            error[i] = "Pack unavailable";
        }
    }
    library = move(next);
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
