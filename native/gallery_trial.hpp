#pragma once

// A trial borrows the renderer and Lift physics, never a live companion's
// event, HWND, scheduler or audio channel. All entry points run on the UI thread.
namespace gallery::trial {
constexpr LL lifetime = 60000;
constexpr wchar_t klass[] = L"AiNative.GalleryTrial";
struct Session {
    pets::Pet pet;
    HWND popup{}, owner{};
    LL started = 0;
    bool overClose = false;
};
unique_ptr<Session> current;

HWND window() { return current ? current->popup : nullptr; }
bool active() { return window() != nullptr; }
int remaining(LL now) {
    return current ? int((clamp(current->started + lifetime - now, 0LL, lifetime) + 999) / 1000) : 0;
}
void stop() {
    // Detach first. Releasing capture and destroying a window dispatch nested messages.
    auto last = move(current);
    if (last && last->popup) {
        if (GetCapture() == last->popup)
            ReleaseCapture();
        DestroyWindow(last->popup);
    }
}

// The trial badge is below the feet, so it stays clear of the flying letter,
// celebration stars and sleep marks. Keep the badge reachable at the edges.
void position(pets::Pet &p, POINT q, POINT monitor) {
    auto area = tokenbar::reserve(workArea(monitor));
    p.z = dpiAt(monitor);
    auto fit = [](long x, long a, long b) { return a <= b ? clamp(x, a, b) : (a + b) / 2; };
    p.at = {fit(q.x, area.left + p.px(96), area.right - p.px(96)),
            fit(q.y, area.top + p.px(190), area.bottom - p.px(40))};
}
void placeBeside(Session &s) {
    auto &p = s.pet;
    RECT dialog{};
    POINT seed = cursor();
    if (s.owner && GetWindowRect(s.owner, &dialog))
        seed = {(dialog.left + dialog.right) / 2, (dialog.top + dialog.bottom) / 2};
    else
        dialog = {seed.x, seed.y, seed.x, seed.y};
    RECT area = tokenbar::reserve(workArea(seed));
    p.z = dpiAt(seed);
    int pad = p.px(106);
    POINT best{};
    int bestCost = INT_MAX;
    for (long x : {dialog.right + pad, dialog.left - pad, area.right - pad, area.left + pad})
        for (int dy : {65, 290, -160, 515, -385}) {
            position(p, {x, seed.y + p.px(float(dy))}, seed);
            RECT body{p.at.x - p.px(82), p.at.y - p.px(170), p.at.x + p.px(82), p.at.y + p.px(38)};
            int cost = intersects(body, dialog) ? 1 : 0;
            for (auto &live : pets::pool) {
                RECT card{};
                if (intersects(body, live->bounds(live->at)) ||
                    (live->card && IsWindowVisible(live->card) && GetWindowRect(live->card, &card) &&
                     intersects(body, card)))
                    cost += 2;
            }
            if (cost < bestCost) {
                best = p.at;
                bestCost = cost;
            }
            if (!cost)
                return;
        }
    p.at = best;
}

void badge(const Session &s, LL now) {
    int seconds = remaining(now);
    Color accent = seconds <= 5 ? 0xffc584 : 0x94f3e2;
    rect(65, 250, 114, 28, 14, 0x111c31, .92f, 0x869ab0, 1);
    star(79, 264, 4.5f, accent);
    label(tr(L"Trial ", L"試用 ") + format(L"{}:{:02}", seconds / 60, seconds % 60),
          87, 249, 66, 29, 0xffffff, 12, true, 1);
    dot(165, 264, 10, s.overClose ? 0xe46776 : 0xffffff, s.overClose ? 1.f : .15f);
    line(161.5f, 260.5f, 168.5f, 267.5f, 0xffffff, 1.5f);
    line(161.5f, 267.5f, 168.5f, 260.5f, 0xffffff, 1.5f);
}
void draw(Session &s, LL now) {
    auto &p = s.pet;
    auto &art = *p.art;
    LL age = max(0LL, now - s.started), phase = age % 20000;
    int sequence = int(age / 20000);
    // Each twenty-second scene tells one little story. All cues are visual.
    p.born = now - phase;
    p.activeAt = now;
    p.job = int((sequence * 2 + int(phase >= 7150)) % art.jobs.size());
    p.guide = phase >= 5200 && phase < 7150 ? p.born + 5200 : 0;
    p.finished = phase >= 13750 && phase < 16900 ? p.born + 13750 : 0;
    p.party = sequence;
    if (p.finished)
        p.celebration = art.celebrations.empty() ? "success" : art.celebrations[sequence % art.celebrations.size()];
    if (age < 650)
        p.hello = s.started;
    if (age >= lifetime - 650)
        p.hello = s.started + lifetime - 650;

    bool landing = p.lift.landing(now);
    bool lifted = p.lift.held || (landing && now - p.lift.dropped < pets::Lift::impact);
    auto monitor = workArea(p.at);
    bool left = p.at.x > (monitor.left + monitor.right) / 2;
    constexpr float x = 122, y = 242;
    auto &image = p.img;
    image.begin(p.px(244), p.px(282), p.z);
    try {
        if (lifted)
            p.lift.paint(art, now, p.at, p.z, x, y);
        else {
            bool asleep = phase >= 16900 && now - p.hello >= 650 && !landing;
            float settle = p.lift.squash(now);
            Transform land(Mat::Scale(1 + settle, 1 - settle, {x, y}));
            if (asleep)
                pets::sleepingPose(p, phase - 16900, x, y, 128, left);
            else {
                float pop = min(1.f, age / 480.f);
                float size = 128 * (1 - .65f * (1 - pop) * (1 - pop) + .065f * sinf(pop * 3.14159f));
                if (pop < 1)
                    mist(p.e.who, x, y - 47, 50 * (1 - pop), age / 1000.f);
                pets::animate(p, now, x, y, size, left, p.closed || age % 4310 < 135, false);
            }
        }
        badge(s, now);
    } catch (...) {
        rt->EndDraw(); // The shared render target must remain usable by the settings panel.
        throw;
    }
    image.finish();
    image.present(s.popup, p.at.x - p.px(122), p.at.y - p.px(246));
}

void tick(LL now) {
    if (!active())
        return;
    if (!remaining(now) || (current->owner && !IsWindow(current->owner))) {
        stop();
        return;
    }
    try {
        auto &p = current->pet;
        if (p.drag && !p.lift.held && p.lift.longPress(now))
            p.lift.pick(now, p.start);
        draw(*current, now);
    } catch (...) {
        stop();
    }
}

LRESULT CALLBACK proc(HWND w, UINT msg, WPARAM a, LPARAM b) {
    if (w != window())
        return DefWindowProcW(w, msg, a, b);
    auto &s = *current;
    auto &p = s.pet;
    POINT q{GET_X_LPARAM(b), GET_Y_LPARAM(b)};
    bool close = q.x >= p.px(151) && q.x < p.px(179) && q.y >= p.px(250) && q.y < p.px(278);
    switch (msg) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_CLOSE:
    case WM_RBUTTONUP:
        stop();
        return 0;
    case WM_NCDESTROY:
        current.reset();
        break;
    case WM_DISPLAYCHANGE:
    case WM_DPICHANGED:
        position(p, p.at, p.at);
        return 0;
    case WM_LBUTTONDOWN:
        p.pressedClose = close;
        p.drag = !close;
        if (p.drag) {
            p.start = p.at;
            ClientToScreen(w, &q);
            p.press = q;
            p.lift.pressed = ms();
        }
        SetCapture(w);
        return 0;
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT ev{sizeof(ev), TME_LEAVE, w};
        TrackMouseEvent(&ev);
        s.overClose = close && !p.drag;
        p.closed = q.y < p.px(248);
        if (p.drag && ClientToScreen(w, &q)) {
            int dx = q.x - p.press.x, dy = q.y - p.press.y;
            if (!p.lift.held && abs(dx) + abs(dy) > p.px(4))
                p.lift.pick(ms(), p.start);
            if (p.lift.held)
                position(p, p.lift.follow(p.start, q, dx, dy, dpiAt(q)), q);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        p.closed = s.overClose = false;
        return 0;
    case WM_LBUTTONUP:
        if (p.pressedClose && close) {
            stop();
            return 0;
        }
        if (p.drag && !p.lift.held)
            p.hello = ms();
        [[fallthrough]];
    case WM_CANCELMODE:
    case WM_CAPTURECHANGED:
        p.drag = p.pressedClose = false;
        p.lift.release(ms());
        if (msg != WM_CAPTURECHANGED && GetCapture() == w)
            ReleaseCapture();
        return 0;
    }
    return DefWindowProcW(w, msg, a, b);
}

void start(shared_ptr<packs::Art> art, HWND owner, LL now) {
    packs::require(art && !art->jobs.empty(), "Invalid preview companion");
    stop();
    static const ATOM registered = [] {
        WNDCLASSW wc{};
        wc.lpfnWndProc = proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
        wc.lpszClassName = klass;
        return RegisterClassW(&wc);
    }();
    packs::require(registered != 0, "Cannot register trial window");
    auto next = make_unique<Session>();
    next->pet.e.who = art->supports(0) ? 0 : 1;
    next->pet.art = move(art);
    next->started = now;
    next->owner = owner;
    placeBeside(*next);
    // No owner relationship: minimizing Settings must not hide the trial.
    next->popup = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOPMOST,
                                  klass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    packs::require(next->popup != nullptr, "Cannot create trial window");
    current = move(next);
    tick(now);
    // A launcher may supply SW_HIDE for the process's first ShowWindow call.
    // Only retry if UpdateLayeredWindow already committed the painted surface.
    RECT r{};
    if (active() && !IsWindowVisible(window()) && GetWindowRect(window(), &r) &&
        r.right - r.left == current->pet.img.w && r.bottom - r.top == current->pet.img.h)
        SetWindowPos(window(), HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    if (!active() || !IsWindowVisible(window())) {
        stop();
        throw runtime_error("Cannot show trial companion");
    }
}
} // namespace gallery::trial
