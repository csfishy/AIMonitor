#pragma once
// Only --gallery-check runs this in its own process with a disposable library.
// Send messages directly to the trial HWND. Never move the desktop pointer.
void testGalleryTrial(shared_ptr<packs::Art> art, ofstream &log) {
    namespace trial = gallery::trial;
    auto expect = [&](bool ok, const char *name) {
        log << name << (ok ? " OK" : " FAIL") << endl;
        packs::require(ok, name);
    };
    packs::require(testing && !trial::active() && pets::pool.empty(), "Trial test requires an isolated session");
    struct Cleanup {
        ~Cleanup() { gallery::trial::stop(); }
    } cleanup;
    auto before = packs::library.config(), pinsBefore = pins::store.localJson();
    auto codex = packs::active[0], claude = packs::active[1];
    auto refs = art.use_count();
    auto sound = audio;
    LL start = ms();
    trial::start(packs::defaults[0], nullptr, start);
    HWND first = trial::window();
    expect(IsWindow(first) && trial::remaining(start) == 60, "Desktop trial starts with sixty seconds");
    trial::start(art, nullptr, start);
    HWND w = trial::window();
    expect(trial::active() && w && GetWindowThreadProcessId(w, nullptr) == GetCurrentThreadId() &&
               (w == first || !IsWindow(first)) && trial::current->pet.art == art,
           "Starting another trial replaces the previous companion");
    constexpr LONG_PTR styles = WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOPMOST;
    expect((GetWindowLongPtrW(w, GWL_EXSTYLE) & styles) == styles, "Trial overlay does not activate");

    auto point = [](float x, float y) { return MAKELPARAM(trial::current->pet.px(x), trial::current->pet.px(y)); };
    auto center = point(122, 175);
    SendMessageW(w, WM_MOUSEMOVE, 0, center);
    expect(trial::active() && trial::current->pet.closed, "Hover squints in desktop trial");
    SendMessageW(w, WM_MOUSELEAVE, 0, 0);
    expect(trial::active() && !trial::current->pet.closed, "Leaving the trial restores the eyes");
    SendMessageW(w, WM_LBUTTONDOWN, MK_LBUTTON, center);
    trial::tick(ms() + 350);
    bool held = trial::active() && trial::current->pet.lift.held;
    if (held)
        SendMessageW(w, WM_MOUSEMOVE, MK_LBUTTON, point(147, 165));
    SendMessageW(w, WM_LBUTTONUP, 0, center);
    expect(held && trial::active() && !trial::current->pet.lift.held && GetCapture() != w,
           "Trial lift and landing release pointer capture");

    auto body = [&](LL elapsed) {
        trial::tick(start + elapsed);
        packs::require(trial::active(), "Trial disappeared while animating");
        auto &pet = trial::current->pet;
        auto &img = pet.img;
        // Exclude the countdown so that its text alone cannot pass this check.
        vector<DWORD> pixels;
        for (int y = pet.px(130); y < min(pet.px(230), img.h); ++y)
            pixels.insert(pixels.end(), img.row(y), img.row(y) + img.w);
        packs::require(any_of(pixels.begin(), pixels.end(), [](DWORD p) { return p >> 24; }), "Blank trial frame");
        return pixels;
    };
    auto firstFrame = body(2000);
    packs::require(saveFile(L"gallery-trial.png", trial::current->pet.img.png()), "Save trial frame");
    expect(firstFrame != body(35000), "Trial renders different animated companion frames");
    trial::tick(start + 59999);
    expect(trial::active() && trial::remaining(start + 59999) == 1, "Trial remains active during its last second");
    trial::tick(start + 60000);
    expect(!trial::active() && !IsWindow(w), "Trial removes its window at sixty seconds");
    trial::start(art, nullptr, ms());
    w = trial::window();
    packs::require(w && GetWindowThreadProcessId(w, nullptr) == GetCurrentThreadId(), "Missing trial window");
    SendMessageW(w, WM_RBUTTONUP, 0, center);
    expect(!trial::active() && !IsWindow(w), "Right-click dismisses a trial early");
    trial::start(art, nullptr, ms());
    w = trial::window();
    packs::require(w && GetWindowThreadProcessId(w, nullptr) == GetCurrentThreadId(), "Missing trial window");
    auto close = point(165, 264);
    SendMessageW(w, WM_LBUTTONDOWN, MK_LBUTTON, close);
    SendMessageW(w, WM_LBUTTONUP, 0, close);
    expect(!trial::active() && !IsWindow(w) && GetCapture() != w, "Trial badge closes without leaving capture");
    trial::stop();
    expect(audio.priority == sound.priority && audio.until == sound.until && audio.nextPickup == sound.nextPickup,
           "Desktop trial leaves the audio channel alone");
    expect(art.use_count() == refs && pets::pool.empty() && packs::library.config() == before &&
               pins::store.localJson() == pinsBefore && packs::active[0] == codex && packs::active[1] == claude,
           "Trial releases artwork without changing live companions, library, pins or provider choices");
}
