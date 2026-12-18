#pragma once
#include <optional>
#include "lift.hpp"
namespace pets {
const wchar_t klass[] = L"AiNative.Companion";
struct Pet {
    HWND body{}, card{};
    Surface img, note;
    Event e{};
    LL noticeUntil = 0, busyUntil = 0, nextClick = 0;
    unsigned long long generation = 0, request = 0;
    bool pressedClose = false, navigating = false;
    W notice;
    shared_ptr<Art> art;
    packs::Playback playback;
    S celebration, remindPose;
    int job = 0, party = rnd(4), reminder = 0, meeting = 0, side = 1;
    float z = 1;
    POINT at{}, origin{}, press{}, start{};
    Lift lift;
    LL activeAt = ms(), born = ms(), finished = 0, guide = 0, exitAt = 0, walk = 0, hello = 0, met = 0,
       nextMeet = 0, alarm = 0, nextAlarm = 0, last = 0;
    LL child = 0;
    bool mini = false, pinned = false, drag = false, moved = false, closed = false, dirty = true, expired = false;
    int px(float v) const { return int(round(v * z)); }
    RECT bounds(POINT p) const {
        if (lift.held)
            return {p.x - px(89), p.y - px(146), p.x + px(89), p.y};
        int a = px(mini ? 31 : 49);
        return {p.x - a, p.y - px(mini ? 68 : 125), p.x + a, p.y};
    }
    bool isNear(const Pet &o) const {
        return &o != this && !o.mini && !o.exitAt && abs(o.at.x - at.x) < px(137) && abs(o.at.y - at.y) < px(60);
    }
    void leave() {
        if (exitAt)
            return;
        exitAt = ms();
        lift = {};
        if (!mini && art)
            art->cue(Return);
        if (card)
            ShowWindow(card, SW_HIDE);
    }
    ~Pet() {
        if (body)
            DestroyWindow(body);
        if (card)
            DestroyWindow(card);
    }
};
vector<unique_ptr<Pet>> pool;
Pet *findId(const S &id) {
    for (auto &o : pool)
        if (o->e.id == id && !o->exitAt)
            return o.get();
    return nullptr;
}
HWND window(Pet *p) {
    return CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOPMOST, klass, L"",
                           WS_POPUP, 0, 0, 0, 0, host, nullptr, inst, p);
}
void boundTo(Pet &p, POINT q, RECT r, float scale) {
    p.z = scale;
    int w = p.px(p.mini ? 36 : p.lift.held ? 89 : 62);
    int h = p.px(p.mini ? 75 : p.lift.held ? 146 : 140);
    p.at = {clamp(q.x, r.left + w, r.right - w), clamp(q.y, r.top + h, r.bottom - 4)};
}
void bound(Pet &p, POINT q) {
    boundTo(p, q, workArea(q), dpiAt(q));
}
void snap(Pet &p) {
    for (auto &o : pool)
        if (p.isNear(*o)) {
            int dir = p.at.x < o->at.x ? -1 : 1;
            POINT q{o->at.x + dir * p.px(83), o->at.y};
            auto r = workArea(o->at);
            if (q.x < r.left + p.px(55) || q.x > r.right - p.px(55))
                q.x = o->at.x - dir * p.px(83);
            bound(p, q);
            p.nextMeet = o->nextMeet = 0;
            return;
        }
}
vector<RECT> busyRects;
void obstacles() {
    busyRects.clear();
    EnumWindows(
        [](HWND w, LPARAM) -> BOOL {
            if (!IsWindowVisible(w) || IsIconic(w))
                return TRUE;
            wchar_t c[128]{};
            GetClassNameW(w, c, 128);
            if (W(c) == klass || W(c) == L"Progman" || W(c) == L"WorkerW" || W(c) == L"Shell_TrayWnd")
                return TRUE;
            DWORD hidden{};
            DwmGetWindowAttribute(w, DWMWA_CLOAKED, &hidden, sizeof hidden);
            RECT r;
            if (!hidden && GetWindowRect(w, &r) && r.right - r.left > 80 && r.bottom - r.top > 65)
                busyRects.push_back(r);
            return TRUE;
        },
        0);
}
bool occupied(RECT r) {
    return any_of(busyRects.begin(), busyRects.end(), [&](RECT b) { return intersects(r, b); });
}
bool freeSpace(Pet &p, POINT pt) {
    for (auto &o : pool)
        if (&p != o.get() && !o->exitAt && intersects(p.bounds(pt), o->bounds(o->at)))
            return false;
    return true;
}
void place(Pet &p, POINT seed, bool join) {
    auto r = workArea(seed);
    p.z = dpiAt(seed);
    if (join && rnd(4) == 0)
        for (auto &o : pool)
            if (!o->mini && !o->exitAt && PtInRect(&r, o->at)) {
                int d = rnd(2) ? 1 : -1;
                POINT q{o->at.x + d * p.px(83), o->at.y};
                if (q.x > r.left + p.px(55) && q.x < r.right - p.px(55) &&
                    none_of(
                        pool.begin(), pool.end(),
                        [&](auto &k) { return k != o && intersects(k->bounds(k->at), p.bounds(q)); })) {
                    bound(p, q);
                    return;
                }
            }
    int w = p.px(66), h = p.px(144);
    POINT q{};
    for (int i = 0; i < 120; i++) {
        q = {i >= 48 ? (rnd(2) ? r.right - w : r.left + w)
                     : long(r.left + w + rnd(max(1L, r.right - r.left - w * 2))),
             long(r.top + h + rnd(max(1L, r.bottom - r.top - h - 10)))};
        if (freeSpace(p, q) && (i >= 48 || !occupied(p.bounds(q))))
            break;
    }
    bound(p, q);
}
W elapsed(LL d) {
    auto s = max(0LL, d) / 1000;
    return s >= 3600 ? format(L"{}:{:02}:{:02}", s / 3600, s / 60 % 60, s % 60)
                     : format(L"{}:{:02}", s / 60, s % 60);
}
void result(Pet &p) {
    auto &e = p.e;
    auto &i = p.note;
    i.begin(p.px(244), p.px(113), p.z);
    Color color = e.who ? 0xe68551 : 0x27ab9e;
    rect(5, 6, 234, 100, 16, 0x35343e, .18f);
    rect(5, 4, 234, 99, 16, 0xfffcf2, 1, color, 1.7f);
    dot(20, 21, 5, color);
    W title = e.id.starts_with("chat:") && !e.who ? L"ChatGPT" : ui::provider(e.who);
    title += L" · " + (e.phase == Abort  ? tr(L"Stopped", L"已停止")
                       : e.phase == Fail ? tr(L"Failed", L"失敗")
                                         : tr(L"Done", L"完成"));
    label(title, 31, 10, 174, 22, 0x364454, 13, true);
    line(215, 17, 223, 25, 0x6e757d, 1.6f);
    line(223, 17, 215, 25, 0x6e757d, 1.6f);
    W text = e.summary.empty() ? (e.phase == ChatEnd ? tr(L"Reply finished at ", L"回覆完成時間 ") +
                                                           date(epoch() - (ms() - p.finished) / 1000, L"%H:%M:%S")
                                                     : title)
                               : e.summary;
    label(text, 17, 32, 210, 41, 0x384455, 12, false, 0, true);
    W info = elapsed(e.duration);
    if (e.tokens >= 0)
        info += L"  ·  " + num(e.tokens + p.child) + L" tokens";
    if (!p.notice.empty())
        label(p.notice, 15, 74, 216, 22, 0x235b70, 11, true);
    else
        label(info, 17, 75, 211, 21, 0x526372, 12, true);
    i.finish();
    p.dirty = false;
}
void notes() {
    vector<RECT> used;
    for (auto &o : pool)
        if (!o->exitAt)
            used.push_back(o->bounds(o->at));
    if (IsWindowVisible(panel)) {
        RECT r;
        GetWindowRect(panel, &r);
        used.push_back(r);
    }
    for (auto &o : pool) {
        auto &p = *o;
        if (!p.finished || p.exitAt || p.mini)
            continue;
        bool changed = p.dirty;
        if (changed)
            result(p);
        auto r = workArea(p.at);
        int w = p.note.w, h = p.note.h;
        RECT best{};
        long long score = LLONG_MAX;
        for (int k = 0; k <= 8; k++)
            for (int i = -k; i <= k; i++)
                for (int j = -k; j <= k; j++) {
                    if (max(abs(i), abs(j)) != k)
                        continue;
                    long x = clamp(p.at.x - w / 2 + i * w / 2, r.left, r.right - w),
                         y = clamp(p.at.y - p.px(132) - h + j * h, r.top, r.bottom - h);
                    RECT b{x, y, x + w, y + h};
                    LL cost = abs(i) + 2 * abs(j);
                    for (auto &u : used) {
                        RECT overlap;
                        if (IntersectRect(&overlap, &u, &b))
                            cost += 100LL * (overlap.right - overlap.left) * (overlap.bottom - overlap.top);
                    }
                    if (cost < score) {
                        best = b;
                        score = cost;
                    }
                    if (score < 100)
                        goto chosen;
                }
    chosen:
        used.push_back(best);
        if (!testing) {
            RECT wr;
            if (!p.card)
                p.card = window(&p);
            if (!p.card)
                continue;
            if (!GetWindowRect(p.card, &wr) || !EqualRect(&wr, &best) || !IsWindowVisible(p.card) || changed)
                p.note.present(p.card, best.left, best.top);
        }
    }
}
POINT between(POINT a, POINT b, float t, float arc = 0) {
    t = clamp(t, 0.f, 1.f);
    float f = t * t * (3 - 2 * t);
    return {long(a.x + f * (b.x - a.x)), long(a.y + f * (b.y - a.y) - arc * sinf(t * 3.14159f))};
}
// Shared animation path. In the manager only the event clock is simulated.
void animate(Pet &p, LL now, float x, float y, float size, bool left, bool shut, bool audible) {
    auto &g = *p.art;
    LL age = now - p.born, t = p.finished ? now - p.finished : 0, back = p.exitAt ? now - p.exitAt : 0;
    LL signal = p.guide ? now - p.guide : 9999, meeting = p.met ? now - p.met : 9999;
    bool landing = p.lift.landing(now);
    float sec = age * .001f;
    auto playPose = [&](const S &key, LL elapsed, float px, float py, float sz, bool face, bool closed,
                        float tilt = 0.f) {
        g.paint(key, elapsed, px, py, sz, face, closed, tilt);
        if (audible && !p.mini)
            p.playback.tick(g, g.resolve(key), elapsed);
    };
    if (landing && g.actions.contains("landing"))
        playPose("landing", now - p.lift.dropped - Lift::impact, x, y, size, left, shut);
    else if (p.exitAt || now - p.hello < 650)
        playPose("wave", p.exitAt ? back : now - p.hello, x, y - 4, size, left, shut, 7 * sinf(sec * 16));
    else if (p.walk && now - p.walk < 820)
        playPose("carry", now - p.walk, x, y - abs(6 * sinf(sec * 16)), size, p.at.x < p.origin.x, shut,
                 4 * cosf(sec * 16));
    else if (signal < 1950 && !p.finished) {
        float f = min(1.f, signal / 480.f);
        if (f < 1)
            plane(x + (left ? 1 : -1) * 83 * (1 - f), y - size - 49 + 39 * f, 25);
        playPose(g.actions.contains("guidance") ? "guidance"
                 : f < 1                        ? "wave"
                                                : "paper",
                 signal, x, y - 5 * sinf(f * 3.14f), size, left, shut);
        star(x + 37, y - size, 4 + 3 * sinf(sec * 8));
    } else if (meeting < 2400 && (!p.finished || t > 1450)) {
        float f = meeting / 2400.f, b = sinf(f * 3.1416f);
        left = p.side < 0;
        playPose("meeting." + to_string(p.meeting), meeting, x + 4 * b * p.side, y - 5 * abs(sinf(f * 12.56f)),
                 size, left, shut, p.side * 4 * b);
        if (p.side > 0) {
            if (p.meeting == 0)
                heart(x + 44, y - 122 - 19 * b, 10 * b);
            else if (p.meeting == 2)
                plane(x + 45 - 52 * cosf(f * 6.28f), y - 121 - 25 * abs(sinf(f * 6.28f)), 0);
            else if (p.meeting == 3) {
                float btm = y - 30 - 4 * sinf(f * 12.56f);
                rect(x + 23, btm - 29, 44, 30, 3, 0xefbe82, 1, 0x9b7159, 2);
                rect(x + 41, btm - 29, 7, 30, 1, 0xffe4ab);
                heart(x + 44, btm - 16, 5);
            } else if (p.meeting == 4) {
                rect(x + 21, y - 51, 44, 40, 6, 0x78cbbd, 1, 0x3d8278, 2);
                dot(x + 43, y - 31, 13, 0xecfcf4);
                for (int k = 0; k < 6; k++) {
                    float a = k * 1.047f + f * 12;
                    dot(x + 43 + 8 * cosf(a), y - 31 + 8 * sinf(a), 3, 0x627b83);
                }
                star(x + 40, y - 62, 8 * b);
            } else if (p.meeting == 5) {
                for (int k = 0; k < 6; k++)
                    dot(x + 36 + 14 * cosf(k * 3.f), y - 20 - k * 8 * b, 6 * b, 0xffebc6, .7f);
            } else if (p.meeting == 1)
                star(x + 42, y - 90 - 30 * b, 12 * b);
        }
    } else if (p.finished) {
        float rise = 0, angle = 1.6f * sinf(sec * 2.4f);
        S pose = "success";
        LL phaseTime = t;
        if (p.e.phase == Fail || p.e.phase == Abort)
            pose = p.e.phase == Fail ? "fail" : "abort";
        else if (t < 1450) {
            pose = p.celebration;
            float f = t / 1450.f, b = sinf(f * 3.14f);
            rise = (p.party == 3 ? 26 : 13) * abs(sinf(f * 6.28f));
            angle = 7 * sinf(f * 12.56f) * b;
            for (int k = 0; k < 8; k++) {
                float a = k * .785f + f, dx = cosf(a) * (45 + 41 * f), dy = sinf(a) * (52 + 39 * f);
                if (p.party == 0)
                    heart(x + dx, y - 77 + dy, 6 * b);
                else if (p.party == 1)
                    rect(x + dx, y - 77 + dy, 4 * b, 8 * b, 1, k % 2 ? 0xf9926f : 0x50d3ba);
                else
                    star(x + dx, y - 77 + dy, 7 * b);
            }
        } else if (p.alarm && now - p.alarm < 2900) {
            float f = (now - p.alarm) / 2900.f, b = sinf(f * 3.14f);
            if (p.reminder == 0)
                rise = 27 * abs(sinf(f * 12.56f));
            if (p.reminder == 1)
                angle = 13 * sinf(f * 19) * b;
            if (p.reminder == 2)
                x += 18 * sinf(f * 18.85f) * b;
            pose = p.remindPose;
            phaseTime = now - p.alarm;
            star(x + 42, y - 144, 10 * b);
        } else if (t % 13000 < 1400)
            pose = "wave";
        playPose(pose, phaseTime, x, y - rise - 2 - 2 * sinf(sec * 2.8f), size, left, shut, angle);
        if (t > 1450)
            star(x + (left ? -1 : 1) * 47, y - 91 + 4 * sinf(sec * 3), 3 + 2 * cosf(sec * 3));
    } else if (p.e.phase == Wait || now - p.activeAt > 45000) {
        bool wait = p.e.phase == Wait;
        playPose(wait ? "wait" : "blink", age, x, y - 2 * sinf(sec * 3), size, left, shut);
        if (wait)
            label(L"?", x + 24, y - size - 12, 26, 28, 0xea9252, 23, true);
        else
            for (int k = 0; k < 3; k++)
                dot(x + 19 + k * 8, y - size - 6 - 5 * sinf(sec * 2 + k), 2.4f, 0x8fcec5);
    } else {
        g.job(p.job, age, x, y, size, left, shut, p.mini);
        // An unrestricted pack can appear for both providers at once.
        if (audible && g.role == "any" && !p.mini && age > 1310) {
            dot(x - 40, y - 15, 7, 0xffffff);
            dot(x - 40, y - 15, 5, p.e.who ? 0xe68551 : 0x27ab9e);
        }
        if (audible && !p.mini && age > 1310)
            p.playback.tick(g, g.resolve(g.jobs[p.job]), age);
    }
}
void frame(Pet &p, LL now) {
    auto &g = *p.art;
    auto &i = p.img;
    LL age = now - p.born, back = p.exitAt ? now - p.exitAt : 0;
    float x = 122, y = 242, size = p.mini ? 69 : 128, sec = age * .001f;
    POINT q = p.at;
    auto r = workArea(q);
    bool left = q.x > (r.left + r.right) / 2;
    bool shut = p.closed || (age % 4310 < 135);
    bool landing = p.lift.landing(now);
    bool suspended = p.lift.held || (landing && now - p.lift.dropped < Lift::impact);
    if (p.lift.impactPending && !suspended) {
        p.lift.impactPending = false;
        if (landing)
            g.cue(audio.pickupCue(), g.sounds.contains("landing") ? "landing" : "");
    }
    bool arriving = !p.lift.held && !p.lift.dropped && !p.exitAt && !p.finished;
    bool fly = arriving && age < 780 && !p.mini;
    if (p.exitAt && back >= 1370) {
        p.expired = true;
        return;
    }
    if (fly)
        q = between(p.origin, q, age / 780.f, p.px(120));
    if (back > 590)
        q = between(p.at, anchor(), (back - 590) / 780.f, p.px(117));
    if (p.lift.held)
        q.y = max(q.y, r.top + p.px(146));
    if (p.walk && now - p.walk < 820)
        q = between(p.origin, p.at, (now - p.walk) / 820.f);
    // Keep the user's preferred position intact while the tray panel is open.
    RECT popup{};
    if (!fly && !p.exitAt && !p.drag && IsWindowVisible(panel) && GetWindowRect(panel, &popup) &&
        intersects(p.bounds(q), popup)) {
        if (popup.left - r.left >= p.px(144))
            q.x = popup.left - p.px(72);
        else if (popup.top - r.top >= p.px(154))
            q.y = popup.top - p.px(10);
    }
    i.begin(p.px(244), p.px(252), p.z);
    if (suspended) {
        if (!p.mini && p.lift.held)
            p.playback.tick(g, g.resolve("carried"), now - p.lift.held);
        p.lift.paint(g, now, q, p.z, x, y);
    } else if (fly || back > 590) {
        float a = fly ? age / 780.f : 1 - (back - 590) / 780.f;
        mist(p.e.who, x, y - 49, 10 + a * 36, sec);
        star(x, y - 48, 6 + 6 * a);
    } else {
        optional<Transform> settle;
        if (landing) {
            float squash = p.lift.squash(now);
            settle.emplace(Mat::Scale(1 + squash, 1 - squash, {x, y}));
        }
        if (arriving && age < 1310) {
            float f = min(1.f, p.mini ? age / 440.f : (age - 780) / 530.f);
            size *= max(0.f, 1 - (1 - f) * (1 - f) + .09f * sinf(f * 3.14f));
            mist(p.e.who, x, y - size * .44f, 38 * (1 - f), sec);
        }
        animate(p, now, x, y, size, left, shut, true);
    }
    if (!suspended && !p.finished && !p.exitAt && !p.notice.empty()) {
        rect(4, 73, 236, 30, 12, 0xfffcf2, 1, 0x27ab9e, 1);
        label(p.notice, 9, 73, 226, 30, 0x235b70, 11, true, 1);
    }
    i.finish();
    p.last = now;
    if (!testing)
        i.present(p.body, q.x - p.px(122), q.y - p.px(246));
}
LL nextLayout = 0, nextCheck = 0;
void feedback(Pet &p, W text) {
    p.notice = move(text);
    p.noticeUntil = ms() + 3500;
    p.dirty = true;
    p.last = nextLayout = 0;
}
void receive(Pet &p, nav::Result result, bool wasFinished) {
    p.navigating = false;
    p.busyUntil = 0;
    if (result != nav::Result::Failed && p.finished && wasFinished) {
        p.leave();
        return;
    }
    switch (result) {
    case nav::Result::Confirmed:
        feedback(p, tr(L"Conversation opened", L"已開啟對話"));
        break;
    case nav::Result::Requested:
        feedback(p, tr(L"Request sent · Check the chat", L"已送出開啟請求，請確認對話"));
        break;
    case nav::Result::Focused:
        feedback(p, tr(L"Window only · Check the chat", L"已切換視窗，請確認對話"));
        break;
    default:
        feedback(p, tr(L"Couldn’t open · Try again", L"無法開啟對話，請稍後再試"));
        break;
    }
}
void capture(Pet &p) {
    if (p.mini || testing || demo || p.e.target.kind != nav::Kind::ClaudeCode)
        return;
    thread([id = p.e.id, generation = p.generation, target = p.e.target]() mutable {
        try {
            nav::captureClaude(target);
            post([id, generation, target = move(target)] {
                auto pet = findId(id);
                if (pet && pet->generation == generation && !pet->request)
                    pet->e.target = target;
            });
        } catch (...) {
        }
    }).detach();
}
void activate(Pet &p) {
    if (!pref.navigate || (p.e.id.starts_with("sample-") && p.e.target.kind == nav::Kind::None)) {
        if (p.finished)
            p.leave();
        else
            p.hello = ms();
        return;
    }
    if (p.e.target.kind == nav::Kind::None) {
        feedback(p, tr(L"No conversation available", L"找不到對應的對話"));
        return;
    }
    if (p.navigating || p.nextClick > ms() || p.exitAt)
        return;
    p.navigating = true;
    p.nextClick = ms() + 1200;
    p.busyUntil = ms() + 8000;
    feedback(p, tr(L"Opening conversation…", L"正在開啟對話…"));
    thread([id = p.e.id, generation = p.generation, request = ++p.request, target = p.e.target,
            done = bool(p.finished)]() mutable {
        auto result = nav::Result::Failed;
        try {
            if (!testing && !demo && target.kind == nav::Kind::ClaudeCode && target.hostSession.empty() &&
                !target.cliPid)
                nav::captureClaude(target);
            result = nav::open(target, done);
        } catch (...) {
        }
        post([id, generation, request, done, result, target = move(target)] {
            auto pet = findId(id);
            if (pet && pet->generation == generation && pet->request == request) {
                pet->e.target = target;
                receive(*pet, result, done && pet->busyUntil && pref.navigate);
            }
        });
    }).detach();
}
void pickUp(Pet &p, LL now) {
    p.lift.pick(now, p.start);
    p.walk = 0;
    p.at = p.start;
    p.last = nextLayout = 0;
}
void putDown(Pet &p) {
    p.drag = false;
    if (p.lift.held) {
        p.closed = WindowFromPoint(cursor()) == p.body;
        p.last = nextLayout = 0;
    }
    p.lift.release(ms());
}
void tick(LL now) {
    if (pool.empty())
        return;
    QUERY_USER_NOTIFICATION_STATE state{};
    if (!testing && SUCCEEDED(SHQueryUserNotificationState(&state)) &&
        (state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_PRESENTATION_MODE)) {
        for (auto &o : pool) {
            ShowWindow(o->body, SW_HIDE);
            if (o->card)
                ShowWindow(o->card, SW_HIDE);
        }
        nextLayout = 0;
        return;
    }
    bool check = now >= nextCheck;
    if (check) {
        nextCheck = now + 1800;
        obstacles();
    }
    for (auto &o : pool) {
        auto &p = *o;
        if (!p.lift.held && p.lift.longPress(now))
            pickUp(p, now);
        if (p.busyUntil && now >= p.busyUntil) {
            p.busyUntil = 0;
            feedback(p, tr(L"Unable to verify conversation", L"無法確認是否開啟對話"));
        }
        if (p.noticeUntil && now >= p.noticeUntil) {
            p.notice.clear();
            p.noticeUntil = 0;
            p.dirty = true;
            nextLayout = 0;
        }
        if (p.mini && !p.exitAt) {
            auto root = findId(p.e.parent);
            if (!root)
                p.leave();
            else {
                int j = 0;
                for (auto &k : pool) {
                    if (k == o)
                        break;
                    if (k->mini && k->e.parent == p.e.parent && !k->exitAt)
                        j++;
                }
                bound(p, {root->at.x + root->px((j % 2 ? -1 : 1) * (78 + j / 4 * 59)),
                          root->at.y - root->px((j / 2 % 2) * 69)});
            }
        } else if (!p.drag && !p.exitAt) {
            if (p.nextAlarm && now >= p.nextAlarm) {
                p.alarm = now;
                p.nextAlarm = p.nextAlarm == p.finished + 45000 ? p.finished + 120000 : 0;
                p.reminder = rnd(3);
                p.remindPose = p.art->variant(p.art->reminders, "reminder." + to_string(p.reminder));
                p.art->cue(Hop + p.reminder);
            }
            bool paired = false;
            for (auto &k : pool)
                if (p.isNear(*k)) {
                    paired = true;
                    if (k->drag || k->lift.landing(now) || p.lift.landing(now))
                        continue;
                    if (now > p.nextMeet && now > k->nextMeet && now - p.born > 2400 && now - k->born > 2400) {
                        p.met = k->met = now;
                        p.meeting = k->meeting = (p.finished || k->finished) ? (rnd(2) ? 0 : 6) : rnd(7);
                        S pairKey = "meeting." + to_string(p.meeting);
                        if (!p.art->actions.contains(pairKey) || !k->art->actions.contains(pairKey))
                            p.meeting = k->meeting = 0;
                        p.side = p.at.x < k->at.x ? 1 : -1;
                        k->side = -p.side;
                        p.nextMeet = k->nextMeet = now + 11000 + rnd(7000);
                    }
                }
            if (check && !paired && !p.lift.landing(now) && !p.pinned && !p.finished && now - p.born > 2400 &&
                occupied(p.bounds(p.at))) {
                POINT old = p.at;
                place(p, old, false);
                if (occupied(p.bounds(p.at)))
                    p.at = old;
                else {
                    p.walk = now;
                    p.origin = old;
                }
            }
        }
        bool idle =
            p.finished && now - p.finished > 1450 && now - p.alarm > 3000 && now - p.met > 2400 && !p.exitAt;
        if (!p.drag && !p.lift.landing(now) && now - p.last < (idle ? 125 : pool.size() > 15 ? 48 : 32))
            continue;
        frame(p, now);
    }
    erase_if(pool, [](auto &o) { return o->expired; });
    if (now >= nextLayout) {
        nextLayout = now + 450;
        notes();
    }
    if (pool.empty() && host)
        KillTimer(host, 2);
}
LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m == WM_NCCREATE)
        SetWindowLongPtrW(w, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW *)b)->lpCreateParams);
    auto ptr = (Pet *)GetWindowLongPtrW(w, GWLP_USERDATA);
    if (!ptr)
        return DefWindowProcW(w, m, a, b);
    auto &p = *ptr;
    auto q = cursor();
    const bool close = w == p.card && GET_X_LPARAM(b) >= p.px(203) && GET_X_LPARAM(b) < p.px(237) &&
                       GET_Y_LPARAM(b) >= p.px(5) && GET_Y_LPARAM(b) < p.px(38);
    switch (m) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_LBUTTONDOWN:
        if (!p.exitAt) {
            p.pressedClose = close;
            SetCapture(w);
            p.drag = true;
            p.moved = false;
            p.press = q;
            p.start = p.at;
            if (w == p.body && !p.mini) {
                p.lift.pressed = ms();
                p.lift.impactPending = false;
                p.art->cue(audio.pickupCue());
                // A walking pet's destination may be far from its visible position.
                RECT visible{};
                if (GetWindowRect(w, &visible) && !IsRectEmpty(&visible))
                    p.start = {visible.left + p.px(122), visible.top + p.px(246)};
            }
        }
        return 0;
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT ev{sizeof ev, TME_LEAVE, w};
        TrackMouseEvent(&ev);
        if (p.drag) {
            int dx = q.x - p.press.x, dy = q.y - p.press.y;
            if (abs(dx) + abs(dy) > 4)
                p.moved = true;
            if (p.moved && !p.mini && !p.pressedClose && !p.exitAt) {
                if (p.lift.pressed && !p.lift.held)
                    pickUp(p, ms());
                p.pinned = true;
                p.walk = 0;
                float oldScale = p.z;
                if (p.lift.held) {
                    float z = dpiAt(q);
                    boundTo(p, p.lift.follow(p.start, q, dx, dy, z), workArea(q), z);
                } else
                    bound(p, {p.start.x + dx, p.start.y + dy});
                if (p.z != oldScale)
                    p.dirty = true;
                nextLayout = 0;
            }
        }
        if (w == p.body && !p.closed) {
            p.closed = true;
            p.last = 0;
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        p.closed = false;
        p.last = 0;
        return 0;
    case WM_LBUTTONUP:
        if (p.drag) {
            bool lifted = p.lift.held || p.lift.longPress(ms());
            putDown(p);
            ReleaseCapture();
            if (lifted || p.moved || abs(q.x - p.press.x) + abs(q.y - p.press.y) > 4) {
                if (p.moved && !p.mini && !p.pressedClose) {
                    snap(p);
                    p.dirty = true;
                    nextLayout = 0;
                }
            } else if (p.pressedClose || close) {
                if (p.pressedClose && close)
                    p.leave();
            } else if (p.mini) {
                if (auto parent = findId(p.e.parent); parent && pref.navigate)
                    activate(*parent);
            } else
                activate(p);
        }
        return 0;
    case WM_CANCELMODE:
        if (GetCapture() == w)
            ReleaseCapture();
        return 0;
    case WM_CAPTURECHANGED:
        if (p.drag)
            putDown(p);
        return 0;
    }
    return DefWindowProcW(w, m, a, b);
}
void trim() {
    vector<Pet *> idle;
    for (auto &o : pool)
        if (!o->mini && o->finished && !o->exitAt)
            idle.push_back(o.get());
    stable_sort(idle.begin(), idle.end(), [](auto a, auto b) { return a->finished < b->finished; });
    for (int i = pref.limit; i < int(idle.size()); i++)
        idle[i - pref.limit]->leave();
}
void event(Event e) {
    if (!pref.pets)
        return;
    auto p = findId(e.id);
    LL now = ms();
    if (e.phase == Begin) {
        if (p)
            return;
        loadArt();
        bool mini = !e.parent.empty();
        Pet *parent = mini ? findId(e.parent) : nullptr;
        if (mini && !parent)
            return;
        if (!mini && !e.conversation.empty())
            for (auto &o : pool)
                if (!o->exitAt && o->finished && o->e.who == e.who && o->e.conversation == e.conversation) {
                    p = o.get();
                    break;
                }
        if (!p) {
            p = pool.emplace_back(make_unique<Pet>()).get();
            p->mini = mini;
            p->art = parent ? parent->art : packs::forTask(e.who);
            p->job = rnd(int(p->art->jobs.size()));
            if (!testing) {
                p->body = window(p);
                if (!p->body) {
                    pool.pop_back();
                    return;
                }
            }
            p->origin = anchor();
            if (mini)
                bound(*p, parent->at);
            else {
                obstacles();
                place(*p, cursor(), true);
            }
            p->art->cue(mini ? HelperPop : Flight);
        } else {
            if (p->card)
                ShowWindow(p->card, SW_HIDE);
            p->finished = p->alarm = p->nextAlarm = p->guide = p->met = p->child = p->walk = 0;
            p->born = now - 1350;
            p->hello = now;
        }
        static unsigned long long generation = 0;
        p->generation = ++generation;
        p->playback = {};
        p->navigating = false;
        p->request = 0;
        p->busyUntil = p->noticeUntil = p->nextClick = 0;
        p->notice.clear();
        p->e = e;
        capture(*p);
        p->activeAt = now;
        if (!testing)
            SetTimer(host, 2, 32, nullptr);
        trim();
        nextLayout = 0;
        return;
    }
    if (!p)
        return;
    // A copied turn ID in a different rollout cannot finish or steer this pet.
    if (p->e.who != e.who ||
        (!p->e.conversation.empty() && !e.conversation.empty() && p->e.conversation != e.conversation))
        return;
    if (p->finished) {
        if (e.phase == Done && e.tokens >= 0) {
            p->e.tokens = e.tokens;
            p->dirty = true;
            nextLayout = 0;
        }
        return;
    }
    p->activeAt = now;
    if (e.phase == Guide) {
        p->art->cue(Guidance);
        p->guide = now;
    }
    if (e.phase == Detach) {
        p->leave();
        return;
    }
    if (e.phase <= Wait) {
        p->e.phase = e.phase;
        return;
    }
    if (p->mini) {
        if (auto root = findId(p->e.parent)) {
            if (!e.who)
                root->child += max(0LL, e.tokens);
            root->dirty = true;
        }
        p->leave();
        return;
    }
    if (!p->navigating) {
        p->notice.clear();
        p->noticeUntil = 0;
    }
    p->e.phase = e.phase;
    p->e.tokens = e.tokens;
    p->e.summary = e.summary;
    p->e.duration = e.duration < 0 ? now - p->born : e.duration;
    p->finished = now;
    p->party = rnd(4);
    p->celebration = p->art->variant(p->art->celebrations, "party." + to_string(p->party));
    p->nextAlarm = (e.phase == Done || e.phase == ChatEnd) ? now + 45000 : 0;
    p->dirty = true;
    p->met = p->guide = p->hello = 0;
    for (auto &o : pool)
        if (o->e.parent == e.id)
            o->leave();
    nextLayout = 0;
    if (e.phase == Done || e.phase == ChatEnd)
        p->art->cue(Completed);
    trim();
    if (IsWindowVisible(panel))
        logs::scan();
}
} // namespace pets
void activity(Event e) {
    pets::event(move(e));
}
void localizePets() {
    for (auto &o : pets::pool)
        o->dirty = true;
}
void togglePets() {
    watching = pref.pets;
    scanId++;
    if (!pref.pets) {
        audio.stop();
        pets::pool.clear();
        KillTimer(host, 2);
    }
}
