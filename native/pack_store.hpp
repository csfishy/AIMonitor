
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
void restore(const fs::path &location = storage) {
    auto cfg = loadJson(location / L"PackSettings.json");
    for (int i = 0; i < 2; i++)
        try {
            active[i] = defaults[i];
            installed[i].clear();
            error[i].clear();
            auto key = str(cfg, i ? "claude" : "codex");
            if (key.empty())
                continue;
            safeName(key);
            require(key.find('/') == S::npos, "Invalid snapshot");
            if (i == 1 && key == installed[0] && active[0] && active[0]->supports(1)) {
                installed[i] = key;
                active[i] = active[0];
                continue;
            }
            auto files = collect(location / L"Packs" / wide(key));
            require(fingerprint(files) == key, "Stored pack integrity check failed");
            active[i] = decode(files, i);
            installed[i] = key;
        } catch (const exception &e) {
            error[i] = e.what();
        }
}
void selectPack(int who, shared_ptr<Art> next, const Files *files = nullptr, const fs::path &location = storage) {
    S key;
    if (!demo && (!testing || location != storage)) {
        if (files) {
            auto base = location / L"Packs";
            fs::create_directories(base);
            // Immutable snapshot: identical reimports can share a directory and textures.
            key = fingerprint(*files);
            auto dir = base / wide(key);
            if (fs::exists(dir)) {
                require(collect(dir) == *files,
                        "Stored copy differs. Restore the folder or remove the corrupted copy.");
                for (int i = 0; i < 2; i++)
                    if (installed[i] == key && active[i])
                        next = active[i];
            } else {
                auto temp = base / wide(key + "-" + to_string(GetCurrentProcessId()) + "-" + to_string(ms()));
                require(fs::create_directory(temp), "Snapshot directory");
                for (auto &[file, data] : *files) {
                    auto path = temp / wide(file);
                    fs::create_directories(path.parent_path());
                    require(saveFile(path, data), "Cannot save pack");
                }
                fs::rename(temp, dir);
            }
        }
        J cfg = {{"codex", who ? installed[0] : key}, {"claude", who ? key : installed[1]}};
        require(saveFile(location / L"PackSettings.json", cfg.dump()), "Cannot save settings");
    }
    installed[who] = key;
    active[who] = next;
    error[who].clear();
}
void preview(fs::path path) {
    auto files = collect(path);
    auto art = decode(files, -1);
    for (int i = 0; i < 2; i++)
        if (art->supports(i))
            active[i] = art;
}
} // namespace packs
void loadArt() {
    packs::loadDefaults();
}
