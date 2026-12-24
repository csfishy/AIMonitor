#pragma once
#include "pack_files.hpp"
namespace packs {
constexpr array<int, 3> appVersion{0, 10, 0};
const vector<S> cues = {"flight", "return",  "guidance", "helper",  "original", "desktop",   "machine",
                        "sweep",  "write",   "water",    "bake",    "carry",    "completed", "hop",
                        "sway",   "shuffle", "pickup1",  "pickup2", "pickup3",  "pickup4",   "pickup5"};
struct Lid {
    Sprite img;
    int x = 0, y = 0;
};
struct Frame {
    Sprite *image = nullptr, *closedImage = nullptr;
    BoxF src{}, upright{};
    P anchor{}, offset{}, pickup{};
    int end = 0;
    shared_ptr<array<Lid, 2>> lids;
    // Both the desktop and the review desk use these exact source pixels.
    void paintEyes(BoxF dst, bool closed) const {
        if (!closed || closedImage || !lids)
            return;
        float k = (dst.bottom - dst.top) / (src.bottom - src.top);
        for (auto &lid : *lids)
            if (lid.img.bitmap)
                lid.img.paint(box(dst.left + k * lid.x, dst.top + k * lid.y, k * 43, k * 43), box(0, 0, 43, 43));
    }
};
struct Emitter {
    S kind;
    P at;
    int interval, life, count;
    float radius;
    Color color;
};
struct Action {
    W english, chinese;
    vector<Emitter> emitters;
    vector<Frame> frames;
    vector<pair<int, S>> markers;
    int duration = 0, blinkPeriod = 0, blinkStart = 0, blinkLength = 0;
    bool loop = true;
    S effect, fallback;
    const Frame &at(LL elapsed) const {
        int phase = int(loop ? elapsed % duration : min<LL>(elapsed, duration - 1));
        for (auto &f : frames)
            if (phase < f.end)
                return f;
        return frames.back();
    }
};
struct Art {
    S id, name, role, ver, author, license;
    bool mirror = true, miniPose = false, blinkPose = false;
    int width = 512, height = 512;
    float scale = 1;
    P anchor{.5f, 1}, pickup{.5f, .25f};
    map<S, Sprite> textures;
    map<S, Action> actions;
    map<S, shared_ptr<S>> waves;
    map<S, S> sounds;
    vector<S> jobs, celebrations, reminders;
    map<S, shared_ptr<array<Lid, 2>>> masks;
    bool supports(int who) const { return role == "any" || role == (who ? "claude" : "codex"); }
    // Precompute the two small eyelid masks while the source pixels are resident.
    void eyelids(Frame &frame, const J &v, const J &m) {
        auto src = frame.src;
        auto &img = *frame.image;
        const auto &eyes = v.at("eyes");
        require(eyes.is_array() && eyes.size() == 2, "Expected two eyes");
        bool focused = v.value("focused", false);
        S key = v.at("file").get<S>() + ":" + to_string(int(src.left)) + ":" + to_string(int(src.top)) +
                eyes.dump() + to_string(focused);
        auto &pair = masks[key];
        if (pair) {
            frame.lids = pair;
            return;
        }
        require(masks.size() <= 256, "Too many eye masks");
        frame.lids = pair = make_shared<array<Lid, 2>>();
        for (int side = 0; side < 2; side++) {
            auto pos = point(eyes.at(side));
            int x = lround(pos.x * (src.right - src.left)), y = lround(pos.y * (src.bottom - src.top));
            if (x < 21 || y < 21 || x + 21 >= src.right - src.left || y + 21 >= src.bottom - src.top)
                continue;
            auto &lid = (*pair)[side];
            lid.x = x - 21;
            lid.y = y - 21;
            auto &b = lid.img;
            b.w = b.h = 43;
            b.pixels.resize(43 * 43);
            Sprite *donor = nullptr;
            int bx = 0, by = 0;
            if (m.contains("blinkPixels") && m.at("actions").contains("blink")) {
                auto &d = m.at("actions").at("blink").at("frames").at(0);
                donor = &textures.at(d.at("file").get<S>());
                auto area = crop(d.at("rect"), donor->w, donor->h);
                auto &coords = m.at("blinkPixels").at(side);
                bx = int(area.left) + number(coords.at(0), 21, int(area.right - area.left) - 22);
                by = int(area.top) + number(coords.at(1), 21, int(area.bottom - area.top) - 22);
            }
            auto get = [&](int dx, int dy) -> DWORD {
                if (donor)
                    return donor->pixels[(by + dy) * donor->w + bx + dx];
                return abs(dx) < 10 && abs(dy - 3 + dx * dx / 22) <= 1 ? 0xff362438 : 0xffdddddd;
            };
            for (int j = -21; j <= 21; j++)
                for (int i = -21; i <= 21; i++) {
                    double edge = clamp((1 - i * i / 256. - j * j / 361.) * 6, 0., 1.);
                    if (focused)
                        edge *= clamp(j + 12 - (side ? -.65 : .55) * i, 0., 1.);
                    auto green = [](DWORD p) { return int((p >> 8) & 255); };
                    DWORD lash = get(i, j);
                    double amount =
                        abs(j) <= 9
                            ? clamp(((green(get(i, -12)) + green(get(i, 12))) * .5 - green(lash) - 12) / 92., 0.,
                                    1.)
                            : 0;
                    int offset = ((int)src.top + y + clamp(j, -4, 7)) * img.w + (int)src.left + x;
                    double f = clamp((i + 18) / 36., 0., 1.);
                    DWORD pix = DWORD(round(255 * (amount + (1 - amount) * edge))) << 24;
                    for (int c = 0; c < 24; c += 8) {
                        double v = ((img.pixels[offset - 18] >> c) & 255) * (1 - f) +
                                   ((img.pixels[offset + 18] >> c) & 255) * f;
                        pix |= DWORD(round(((lash >> c) & 255) * amount + v * edge * (1 - amount))) << c;
                    }
                    b.pixels[(j + 21) * 43 + i + 21] = pix;
                }
            b.upload();
        }
    }
    void init(const J &m, Files *files = nullptr, int builtin = -1) {
        id = m.at("id").get<S>();
        name = m.at("name").get<S>();
        role = m.value("role", "any");
        ver = m.at("version").get<S>();
        version(ver);
        author = m.value("author", "");
        license = m.value("license", "");
        safeName(id);
        miniPose = m.value("useMiniPose", true);
        blinkPose = m.value("useBlinkPose", false);
        require(id.find('/') == S::npos && (!files || !lower(wide(id)).starts_with(L"builtin.")) &&
                    name.size() <= 128 && !name.empty() && (supports(0) || supports(1)),
                "Invalid ID, name or role");
        require(author.size() <= 256 && license.size() <= 256, "Metadata too long");
        require(version(m.value("minAppVersion", "0.0.0")) <= appVersion,
                "Requires a newer AIMonitor");
        if (m.contains("canvas")) {
            auto &c = m.at("canvas");
            width = number(c.at("width"), 1, 4096);
            height = number(c.at("height"), 1, 4096);
            if (c.contains("anchor"))
                anchor = point(c.at("anchor"));
            if (c.contains("scale"))
                scale = real(c.at("scale"), .25f, 1.5f);
            mirror = c.value("mirror", true);
        }
        if (m.contains("anchors") && m.at("anchors").contains("pickup"))
            pickup = point(m.at("anchors").at("pickup"));
        if (files) {
            for (auto &[file, s] : *files) {
                if (file.ends_with(".png") && file.starts_with("sprites/")) {
                    auto &tex = textures[file];
                    tex.loadBytes({(BYTE *)s.data(), DWORD(s.size())});
                    require(
                        any_of(tex.pixels.begin(), tex.pixels.end(), [](DWORD c) { return (c >> 24) > 0; }) &&
                            any_of(tex.pixels.begin(), tex.pixels.end(), [](DWORD c) { return (c >> 24) < 255; }),
                        "Expected a visible transparent sprite");
                    require(tex.w == _byteswap_ulong(u32(s, 16)) && tex.h == _byteswap_ulong(u32(s, 20)),
                            "PNG dimensions");
                }
                if (file.ends_with(".wav"))
                    waves[file] = make_shared<S>(s);
            }
        } else {
            for (int i = 0; i < 3; i++)
                textures["sprites/" + name + array<S, 3>{"", "Work", "Hobbies"}[i] + ".png"].load(101 + 2 * i +
                                                                                                  builtin);
            textures["sprites/Carried.png"].load(107, 18);
        }
        if (m.contains("sounds")) {
            sounds = m.at("sounds").get<map<S, S>>();
            for (auto &[cue, path] : sounds)
                require(path == "mute" || waves.contains(path), "Unknown sound: " + path);
        }
        const auto &table = m.at("actions");
        require(table.is_object() && table.contains("idle") && table.size() <= 128,
                "Missing idle or too many actions");
        int count = 0;
        for (auto &[key, v] : table.items()) {
            require(v.is_object() && !key.empty() && key.size() <= 80, "Invalid action");
            auto &a = actions[key];
            a.loop = v.value("loop", true);
            a.fallback = v.value("fallback", "");
            if (v.contains("displayName")) {
                auto &names = v.at("displayName");
                a.english = clean(wide(str(names, "en")), 64);
                a.chinese = clean(wide(str(names, "zh-TW")), 64);
            }
            if (v.contains("particles") && v.at("particles").is_array()) {
                for (auto &e : v.at("particles")) {
                    require(a.emitters.size() < 8 && e.is_object(), "Particle limit");
                    auto type = str(e, "type"), key = str(e, "anchor");
                    require(type == "waterDrop" || type == "star" || type == "heart" || type == "steam" ||
                                type == "dust",
                            "Particle type");
                    auto &local = field(v, "anchors");
                    auto &anchors = local.contains(key) ? local : field(m, "anchors");
                    if (!anchors.contains(key))
                        continue;
                    int every = e.contains("intervalMs") ? number(e.at("intervalMs"), 50, 60000) : 300;
                    int life = e.contains("lifetimeMs") ? number(e.at("lifetimeMs"), 50, 5000) : 600;
                    int count = e.contains("count") ? number(e.at("count"), 1, 16) : 4;
                    float radius = e.contains("size")    ? real(e.at("size"), .5f, 16)
                                   : type == "waterDrop" ? 2.f
                                                         : 5.f;
                    Color color = type == "waterDrop" ? 0xadfaff
                                  : type == "heart"   ? 0xff86a8
                                  : type == "star"    ? 0xffdf7a
                                                      : 0xfffbe0;
                    if (e.contains("color"))
                        color = Color(number(e.at("color"), 0, 16777215));
                    a.emitters.push_back({type, point(anchors.at(key)), every, life, count, radius, color});
                }
            } else
                a.effect = v.value("particles", "");
            if (v.contains("markers"))
                require(v.at("markers").is_array(), "Expected marker array");
            if (v.contains("blink")) {
                auto &b = v.at("blink");
                a.blinkPeriod = number(b.at(0), 100, 60000);
                a.blinkStart = number(b.at(1), 0, a.blinkPeriod - 1);
                a.blinkLength = number(b.at(2), 1, a.blinkPeriod - a.blinkStart);
            }
            if (v.contains("frames")) {
                require(v.at("frames").is_array(), "Invalid frames");
                for (auto &spec : v.at("frames")) {
                    require(++count <= 1024 && spec.is_object(), "Invalid frame or frame budget exceeded");
                    Frame f;
                    auto file = spec.at("file").get<S>();
                    require(textures.contains(file), "Missing sprite: " + file);
                    auto &img = textures.at(file);
                    f.image = &img;
                    if (spec.contains("closedFile")) {
                        f.closedImage = &textures.at(spec.at("closedFile").get<S>());
                        require(f.closedImage->w == img.w && f.closedImage->h == img.h,
                                "Closed sprite size mismatch");
                    }
                    f.src = spec.contains("rect") ? crop(spec.at("rect"), img.w, img.h)
                                                  : box(0, 0, float(img.w), float(img.h));
                    auto src = f.src;
                    if (spec.contains("upright"))
                        f.upright = crop(spec.at("upright"), int(src.right - src.left), int(src.bottom - src.top));
                    f.anchor = spec.contains("anchor") ? point(spec.at("anchor")) : anchor;
                    f.pickup = spec.contains("pickup") ? point(spec.at("pickup")) : pickup;
                    if (spec.contains("offset"))
                        f.offset = point(spec.at("offset"), 4096);
                    else if (v.contains("offset"))
                        f.offset = point(v.at("offset"), 4096);
                    if (spec.contains("eyes"))
                        eyelids(f, spec, m);
                    else if (v.contains("eyes")) {
                        J data = spec;
                        data["eyes"] = v.at("eyes");
                        eyelids(f, data, m);
                    }
                    f.end = a.duration += number(spec.contains("durationMs")     ? spec.at("durationMs")
                                                 : v.contains("frameDurationMs") ? v.at("frameDurationMs")
                                                                                 : J(1000),
                                                 1, 60000);
                    a.frames.push_back(move(f));
                }
            }
            require(a.duration || (!a.fallback.empty() && key != "idle"), "No frames: " + key);
            if (a.duration && key.starts_with("work.") && !v.contains("markers") && !v.contains("sound")) {
                auto cue = key.substr(5);
                if (sounds.contains(cue))
                    a.markers.emplace_back(0, cue);
                else if (find(cues.begin() + Original, cues.begin() + Carry, cue) != cues.begin() + Carry)
                    a.markers.emplace_back(0, "builtin." + cue);
            }
            auto add = [&](int at, S cue) {
                // Allow unqualified built-in names only when no pack sound shadows them.
                if (!sounds.contains(cue) && find(cues.begin(), cues.end(), cue) != cues.end())
                    cue = "builtin." + cue;
                require(a.duration && a.markers.size() < 64 &&
                            (cue == "mute" || sounds.contains(cue) ||
                             (cue.starts_with("builtin.") &&
                              find(cues.begin(), cues.end(), cue.substr(8)) != cues.end())),
                        "Invalid sound cue: " + cue);
                a.markers.emplace_back(at, cue);
            };
            if (v.contains("sound"))
                add(0, v.at("sound").get<S>());
            if (v.contains("markers"))
                for (auto &mark : v.at("markers"))
                    add(number(mark.at("atMs"), 0, a.duration - 1), mark.at("sound").get<S>());
            sort(a.markers.begin(), a.markers.end());
            if (a.duration && key.starts_with("work.") && key.size() > 5)
                jobs.push_back(key);
            if (a.duration && key.starts_with("party."))
                celebrations.push_back(key);
            if (a.duration && key.starts_with("reminder."))
                reminders.push_back(key);
        }
        for (auto &[key, a] : actions) {
            if (a.fallback.empty())
                continue;
            set<S> seen;
            for (S k = key; !k.empty();) {
                require(seen.insert(k).second && seen.size() < 20, "Fallback cycle or depth: " + key);
                if (actions.contains(k))
                    k = actions.at(k).fallback;
                else
                    k = alternative(k);
            }
        }
        if (jobs.empty())
            jobs.push_back("work.original");
        if (!deferTextures)
            for (auto &[file, img] : textures)
                vector<DWORD>().swap(img.pixels);
    }
    void uploadPending() {
        for (auto &[file, img] : textures)
            if (!img.bitmap) {
                img.upload();
                vector<DWORD>().swap(img.pixels);
            }
        for (auto &[key, pair] : masks)
            for (auto &lid : *pair)
                if (lid.img.w && !lid.img.bitmap)
                    lid.img.upload();
    }
    S variant(const vector<S> &choices, const S &preferred) const {
        if (choices.empty() || actions.contains(preferred))
            return preferred;
        return choices[rnd(int(choices.size()))];
    }
    static S alternative(const S &key) {
        if (key.starts_with("work."))
            return "typing";
        if (key.starts_with("party."))
            return "success";
        if (key == "success" || key == "stretch" || key.starts_with("meeting.") || key.starts_with("reminder."))
            return "wave";
        if (key == "wait" || key == "fail" || key == "abort")
            return "worried";
        if (key == "worried")
            return "blink";
        return "idle";
    }
    const Action &resolve(S key) const {
        for (int i = 0; i < 24; i++) {
            auto it = actions.find(key);
            if (it == actions.end())
                key = alternative(key);
            else if (it->second.duration)
                return it->second;
            else
                key = it->second.fallback;
        }
        return actions.at("idle");
    }
    void cue(int index, S overrideName = {}) const {
        S key = overrideName.empty() ? cues.at(index) : overrideName;
        if (key == "mute")
            return;
        if (key.starts_with("builtin.")) {
            int i = int(find(cues.begin(), cues.end(), key.substr(8)) - cues.begin());
            if (i < SoundCount)
                audio.play(index, nullptr, i);
            return;
        }
        if (overrideName.empty() && index >= Pickup1 && !sounds.contains(key) && sounds.contains("pickup"))
            key = "pickup";
        auto it = sounds.find(key);
        if (it == sounds.end())
            audio.play(index);
        else if (it->second != "mute")
            audio.play(index, waves.at(it->second));
    }
    void paint(S key, LL elapsed, float x, float bottom, float size, bool left, bool closed, float angle = 0,
               bool held = false) const {
        if (size < 1)
            return;
        auto &a = resolve(key);
        bool blinking = a.blinkPeriod && elapsed % a.blinkPeriod >= a.blinkStart &&
                        elapsed % a.blinkPeriod < a.blinkStart + a.blinkLength;
        auto &normal = a.at(elapsed);
        const Frame &f = (blinking || (blinkPose && closed && !held && !normal.lids)) && actions.contains("blink")
                             ? resolve("blink").at(elapsed)
                             : normal;
        auto src = f.src;
        size *= scale;
        float k = size / (src.bottom - src.top), w = (src.right - src.left) * k;
        if (w > size * 1.6f) {
            w = size * 1.6f;
            k = w / (src.right - src.left);
            size = k * (src.bottom - src.top);
        }
        left = left && mirror;
        P pivot = held ? f.pickup : f.anchor;
        float l = x - w * pivot.x + f.offset.x * w / width,
              y = bottom - size * pivot.y + f.offset.y * size / height;
        Transform t(Mat::Scale(left ? -1.f : 1.f, 1, {x, bottom}) * Mat::Rotation(angle, {x, bottom - 40}));
        auto image = closed && f.closedImage ? f.closedImage : f.image;
        image->paint(box(l, y, w, size), src);
        if (left && f.upright.right > 0) {
            auto area = f.upright;
            auto dst = box(l + k * area.left, y + k * area.top, k * (area.right - area.left),
                           k * (area.bottom - area.top));
            Transform flip(Mat::Scale(-1, 1, {(dst.left + dst.right) / 2, dst.top}));
            image->paint(dst, box(src.left + area.left, src.top + area.top, area.right - area.left,
                                  area.bottom - area.top));
        }
        f.paintEyes(box(l, y, w, size), closed);
        // Coordinates are relative to the same clipped frame as the sprite.
        for (auto &e : a.emitters) {
            float cx = l + e.at.x * w, cy = y + e.at.y * size;
            LL clock = a.loop ? elapsed : min<LL>(elapsed, a.duration + e.life);
            for (int j = 0; j < e.count; j++) {
                LL age = clock % e.interval + j * e.interval;
                if (age > clock || age >= e.life || (!a.loop && clock - age >= a.duration))
                    continue;
                float f = age / float(e.life), k = size / 128.f, alpha = sinf(float(pi * f));
                float dx = sin(f * 5 + j) * 6 * k, dy = (e.kind == "waterDrop" ? 24 * f * f : -30 * f) * k;
                float r = e.radius * k * alpha;
                if (e.kind == "star")
                    star(cx + dx, cy + dy, r, e.color);
                else if (e.kind == "heart")
                    heart(cx + dx, cy + dy, r, e.color);
                else
                    dot(cx + dx, cy + dy, r, e.color, alpha, e.kind == "waterDrop" ? 1.5f * r : r);
            }
        }
    }
    void job(int index, LL elapsed, float x, float y, float size, bool left, bool closed,
             bool mini = false) const {
        auto &key = jobs.at(index);
        auto &a = resolve(key);
        auto &effect = a.effect;
        float time = elapsed * .001f, breath = 1 + sinf(time * 3.6f), angle = 0, off = 0;
        int phase = int(elapsed % a.duration);
        if (effect == "sweep") {
            angle = cosf((phase / float(a.duration)) * 6.283f) * 2.4f;
            if (!mini)
                off = 5 * sinf(time * 1.7f);
        }
        paint(mini && actions.contains("mini") && miniPose ? "mini" : key, elapsed, x + (left ? -off : off),
              y - breath * size / 180, size, left, closed, angle);
        if (mini)
            return;
        bool drops = a.at(elapsed).src.left != a.frames.front().src.left;
        if (effect.empty())
            return;
        int b = phase;
        Transform m(Mat::Scale((left ? -size : size) / 128, size / 128) * Mat::Translation(x, y));
        if (effect == "desktop" && phase < 1640) {
            float p = phase % 320 / 320.f;
            star(48 + 10 * p, -58 - 13 * p, 4 * sinf(p * 3.1416f));
        }
        if (effect == "write" && b >= 1760)
            star(49, -33 - (b - 1760) * .035f, 6 * sinf((b - 1760) * .0049f));
        for (int i = 0; i < 3; i++) {
            float p = fmodf(time + i * .23f, 1);
            if (effect == "machine") {
                float u = 6.28f * (time / 1.04f + i / 3.f);
                dot(43 + 8 * cosf(u), -25 + 8 * sinf(u), 1.4f, 0xfff3be);
                dot(45 + 6 * sinf(u), -48 - 36 * p, 4 + 7 * p, 0xffffff, .6f * sinf(p * 3.14f));
            }
            if (effect == "sweep")
                dot(41 + 38 * p + off, -9 - (14 + 4 * i) * p, 4 + 9 * p, 0xfffbe0, .6f * sinf(p * 3.14f));
            if (effect == "water" && drops) {
                float drop = fmodf(time * 2.7f + i / 3.f, 1);
                dot(31 + 10 * drop, -33 + 11 * drop * drop, 1.3f, 0xadfaff, 1, 1.7f);
            }
            if (effect == "bake")
                dot(20 + p * 37, -26 - 19 * sinf(p * 3.14f), 3 * sinf(p * 3.14f), 0xffebcb);
        }
    }
};
struct Playback {
    const Action *last = nullptr;
    LL previous = -1;
    void tick(const Art &art, const Action &a, LL t, int priority = Original) {
        LL since = last == &a && previous <= t ? previous : -1;
        last = &a;
        previous = t;
        LL latest = -1;
        const S *sound = nullptr;
        for (auto &[offset, key] : a.markers) {
            if (t < offset)
                continue;
            LL when = a.loop ? t - (t - offset) % a.duration : offset;
            if (when > since && when > latest) {
                latest = when;
                sound = &key;
            }
        }
        if (sound)
            art.cue(priority, *sound);
    }
};
} // namespace packs
using packs::Art;
