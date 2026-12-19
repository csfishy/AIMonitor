#pragma once
namespace creator {
using namespace packs;
const vector<S> keys = {"idle",         "typing",     "tap",        "blink",      "mini",          "carry",
                        "paper",        "wave",       "carried",    "landing",    "guidance",      "wait",
                        "fail",         "abort",      "success",    "worried",    "work.original", "work.desktop",
                        "work.machine", "work.sweep", "work.write", "work.water", "work.bake",     "party.0",
                        "party.1",      "party.2",    "party.3",    "reminder.0", "reminder.1",    "reminder.2",
                        "meeting.0",    "meeting.1",  "meeting.2",  "meeting.3",  "meeting.4",     "meeting.5",
                        "meeting.6"};
J catalog() {
    J items = J::array();
    for (auto &k : keys)
        items.push_back(
            {{"id", k}, {"required", k == "idle"}, {"fallback", k == "idle" ? "" : Art::alternative(k)}});
    return {{"schemaVersion", 1},
            {"actions", items},
            {"sounds", cues},
            {"variants", {"work.*", "party.*", "reminder.*"}}};
}
fs::path saveDestination(HWND owner, bool kit, const W &suggestion) {
    wchar_t path[32768]{};
    wcscpy_s(path, suggestion.c_str());
    OPENFILENAMEW o{sizeof(o)};
    o.hwndOwner = owner;
    o.lpstrFile = path;
    o.nMaxFile = 32768;
    o.lpstrFilter = kit ? L"ZIP\0*.zip\0" : L"PNG\0*.png\0";
    o.lpstrDefExt = kit ? L"zip" : L"png";
    o.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT;
    if (!GetSaveFileNameW(&o))
        return {};
    require(lower(fs::path(path).extension().wstring()) == (kit ? L".zip" : L".png"), "Check filename extension.");
    return path;
}
struct Project {
    Files data;
    shared_ptr<Art> art;
    J report = {{"valid", false},
                {"warnings", J::array()},
                {"errors", J::array()},
                {"fallback", J::object()},
                {"missing", J::array()}};
    vector<S> all = keys;
    // Both the CLI and the details view render from the resolved in-memory edition.
    void useArt(shared_ptr<Art> selected) {
        art = move(selected);
        for (auto &[k, v] : art->actions)
            if (find(all.begin(), all.end(), k) == all.end())
                all.push_back(k);
        for (auto &k : all) {
            auto &pose = art->resolve(k);
            for (auto &[target, v] : art->actions)
                if (&v == &pose && target != k) {
                    report["fallback"][k] = target;
                    report["missing"].push_back(k);
                    report["warnings"].push_back(
                        {{"file", "manifest.json"},
                         {"field", "actions." + k},
                         {"action", k},
                         {"resolved", target},
                         {"suggestion", "Add frames for " + k + " or keep the fallback."}});
                }
        }
    }
    void load(fs::path path) {
        S file = "manifest.json", key, fieldName = "schemaVersion",
          hint = "Check the pack root, JSON syntax and schemaVersion 1.";
        try {
            data = collect(path);
            auto m = manifest(data.at(file));
            for (S name : {"id", "name", "version", "minAppVersion", "role"}) {
                fieldName = name;
                hint = "Check the metadata against manifest-v1.schema.json.";
                if (name == "version" || name == "minAppVersion")
                    version(m.value(name, name == "version" ? "" : "0.0.0"));
                else if (name == "role")
                    require(set<S>{"any", "codex", "claude"}.contains(m.value(name, "any")), "Invalid role");
                else
                    require(!str(m, name.c_str()).empty(), "Missing " + name);
            }
            fieldName = "actions.idle.frames";
            hint = "Add an idle action with a transparent PNG.";
            auto &table = m.at("actions");
            require(table.contains("idle"), "Missing idle");
            require(table.size() <= 128, "Too many actions");
            for (auto &[k, v] : table.items()) {
                key = k;
                fieldName = "actions." + key;
                hint = "Check the action, timing, anchors and fallback.";
                if (v.contains("frameDurationMs")) {
                    fieldName += ".frameDurationMs";
                    hint = "Use 1 to 60000 ms per frame.";
                    number(v.at("frameDurationMs"), 1, 60000);
                }
                if (v.contains("particles") && v.at("particles").is_array()) {
                    fieldName = "actions." + key + ".particles";
                    require(v.at("particles").size() <= 8, "Particle limit");
                }
                int index = 0;
                for (auto &frame : field(v, "frames")) {
                    auto base = "actions." + key + ".frames[" + to_string(index++) + "].";
                    fieldName = base + "file";
                    file = str(frame, "file");
                    hint = "Provide a matching sprite PNG in sprites/.";
                    require(data.contains(file), "Missing sprite: " + file);
                    auto &img = data.at(file);
                    if (frame.contains("rect")) {
                        fieldName = base + "rect";
                        hint = "Keep [x,y,width,height] inside the PNG.";
                        crop(frame.at("rect"), _byteswap_ulong(u32(img, 16)), _byteswap_ulong(u32(img, 20)));
                    }
                    file = "manifest.json";
                    fieldName = base + "durationMs";
                    hint = "Use an integer between 1 and 60000 ms.";
                    if (frame.contains("durationMs"))
                        number(frame.at("durationMs"), 1, 60000);
                }
                if (field(v, "particles").is_array())
                    for (auto &e : v.at("particles")) {
                        auto anchor = str(e, "anchor");
                        if (!field(v, "anchors").contains(anchor) && !field(m, "anchors").contains(anchor))
                            report["warnings"].push_back(
                                {{"file", "manifest.json"},
                                 {"field", "actions." + k + ".particles"},
                                 {"action", k},
                                 {"suggestion", "Define anchor " + anchor + " to enable this emitter."}});
                    }
            }
            key.clear();
            file = "manifest.json";
            fieldName = "actions";
            hint = "Check the action definitions, asset formats, fallback chains and minimum app version.";
            useArt(decode(data, -1));
            for (S f : {"character/reference.png", "character/identity.json", "preview.png", "LICENSE"})
                if (!data.contains(f))
                    report["warnings"].push_back(
                        {{"file", f},
                         {"suggestion", f.starts_with("character/") ? "Optional reference for future artwork."
                                                                    : "Add before public submission."}});
            report["id"] = art->id;
            report["version"] = art->ver;
            report["jobs"] = art->jobs;
            report["valid"] = true;
        } catch (const exception &e) {
            if (string_view(e.what()).starts_with("PNG pixel budget")) {
                file = utf(path.filename().wstring());
                fieldName = "png.totalPixels";
                hint = "Sum width x height for all PNGs including references. Reduce dimensions or remove unused "
                       "images.";
            }
            report["error"] = e.what();
            report["errors"].push_back({{"file", file},
                                        {"field", fieldName},
                                        {"action", key},
                                        {"message", e.what()},
                                        {"suggestion", hint}});
            throw;
        }
    }
    S sheet(bool full) {
        Surface canvas;
        auto list = full ? all : vector<S>{"idle", art->jobs.front(), "carried", "success", "wave"};
        int w = full ? 200 : 150, h = full ? 191 : 150;
        canvas.begin(w * 5, int((list.size() + 4) / 5) * h);
        if (full)
            rect(0, 0, float(w * 5), float(int((list.size() + 4) / 5) * h), 0, 0x10242f);
        for (int i = 0; i < int(list.size()); ++i) {
            auto &k = list[i];
            float x = float((i % 5) * w), y = float((i / 5) * h);
            Clip clip(box(x, y, float(w), float(h)));
            auto &a = art->resolve(k);
            art->paint(k, full ? a.duration / 2 : 0, x + w / 2.f, y + 143, 133, !full && i == 4, false);
            if (full) {
                label(wide(k), x + 3, y + 144, w - 6.f, 22, 0xffffff, 14, true, 1);
                bool used = report["fallback"].contains(k);
                label(used ? L"→ " + wide(str(report["fallback"], k.c_str()))
                           : to_wstring(a.frames.size()) + (a.frames.size() == 1 ? L" frame" : L" frames"),
                      x + 3, y + 166, w - 6.f, 20, used ? 0xffc57a : 0x72ead7, 12, false, 1);
            }
        }
        canvas.finish();
        return canvas.png();
    }
};
void initPack(fs::path source, fs::path dir) {
    require(!dir.empty() && !fs::exists(dir), "Choose a new folder.");
    auto png = bytes(source, 16 * MiB);
    require(png.starts_with("\x89PNG\r\n\x1a\n"), "Expected PNG");
    S id = "local.pet-" + updates::hash(png).substr(7, 12);
    J m = J::parse(
        R"({"schemaVersion":1,"version":"1.0.0","role":"any","actions":{"idle":{"frames":[{"file":"sprites/idle.png"}]}}})");
    m["id"] = id;
    m["name"] = clean(wide(utf(source.stem().wstring()))).empty() ? "Pet" : utf(source.stem().wstring());
    Files files = {{"manifest.json", m.dump(2)}, {"sprites/idle.png", png}};
    decode(files, -1);
    require(fs::create_directory(dir), "Cannot create folder");
    fs::create_directory(dir / L"sprites");
    for (auto &[name, value] : files)
        require(saveFile(dir / wide(name), value), "Cannot write project");
}
bool inside(fs::path root, fs::path path) {
    auto base = fs::canonical(root);
    for (auto dir = fs::weakly_canonical(fs::absolute(path));; dir = dir.parent_path()) {
        if (fs::exists(dir) && fs::equivalent(dir, base))
            return true;
        if (dir == dir.parent_path())
            break;
    }
    return false;
}
int cli(W op, fs::path source, fs::path out) {
    Project p;
    auto emit = [&](J j, fs::path dest) {
        auto json = j.dump(2, 32, false, J::error_handler_t::replace) + "\n";
        auto h = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD n = 0;
        if (h && h != INVALID_HANDLE_VALUE)
            WriteFile(h, json.data(), DWORD(json.size()), &n, nullptr);
        return saveFile(dest, json);
    };
    try {
        if (op == L"--list-actions")
            return emit(catalog(), L"actions.json") ? 0 : 2;
        if (op != L"--init-pack" &&
            (fs::is_directory(source) || lower(source.filename().wstring()) == L"manifest.json")) {
            auto root = fs::is_directory(source) ? source : fs::absolute(source).parent_path();
            if (inside(root, fs::current_path()))
                return 2;
            require(out.empty() || !inside(root, out), "Save outside the project.");
        }
        if (op == L"--init-pack") {
            initPack(source, out);
            source = out;
        }
        p.load(source);
        if (op == L"--pack") {
            require(lower(out.extension().wstring()) == L".aimon-pet" && !fs::exists(out),
                    "Choose a new .aimon-pet path.");
            require(saveFile(out, packs::zip(p.data)), "Cannot write pack");
        }
        if (op == L"--contact-sheet" || op == L"--validate-pack") {
            bool full = op == L"--contact-sheet";
            require(saveFile(full ? L"contact-sheet.png" : L"pack-preview.png", p.sheet(full)), "Cannot save PNG");
        }
    } catch (const exception &e) {
        p.report["valid"] = false;
        p.report["error"] = e.what();
        if (p.report["errors"].empty())
            p.report["errors"].push_back(
                {{"message", e.what()}, {"suggestion", "Check source, output path and write permissions."}});
    }
    return emit(p.report, L"pack-report.json") ? (p.report["valid"].get<bool>() ? 0 : 1) : 2;
}
} // namespace creator
