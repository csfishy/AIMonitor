#pragma once
#include "gallery_catalog.hpp"

// Local exhibition only. No network fallback and no real community listings.
// The gallery passes these bytes through the same validation as any download.
namespace gallery::communityDemo {
struct Mascot {
    S slug, name, en, zh, role;
    Color fur, shade, edge, ribbon, accent;
    int pitch;
};

// A soft, shaded volume with a rim readable on dark and light desktops.
void puff(float x, float y, float rx, float ry, Color top, Color base, Color edge, float degrees = 0) {
    Transform tilt(Mat::Rotation(degrees, {x, y}));
    auto fill = tokenbar::gradient({x - rx * .3f, y - ry}, {x + rx * .3f, y + ry},
                                   {{0, ColorF(0xfff9eb)}, {.32f, ColorF(top)}, {.91f, ColorF(base)},
                                    {1, ColorF(top)}});
    auto area = Ellipse({x, y}, rx, ry);
    rt->FillEllipse(area, fill.Get());
    rt->DrawEllipse(area, brush(edge), 2.8f);
}

constexpr int cell = 256, columns = 4;
void pose(const Mascot &m, int frame, bool closed) {
    bool bunny = m.slug == "momo", penguin = m.slug == "sora";
    bool work = frame / 2 == 1, held = frame / 2 == 2, cheer = frame / 2 == 3;
    int step = frame % 2;
    float lift = (held ? 0.f : step * (cheer ? 9.f : 3.f));
    float head = 122 - lift + (work ? 4 : 0);
    auto plush = [&](float x, float y, float rx, float ry, float angle = 0) {
        puff(x, y, rx, ry, m.fur, m.shade, m.edge, angle);
    };
    constexpr Color cocoa = 0x42283b, cream = 0xfff5e4;
    if (!held)
        dot(128, 236, 67, 0x322043, .19f, 8);
    plush(128, 188 - lift, 58, 51);
    dot(128, 203 - lift, 42, cream, 1, 31);
    for (int i : {-1, 1}) {
        float kick = held ? i * (step ? 6.f : -6.f) : 0.f;
        puff(128 + i * 37.f, 225 - lift + kick, 20, 14, penguin ? 0xffd675 : m.fur,
             penguin ? 0xff9352 : m.shade, m.edge, i * 12.f + kick);
        if (bunny)
            dot(128 + i * 37.f, 227 - lift + kick, 8, 0xff92a6, .8f, 5);
    }
    // Knotted scarf and a tiny enamel star.
    rect(77, 166 - lift, 102, 27, 14, m.ribbon, 1, m.edge, 2.8f);
    puff(169, 197 - lift, 11, 22, m.accent, m.ribbon, m.edge, -25);
    for (int i : {-1, 1}) {
        float tilt = i * (15.f + step * 5);
        if (bunny) {
            plush(128 + 43.f * i, head - 63, 23, 43, tilt);
            Transform turn(Mat::Rotation(tilt, {128 + i * 43.f, head - 63}));
            dot(128 + i * 43.f, head - 65, 12, 0xff96aa, .85f, 31);
        } else if (!penguin) {
            plush(128 + 61.f * i, head - 44, 29, 29);
            dot(128 + 61.f * i, head - 44, 17, 0xc86a43);
            dot(128 + 61.f * i, head - 41, 14, 0xffae86);
        }
    }
    plush(128, head, 87, 67);
    if (penguin) {
        // Cream heart-shaped facial disc and a small sailor's cap.
        for (int i : {-1, 1})
            dot(128 + i * 32.f, head + 11, 39, cream, 1, 43);
        dot(128, head + 28, 53, cream, 1, 31);
        Transform turn(Mat::Rotation(-14.f + step * 3, {99, head - 60}));
        puff(99, head - 68, 39, 19, cream, 0xb7dfff, m.edge);
        rect(66, head - 66, 66, 17, 8, m.ribbon, 1, m.edge, 2);
        star(99, head - 62, 10);
    } else if (bunny) {
        // Sakura blossom.
        for (int i = 0; i < 5; ++i) {
            float a = (float(pi) * .4f * i) + step * .14f;
            puff(187 + 12 * sinf(a), head - 48 - 12 * cosf(a), 9, 10, 0xff91ab, 0xef547e, 0xc04367);
        }
        dot(187, head - 48, 8, 0xffe484);
    } else {
        dot(128, head + 22, 29, cream, 1, 21);
        // A two-leaf sprout.
        puff(116, head - 74, 19, 9, 0xc1ef77, 0x6eba63, 0x50814f, 33 + step * 4.f);
        puff(140, head - 78, 21, 10, 0xc1ef77, 0x47ab7b, 0x50814f, -40 + step * 4.f);
    }
    for (int i : {-1, 1}) {
        float x = 128 + i * 36.f, y = head + 8;
        dot(x + i * 18, y + 16, 14, 0xff7c88, .53f, 8);
        dot(x + i * 15, y + 14, 3, 0xffebe0, .9f, 2);
        if (closed || (cheer && step && i == 1)) {
            float arc = cheer ? -4.f : 4.f;
            line(x - 10, y, x, y + arc, cocoa, 4);
            line(x, y + arc, x + 10, y, cocoa, 4);
            dot(x, y + arc, 2, cocoa);
        } else {
            dot(x, y, 10.5f, cocoa, 1, 14);
            dot(x, y + 7, 6, 0xc66b53, .82f, 4);
            dot(x - 3, y - 5, 4.4f, 0xffffff);
            dot(x + 4, y + 3, 2, 0xffefc4);
        }
    }
    if (penguin)
        puff(128, head + 18, 13, 8, 0xffdc61, 0xff9845, 0xbf6333);
    else {
        dot(128, head + 14, bunny ? 5.f : 9.f, cocoa, 1, bunny ? 4.f : 6.f);
        for (int i : {-1, 1}) {
            line(128, head + 17, 128 + i * 7.f, head + 24, cocoa, 3);
            line(128 + i * 7.f, head + 24, 128 + i * 12.f, head + 21, cocoa, 3);
        }
    }
    if (held)
        dot(128, head + 28, 6, 0xc74b64, 1, 7);
    star(155, 188 - lift, 10, 0xffdc6d);
    for (int i : {-1, 1}) {
        float x = 128 + i * (work ? 43.f : held || cheer ? 77.f : 48.f);
        float y = work ? 202 + i * (step ? 6.f : -6.f)
                       : held ? 182 + i * (step ? 10.f : -10.f)
                              : cheer ? 161 - lift : 201 - lift;
        plush(x, y, 17, 19, i * 22.f);
    }
    if (work) {
        rect(69, 203, 118, 39, 8, m.ribbon, 1, m.edge, 3);
        rect(60, 237, 136, 8, 4, m.accent, 1, m.edge, 2);
        star(128, 220, step ? 12.f : 9.f, 0xfffbe9);
        star(194, step ? 186.f : 193.f, 7, 0xffcc55);
    } else if (cheer) {
        star(26, 108 - lift, 12);
        star(229, 99 + lift, 10);
    } else if (!held)
        heart(128, 201 - lift, 16, 0xff597d);
}

// Brief two-note chime, 24 kHz mono PCM. Only played on explicit Listen.
S chime(int hz) {
    constexpr int samples = 9600;
    S pcm = "RIFF";
    auto append = [&](unsigned n, int bytes = 4) {
        for (int i = 0; i < bytes; ++i)
            pcm.push_back(char((n >> (8 * i)) & 255));
    };
    append(36 + samples * 2);
    pcm += "WAVEfmt ";
    append(16);
    append(65537);
    append(24000);
    append(48000);
    append(0x100002);
    pcm += "data";
    append(samples * 2);
    for (int i = 0; i < samples; ++i) {
        double value = 0;
        for (int j : {0, 1}) {
            double t = i / 24000. - j * .105;
            if (t > 0)
                value += sin(t * 2 * pi * hz * (1 + j * .5)) * exp(-15 * t) * min(1., t * 160);
        }
        append(unsigned(lround(value * 4900 * min(1., (samples - i) / 600.))), 2);
    }
    return pcm;
}

struct Exhibit {
    J listing;
    S preview, archive;
};
Exhibit makeExhibit(const Mascot &m) {
    Exhibit item;
    packs::Files files;
    S open = "sprites/open.png", shut = "sprites/closed.png", sound = "sounds/bell.wav";
    Surface atlas;
    for (bool closed : {false, true}) {
        atlas.begin(cell * columns, cell * 2);
        for (int i = 0; i < 8; ++i) {
            Transform shift(Mat::Translation(float(i % columns * cell), float(i / columns * cell)));
            pose(m, i, closed);
        }
        atlas.finish();
        files[closed ? shut : open] = atlas.png();
        if (!closed)
            item.preview = atlas.png({0, 0, cell, cell});
    }
    files[sound] = chime(m.pitch);
    J actions = J::object();
    auto add = [&](const S &key, int first, int duration, bool closed = false) {
        J frames = J::array();
        for (int i : {first, first + 1}) {
            auto area = J::array({i % columns * cell, i / columns * cell, cell, cell});
            frames.push_back(J{{"file", closed ? shut : open}, {"closedFile", shut}, {"rect", area},
                               {"durationMs", duration}});
        }
        actions[key] = {{"frames", move(frames)}};
    };
    add("idle", 0, 540);
    add("mini", 0, 430);
    add("work.desktop", 2, 185);
    add("carried", 4, 160);
    add("wave", 6, 240);
    add("guidance", 6, 360);
    add("success", 6, 290);
    add("sleep", 0, 890, true);
    actions["success"]["particles"] = J::array({J{{"anchor", "spark"}, {"type", "star"}}});
    J pack = {{"schemaVersion", 1}, {"id", "community." + m.slug}, {"name", m.name}, {"role", m.role},
              {"version", "1.0.0"}, {"minAppVersion", "0.7.0"}, {"author", "AIMonitor Demo"},
              {"license", "MIT"}, {"actions", move(actions)}, {"sounds", {{"completed", sound}}},
              {"anchors", {{"spark", {.8, .33}}, {"pickup", {.5, .23}}}},
              {"canvas", {{"width", cell}, {"height", cell}, {"anchor", {.5, .96}}}}};
    files["manifest.json"] = pack.dump();
    item.archive = packs::zip(files);
    J providers = m.role == "any" ? J::array({"codex", "claude"}) : J::array({m.role});
    item.listing = {{"id", pack["id"]}, {"name", m.name}, {"version", pack["version"]}, {"author", pack["author"]},
                    {"official", false}, {"approved", true}, {"license", pack["license"]}, {"builtin", false},
                    {"featured", m.slug == "momo"}, {"minAppVersion", pack["minAppVersion"]},
                    {"description", {{"en", m.en}, {"zh-TW", m.zh}}}, {"providers", providers},
                    {"actions", pack["actions"].size()}, {"sounds", pack["sounds"].size()},
                    {"size", item.archive.size()}, {"preview", "community/" + m.slug + "/preview.png"},
                    {"previewSha256", updates::hash(item.preview).substr(7)}, {"release", "community-" + m.slug + "-v1.0.0"},
                    {"file", m.slug + ".aimon-pet"}, {"sha256", updates::hash(item.archive).substr(7)}};
    return item;
}

inline const Mascot characters[] = {
            {"momo", "Momo", "A peach bunny with a cherry blossom. Watch her ears bob as she types.",
             "戴著櫻花的蜜桃兔，敲鍵盤時長耳朵也跟著輕輕晃動。", "any",
             0xffe5d9, 0xffadac, 0xb85269, 0xee7393, 0xffdb68, 660},
            {"sora", "Sora", "This little sailor brings a sea breeze to every coding session.",
             "戴著水手帽的小企鵝，陪你寫程式時也帶來一陣海風。", "codex",
             0x89d5f7, 0x5981dc, 0x38558c, 0x4163b8, 0x8df4e7, 784},
            {"kinako", "Kinako", "A honey bear with a tiny sprout. A wink and a stretch mark a job well done.",
             "頭上冒出嫩芽的小蜜熊，完工就伸伸懶腰，朝你眨眨眼。", "claude",
             0xffd271, 0xf49346, 0x9d502b, 0x329684, 0x98e99e, 523}
        };

// A small invitation on the empty Community page. This draws only the
// illustration. Full in-memory packs are built in the separate demo process.
void invitation(float cx, float bottom) {
    for (int i : {1, 2, 0}) {
        float size = i ? 112.f : 140.f;
        float offset = i == 1 ? -79.f : i == 2 ? 79.f : 0;
        Transform place(Mat::Scale(size / cell, size / cell) *
                        Mat::Translation(cx + offset - size / 2, bottom - size - (i ? 6.f : 0.f)));
        pose(characters[i], i ? 0 : 6, false);
    }
}

// First call must be on the UI thread outside a paint pass. Cache the
// generated bytes so preview, trial and installation share exactly one hash.
const auto &exhibits() {
    static const auto data = [] {
        vector<Exhibit> rows;
        for (auto &m : characters)
            rows.push_back(makeExhibit(m));
        return rows;
    }();
    return data;
}
S catalog() {
    J rows = J::array();
    for (auto &entry : exhibits())
        rows.push_back(entry.listing);
    return J{{"schemaVersion", 1}, {"catalogVersion", 1}, {"collection", "community"}, {"companions", move(rows)}}.dump();
}
const Exhibit &findEntry(const Item &item) {
    for (auto &entry : exhibits())
        if (item.community && entry.listing["id"] == item.id && entry.listing["sha256"] == item.sha256 &&
            entry.listing["previewSha256"] == item.previewSha256)
            return entry;
    throw runtime_error("Unknown demo companion");
}
S preview(const Item &item) { return findEntry(item).preview; }
S archive(const Item &item) { return findEntry(item).archive; }
} // namespace gallery::communityDemo
