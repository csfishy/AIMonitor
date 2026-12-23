#pragma once
#include <optional>
#include "lift.hpp"
namespace pets {struct Pet;}
namespace petMenu {void show(const pets::Pet &root,POINT point);}
namespace integrated {
void open(pets::Pet &);
bool openCard(const pins::Item &, POINT);
void dismiss(S, unsigned long long);
void change(const Event &);
void close();
}
namespace pets {
const wchar_t klass[] = L"AiNative.Companion";
struct Pet {
    HWND body{}, card{};
    Surface img, note;
    bool readingCard = false, overClose = false;
    Event e{};
    logs::Timeline timeline;
    LL noticeUntil = 0, busyUntil = 0, nextClick = 0;
    unsigned long long generation = 0, request = 0, pressGeneration = 0;
    LL taskStarted = 0; // The animation clock (born) can restart on recall or be backdated on wake.
    bool pressedClose = false, navigating = false;
    W notice;
    shared_ptr<Art> art;
    packs::Playback playback;
    S celebration, remindPose;
    // Sleeping pets are presentation only. Their pin may have a Claude host
    // but no CLI session, so never use an invented session or a live turn.
    S restKey, returnKey;
    bool resting = false, doublePress = false;
    bool wakeCuePending = false;
    UINT_PTR pendingClick = 0;
    bool sleeping() const { return resting || !restKey.empty(); }
    S pinKey() const { return restKey.empty() ? pins::conversationKey(e) : pins::store.canonical(restKey); }
    LL idleSince() const { return restKey.empty() ? finished : born; }
    void cancelBodyClick() {
        if (pendingClick) KillTimer(body, pendingClick);
        pendingClick = 0;
    }
    int job = 0, party = rnd(4), reminder = 0, meeting = 0, side = 1;
    float z = 1;
    POINT at{}, origin{}, press{}, start{}, returnEnd{};
    LL redirected = 0;
    Lift lift;
    LL activeAt = ms(), born = ms(), finished = 0, guide = 0, exitAt = 0, walk = 0, hello = 0, met = 0,
       nextMeet = 0, alarm = 0, nextAlarm = 0, last = 0;
    LL child = 0;
    struct HelperCost {
        S session;
        LL tokens = -1;
    };
    map<S, HelperCost> helperCosts;
    bool mini = false, pinned = false, drag = false, moved = false, closed = false, dirty = true, expired = false;
    int px(float v) const { return int(round(v * z)); }
    RECT bounds(POINT p) const {
        if (lift.held)
            return {p.x - px(89), p.y - px(146), p.x + px(89), p.y};
        int a = px(mini ? 31.f : 49.f);
        return {p.x - a, p.y - px(mini ? 68.f : 125.f), p.x + a, p.y};
    }
    bool isNear(const Pet &o) const {
        return &o != this && !o.mini && !o.exitAt && abs(o.at.x - at.x) < px(137) && abs(o.at.y - at.y) < px(60);
    }
    // The mist is 53 DIP above the foot position used by the body window.
    POINT mistAt(POINT center) const { return {center.x, center.y + px(53)}; }
    void leave() {
        if (exitAt)
            return;
        cancelBodyClick();
        exitAt = ms();
        if (walk && exitAt - walk < 820) {
            RECT visible{};
            if (body && GetWindowRect(body, &visible))
                at = {visible.left + px(122), visible.top + px(246)};
        }
        origin = at;
        walk = 0;
        lift = {};
        POINT center{};
        auto key = mini ? S{} : pinKey();
        if (art && !key.empty())
            for (auto &item : pins::store.items)
                if (item.key == key)
                    item.lastCompanion = art->id;
        if (!key.empty() && tokenbar::cardCenter(key, center)) {
            returnKey = move(key);
            returnEnd = mistAt(center);
            if (body)
                SetWindowPos(body, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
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
    if(p.z!=scale) {p.dirty=true;p.last=0;}
    p.z = scale;
    int w = p.px(p.mini ? 36.f : p.lift.held ? 89.f : 62.f);
    int h = p.px(p.mini ? 75.f : p.lift.held ? 146.f : 140.f);
    p.at = {r.right-r.left<2*w?r.left+(r.right-r.left)/2:clamp(q.x, r.left + w, r.right - w),
            clamp(q.y, min(r.top + h,r.bottom - 4), r.bottom - 4)};
}
void bound(Pet &p, POINT q) {
    boundTo(p, q, tokenbar::reserve(workArea(q)), dpiAt(q));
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
    auto r = tokenbar::reserve(workArea(seed));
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
// Use the rail material on the companion's own transparent surface. Keep the
// margin clear so the rounded corners remain click-through.
void messageGlass(float x, float y, float w, float h, float r, bool reading) {
    Transform origin(Mat::Translation(x, y));
    if (glassui::contrast) {
        glassui::sheet(w, h, r);
        return;
    }
    // Keep the rail's clear glass at rest. Darken only beneath the text on hover.
    if (reading)
        rect(1, 1, w - 2, h - 2, r - 1, tokenbar::night, .59f);
    tokenbar::glass(w, h, r, false, false);
}
Color messageInk() {
    return glassui::contrast ? glassui::sys(COLOR_WINDOWTEXT) : tokenbar::white;
}
void result(Pet &p) {
    auto &e = p.e;
    auto &i = p.note;
    i.begin(p.px(244), p.px(113), p.z);
    const Color ink = messageInk();
    // Small type over a white desktop needs a lighter apricot than the chart stroke.
    const Color color = glassui::contrast ? ink : e.who ? 0xffd4aa : tokenbar::accent(0);
    messageGlass(5, 4, 234, 101, 17, p.readingCard);
    W title = e.id.starts_with("chat:") && !e.who ? L"ChatGPT" : ui::provider(e.who);
    title += L"  /  " + (e.phase == Abort  ? tr(L"Stopped", L"已停止")
                       : e.phase == Fail ? tr(L"Failed", L"失敗")
                                         : tr(L"Done", L"完成"));
    bool published=e.id.starts_with("gallery-publication-");
    if(published)title=demo?tr(L"Gallery · Practice",L"探索中心 · 演練"):tr(L"Gallery · Published",L"探索中心 · 已上架");
    label(title, 19, 10, 184, 22, color, 13, true);
    if (p.overClose) dot(219, 21, 10, ink, .18f);
    line(215, 17, 223, 25, ink, 1.5f);
    line(223, 17, 215, 25, ink, 1.5f);
    W text = e.summary.empty() ? (e.phase == ChatEnd ? tr(L"Reply finished at ", L"回覆完成時間 ") +
                                                           date(epoch() - (ms() - p.finished) / 1000, L"%H:%M:%S")
                                                     : title)
                               : e.summary;
    label(text, 19, 31, 206, 40, ink, 12, false, 0, true);
    line(19, 73, 225, 73, ink, .85f, .34f);
    W amount;
    if (e.tokens >= 0 || p.child > 0) {
        bool partial = e.tokens < 0 || any_of(p.helperCosts.begin(), p.helperCosts.end(),
                                              [](const auto &entry) { return entry.second.tokens < 0; });
        if (partial) amount = L"≥";
        amount += num(max(0LL, e.tokens) + p.child) + L" tokens";
    }
    if (!p.notice.empty())
        label(p.notice, 19, 75, 206, 23, ink, 11, true);
    else if (published)
        label(tr(L"Click to sleep", L"點一下讓精靈睡覺"), 19, 75, 206, 23, ink, 12, true);
    else {
        rt->DrawEllipse(Ellipse({25, 87}, 5.5f, 5.5f), brush(ink), 1.2f);
        line(25, 83.5f, 25, 87, ink, 1.2f);
        line(25, 87, 28, 88.5f, ink, 1.2f);
        auto elapsed = taskElapsed(e.duration);
        bool hours = elapsed.size() > 7;
        label(elapsed, 36, 75, hours ? 80.f : 71.f, 23, ink, hours ? 11.f : 12.f, true);
        label(amount, hours ? 119.f : 107.f, 75, hours ? 106.f : 118.f, 23, ink,
              hours && amount.size()>16 ? 10.f : amount.size()>16 ? 11.f : 12.f, true, 2);
    }
    i.finish();
    if (!glassui::contrast) tokenbar::shadow.apply(i, p.z, 0);
    p.dirty = false;
}
// Placement depends on the ordered geometry, not the contents of a card.
// Reuse coordinates only; still repaint dirty cards and restore hidden HWNDs.
struct NoteLayout {
    vector<RECT> scene, positions;
    bool same(const vector<RECT> &other) const {
        return scene.size()==other.size() && equal(scene.begin(),scene.end(),other.begin(),
            [](const RECT &a,const RECT &b){return EqualRect(&a,&b);});
    }
};
NoteLayout noteCache;
bool showsNote(const Pet &p) {return p.finished && !p.exitAt && !p.mini && !p.sleeping();}
void notes() {
    if(none_of(pool.begin(),pool.end(),[](auto &p){return showsNote(*p);})) {
        noteCache.scene.clear();noteCache.positions.clear();
        return;
    }
    vector<RECT> scene;
    scene.reserve(2*pool.size());
    for(auto &o:pool) if(showsNote(*o)) {
        auto &p=*o;
        scene.push_back(tokenbar::reserve(workArea(p.at)));
        scene.push_back({p.at.x,p.at.y-p.px(p.lift.held?153.f:132.f),p.px(244),p.px(113)});
    }
    bool reuse=noteCache.same(scene) && noteCache.positions.size()==scene.size()/2;
    if(!reuse) noteCache.positions.clear();
    size_t index=0;
    for (auto &o : pool) {
        auto &p = *o;
        if (!showsNote(p))
            continue;
        bool changed = p.dirty;
        if (changed)
            result(p);
        auto r = scene[2*index];
        int w = p.note.w, h = p.note.h;
        RECT best{};
        if(reuse)best=noteCache.positions[index];
        else{
            // Keep the note above its owner. At the top edge it overlays the pet.
            long x=clamp(p.at.x-w/2,r.left,max(r.left,r.right-w));
            long y=clamp(scene[2*index+1].top-h,r.top,max(r.top,r.bottom-h));
            best={x,y,x+w,y+h};
        }
        if(!reuse) noteCache.positions.push_back(best);
        ++index;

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
    if(!reuse) noteCache.scene=move(scene);
}
POINT between(POINT a, POINT b, float t, float arc = 0) {
    t = clamp(t, 0.f, 1.f);
    float f = t * t * (3 - 2 * t);
    return {long(a.x + f * (b.x - a.x)), long(a.y + f * (b.y - a.y) - arc * sinf(t * 3.14159f))};
}
// Drifting sleep marks have a dark rim so they also read over light windows.
void sleepingPose(Pet &p, LL age, float x, float y, float size, bool left) {
    float s = age * .001f, breath = sinf(s * 1.85f);
    auto &g = *p.art;
    g.paint(g.actions.contains("sleep") ? "sleep" : "blink", age, x, y - 1.5f * breath,
            size * (1 + .012f * breath), left, true, 1.8f * breath);
    if (size < 100)
        return;
    for (int k = 0; k < 3; ++k) {
        float f = fmodf(s / 3.6f + k / 3.f, 1.f);
        float alpha = sinf(f * 3.14159f), w = 6 + 7 * f;
        float a = x + (left ? -1 : 1) * (36 + 18 * f + 4 * sinf(6.28f * f)) - w * .5f;
        float b = y - size * .79f - 61 * f;
        Transform slant(Mat::Rotation(-9 + 6 * sinf(f * 5), {a + w * .5f, b + w * .5f}));
        for (int layer = 0; layer < 2; ++layer) {
            float stroke = layer ? 2.3f : 4.4f;
            Color color = !layer ? 0x36435d : p.e.who ? 0xffe6bb : 0xc7fff3;
            line(a, b, a + w, b, color, stroke, alpha);
            line(a + w, b, a, b + w, color, stroke, alpha);
            line(a, b + w, a + w, b + w, color, stroke, alpha);
            for (float dx : {0.f, w})
                for (float dy : {0.f, w})
                    dot(a + dx, b + dy, stroke / 2, color, alpha);
        }
    }
}
// Shared animation path. In the manager only the event clock is simulated.
void animate(Pet &p, LL now, float x, float y, float size, bool left, bool shut, bool audible) {
    auto &g = *p.art;
    LL age = now - p.born, t = p.finished ? now - p.finished : 0, back = p.exitAt ? now - p.exitAt : 0;
    LL signal = p.guide && now >= p.guide ? now - p.guide : 9999, meeting = p.met ? now - p.met : 9999;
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
    else if (p.sleeping())
        sleepingPose(p, age, x, y, size, left);
    else if (signal < 1950 && !p.finished) {
        // A recalled sleeper can still be in flight. Play once on the first
        // visible guidance frame, through the pack's normal sound routing.
        if (audible && p.wakeCuePending) {
            p.wakeCuePending = false;
            g.cue(Guidance);
        }
        float f = min(1.f, signal / 480.f);
        if (f < 1)
            plane(x + (left ? 1 : -1) * 83 * (1 - f), y - size - 49 + 39 * f, 25);
        playPose(g.actions.contains("guidance") ? "guidance"
                 : f < 1                        ? "wave"
                                                : "paper",
                 signal, x, y - 5 * sinf(f * 3.14f), size, left, shut);
        star(x + 37, y - size, 4 + 3 * sinf(sec * 8));
    } else if (p.walk && now - p.walk < 820)
        playPose("carry", now - p.walk, x, y - abs(6 * sinf(sec * 16)), size, p.at.x < p.origin.x, shut,
                 4 * cosf(sec * 16));
    else if (meeting < 2400 && (!p.finished || t > 1450)) {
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
        if (audible && !p.mini && age > 1310)
            p.playback.tick(g, g.resolve(g.jobs[p.job]), age);
    }
    // A shared skin needs its provider badge even when the job pose changes.
    if (audible && g.role == "any" && !p.mini && !p.exitAt && age > 1310) {
        dot(x - 40, y - 15, 7, 0xffffff);
        dot(x - 40, y - 15, 5, p.e.who ? 0xe68551 : 0x27ab9e);
    }
}
void frame(Pet &p, LL now) {
    auto &g = *p.art;
    auto &i = p.img;
    LL age = now - p.born, back = p.exitAt ? now - p.exitAt : 0;
    float x = 122, y = 242, size = p.mini ? 69.f : 128.f, sec = age * .001f;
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
    if (fly)
        q = between(p.origin, q, age / 780.f, float(p.px(120)));
    bool delivered = false;
    if (back > 590) {
        float progress = min(1.f, (back - 590) / 780.f);
        if (!p.returnKey.empty()) {
            POINT center{};
            bool visible = tokenbar::cardCenter(pins::store.canonical(p.returnKey), center);
            POINT end = visible ? p.mistAt(center) : anchor();
            if (end.x != p.returnEnd.x || end.y != p.returnEnd.y) {
                // Rebase a moving destination on the current flight, never
                // jump to a different row when the user scrolls the rail.
                if (back >= 1370) {
                    p.expired = true;
                    return;
                }
                p.origin = between(p.origin, p.returnEnd, (back - 590 - p.redirected) / float(780 - p.redirected));
                p.redirected = back - 590;
                p.returnEnd = end;
            }
            if (!visible)
                p.returnKey.clear();
        } else
            p.returnEnd = anchor();
        delivered = !p.returnKey.empty() && back >= 1370;
        if (back >= (delivered ? 1660 : 1370)) {
            p.expired = true;
            return;
        }
        q = between(p.origin, p.returnEnd, (back - 590 - p.redirected) / float(780 - p.redirected));
        q.y -= lround(p.px(117) * sinf(progress * 3.14159f));
    }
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
    } else if (delivered) {
        float f = (back - 1370) / 290.f, a = 1 - f, radius = 8 + f * 21;
        Color color = p.e.who ? 0xffd29e : 0xa9fbe9;
        rt->DrawEllipse(Ellipse({x, y - 49}, radius, radius), brush(color, a * .8f), 2 * a);
        for (int k = 0; k < 5; ++k) {
            float angle = k * 1.257f + f * .4f;
            star(x + radius * cosf(angle), y - 49 + radius * sinf(angle), 4 * a, 0xfffbe5, a);
        }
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
        // Brief navigation feedback shares the pet window, not the result card.
        const RECT notice{q.x - p.px(122) + p.px(4), q.y - p.px(246) + p.px(73),
                          q.x - p.px(122) + p.px(240), q.y - p.px(246) + p.px(103)};
        messageGlass(4, 73, 236, 30, 12, p.closed && PtInRect(&notice, cursor()));
        label(p.notice, 9, 73, 226, 30, messageInk(), 11, true, 1);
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
// Keep the original turn and window for the next prompt, including chats
// without a pin. Sleeping is local presentation, not a synthetic task.
void restAfterResult(Pet &p) {
    if (!p.finished || p.exitAt || p.mini || p.sleeping()) return;
    p.cancelBodyClick();
    p.resting = true;
    p.navigating = false;
    p.busyUntil = p.noticeUntil = p.nextAlarm = p.alarm = p.hello = p.met = p.walk = 0;
    p.notice.clear();
    p.playback = {};
    if (p.card) ShowWindow(p.card, SW_HIDE);
    p.last = nextLayout = 0;
    pins::confirmResult(p.e);
}
void readFromBar(const S &key, const S &turn) {
    if (!pins::store.acknowledge(key, turn)) return;
    for (auto &pet : pool)
        if (pet->e.id == turn && pet->pinKey() == pins::store.canonical(key))
            restAfterResult(*pet);
}
void receive(Pet &p, nav::Result result, bool wasFinished) {
    if (p.exitAt) return;
    p.navigating = false;
    p.busyUntil = 0;
    if (result != nav::Result::Failed && p.finished && wasFinished) {
        restAfterResult(p);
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
                pins::capture(target, id);
                auto pet = findId(id);
                if (pet && pet->generation == generation && !pet->request)
                    pet->e.target = target;
            });
        } catch (...) {
        }
    }).detach();
}
void greet(Pet &p) {
    if (!p.exitAt && !p.drag) {
        p.hello = ms();
        p.last = 0;
    }
}
void activate(Pet &p) {
    if (p.exitAt) return;
    if (p.e.id.starts_with("gallery-publication-") || !pref.navigate || (p.e.id.starts_with("sample-") && p.e.target.kind == nav::Kind::None)) {
        if (p.finished)
            restAfterResult(p);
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
    static LL nextVisibility=0;
    static bool hidden=false;
    if(!testing && now>=nextVisibility) {
        QUERY_USER_NOTIFICATION_STATE state{};
        hidden=SUCCEEDED(SHQueryUserNotificationState(&state)) &&
            (state==QUNS_RUNNING_D3D_FULL_SCREEN || state==QUNS_PRESENTATION_MODE);
        nextVisibility=now+200;
    }
    if (!testing && hidden) {
        for (auto &o : pool) {
            if(IsWindowVisible(o->body)) ShowWindow(o->body, SW_HIDE);
            if (o->card && IsWindowVisible(o->card))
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
                bound(p, {root->at.x + root->px((j % 2 ? -1.f : 1.f) * (78 + j / 4 * 59)),
                          root->at.y - root->px((j / 2 % 2) * 69.f)});
            }
        } else if (!p.drag && !p.exitAt && !p.sleeping()) {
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
                    if (k->sleeping() || k->drag || k->lift.landing(now) || p.lift.landing(now))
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
        bool idle = !p.exitAt && ((p.sleeping() && now - p.born > 1310) ||
                                 (p.finished && now - p.finished > 1450 && now - p.alarm > 3000 && now - p.met > 2400));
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
    case WM_NCHITTEST:
        return p.exitAt ? HTTRANSPARENT : DefWindowProcW(w, m, a, b);
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_RBUTTONUP:
        if (!p.exitAt) {
            auto root = p.mini ? findId(p.e.parent) : &p;
            if (root && !root->exitAt) petMenu::show(*root,q);
        }
        return 0;
    case WM_TIMER:
        if (a == 1 && p.pendingClick) {
            p.cancelBodyClick();
            if (!p.mini && p.pressGeneration == p.generation) greet(p);
        }
        return 0;
    case WM_LBUTTONDBLCLK:
    case WM_LBUTTONDOWN:
        if (!p.exitAt) {
            p.doublePress = m == WM_LBUTTONDBLCLK && w == p.body &&
                            p.pendingClick && p.pressGeneration == p.generation;
            p.cancelBodyClick();
            p.pressedClose = close;
            p.pressGeneration = p.generation;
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
        // Entering the exposed part of a note raises it without activating it.
        // Its owner also provides a target when another note fully covers it.
        if (p.card && IsWindowVisible(p.card) && !p.drag &&
            ((w==p.card && !p.readingCard) || (w==p.body && !p.closed)))
            SetWindowPos(p.card,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
        if (w == p.card && (!p.readingCard || p.overClose != close)) {
            p.readingCard = p.dirty = true;
            p.overClose = close;
            nextLayout = 0;
        }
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
                    boundTo(p, p.lift.follow(p.start, q, dx, dy, z), tokenbar::reserve(workArea(q)), z);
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
        if (w == p.card) {
            p.readingCard = p.overClose = false;
            p.dirty = true;
            nextLayout = 0;
            return 0;
        }
        p.closed = false;
        p.last = 0;
        return 0;
    case WM_LBUTTONUP:
        if (p.drag) {
            bool lifted = p.lift.held || p.lift.longPress(ms());
            putDown(p);
            ReleaseCapture();
            // A later turn can take over this body between button down and up.
            if (p.exitAt || p.pressGeneration != p.generation)
                return 0;
            if (lifted || p.moved || abs(q.x - p.press.x) + abs(q.y - p.press.y) > 4) {
                if (p.moved && !p.mini && !p.pressedClose) {
                    snap(p);
                    p.dirty = true;
                    nextLayout = 0;
                }
            } else if (p.pressedClose || close) {
                if (p.pressedClose && close) restAfterResult(p);
            } else if (p.mini) {
                if (auto parent = findId(p.e.parent)) {
                    if (!p.doublePress) p.pendingClick = SetTimer(w, 1, GetDoubleClickTime(), nullptr);
                    if (p.doublePress) integrated::open(*parent);
                    else greet(*parent);
                }
            } else if (p.doublePress || w == p.card) {
                integrated::open(p);
            } else {
                p.pendingClick = SetTimer(w, 1, GetDoubleClickTime(), nullptr);
                if (!p.pendingClick) greet(p);
            }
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
        if (!o->mini && o->idleSince() && !o->exitAt)
            idle.push_back(o.get());
    stable_sort(idle.begin(), idle.end(), [](auto a, auto b) { return a->idleSince() < b->idleSince(); });
    for (int i = pref.limit; i < int(idle.size()); i++)
        idle[i - pref.limit]->leave();
}
shared_ptr<packs::Art> assignedArt(int who, const S &id) {
    if (!id.empty() && packs::library.entries.contains(id)) {
        try {
            auto a = packs::library.current(id);
            if (a->supports(who)) return a;
        } catch (...) {} // Removed or unavailable packs must not prevent tasks from spawning.
    }
    return {};
}
void dress(Pet &p, const shared_ptr<packs::Art> &a) {
    if (p.art == a) return;
    p.art = a;
    p.job = rnd(int(a->jobs.size()));
    p.playback = {};
    p.celebration = a->variant(a->celebrations, "party." + to_string(p.party));
    p.remindPose = a->variant(a->reminders, "reminder." + to_string(p.reminder));
    p.dirty = true;
    p.last = nextLayout = 0;
}
bool assignCompanion(const S &key, const S &id) {
    auto &store = pins::store;
    if (!pins::validKey(key) || !store.visible(key) || store.canonical(key) != key) return false;
    int who = !key.starts_with("codex:");
    auto a = assignedArt(who,id);
    if (!id.empty() && !a) return false;
    if (id.empty()) store.companions.erase(key);
    else store.companions[key] = id;
    store.saveLocal();
    for (auto &item : store.items)
        if (item.key == key) item.lastCompanion.clear();
    for (auto &p : pool) {
        if (p->mini || p->exitAt || p->pinKey() != key) continue;
        if (!a) a = packs::forTask(who);
        dress(*p,a);
        for (auto &child : pool)
            if (child->mini && !child->exitAt && child->e.parent == p->e.id) dress(*child,a);
    }
    return true;
}
Pet *spawn(int who, Pet *parent, const POINT *from = nullptr, const S &preferred = {}, const S &key = {}) {
    loadArt();
    auto *p = pool.emplace_back(make_unique<Pet>()).get();
    p->mini = parent != nullptr;
    p->art = parent ? parent->art : assignedArt(who,pins::store.assigned(key));
    if (!p->art) p->art = packs::forTask(who, preferred);
    p->job = rnd(int(p->art->jobs.size()));
    if (!testing) {
        p->body = window(p);
        if (!p->body) {
            pool.pop_back();
            return nullptr;
        }
    }
    if (parent)
        bound(*p, parent->at);
    else {
        obstacles();
        place(*p, from ? *from : cursor(), !from);
    }
    p->origin = from ? p->mistAt(*from) : anchor();
    p->art->cue(parent ? HelperPop : Flight);
    return p;
}
void attach(Pet &p, Event e) {
    p.readingCard = p.overClose = false;
    p.cancelBodyClick();
    static unsigned long long generation = 0;
    p.generation = ++generation;
    p.playback = {};
    p.navigating = false;
    p.request = 0;
    p.busyUntil = p.noticeUntil = p.nextClick = 0;
    p.notice.clear();
    p.timeline={};
    p.e = move(e);
    p.activeAt = ms();
    p.taskStarted = p.sleeping() ? 0 : p.activeAt;
    if (!p.sleeping()) {
        if (!p.mini && pref.tokenBar) {
            const auto &live = pins::store.live;
            auto it = live.find(pins::rawKey(p.e.who, p.e.conversation));
            if (it != live.end() && it->second.id == p.e.id && it->second.active() && it->second.started > 0)
                p.taskStarted = it->second.started;
        }
        capture(p);
    }
    p.last = 0;
    if (!testing)
        SetTimer(host, 2, 32, nullptr);
    trim();
    nextLayout = 0;
}
void wake(Pet &p, Event e) {
    auto fixed = pins::store.assigned(p.pinKey());
    if (!fixed.empty()) {
        auto a = assignedArt(e.who, fixed);
        dress(p, a ? a : packs::forTask(e.who));
    }
    const bool wasSleeping = p.sleeping();
    if (p.card)
        ShowWindow(p.card, SW_HIDE);
    p.finished = p.alarm = p.nextAlarm = p.guide = p.met = p.child = p.walk = 0;
    p.helperCosts.clear();
    LL now = ms();
    if (!wasSleeping || now - p.born >= 1310)
        p.born = now - 1350;
    // The wave would mask the paper plane's first 480 ms. If recall is
    // still in flight, start the visual cue once the pet has landed.
    p.hello = wasSleeping ? 0 : now;
    p.wakeCuePending = wasSleeping;
    if (wasSleeping)
        p.guide = max(now, p.born + 1310);
    p.resting = false;
    p.restKey.clear();
    attach(p, move(e));
}
// Restoring a display must not synthesize a Begin in the log or token ledger.
Pet *recall(const pins::Item &item, POINT center) {
    if (!pref.pets || item.key.empty() ||
        (item.key.starts_with("claude-code:") && pins::store.conflict.contains(item.key.substr(12))))
        return nullptr;
    Event e{};
    bool working = pins::store.running(item, e);
    for (auto &o : pool) {
        if (o->mini || o->exitAt || o->pinKey() != item.key)
            continue;
        if (working && o->sleeping())
            wake(*o, move(e));
        return o.get();
    }
    if (!working) {
        e.who = item.who;
        e.id = "rest:" + item.key;
        e.target = pins::target(item);
        e.conversation = e.target.session;
    } else if (findId(e.id))
        return nullptr;
    auto p = spawn(item.who, nullptr, &center, item.lastCompanion, item.key);
    if (!p)
        return nullptr;
    if (!working)
        p->restKey = item.key;
    attach(*p, move(e));
    return p;
}
// Claude can publish the host-to-session link after a turn has already
// started. Keep the real working pet and retire any now-redundant sleeper.
void reconcileSleepers() {
    set<S> occupied;
    for (auto &o : pool)
        if (!o->exitAt && !o->mini && !o->sleeping())
            occupied.insert(o->pinKey());
    for (auto &o : pool) {
        if (o->exitAt || !o->sleeping())
            continue;
        auto key = o->pinKey();
        if (key.empty()) continue;
        if (!occupied.insert(key).second) {
            o->leave();
            continue;
        }
        // A live turn may already exist without a body, for example when
        // companions were disabled while the token bar continued watching.
        auto &items = pins::store.items;
        auto it = find_if(items.begin(), items.end(), [&](const pins::Item &item) { return item.key == key; });
        Event e{};
        if (it != items.end() && pins::store.running(*it, e) && !findId(e.id))
            wake(*o, move(e));
    }
}
void event(Event e) {
    if (!pref.pets)
        return;
    // A helper's authoritative usage can arrive after either body has
    // finished. Replace its own contribution instead of counting it twice.
    // Claude sidechains require message deduplication in the history reader.
    if (!e.parent.empty() && (e.phase == Begin || (e.phase >= Done && e.phase <= Abort))) {
        if (auto root = findId(e.parent); root && !root->mini && root->e.who == e.who) {
            if (e.phase == Begin && root->finished)
                return;
            auto [it, added] = root->helperCosts.try_emplace(e.id, Pet::HelperCost{e.conversation});
            auto &cost = it->second;
            if (!cost.session.empty() && !e.conversation.empty() && cost.session != e.conversation)
                return;
            auto &before = cost.tokens;
            if (!e.who && e.phase != Begin && e.tokens >= 0 && before != e.tokens) {
                root->child += e.tokens - max(0LL, before);
                before = e.tokens;
                root->dirty = true;
                nextLayout = 0;
            } else if (added)
                root->dirty = true;
        }
    }
    auto p = findId(e.id);
    LL now = ms();
    if (e.phase == Begin) {
        if (p)
            return;
        bool mini = !e.parent.empty();
        Pet *parent = mini ? findId(e.parent) : nullptr;
        if (mini && !parent)
            return;
        if (!mini && !e.conversation.empty()) {
            auto key = pins::conversationKey(e);
            for (auto &o : pool) {
                if (o->exitAt || o->mini || !o->idleSince() || o->e.who != e.who)
                    continue;
                if ((!key.empty() && o->pinKey() == key) ||
                    (o->restKey.empty() && o->e.conversation == e.conversation)) {
                    wake(*o, move(e));
                    return;
                }
            }
        }
        if (auto created = spawn(e.who, parent, nullptr, {}, pins::conversationKey(e)))
            attach(*created, move(e));
        return;
    }
    if (!p && e.phase <= Wait && e.parent.empty() && pref.tokenBar && !pool.empty()) {
        // A monitor that joined mid-turn may first see Work or Wait.
        reconcileSleepers();
        p = findId(e.id);
    }
    if (!p || p->sleeping())
        return;
    // A copied turn ID in a different rollout cannot finish or steer this pet.
    if (p->e.who != e.who ||
        (!p->e.conversation.empty() && !e.conversation.empty() && p->e.conversation != e.conversation))
        return;
    if (p->finished) {
        if (e.phase == p->e.phase && e.tokens >= 0) {
            p->e.tokens = e.tokens;
            p->e.reported = e.reported;
            p->dirty = true;
            nextLayout = 0;
        }
        // A later line of the same final message revises the result. It is
        // not a second completion: no sound, alarm or notification.
        if (e.revision && e.phase == Done && p->e.phase == Done && !e.summary.empty() && e.summary != p->e.summary) {
            p->e.summary = e.summary;
            p->dirty = true;
            nextLayout = 0;
        }
        return;
    }
    p->activeAt = now;
    p->e.context=e.context;
    if (e.phase == Guide) {
        p->wakeCuePending = false;
        p->art->cue(Guidance);
        p->guide = now;
    }
    if (e.phase == Detach) {
        p->leave();
        return;
    }
    if (e.phase <= Wait) {
        p->e.phase = e.phase;
        p->e.query=e.query;
        p->e.summary = e.phase == Wait ? e.summary : W{};
        // A bar enabled halfway through a task is seeded from this snapshot.
        if (e.tokens >= 0) {
            p->e.tokens = e.tokens;
            p->e.reported = e.reported;
        }
        if (!e.task.empty())
            p->e.task = move(e.task);
        return;
    }
    if (p->mini) {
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
    p->e.duration = e.duration >= 0 ? e.duration :
        p->taskStarted > 0 && now >= p->taskStarted ? now - p->taskStarted : -1;
    p->finished = now;
    p->party = rnd(4);
    p->celebration = p->art->variant(p->art->celebrations, "party." + to_string(p->party));
    p->nextAlarm = (e.phase == Done || e.phase == ChatEnd) ? now + 45000 : 0;
    p->dirty = true;
    p->met = p->guide = p->hello = 0;
    p->wakeCuePending = false;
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
    if(!e.update.empty()) {
        auto p=pets::findId(e.id);
        if(!p && pref.tokenBar && e.parent.empty()) {
            auto &s=pins::store;
            auto raw=pins::rawKey(e.who,e.conversation);
            auto it=s.live.find(raw);
            if(it!=s.live.end() && it->second.active() && it->second.id==e.id &&
               it->second.conversation==e.conversation) {
                if(s.visible(s.canonical(raw))) it->second.progress.add(e.updateAt,e.update);
                integrated::change(e);
            }
            return;
        }
        if(p && !p->finished && !p->mini && e.parent.empty() && p->e.who==e.who &&
           p->e.conversation==e.conversation && p->timeline.add(e.updateAt,e.update))
            integrated::change(e);
        return;
    }
    pins::event(e);
    pets::event(e);
    integrated::change(e);
}
void localizePets() {
    for (auto &o : pets::pool)
        o->dirty = true;
}
void togglePets() {
    bool wasWatching = watching;
    watching = pref.pets || pref.tokenBar;
    if (wasWatching != watching)
        scanId++;
    if (!pref.pets) {
        integrated::close();
        audio.stop();
        pets::pool.clear();
        KillTimer(host, 2);
    }
}
