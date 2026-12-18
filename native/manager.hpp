#pragma once
#include <future>
namespace creator {
HWND page{};
void open(HWND);
void fit();
bool active() {
    return page && (GetWindowLongPtrW(page, GWL_STYLE) & WS_VISIBLE);
}

} // namespace creator
namespace manager {
using namespace packs;
constexpr wchar_t klass[] = L"AiNative.CompanionCenter";
HWND window{};
bool viewerOnly = false;
Surface screen, animation;
BoxF animatedArea{};
constexpr UINT animate = 17;
float zoom = 1;
struct Button {
    int code;
    BoxF area;
};
enum Command {
    All = 1,
    Favorites,
    Import,
    Export,
    Remove,
    Versions,
    Star,
    Flip,
    Listen,
    Pose,
    Next,
    Prev,
    Stage,
    Apply0,
    Apply1,
    Candidate0,
    Candidate1,
    Mode0,
    Mode1,
    PageUp,
    PageDown,
    Reset0,
    Reset1,
    Reload,
    CheckLocal,
    Details,
    CreatePack,
    Card = 100
};
vector<Button> buttons;
vector<S> listing;
map<S, Sprite> icons;
shared_ptr<Art> selected;
S id;
int scroll = 0, rows = 4, hover = 0, down = 0, focus = 0, action = 0;
bool favorites = false, left = false, busy = false;
LL started = 0;
float px = 0, py = 0, stageX = 0, stageY = 0;
pets::Lift lift;
W message;
struct Choice {
    S key;
    W name;
};
vector<Choice> choices;
void status(W text) {
    message = move(text);
}
void refreshList() {
    listing.clear();
    for (auto &[key, item] : library.entries)
        if (!favorites || item.favorite)
            listing.push_back(key);
    scroll = clamp(scroll, 0, max(0, int(listing.size()) - rows));
}
W actionName(const Art &a, const S &key, W fallback = {}) {
    if (auto it = a.actions.find(key); it != a.actions.end()) {
        auto &act = it->second;
        if (zh() && !act.chinese.empty())
            return act.chinese;
        if (!act.english.empty())
            return act.english;
    }
    if (!fallback.empty())
        return fallback;
    static const map<S, pair<W, W>> names = {{"starlight", {L"Starlight laptop", L"星光筆電"}},
                                             {"party.0", {L"Hearts", L"愛心慶祝"}},
                                             {"party.1", {L"Confetti", L"彩帶慶祝"}},
                                             {"party.2", {L"Stars", L"星光慶祝"}},
                                             {"party.3", {L"Jump", L"開心跳躍"}},
                                             {"meeting.1", {L"High five", L"擊掌"}},
                                             {"meeting.2", {L"Paper plane", L"傳紙飛機"}},
                                             {"meeting.3", {L"Carry a box", L"一起搬箱子"}},
                                             {"meeting.4", {L"Team machining", L"一起操作機器"}},
                                             {"meeting.5", {L"Sweep together", L"一起打掃"}},
                                             {"meeting.6", {L"Greeting", L"互相打招呼"}},
                                             {"reminder.1", {L"Sway", L"搖擺提醒"}},
                                             {"reminder.2", {L"Shuffle", L"踏步提醒"}}};
    auto it = names.find(key == "work.starlight" ? "starlight" : key);
    if (it != names.end())
        return zh() ? it->second.second : it->second.first;
    return tr(L"Custom action ", L"自訂動作 ") + to_wstring(choices.size());
}
void selectId(S key) {
    shared_ptr<Art> a;
    try {
        a = library.current(key);
    } catch (...) {
        selected.reset();
        id = key;
        choices.clear();
        return;
    }
    selected = a;
    id = key;
    choices = {{"idle", tr(L"Idle", L"待機")}};
    for (auto &job : a->jobs) {
        static const map<S, pair<W, W>> jobs = {
            {"work.original", {L"Original", L"日常工作"}}, {"work.desktop", {L"Computer", L"操作電腦"}},
            {"work.sweep", {L"Sweeping", L"大掃除"}},      {"work.write", {L"Writing", L"寫作"}},
            {"work.water", {L"Watering", L"澆花"}},        {"work.bake", {L"Baking", L"烘焙"}},
            {"work.machine", {L"Machine", L"操作機器"}}};
        auto it = jobs.find(job);
        W name = it == jobs.end() ? W() : (zh() ? it->second.second : it->second.first);
        choices.push_back({job, tr(L"Work · ", L"工作 · ") + actionName(*a, job, name)});
    }
    choices.push_back({"guidance", tr(L"Guidance", L"收到引導")});
    choices.push_back({"mini", tr(L"Helper", L"子精靈")});
    choices.push_back({"carried", tr(L"Lift", L"拎起")});
    choices.push_back({"success", tr(L"Complete", L"完成")});
    choices.push_back({"reminder.0", tr(L"Reminder", L"久候提醒")});
    choices.push_back({"meeting.0", tr(L"Together", L"雙人互動")});
    choices.push_back({"wait", tr(L"Waiting", L"等候")});
    if (a->actions.contains("carry"))
        choices.push_back({"carry", tr(L"Carrying", L"搬運")});
    if (a->actions.contains("wave"))
        choices.push_back({"wave", tr(L"Wave", L"揮手")});
    if (a->actions.contains("blink"))
        choices.push_back({"blink", tr(L"Blink", L"瞇眼")});
    for (auto &[k, v] : a->actions)
        if ((k.starts_with("party.") || k.starts_with("reminder.") || k.starts_with("meeting.")) &&
            k != "meeting.0" && k != "reminder.0")
            choices.push_back({k, actionName(*a, k)});
    for (auto &c : choices)
        c.name = actionName(*a, c.key, c.name);
    action = 1;
    started = ms();
    lift = {};
}
void reveal(S key) {
    refreshList();
    auto it = find(listing.begin(), listing.end(), key);
    if (it == listing.end()) {
        if (listing.empty()) {
            selected.reset();
            id.clear();
            return;
        }
        it = listing.begin();
    }
    auto index = int(it - listing.begin());
    if (index < scroll || index >= scroll + rows)
        scroll = index;
    refreshList();
    selectId(listing[index]);
}
void init() {
    message = warning;
    icons.clear();
    left = favorites = false;
    down = hover = focus = scroll = 0;
    lift = {};
    reveal(library.selected(0));
}
void thumbnail(const S &item) {
    if (icons.contains(item) || library.entries.at(item).effective().failed)
        return;
    auto a = library.current(item);
    Surface tmp;
    tmp.begin(120, 120);
    a->paint("idle", 0, 60, 116, 110, false, false);
    tmp.finish();
    Sprite b;
    b.w = b.h = 120;
    b.pixels.assign(tmp.bits, tmp.bits + 14400);
    b.upload();
    vector<DWORD>().swap(b.pixels);
    icons[item] = move(b);
}
int target(float x, float y) {
    for (auto &b : buttons)
        if (hit(b.area, x, y))
            return b.code;
    return 0;
}
void buttonFace(float x, float y, float w, float h, const W &text, bool chosen, bool enabled, bool solid,
                bool over, bool focused, bool remove) {
    auto &p = ui::colors;
    auto color = enabled ? (chosen || over ? p.accent : p.ink) : p.muted;
    if (remove && enabled)
        color = pref.light ? 0xb74142 : 0xff9394;
    rect(x, y, w, h, 7,
         solid && enabled ? p.accent
         : chosen || over ? p.selected
                          : p.surface,
         1, chosen || over || focused ? p.accent : p.edge, focused ? 2.f : 1.f);
    label(text, x + 4, y, w - 8, h, solid && enabled ? p.field : color, 13, chosen || solid, 1);
    if (!enabled)
        rect(x, y, w, h, 7, p.field, .52f);
}
void button(int code, float x, float y, float w, float h, W text, bool chosen = false, bool enabled = true,
            bool solid = false) {
    if (enabled)
        buttons.push_back({code, box(x, y, w, h)});
    bool over = enabled && (hover == code || down == code);
    buttonFace(x, y, w, h, text, chosen, enabled, solid, over, focus == code, code == Remove);
}
void preview(float x, float y, float w, float h) {
    auto &p = ui::colors;
    auto &a = *selected;
    auto &c = choices[action];
    LL now = ms(), t = now - started;
    float mid = x + w / 2, bottom = y + h / 2 + 80;
    stageX = mid;
    stageY = bottom;

    rect(x, y, w, h, 12, pref.light ? 0xeaf4fa : 0x112b31);
    Clip clip(box(x, y, w, h));
    for (float dx = 18; dx < w; dx += 22)
        for (float dy = 18; dy < h; dy += 22)
            dot(x + dx, y + dy, 1, p.accent, .14f);
    dot(mid, bottom - 3, 76, p.accent, .12f, 9);
    float size = min(174.f, h - 42);
    bool shut = hover == Stage && abs(px - mid) < 72 && py > bottom - size && py < bottom;
    bool landing = lift.landing(now);
    if (lift.held || (landing && now - lift.dropped < pets::Lift::impact)) {
        float f = lift.held ? 0.f : clamp(float(now - lift.dropped) / pets::Lift::impact, 0.f, 1.f);
        float cx = px + (mid - px) * f, cy = py + (bottom - 99 - py) * f;
        lift.paint(a, now, {long(cx), long(cy)}, 1, cx, cy + 91);
    } else {
        float squash = landing ? lift.squash(now) : 0;
        Transform settle(Mat::Scale(1 + squash, 1 - squash, {mid, bottom}));
        auto key = c.key;
        if (key == "carried") {
            Transform grip(Mat::Translation(mid, bottom - 118));
            a.paint(key, t, 0, 0, 146, left, false, 0, true);
        } else if (key == "idle" || key == "blink" || key == "wave") {
            a.paint(key, t, mid, bottom, size, left, shut);
        } else {
            static pets::Pet simulated;
            auto &p = simulated;
            p.art = selected;
            p.born = now - t;
            p.activeAt = now;
            p.hello = p.exitAt = p.guide = p.walk = p.met = p.alarm = p.finished = 0;
            p.e.phase = Begin;
            p.lift = lift;
            p.mini = key == "mini";
            p.job = key.starts_with("work.") ? action - 1 : 0;
            auto index = [&](int cap) {
                return key.back() >= '0' && key.back() < '0' + cap ? key.back() - '0' : 0;
            };
            if (key == "guidance")
                p.guide = now - t % 1950;
            if (key == "wait")
                p.e.phase = Wait;
            if (key == "carry") {
                p.walk = now - t % 820;
                p.at.x = left ? -1 : 1;
            }
            if (key.starts_with("meeting.")) {
                p.met = now - t % 2400;
                p.meeting = index(7);
            }
            if (key.starts_with("party.") || key == "success") {
                p.finished = now - t % 4200;
                p.party = index(4);
                p.celebration = key;
            }
            if (key.starts_with("reminder.")) {
                p.finished = now - 45000;
                p.alarm = now - t % 2900;
                p.reminder = index(3);
                p.remindPose = key;
            }
            float factor = size / 128.f;
            Transform stage(Mat::Scale(factor, factor) * Mat::Translation(mid, bottom));
            if (p.met) {
                p.side = 1;
                pets::animate(p, now, -45, 0, 128, false, shut, false);
                p.side = -1;
                pets::animate(p, now, 45, 0, 128, true, shut, false);
            } else
                pets::animate(p, now, 0, p.mini ? -22.f : 0.f, p.mini ? 69.f : 128.f, left, shut, false);
            p.art.reset();
        }
    }
    bool own = a.actions.contains(c.key) && a.actions.at(c.key).duration;
    W kind = own ? tr(L"Pack animation", L"模組動作")
             : c.key == "mini" || c.key == "carried" || c.key.starts_with("meeting.")
                 ? tr(L"Shared motion", L"共用效果")
                 : tr(L"Fallback", L"替代動作");
    label(kind, x + 14, y + 8, 168, 22, p.accent, 12, true);
    label(tr(L"Drag to lift  ·  Hover to squint", L"按住拖曳試拎  ·  滑鼠移入瞇眼"), x + 8, y + h - 28, w - 16, 22,
          p.muted, 12, false, 1);
}
float centerZoom(int width, int height, float dpi) {
    return min({dpi, width / 920.f, height / 640.f});
}
BoxF pageBounds(float w, float h) {
    return {22.f, 65.f, w - 22.f, h - 12.f};
}
BoxF pageSlot(float w) {
    return box(w - 316, 14, 142, 36);
}
BoxF toolSlot(float w) {
    return box(w - 162, 14, 140, 36);
}
void pageHeader(float w, const W &title, const W &hint) {
    auto &p = ui::colors;
    label(title, 24, 14, w - 645, 35, p.ink, 23, true);
    label(hint, w - 610, 17, 273, 30, p.muted, 12, false, 2);
}
void render(int width, int height, float dpi) {
    auto &p = ui::colors;
    zoom = centerZoom(width, height, dpi);
    float w = width / zoom, h = height / zoom;
    auto bounds = pageBounds(w, h);
    float split = clamp(w * .355f, 326.f, 460.f), r = split + 18, rw = bounds.right - r;
    rows = max(1, int((h - 237) / 83));
    refreshList();
    for (int i = scroll; i < min(int(listing.size()), scroll + rows); i++)
        try {
            thumbnail(listing[i]);
        } catch (...) {
        }
    buttons.clear();
    screen.begin(width, height, zoom);
    rect(0, 0, w, h, 0, p.field);
    pageHeader(w, tr(L"Companion Center", L"精靈管理中心"),
               demo ? tr(L"Demo  ·  Session only", L"示範模式  ·  本次設定不會儲存")
                    : tr(L"Local library  ·  Offline ready", L"本機模組庫  ·  可離線使用"));
    auto page = pageSlot(w), tool = toolSlot(w);
    button(CreatePack, page.left, page.top, page.right - page.left, page.bottom - page.top,
           tr(L"Create & share", L"創作與分享"));
    button(Import, tool.left, tool.top, tool.right - tool.left, tool.bottom - tool.top,
           tr(L"＋ Import pack", L"＋ 匯入模組"), false, true, true);
    for (int i = 0; i < 2; i++) {
        float width = (bounds.right - bounds.left - 14) / 2, x = bounds.left + i * (width + 14);
        rect(x, bounds.top, width, 67, 10, p.surface, 1, p.edge, 1);
        dot(x + 18, 86, 5, i ? 0xef9659 : 0x2cbdad);
        label(ui::provider(i), x + 30, 74, 100, 23, p.ink, 14, true);
        int candidates = 0;
        for (auto &[key, item] : library.entries)
            if (item.favorite && (item.mask & (1 << i)))
                ++candidates;
        W info = candidates ? tr(L"Random favorites · ", L"從收藏隨機挑選 · ") + to_wstring(candidates)
                            : tr(L"Empty pool · using default", L"空名單 · 使用內建精靈");
        label(library.shuffle[i] ? info : clean(wide(active[i]->name)), x + 15, 97, width - 208, 24, p.muted, 13);
        button(Mode0 + i, x + width - 193, 83, 96, 30,
               library.shuffle[i] ? tr(L"Random", L"隨機") : tr(L"Fixed", L"固定"), library.shuffle[i]);
        button(Reset0 + i, x + width - 89, 83, 76, 30, tr(L"Default", L"還原內建"));
    }
    button(All, 22, 148, (split - 30) / 2, 34,
           tr(L"My packs", L"我的精靈") + L"  " + to_wstring(library.entries.size()), !favorites);
    button(Favorites, 30 + (split - 30) / 2, 148, (split - 30) / 2, 34, tr(L"★ Favorites", L"★ 我的收藏"),
           favorites);
    for (int i = 0; i < rows && i + scroll < int(listing.size()); i++) {
        auto key = listing[i + scroll];
        auto &entry = library.entries.at(key);
        auto &v = entry.effective();
        float y = 195 + i * 83.f;
        bool on = id == key;
        buttons.push_back({Card + i, box(22, y, split - 22, 74)});
        rect(22, y, split - 22, 74, 10, on || hover == Card + i ? p.selected : p.surface, 1,
             on || focus == Card + i ? p.accent : p.edge, on || focus == Card + i ? 2.f : 1.f);
        if (icons.contains(key))
            icons.at(key).paint(box(30, y + 5, 64, 64), box(0, 0, 120, 120));
        auto name = entry.broken() ? tr(L"⚠ Repair · ", L"⚠ 異常 · ") + entry.title : entry.title;
        label(name, 103, y + 10, split - 144, 25, p.ink, 15, true);
        label((entry.builtin() ? tr(L"Built-in", L"內建") : tr(L"Local", L"本機")) + L"  ·  v" + wide(v.ver), 103,
              y + 36, split - 128, 23, p.muted, 12);
        if (entry.favorite)
            label(L"★", split - 36, y + 18, 30, 32, p.warn, 18, true, 1);
    }
    if (listing.empty())
        label(tr(L"Star a pack to see it here.", L"按下星號即可將精靈加入收藏。"), 28, 210, split - 40, 58,
              p.muted, 13, false, 1, true);
    label(tr(L"Drop a pack or folder here", L"拖放模組或資料夾至此"), 24, h - 42, split - 107, 32, p.muted, 12);
    button(PageUp, split - 74, h - 42, 33, 30, L"↑", false, scroll > 0);
    button(PageDown, split - 36, h - 42, 33, 30, L"↓", false, scroll + rows < int(listing.size()));
    rect(r, 148, rw, bounds.bottom - 148, 12, p.surface, 1, p.edge, 1);
    if (!id.empty() && library.entries.at(id).broken()) {
        button(Reload, r + rw - 237, 165, 109, 32, tr(L"Reload", L"重新載入"));
        if (!selected) {
            button(Import, r + 18, 165, 150, 32, tr(L"Repair pack", L"匯入原檔修復"));
            button(Remove, r + rw - 118, 165, 100, 32, tr(L"Remove", L"移除"));
        }
    }
    if (selected) {
        auto &entry = library.entries.at(id);
        auto &v = entry.effective();
        float x = r + 18, len = rw - 36;
        label(clean(wide(selected->name)), x, 158, len - 242, 29, p.ink, 18, true);
        label(clean(wide(selected->author)) + L"   ·   " + wide(v.ver) + L"   ·   " +
                  clean(wide(selected->license)) +
                  (v.bytes ? L"   ·   " + to_wstring((v.bytes + 1023) / 1024) + L" KiB" : L""),
              x, 186, len - (entry.broken() ? 232 : 104), 22, p.muted, 12);
        button(Star, r + rw - 118, 165, 100, 32,
               entry.favorite ? tr(L"★ Saved", L"★ 已收藏") : tr(L"☆ Save", L"☆ 加入收藏"), entry.favorite);
        animatedArea = box(x, 217, len, h - 425);
        buttons.push_back({Stage, animatedArea});
        preview(x, 217, len, h - 425);
        float y = h - 197;
        button(Prev, x, y, 32, 31, L"‹");
        button(Pose, x + 38, y, len - 278, 31, choices[action].name + L"  ▾");
        button(Next, x + len - 234, y, 32, 31, L"›");
        button(Flip, x + len - 195, y, 92, 31, tr(L"Mirror", L"左右翻轉"), left, selected->mirror);
        button(Listen, x + len - 96, y, 96, 31, tr(L"♪ Listen", L"♪ 試聽"));
        float half = (len - 10) / 2;
        for (int i = 0; i < 2; i++) {
            float bx = x + i * (half + 10);
            bool ok = selected->supports(i), applied = !library.shuffle[i] && library.selected(i) == id;
            button(Apply0 + i, bx, y + 43, half, 33,
                   (applied ? tr(L"✓ In use · ", L"✓ 使用中 · ") : tr(L"Apply to ", L"套用至 ")) + ui::provider(i),
                   applied, ok, ok && !applied);
            bool checked = entry.favorite && (entry.mask & (1 << i));
            button(Candidate0 + i, bx, y + 84, half, 29,
                   (checked ? W(L"☑  ") : W(L"☐  ")) + ui::provider(i) + tr(L" random pool", L" 隨機名單"),
                   checked, ok);
        }
        float unit = (len - 32) / 5;
        button(Details, x, y + 124, unit, 29, tr(L"Details", L"詳細資料"));
        button(CheckLocal, x + unit + 8, y + 124, unit, 29, tr(L"Update file", L"檢查更新檔"), false,
               !entry.builtin());
        button(Versions, x + (unit + 8) * 2, y + 124, unit, 29, tr(L"Rollback", L"還原舊版"), false,
               entry.versions.size() > 1);
        button(Export, x + (unit + 8) * 3, y + 124, unit, 29, tr(L"Export", L"匯出"), false, !entry.builtin());
        button(Remove, x + (unit + 8) * 4, y + 124, unit, 29, tr(L"Remove", L"移除"), false, !entry.builtin());
        label(message.empty() ? tr(L"Changes apply to new companions only.", L"變更只會套用至新出現的精靈。")
                              : message,
              x, y + 157, len, 23, p.muted, 12);
    } else
        label(id.empty() ? tr(L"Select a companion to preview", L"選取精靈後即可預覽")
                         : tr(L"Unavailable. Reload or import the original pack.",
                              L"模組異常，請重新載入或匯入原始檔案。"),
              r + 16, 200, rw - 32, 100, p.muted, 16, true, 1);
    screen.finish();
}

int popup(const vector<W> &items, int checked = -1) {
    HMENU menu = CreatePopupMenu();
    for (int j = 0; j < int(items.size()); ++j)
        AppendMenuW(menu, MF_STRING | (j == checked ? MF_CHECKED : 0), j + 1, items[j].c_str());
    POINT at = cursor();
    int n = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, at.x, at.y, 0, window, nullptr);
    DestroyMenu(menu);
    return n - 1;
}
bool ask(W text) {
    return MessageBoxW(window, text.c_str(), tr(L"Companion Center", L"精靈管理中心").c_str(),
                       MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES;
}
struct Cancelled {};
bool processing = false, cancelRequested = false;
template <class F> auto background(W progress, F fn, bool cancellable = true) {
    struct Scope {
        W title;
        Scope(W text) {
            processing = true;
            cancelRequested = false;
            if (window) {
                wchar_t old[256]{};
                GetWindowTextW(window, old, 256);
                title = old;
                SetWindowTextW(window, text.c_str());
                status(text);
                InvalidateRect(window, nullptr, FALSE);
            }
        }
        ~Scope() {
            processing = false;
            message.clear();
            if (window)
                SetWindowTextW(window, title.c_str());
        }
    } guard(progress);
    auto job = std::async(std::launch::async, [task = move(fn)]() mutable {
        verify(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        struct Apartment {
            ~Apartment() {
                wic.Reset();
                CoUninitialize();
            }
        } apartment;
        verify(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)));
        deferTextures = true;
        return task();
    });
    if (window)
        while (job.wait_for(chrono::milliseconds(8)) != future_status::ready) {
            MSG msg{};
            for (int i = 0; i < 32 && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE); i++) {
                if (msg.message == WM_QUIT) {
                    PostQuitMessage(int(msg.wParam));
                    cancelRequested = true;
                    job.wait();
                    break;
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
    auto result = job.get();
    if (cancellable && cancelRequested)
        throw Cancelled{};
    return result;
}
void importFile(fs::path path, bool confirm = true, bool update = false) {
    struct Prepared {
        Files data;
        shared_ptr<Art> art;
        S hash;
        bool matches;
    };
    auto prepared = background(tr(L"Checking pack… (Esc to cancel)", L"正在驗證模組…（Esc 取消）"),
                               [path, root = library.root] {
                                   auto data = collect(path);
                                   auto art = decode(data, -1);
                                   auto hash = fingerprint(data);
                                   bool matches = root.empty();
                                   if (!matches)
                                       try {
                                           matches = collect(root / L"Packs" / wide(hash)) == data;
                                       } catch (...) {
                                       }
                                   return Prepared{move(data), move(art), hash, matches};
                               });
    auto &f = prepared.data;
    auto a = prepared.art;
    bool repair = false;
    if (update) {
        if (a->id != id) {
            status(tr(L"This file belongs to another companion.", L"這個檔案屬於另一隻精靈，未進行更新。"));
            return;
        }
        if (version(a->ver) <= version(selected->ver)) {
            status(tr(L"The selected file is not newer.", L"選取的檔案沒有更新的版本。"));
            return;
        }
    }
    W note = tr(L"Import this local pack?", L"要匯入這個本機模組嗎？");
    if (library.entries.contains(a->id)) {
        auto &old = library.entries.at(a->id);
        for (auto &e : old.versions)
            if (e.key == prepared.hash || e.ver == a->ver) {
                require(e.key == prepared.hash, "Duplicate version with different content");
                if (!prepared.matches || e.failed) {
                    repair = true;
                    break;
                }
                favorites = false;
                reveal(a->id);
                status(tr(L"Already installed. Use Rollback for an earlier version.",
                          L"此版本已安裝，可用「還原舊版」切換。"));
                return;
            }
        note = tr(L"Switch to the imported version? The previous version will be kept.",
                  L"要切換到匯入的版本嗎？原版本將保留，可隨時還原。");
        note += L"\n" + clean(old.title) + L"  v" + wide(old.versions.front().ver) + L" → v" + wide(a->ver);
    }
    if (repair)
        note = tr(L"Repair this version from the original file?", L"要用原始檔修復此版本嗎？");
    note += L"\n\n" + clean(wide(a->name)) + L"   v" + wide(a->ver) + L"\n" + clean(wide(a->author)) + L"   ·   " +
            clean(wide(a->license)) + L"\n" + wide(a->id);
    if (confirm && !ask(note))
        return;
    Catalog next = library;
    a->uploadPending();
    next.add(f, a, false, prepared.hash);
    if (!next.transient())
        background(
            tr(L"Saving pack…", L"正在儲存模組…"),
            [&] {
                storeSnapshot(next.root, prepared.hash, f);
                return true;
            },
            false);
    commit(move(next));
    icons.erase(a->id);
    favorites = false;
    reveal(a->id);
    if (repair) {
        status(tr(L"Pack repaired.", L"已修復模組。"));
        return;
    }
    status(update
               ? tr(L"Updated. Existing companions keep their appearance.", L"已更新，現有精靈會保留原本的造型。")
               : tr(L"Imported. Choose a provider below the preview.", L"已匯入，可在預覽下方選擇套用來源。"));
}
void chooseFile(bool save, bool update = false) {
    wchar_t file[32768]{};
    OPENFILENAMEW o{sizeof(o)};
    o.hwndOwner = window;
    o.lpstrFile = file;
    o.nMaxFile = 32768;
    o.lpstrFilter = save ? L"Companion Pack\0*.aimon-pet\0" : L"Companion Pack\0*.aimon-pet;manifest.json\0";
    o.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    W caption = tr(L"Select a local update file", L"選取本機模組更新檔");
    if (update)
        o.lpstrTitle = caption.c_str();
    if (!save) {
        o.Flags |= OFN_FILEMUSTEXIST;
        if (GetOpenFileNameW(&o))
            importFile(file, true, update);
    } else {
        o.lpstrDefExt = L"aimon-pet";
        o.Flags |= OFN_OVERWRITEPROMPT;
        wcscpy_s(file, wide(id + "-" + selected->ver + ".aimon-pet").c_str());
        if (GetSaveFileNameW(&o)) {
            require(lower(fs::path(file).extension().wstring()) == L".aimon-pet", "Expected .aimon-pet");
            auto data = background(tr(L"Compressing… (Esc to cancel)", L"正在壓縮…（Esc 取消）"),
                                   [catalog = library, edition = library.entries.at(id).effective()] {
                                       return packs::zip(catalog.files(edition));
                                   });
            background(
                tr(L"Saving…", L"正在儲存…"),
                [&] {
                    require(saveFile(file, data), "Export failed");
                    return true;
                },
                false);
            status(tr(L"Exported successfully.", L"模組已匯出。"));
        }
    }
}
void listen() {
    if (!pref.sound || !pref.pets) {
        status(tr(L"Enable desktop companions and sounds in Settings.", L"請先在設定開啟桌面互動與精靈音效。"));
        return;
    }
    auto &key = choices[action].key;
    auto &a = selected->resolve(key);
    if (!a.markers.empty())
        selected->cue(Guidance, a.markers.front().second);
    else if (key == "carried")
        selected->cue(audio.pickupCue());
    else if (key == "mini")
        selected->cue(HelperPop);
    else if (key == "success" || key.starts_with("party."))
        selected->cue(Completed);
    else if (key.starts_with("reminder."))
        selected->cue(Hop);
    else if (key == "guidance")
        selected->cue(Guidance);
    else if (key == "idle")
        selected->cue(Flight);
    else
        status(tr(L"No sound for this action.", L"這個動作沒有音效。"));
}
void details() {
    auto &e = library.entries.at(id);
    auto &v = e.effective();
    W description = clean(wide(selected->name)) + L"   v" + wide(v.ver) + L"\n" + wide(id) + L"\n" +
                    tr(L"Author  ", L"作者　") + clean(wide(selected->author)) + L"\n" +
                    tr(L"License  ", L"授權　") + clean(wide(selected->license)) + L"\n" +
                    tr(L"Minimum version  ", L"最低版本　") + wide(v.minimum) + L"\n" +
                    tr(L"Installed versions  ", L"已安裝版本　");
    for (auto &x : e.versions)
        description += wide(x.ver) + L"  ";
    description += L"\n\n" + tr(L"Actions and fallback", L"動作與替代方式") + L"\n";
    for (S key : {"idle", "work.original", "work.desktop", "work.sweep", "work.machine", "work.write", "work.bake",
                  "work.water", "carried", "success", "wait", "wave", "meeting.0", "reminder.0"}) {
        auto &target = selected->resolve(key);
        for (auto &[name, a] : selected->actions)
            if (&a == &target)
                description += wide(key) + (key == name ? W(L"   ✓") : L"  →  " + wide(name)) + L"\n";
    }
    W title = tr(L"Pack details", L"精靈詳細資料");
    W save = tr(L"Save contact sheet…", L"儲存動作總覽圖…");
    W closeLabel = tr(L"Close", L"關閉");
    TASKDIALOG_BUTTON buttons[] = {{101, save.c_str()}, {IDCANCEL, closeLabel.c_str()}};
    TASKDIALOGCONFIG cfg{sizeof(cfg)};
    cfg.hwndParent = window;
    cfg.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
    cfg.pszWindowTitle = title.c_str();
    cfg.pszContent = description.c_str();
    cfg.pButtons = buttons;
    cfg.cButtons = 2;
    cfg.nDefaultButton = IDCANCEL;
    int clicked = 0;
    verify(TaskDialogIndirect(&cfg, &clicked, nullptr, nullptr));
    if (clicked != 101)
        return;
    auto dest = creator::saveDestination(window, false, wide(id + "-" + v.ver + "-sheet.png"));
    if (dest.empty())
        return;
    creator::Project sheet;
    sheet.useArt(selected);
    require(saveFile(dest, sheet.sheet(true)), "Cannot save contact sheet");
    status(tr(L"Contact sheet saved.", L"已儲存動作總覽圖。"));
}
void change(int code) {
    message.clear();
    if (code == CreatePack) {
        creator::open(window);
        return;
    }
    if (code == Import) {
        chooseFile(false);
        return;
    }
    if (code == All || code == Favorites) {
        favorites = code == Favorites;
        scroll = 0;
        reveal(id);
        return;
    }
    if (code == PageUp || code == PageDown) {
        scroll += code == PageUp ? -1 : 1;
        refreshList();
        return;
    }
    if (code >= Card) {
        selectId(listing.at(scroll + code - Card));
        return;
    }
    if (code == Mode0 || code == Mode1 || code == Reset0 || code == Reset1) {
        Catalog next = library;
        int who = (code == Mode1 || code == Reset1);
        if (code == Reset0 || code == Reset1)
            next.use(defaults[who]->id, who);
        else
            next.shuffle[who] = !next.shuffle[who];
        commit(move(next));
        if (library.shuffle[who]) {
            bool found = false;
            for (auto &[key, item] : library.entries)
                if (item.favorite && (item.mask & (1 << who)))
                    found = true;
            if (!found)
                status(tr(L"Empty random pool. Using the default.", L"隨機名單為空，將使用內建精靈。"));
        }
        return;
    }
    if (code == Reload && !id.empty() && !library.entries.at(id).builtin()) {
        auto next = library;
        auto &versions = next.entries.at(id).versions;
        auto recovered = background(tr(L"Checking versions… (Esc to cancel)", L"正在重新檢查版本…（Esc 取消）"),
                                    [&next, &versions, key = id] {
                                        shared_ptr<Art> first;
                                        for (auto &v : versions) {
                                            v.failed = false;
                                            try {
                                                auto files = next.files(v);
                                                auto art = decode(files, -1);
                                                require(art->id == key, "Wrong companion");
                                                if (!first) {
                                                    first = art;
                                                    v.texture = first;
                                                }
                                            } catch (...) {
                                                v.failed = true;
                                            }
                                        }
                                        return first;
                                    });
        if (recovered)
            recovered->uploadPending();
        commit(move(next));
        icons.erase(id);
        reveal(id);
        status(library.entries.at(id).broken() ? tr(L"Reimport original to repair.", L"請匯入原始模組修復。")
                                               : tr(L"Reloaded", L"已重新載入"));
        return;
    }
    if (!selected && (id.empty() || code != Remove))
        return;
    if (code == CheckLocal) {
        chooseFile(false, true);
        return;
    }
    if (code == Details) {
        details();
        return;
    }
    if (code == Export) {
        chooseFile(true);
        return;
    }
    if (code == Flip) {
        left = !left;
        return;
    }
    if (code == Listen) {
        listen();
        return;
    }
    if (code == Prev || code == Next || code == Pose) {
        int n = int(choices.size());
        if (code == Pose) {
            vector<W> titles;
            for (auto &c : choices)
                titles.push_back(c.name);
            int choice = popup(titles, action);
            if (choice < 0)
                return;
            action = choice;
        } else
            action = (action + n + (code == Prev ? -1 : 1)) % n;
        started = ms();
        lift = {};
        return;
    }
    Catalog next = library;
    auto &item = next.entries.at(id);
    if (code == Star) {
        item.favorite = !item.favorite;
        if (!item.favorite)
            item.mask = 0;
    } else if (code == Candidate0 || code == Candidate1) {
        int who = code - Candidate0;
        require(selected->supports(who), "Incompatible provider");
        item.favorite = true;
        item.mask ^= 1 << who;
        if (!next.shuffle[who])
            status(tr(L"Pool saved. Click Fixed above to switch to random.",
                      L"已儲存名單。點選上方「固定」即可切換為隨機。"));
    } else if (code == Apply0 || code == Apply1)
        next.use(id, code - Apply0);
    else if (code == Versions) {
        vector<W> list;
        for (size_t j = 1; j < item.versions.size(); j++)
            list.push_back(L"v" + wide(item.versions[j].ver));
        int choice = popup(list);
        if (choice < 0)
            return;
        next.rollback(id, choice + 1);
        status(tr(L"Version restored.", L"已還原所選版本。"));
    } else if (code == Remove) {
        if (!ask(tr(L"Remove all installed versions? Active companions stay until dismissed.",
                    L"移除此精靈的所有已安裝版本？現有精靈會保留至關閉。")))
            return;
        next.remove(id);
    } else
        return;
    commit(move(next));
    if (code == Remove || code == Versions || code == Star) {
        icons.erase(id);
        reveal(id);
        cleanup();
    }
}
void close() {
    if (!window)
        return;
    auto w = window;
    window = nullptr;
    DestroyWindow(w);
    selected.reset();
    icons.clear();
    buttons.clear();
    lift = {};
    if (viewerOnly) {
        PostMessageW(host, WM_CLOSE, 0, 0);
        return;
    }
    ui::dialog = 1;
    ui::focus = ui::Packs;
    ui::redraw();
    SetForegroundWindow(panel);
    SetFocus(panel);
    cleanup();
}
void problem(const exception &e) {
    W msg = tr(L"Unable to complete the operation.", L"無法完成操作。") + W(L"\n\n") + clean(wide(e.what()));
    if (string_view(e.what()).starts_with("PNG pixel budget"))
        msg += tr(L"\nReduce PNG dimensions or remove unused images. All PNGs count toward the limit.",
                  L"\n所有 PNG 的寬 × 高加總超過上限，請縮小圖檔尺寸或移除未使用的圖片。");
    MessageBoxW(window, msg.c_str(), L"AI Monitor", MB_ICONWARNING);
}
LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    try {
        if (creator::active()) {
            if (m == WM_PAINT) {
                ValidateRect(w, nullptr);
                return 0;
            }
            if (m == WM_DROPFILES) {
                DragFinish(HDROP(a));
                return 0;
            }
            if (m == WM_TIMER || m == WM_MOUSEWHEEL || m == WM_LBUTTONDOWN || m == WM_LBUTTONUP ||
                m == WM_MOUSEMOVE)
                return 0;
            if (m == WM_KEYDOWN) {
                if (a == VK_ESCAPE)
                    SendMessageW(creator::page, WM_COMMAND, IDCANCEL, 0);
                return 0;
            }
        }
        switch (m) {
        case WM_CLOSE:
            if (processing)
                cancelRequested = true;
            if (!busy && !processing)
                close();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_GETMINMAXINFO: {
            auto *info = (MINMAXINFO *)b;
            info->ptMinTrackSize = {720, 555};
            return 0;
        }
        case WM_DPICHANGED: {
            RECT r = *(RECT *)b;
            SetWindowPos(w, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_SIZE:
            if (creator::active())
                creator::fit();
            InvalidateRect(w, nullptr, FALSE);
            return 0;
        case WM_TIMER:
            // Keep the large library surface static between user actions. Only
            // re-rasterize the preview and blit its dirty rectangle on a tick.
            if (a == animate && !busy && !IsIconic(w) && selected && !GetUpdateRect(w, nullptr, FALSE)) {
                auto r = animatedArea;
                int x = int(ceil(r.left * zoom)), y = int(ceil(r.top * zoom));
                int width = int(r.right * zoom) - x, height = int(r.bottom * zoom) - y;
                if (width <= 0 || height <= 0)
                    return 0;
                animation.begin(width, height, zoom);
                {
                    Transform translate(Mat::Translation(-x / zoom, -y / zoom));
                    rect(r.left, r.top, r.right - r.left, r.bottom - r.top, 0, ui::colors.surface);
                    preview(r.left, r.top, r.right - r.left, r.bottom - r.top);
                }
                animation.finish();
                HDC dc = GetDC(w);
                if (dc) {
                    BitBlt(dc, x, y, width, height, animation.dc, 0, 0, SRCCOPY);
                    ReleaseDC(w, dc);
                }
            }
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(w, &ps);
            RECT area{};
            GetClientRect(w, &area);
            try {
                if (area.right > 0 && area.bottom > 0) {
                    render(area.right, area.bottom, GetDpiForWindow(w) / 96.f);
                    BitBlt(dc, 0, 0, area.right, area.bottom, screen.dc, 0, 0, SRCCOPY);
                }
            } catch (...) {
                EndPaint(w, &ps);
                throw;
            }
            EndPaint(w, &ps);
            return 0;
        }
        case WM_DROPFILES: {
            auto drop = (HDROP)a;
            wchar_t file[32768]{};
            auto n = DragQueryFileW(drop, 0xffffffff, nullptr, 0);
            DragQueryFileW(drop, 0, file, 32768);
            DragFinish(drop);
            if (!busy && n == 1) {
                busy = true;
                importFile(file);
                busy = false;
            } else if (n != 1)
                status(tr(L"Drop one pack at a time.", L"每次請拖放一個模組。"));
            break;
        }
        case WM_MOUSEWHEEL:
            scroll -= GET_WHEEL_DELTA_WPARAM(a) / WHEEL_DELTA;
            refreshList();
            break;
        case WM_MOUSELEAVE:
            hover = 0;
            break;
        case WM_CAPTURECHANGED:
            if (lift.held)
                lift.release(ms());
            down = 0;
            break;
        case WM_KEYDOWN: {
            if (processing && a == VK_ESCAPE)
                cancelRequested = true;
            if (busy)
                break;
            if (a == VK_ESCAPE) {
                close();
                return 0;
            }
            if (a == VK_TAB && !buttons.empty()) {
                int i = 0, N = int(buttons.size());
                while (i < N && buttons[i].code != focus)
                    i++;
                focus = buttons[(i + (GetKeyState(VK_SHIFT) < 0 ? N - 1 : 1)) % N].code;
            } else if (a == VK_RETURN || a == VK_SPACE) {
                for (auto &btn : buttons)
                    if (btn.code == focus) {
                        busy = true;
                        change(focus);
                        busy = false;
                        break;
                    }
            } else if (a == VK_LEFT || a == VK_RIGHT)
                change(a == VK_LEFT ? Prev : Next);
            break;
        }
        case WM_LBUTTONDOWN:
        case WM_MOUSEMOVE:
        case WM_LBUTTONUP: {
            if (busy)
                return 0;
            px = GET_X_LPARAM(b) / zoom;
            py = GET_Y_LPARAM(b) / zoom;
            int oldHover = hover;
            hover = target(px, py);
            if (oldHover != hover)
                InvalidateRect(w, nullptr, FALSE);
            if (m == WM_MOUSEMOVE) {
                if (!selected)
                    InvalidateRect(w, nullptr, FALSE);
                TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, w};
                TrackMouseEvent(&track);
                SetCursor(LoadCursor(nullptr, hover || down == Stage ? IDC_HAND : IDC_ARROW));
                if (down == Stage && lift.held) {
                    px = clamp(px, stageX - 151, stageX + 151);
                    py = clamp(py, stageY - 144, stageY - 80);
                }
                return 0;
            }
            if (m == WM_LBUTTONDOWN) {
                focus = 0;
                down = hover;
                if (down)
                    SetCapture(w);
                if (down == Stage && selected) {
                    lift.pick(ms(), {long(px), long(py)});
                    lift.left = left;
                }
            } else {
                int prior = down;
                down = 0;
                if (lift.held) {
                    px = clamp(px, stageX - 151, stageX + 151);
                    py = clamp(py, stageY - 144, stageY - 80);
                    lift.release(ms());
                }
                if (GetCapture() == w)
                    ReleaseCapture();
                if (prior && prior == hover && prior != Stage) {
                    busy = true;
                    change(prior);
                    busy = false;
                }
            }
            break;
        }
        default:
            return DefWindowProcW(w, m, a, b);
        }
        InvalidateRect(w, nullptr, FALSE);
    } catch (const Cancelled &) {
        busy = false;
        status(tr(L"Cancelled.", L"已取消。"));
        InvalidateRect(w, nullptr, FALSE);
    } catch (const exception &e) {
        if (m == WM_PAINT || m == WM_TIMER) {
            KillTimer(w, animate);
            close();
        }
        problem(e);
        busy = false;
    }
    return 0;
}
void open() {
    if (window) {
        ShowWindow(window, SW_RESTORE);
        SetForegroundWindow(window);
        return;
    }
    try {
        init();
        auto point = cursor();
        auto area = workArea(point);
        auto z = dpiAt(point);
        int width = min(int(area.right - area.left), int(1016 * z)),
            height = min(int(area.bottom - area.top), int(742 * z));
        window = CreateWindowExW(
            WS_EX_LAYERED | WS_EX_ACCEPTFILES, klass,
            tr(L"AI Monitor  ·  Companion Center", L"AI Monitor  ·  精靈管理中心").c_str(),
            WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, area.left + (area.right - area.left - width) / 2,
            area.top + (area.bottom - area.top - height) / 2, width, height, nullptr, nullptr, inst, nullptr);
        require(window != nullptr, "Cannot create window");
        SetLayeredWindowAttributes(window, 0, BYTE(ui::contrast ? 255 : pref.alpha * 255 / 100), LWA_ALPHA);
        ShowWindow(panel, SW_HIDE);
        // A launcher may supply SW_HIDE through STARTUPINFO. This user-requested
        // surface must still be shown, including when the tray started hidden.
        ShowWindow(window, SW_SHOW);
        SetWindowPos(window, HWND_TOP, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_SHOWWINDOW);
        SetForegroundWindow(window);
        UpdateWindow(window);
        SetTimer(window, animate, 50, nullptr);
    } catch (const exception &e) {
        problem(e);
    }
}
} // namespace manager
