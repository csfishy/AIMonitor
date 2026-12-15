#pragma once
enum Sound {
    Flight,
    Return,
    Guidance,
    HelperPop,
    Original,
    Desktop,
    Machine,
    Sweep,
    Write,
    Water,
    Bake,
    Carry,
    Completed,
    Hop,
    Sway,
    Shuffle,
    Pickup1, Pickup2, Pickup3, Pickup4, Pickup5,
    SoundCount
};
struct Audio {
    int priority = 0, nextPickup = Pickup1;
    int pickupCue() {
        int cue = nextPickup;
        nextPickup = cue == Pickup5 ? Pickup1 : cue + 1;
        return cue;
    }
    LL until = 0, workAt = 0;
    void stop() {
        if (priority)
            PlaySoundW(nullptr, nullptr, 0);
        priority = 0;
        until = workAt = 0;
    }
    void play(int cue) {
        if (!pref.sound || !pref.pets || testing)
            return;
        LL now = ms();
        bool pickup = cue >= Pickup1 && cue <= Pickup5;
        int p = cue == Completed ? 5 : (cue <= Guidance || pickup) ? 4 :
                cue == HelperPop ? 3 : cue >= Hop ? 2 : 1;
        if (p == 1 && now < workAt)
            return;
        // A quick drop can land before the 156 ms press sound has finished.
        if (!pickup && now < until && p <= priority && !(cue == Return && priority == 5 && until - now < 620))
            return;
        Resource r = res(201 + cue);
        PlaySoundW((LPCWSTR)r.data, nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
        priority = p;
        until = now + (r.size - 44) / 48;
        if (p == 1)
            workAt = now + 6500 + rnd(3000);
    }
    void work(int who, int job, LL t) {
        static int cycle[] = {400, 2100, 1040, 1300, 2400, 2900, 1020}, offset[] = {200, 0, 0, 70, 0, 950, 0};
        int phase = int(t % cycle[job]) - offset[job];
        if (phase >= 0 && phase < 120)
            play(who && job == 0 ? Write : Original + job);
    }
} audio;
void star(float x, float y, float r, Color c = 0xffdf7a, float a = 1) {
    poly({{x, y - r * 1.4f},
          {x + r * .28f, y - r * .28f},
          {x + r, y},
          {x + r * .28f, y + r * .28f},
          {x, y + r * 1.4f},
          {x - r * .28f, y + r * .28f},
          {x - r, y},
          {x - r * .28f, y - r * .28f}},
         c, a);
}
void heart(float x, float y, float r) {
    dot(x - r * .43f, y - r * .22f, r * .57f, 0xff86a8);
    dot(x + r * .43f, y - r * .22f, r * .57f, 0xff86a8);
    poly({{x - r * .95f, y}, {x + r * .95f, y}, {x, y + r}}, 0xff86a8);
    dot(x - r * .55f, y - r * .4f, r * .14f, 0xffffff);
}
void plane(float x, float y, float angle = 0) {
    Transform m(Mat::Rotation(angle, {x, y}));
    poly({{x - 16, y - 8}, {x + 17, y - 7}, {x - 1, y + 12}, {x - 5, y + 1}}, 0xfff6da);
    poly({{x - 5, y + 1}, {x + 17, y - 7}, {x - 6, y + 10}}, 0xffca88);
}
void mist(int who, float x, float y, float r, float t) {
    for (int i = 0; i < 10; i++) {
        float k = i * 2.4f + t * 1.8f * (i % 2 ? 1 : -1);
        float d = r * (.16f + .048f * i);
        dot(x + cosf(k) * d, y + sinf(k) * d * .8f, r * (.52f + .14f * sinf(i + t * 5)), who ? 0xffd29e : 0xa9fbe9,
            .35f);
    }
    for (int i = 0; i < 7; i++)
        star(x + cosf(2.4f * i + t) * r, y + sinf(2.4f * i + t) * r, 2 + abs(sinf(t * 5 + i)) * 2, 0xfffbe5);
}
enum Pose {
    Typing,
    Tap,
    Blink,
    Mini,
    Box,
    Paper,
    Success,
    Worried,
    Wave
};
Sprite carried;
struct Art {
    Sprite atlas[3];
    int who = 0;
    struct Lid {
        Sprite img;
        int x, y;
    };
    map<int, array<Lid, 2>> lids;
    BoxF tile(int frame) {
        int n = frame % 9, x = n % 3, y = n / 3;
        if (frame >= 9)
            return box(x * 418.f, y * 418.f, 418, 418);
        static const float cols[][4] = {{0, 411, 833, 1254}, {0, 404, 814, 1254}}, rows[] = {0, 410, 818, 1254};
        return {cols[who][x], rows[y], cols[who][x + 1], rows[y + 1]};
    }
    void pair(int frame, initializer_list<int> cloud, initializer_list<int> flame, bool focused = false) {
        auto coords = who ? flame : cloud;
        if (coords.size() != 4)
            return;
        auto src = tile(frame), donor = tile(Blink);
        auto &img = atlas[frame / 9];
        for (int side = 0; side < 2; side++) {
            Lid &lid = lids[frame][side];
            int x = coords.begin()[2 * side], y = coords.begin()[2 * side + 1];
            lid.x = x - 21;
            lid.y = y - 21;
            auto &b = lid.img;
            b.w = b.h = 43;
            b.pixels.resize(43 * 43);
            int bx = int(donor.left) + (who ? (side ? 288 : 213) : (side ? 271 : 203)),
                by = int(donor.top) + (who ? 262 : (side ? 275 : 280));
            auto get = [&](int dx, int dy) { return atlas[0].pixels[(by + dy) * 1254 + bx + dx]; };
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
                    int offset = ((int)src.top + y + clamp(j, -4, 7)) * 1254 + (int)src.left + x;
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
    void init(int id) {
        who = id;
        for (int i = 0; i < 3; i++)
            atlas[i].load(101 + 2 * i + who);
        pair(0, {203, 275, 265, 273}, {217, 262, 281, 266}, true);
        pair(1, {211, 274, 273, 272}, {207, 260, 271, 265}, true);
        pair(3, {236, 210, 285, 201}, {227, 191, 280, 178});
        pair(4, {282, 178, 334, 172}, {216, 175, 270, 166}, true);
        pair(5, {224, 242, 278, 237}, {230, 223, 290, 216});
        pair(6, {210, 216, 276, 211}, {218, 217, 291, 210});
        pair(8, {196, 229, 257, 214}, {199, 233, 266, 211});
        for (int f : {9, 10})
            pair(f, {209, 263, 268, 259}, {188, 248, 248, 248}, true);
        pair(12, {216, 233, 267, 224}, {172, 239, 230, 233}, true);
        pair(13, {212, 227, 265, 221}, {172, 239, 230, 233}, true);
        pair(15, {218, 230, 276, 222}, {190, 220, 253, 211});
        pair(18, {208, 242, 267, 249}, {209, 227, 272, 222});
        pair(19, {208, 242, 267, 249}, {203, 225, 267, 224});
        pair(21, {210, 260, 269, 256}, {210, 256, 272, 253}, true);
        pair(22, {210, 260, 269, 256}, {206, 256, 268, 254}, true);
        pair(23, {}, {204, 219, 269, 214});
        pair(24, {216, 232, 276, 230}, {204, 218, 271, 210});
        pair(26, {216, 232, 276, 230}, {200, 215, 267, 206});
        for (auto &img : atlas)
            vector<DWORD>().swap(img.pixels);
    }
    void paint(int frame, float x, float bottom, float size, bool left, bool closed, float angle = 0) {
        if (size < 1)
            return;
        auto src = tile(frame);
        float k = size / (src.bottom - src.top), width = (src.right - src.left) * k;
        Transform t(Mat::Scale(left ? -1.f : 1.f, 1, {x, bottom}) * Mat::Rotation(angle, {x, bottom - 40}));
        float l = x - width / 2, y = bottom - size;
        atlas[frame / 9].paint(box(l, y, width, size), src);
        if (left && frame == Success) {
            auto area = who ? box(218, 280, 72, 61) : box(210, 273, 73, 62);
            auto dst = box(l + k * area.left, y + k * area.top, k * (area.right - area.left),
                           k * (area.bottom - area.top));
            Transform flip(Mat::Scale(-1, 1, {(dst.left + dst.right) / 2, dst.top}));
            atlas[0].paint(dst, box(src.left + area.left, src.top + area.top, area.right - area.left,
                                    area.bottom - area.top));
        }
        if (closed && lids.count(frame))
            for (auto &lid : lids[frame])
                lid.img.paint(box(l + k * lid.x, y + k * lid.y, k * 43, k * 43), box(0, 0, 43, 43));
    }
    void job(int job, LL elapsed, float x, float y, float size, bool left, bool closed, bool mini = false) {
        float time = elapsed * .001f, breath = 1 + sinf(time * 3.6f), angle = 0, off = 0;
        int pose = 0;
        int a = elapsed % 2100, b = elapsed % 2400, c = elapsed % 2900, d = elapsed % 1020;
        float sweep = (elapsed % 1300) / 1300.f;
        switch (job) {
        case 0:
            pose = (elapsed + 650) % 3530 < 135 ? Blink : elapsed % 400 < 200 ? Typing : Tap;
            break;
        case 1:
            pose = 9 + (a < 1640 && a % 320 < 160);
            break;
        case 2:
            pose = 12 + (elapsed % 1040 > 540);
            break;
        case 3:
            angle = cosf(sweep * 6.283f) * 2.4f;
            pose = angle > 0 ? 15 : 16;
            off = mini ? 0 : 5 * sinf(time * 1.7f);
            break;
        case 4:
            pose = 21 + (b >= 1760 ? 2 : b % 610 < 270 ? 0 : 1);
            break;
        case 5:
            pose = 18 + (c < 720 || c >= 2570 ? 0 : c < 1220 || c >= 2010 ? 1 : 2);
            break;
        case 6:
            pose = 24 + (d < 310 ? 0 : d < 470 || d >= 850 ? 1 : 2);
            break;
        }
        paint(pose, x + (left ? -off : off), y - breath * size / 180, size, left, closed, angle);
        if (mini)
            return;
        Transform m(Mat::Scale((left ? -size : size) / 128, size / 128) * Mat::Translation(x, y));
        if (job == 1 && a < 1640) {
            float p = a % 320 / 320.f;
            star(48 + 10 * p, -58 - 13 * p, 4 * sinf(p * 3.1416f));
        }
        if (job == 4 && b >= 1760)
            star(49, -33 - (b - 1760) * .035f, 6 * sinf((b - 1760) * .0049f));
        for (int i = 0; i < 3; i++) {
            float p = fmodf(time + i * .23f, 1);
            if (job == 2) {
                float u = 6.28f * (time / 1.04f + i / 3.f);
                dot(43 + 8 * cosf(u), -25 + 8 * sinf(u), 1.4f, 0xfff3be);
                dot(45 + 6 * sinf(u), -48 - 36 * p, 4 + 7 * p, 0xffffff, .6f * sinf(p * 3.14f));
            }
            if (job == 3)
                dot(41 + 38 * p + off, -9 - (14 + 4 * i) * p, 4 + 9 * p, 0xfffbe0, .6f * sinf(p * 3.14f));
            if (job == 5 && pose != 18) {
                float drop = fmodf(time * 2.7f + i / 3.f, 1);
                dot(31 + 10 * drop, -33 + 11 * drop * drop, 1.3f, 0xadfaff, 1, 1.7f);
            }
            if (job == 6)
                dot(20 + p * 37, -26 - 19 * sinf(p * 3.14f), 3 * sinf(p * 3.14f), 0xffebcb);
        }
    }
} arts[2];
void loadArt() {
    if (!arts[0].atlas[0].w) {
        for (int i = 0; i < 2; i++)
            arts[i].init(i);
        carried.load(107, 18);
        vector<DWORD>().swap(carried.pixels);
    }
}
