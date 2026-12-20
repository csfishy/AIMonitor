#pragma once
#include "reference.hpp"
namespace creator {
W reportPath(bool cn) {
    return cn ? L" 完工後請確認檔案存在，並在最後回覆中單獨一行列出 .aimon-pet "
                L"的完整絕對路徑（含檔名）。若無法提供本機路徑，請提供可下載的成品。"
              : L" Verify the file exists and show its full absolute path including the .aimon-pet filename on a "
                L"separate line in your final reply. If a local path is unavailable, provide the downloadable "
                L"pack.";
}
bool advanced(HWND w) {
    auto menu = CreatePopupMenu();
    require(menu != nullptr, "Cannot create menu");
    auto title = tr(L"Export developer templates (.zip)…", L"匯出開發範本 (.zip)…");
    AppendMenuW(menu, MF_STRING, 2, tr(L"Submit a companion…", L"投稿精靈模組…").c_str());
    AppendMenuW(menu, MF_STRING, 1, title.c_str());
    auto center = GetParent(w);
    RECT client{};
    GetClientRect(center, &client);
    auto z = manager::zoom;
    auto slot = manager::toolSlot(client.right / z);
    POINT anchor{lround(slot.right * z), lround(slot.bottom * z)};
    ClientToScreen(center, &anchor);
    int choice =
        TrackPopupMenu(menu, TPM_RIGHTALIGN | TPM_RETURNCMD | TPM_NONOTIFY, anchor.x, anchor.y, 0, w, nullptr);
    DestroyMenu(menu);
    if (choice == 2)
        manager::submit::action(manager::SubmitFile);
    return choice == 1;
}
// Read the exact offline kit shipped with this build. No user files or account data.
const map<S, J> &references() {
    static const auto appendix = [] {
        auto r = res(301);
        struct Reader {
            mz_zip_archive z{};
            ~Reader() { mz_zip_reader_end(&z); }
        } zip;
        require(mz_zip_reader_init_mem(&zip.z, r.data, r.size, 0) != 0, "Cannot read embedded creator kit");
        map<S, J> refs;
        for (S name : {"manifest-v1.schema.json", "actions.json", "Starter/manifest.json", "Luma/manifest.json",
                       "Luma/character/identity.json"}) {
            S path = name;
            int index = mz_zip_reader_locate_file(&zip.z, path.c_str(), nullptr, 0);
            if (index < 0) {
                replace(path.begin(), path.end(), '/', '\\');
                index = mz_zip_reader_locate_file(&zip.z, path.c_str(), nullptr, 0);
            }
            mz_zip_archive_file_stat info{};
            require(index >= 0 && mz_zip_reader_file_stat(&zip.z, index, &info) && info.m_uncomp_size > 0 &&
                        info.m_uncomp_size <= 65536,
                    "Missing creator reference: " + name);
            S raw(size_t(info.m_uncomp_size), '\0');
            require(mz_zip_reader_extract_to_mem(&zip.z, index, raw.data(), raw.size(), 0) != 0,
                    "Cannot extract " + name);
            refs[name] = J::parse(raw);
        }
        return refs;
    }();
    return appendix;
}
W kitJson(int bits) {
    auto &appendix = references();
    W text;
    auto add = [&](S name, const J &value) { text += L"\r\n\r\n" + wide(name) + L"\r\n" + wide(value.dump()); };
    for (S name :
         {"manifest-v1.schema.json", "actions.json", "Starter/manifest.json", "Luma/character/identity.json"})
        add(name, appendix.at(name));
    // Include only relevant timeline examples, keeping their original filenames and keys.
    if (bits & 511) {
        auto sample = appendix.at("Luma/manifest.json");
        auto &actions = sample["actions"];
        actions.erase("work.bake");
        if (!(bits & 15))
            actions.erase("work.starlight");
        if (!(bits & 16))
            actions.erase("carried");
        if (!(bits & 32))
            actions.erase("blink");
        if (!(bits & 64))
            actions.erase("success");
        if (!(bits & 128))
            actions.erase("wave");
        if (!(bits & 256)) {
            sample.erase("sounds");
            for (auto &action : actions) {
                action.erase("markers");
                action.erase("sound");
            }
        }
        add("Luma/manifest.json", sample);
    }
    return text;
}
W summaryText(const W &idea, int bits, bool chinese) {
    W result = chinese ? L"請為我製作一隻原創精靈。\r\n" : L"Create an original companion for me.\r\n";
    result += idea;
    result += chinese ? L"\r\n\r\n希望的動作\r\n待機" : L"\r\n\r\nRequested poses\r\nIdle";
    const pair<W, W> names[] = {{L"Computer", L"操作電腦"}, {L"Writing", L"寫作"},     {L"Machine", L"操作機器"},
                                {L"Sweeping", L"大掃除"},   {L"Lift", L"拎起"},        {L"Blink", L"瞇眼"},
                                {L"Success", L"完工"},      {L"Together", L"雙人互動"}};
    for (int i = 0; i < 8; i++)
        if (bits & (1 << i))
            result += (chinese ? L"、" + names[i].second : L", " + names[i].first);
    result += chinese ? (bits & 256 ? L"\r\n\r\n搭配內建音效。" : L"\r\n\r\n不新增音效。")
                      : (bits & 256 ? L"\r\n\r\nUse built-in sounds." : L"\r\n\r\nDo not add sounds.");
    return result + (chinese ? L"\r\n請提供可匯入的精靈模組、動作總覽圖與替代動作報告。"
                             : L"\r\nDeliver an importable pack, a contact sheet and a fallback report.");
}
W prompt(W idea, int bits, bool chinese) {
    W result = chinese ? L"請依 AIMonitor Companion Pack v1 製作原創精靈，構想如下。\r\n"
                       : L"Create an original AIMonitor Companion Pack v1. Concept follows.\r\n";
    result += idea + (chinese ? L"\r\n\r\n指定動作與聲音  idle" : L"\r\n\r\nRequested poses and sounds  idle");
    int i = 0;
    for (W k : {L"work.desktop", L"work.write", L"work.machine", L"work.sweep", L"carried", L"blink", L"success",
                L"meeting.0", L"builtin audio cues"})
        if (bits & (1 << i++))
            result += L", " + k;
    result += chinese
                  ? L"\r\n\r\n請依上方構想及指定動作創作。先固定角色比例、配色及五官，製作 "
                    L"character/reference.png 和 character/identity.json。使用透明 "
                    L"PNG，對齊腳底、眼睛與抓取點，確認左右翻轉時勾勾仍正向。新角色自訂唯一 "
                    L"id，更新既有角色則保留 id 並遞增 version。"
                  : L"\r\n\r\nFollow the concept and requested actions above. Establish proportions, palette and "
                    L"facial features in character/reference.png and character/identity.json. Create transparent "
                    L"PNGs with aligned feet, eyes and pickup points. Preserve upright check marks when mirrored. "
                    L"Use a unique ID for a new pack. For updates, keep the ID and increment version.";
    if (!(bits & 256))
        result += chinese ? L" 不新增音效。" : L" Do not add sounds.";
    result +=
        chinese ? L"\r\n\r\n請直接交付 .aimon-pet（ZIP 根目錄放 manifest.json，圖檔放 "
                  L"sprites/）、總覽圖及替代動作報告。若可使用 AIMonitor-win-x64.exe，依序執行 "
                  L"--validate-pack、--missing-actions、--contact-sheet、--pack 資料夾 --output "
                  L"新檔.aimon-"
                  L"pet，再驗證成品。若無法執行，請自行檢查並註明未經原生驗證。請勿讀取對話或憑證、在模組加入腳本"
                  L"、連網或上傳。"
                : L"\r\n\r\nDeliver an .aimon-pet ZIP with manifest.json at the root and artwork under sprites/, "
                  L"plus a contact sheet and fallback report. If AIMonitor-win-x64.exe is available, use "
                  L"--validate-pack, --missing-actions, --contact-sheet and --pack folder --output new.aimon-pet, "
                  L"then validate the archive. Otherwise check locally and disclose that native validation was "
                  L"not run. Stay offline. No chat logs, credentials, bundled scripts or uploads.";
    result += reportPath(chinese);
    {
        result += chinese ? L"\r\n\r\n下方已附規格與範例，無須向使用者索取工具包。Schema "
                            L"和動作清單供查閱，不放入模組。Starter 與 Luma 僅示範格式，請勿沿用其角色、id "
                            L"或授權。只製作上方指定動作並自行產生對應素材，移除未使用的檔案引用。"
                          : L"\r\n\r\nAll JSON references follow. No kit upload is needed. Keep the schema and "
                            L"action catalog outside the pack. Starter and Luma are format examples only. Do not "
                            L"copy their identity, IDs or licenses. Create assets for the requested actions only "
                            L"and remove unused file references.";
        if (bits & 511)
            result += chinese ? L" 進階範例僅示範時間軸與動作結構，請改為指定動作 ID。"
                              : L" Adapt the advanced timeline examples to the requested action IDs.";
        result +=
            chinese
                ? L" 內建音效請加 builtin. 前綴，例如 builtin.pickup1。封裝前加總所有 PNG（含參考圖）的寬 × "
                  L"高，不得超過 25,165,824 像素，每邊最多 "
                  L"4096。移除多餘圖檔，必要時縮小並同步調整圖格座標。"
                : L" Prefix built-in sounds with builtin. (e.g. builtin.pickup1). Before packing, sum width x "
                  L"height across all PNGs including references. Limit 25,165,824 "
                  L"pixels total and 4096 per side. Remove unused files or resize and adjust frame coordinates.";
        result += kitJson(bits);
    }
    return result;
}
} // namespace creator
#include "draft.hpp"
#include "creation_jobs.hpp"
#include <uxtheme.h>
#pragma comment(lib, "uxtheme.lib")
namespace creator {
// Both modes use the center's logical coordinates. Grow the editors, not the chrome.
struct Layout {
    BoxF bounds;
    float inner, side, left, right, tabs, edit, actions, poses, style, preview;
    // Use the manager's card margins in the editor's local coordinates.
    Layout(float w, float h) {
        auto area =
            manager::pageBounds(w + 2 * manager::creatorInset, h + manager::creatorTop + manager::creatorBottom);
        bounds = {area.left - manager::creatorInset, area.top - manager::creatorTop,
                  area.right - manager::creatorInset, area.bottom - manager::creatorTop};
        const float available = bounds.right - bounds.left - 14;
        side = clamp(available * .42f - 36, 330.f, 460.f);
        inner = available - 72 - side;
        left = bounds.left + 18;
        right = bounds.right - 18 - side;
        tabs = bounds.top + 18;
        edit = tabs + 52;
        actions = bounds.bottom - 70;
        poses = actions - 132;
        style = poses - 82;
        preview = min({inner * .44f, style - edit - 36, 268.f});
    }
    BoxF editor(bool image) const {
        if (image)
            return box(left + preview + 14, edit + 44, inner - preview - 14, preview - 44);
        return box(left, edit, inner, poses - edit - 52);
    }
    BoxF promptBox() const { return box(right, edit, side, actions - edit - 100); }
};
} // namespace creator
#include "creator_tour.hpp"
namespace creator {
struct View {
    tour::State guide;
    bool photoPage() const { return guide.active() ? guide.image() : imageMode; }
    float scale = 1;
    Surface background, button;
    HFONT font{};
    HBRUSH fill{};
    bool ready = false, report = false, copied = false;
    bool imageMode = false, composing = false;
    int detail = 0;
    int style = 0, plan = 1;
    int estimated = 0, count = 0, mask = 0;
    bool installed[2]{};

    W drafts[2], status, lastTicket, lastFull;
    Sprite photo;
    ~View() {
        if (font)
            DeleteObject(font);
        if (fill)
            DeleteObject(fill);
    }
};
View *view(HWND w) {
    return reinterpret_cast<View *>(GetWindowLongPtrW(w, DWLP_USER));
}
bool guiding() {
    return active() && view(page) && view(page)->guide.active();
}
COLORREF rgb(Color c) {
    return RGB(c >> 16, (c >> 8) & 255, c & 255);
}
void appearance(HWND w, View &v) {
    ui::theme();
    SetLayeredWindowAttributes(w, 0, manager::editorOpacity(), LWA_ALPHA);
    if (v.fill)
        DeleteObject(v.fill);
    v.fill = CreateSolidBrush(rgb(ui::colors.field));
    BOOL dark = !pref.light && !ui::contrast;

    for (int id : {320, 321})
        SetWindowTheme(GetDlgItem(w, id), dark ? L"DarkMode_Explorer" : nullptr, nullptr);
}
bool visibleInCreator(const View &v, int id) {
    if (id >= 350 && id <= 352)
        return false;
    if (id >= 332 && id <= 339)
        return v.photoPage();
    if (id >= 302 && id <= 310)
        return v.plan == 3;
    if (id == 321)
        return v.detail != 0 && !v.guide.active();
    return true;
}
// Keep the IME, selection and native scrolling of multiline edits. Hide the
// empty track when all wrapped lines fit in the current formatting rectangle.
void updateScroll(HWND edit) {
    RECT box{};
    SendMessageW(edit, EM_GETRECT, 0, LPARAM(&box));
    auto font = HFONT(SendMessageW(edit, WM_GETFONT, 0, 0));
    if (!font || box.bottom <= box.top)
        return;
    auto dc = GetDC(edit);
    if (!dc)
        return;
    auto old = SelectObject(dc, font);
    TEXTMETRICW metric{};
    GetTextMetricsW(dc, &metric);
    SelectObject(dc, old);
    ReleaseDC(edit, dc);
    if (metric.tmHeight <= 0)
        return;
    auto lines = SendMessageW(edit, EM_GETLINECOUNT, 0, 0);
    bool overflow = lines > (box.bottom - box.top) / metric.tmHeight;
    if (overflow != bool(GetWindowLongPtrW(edit, GWL_STYLE) & WS_VSCROLL))
        ShowScrollBar(edit, SB_VERT, overflow);
}
void layout(HWND w, View &v) {
    RECT r{};
    auto parent = GetParent(w);
    GetClientRect(parent, &r);
    if (!r.right || !r.bottom)
        return;
    float previous = v.scale;
    v.scale = manager::centerZoom(r.right, r.bottom, GetDpiForWindow(parent) / 96.f);
    auto body = manager::editorRect(r.right, r.bottom, v.scale);
    int width = body.right - body.left, height = body.bottom - body.top;
    Layout g(width / v.scale, height / v.scale);
    auto px = [&](float x) { return int(round(x * v.scale)); };
    SetWindowPos(w, nullptr, body.left, body.top, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    auto place = [&](int id, BoxF b, float inset = 0) {
        int x = px(b.left + inset), y = px(b.top + inset);
        MoveWindow(GetDlgItem(w, id), x, y, px(b.right - inset) - x, px(b.bottom - inset) - y, FALSE);
    };
    auto row = [&](int first, int count, float x, float y, float span, float h) {
        float step = (span + 8) / count;
        for (int i = 0; i < count; i++)
            place(first + i, box(x + i * step, y, step - 8, h));
    };
    bool guiding = v.guide.active();
    bool image = v.photoPage();
    row(330, 2, g.left, g.tabs, g.inner, 38);
    auto edit = g.editor(image);
    if (image) {
        row(332, 3, edit.left, g.edit, edit.right - edit.left, 34);
        row(336, 4, g.left, g.style, g.inner, 37);
    }
    place(320, edit, image ? 7.f : 10.f);
    row(340, 4, g.left, g.poses, g.inner, 38);
    for (int i = 0; i < 3; i++)
        row(302 + i * 3, 3, g.left, g.poses + 44 + 27.f * i, g.inner, 26);
    const float half = (g.side - 8) / 2;
    for (int col : {0, 1}) {
        float x = g.right + col * (half + 8);
        place(344 + col, box(x, g.actions - 46, half, 38));
        place(col ? 335 : 311, box(x, g.actions, !image && col == 0 ? g.side : half, 34));
    }
    place(346, box(g.right + g.side - 116, g.tabs, 116, 36));
    place(347, box(g.right + g.side - 116, g.actions - 90, 116, 34));
    place(323, box(g.left + g.inner - 204, g.actions, 100, 34));
    place(322, box(g.left + g.inner - 96, g.actions, 96, 34));
    place(321, g.promptBox(), 10);
    if (guiding) {
        auto card = tour::scene(g, v.guide.index).card;
        row(350, 3, card.left + 16, card.bottom - 59, card.right - card.left - 32, 42);
        EnableWindow(GetDlgItem(w, 350), v.guide.index > 0);
        EnableWindow(GetDlgItem(w, 351), v.guide.index + 1 < tour::Count);
    }
    for (auto child = GetWindow(w, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        int id = GetDlgCtrlID(child);
        bool show = guiding ? id >= 350 && id <= 352 : visibleInCreator(v, id);
        if (show != bool(GetWindowLongPtrW(child, GWL_STYLE) & WS_VISIBLE))
            ShowWindow(child, show ? SW_SHOWNA : SW_HIDE);
    }
    if (!v.font || round(15 * previous) != px(15)) {
        auto old = v.font;
        v.font = CreateFontW(-px(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        for (int id : {320, 321})
            SendDlgItemMessageW(w, id, WM_SETFONT, WPARAM(v.font), FALSE);
        if (old)
            DeleteObject(old);
    }
    for (int id : {320, 321})
        updateScroll(GetDlgItem(w, id));
    RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}
Color providerColor(int who) {
    return glassui::provider(who);
}
void usageCards(const Layout &g, const View &v, bool observed) {
    auto &p = ui::colors;
    auto b = g.promptBox();
    float x = b.left, w = g.side, h = (b.bottom - b.top - 12) / 2;
    for (int who : {0, 1}) {
        const auto &model = jobs::benchmarks[who];
        auto usage = model.breakdown(v.count, observed);
        auto past = jobs::history(who, v.plan, v.mask, v.photoPage());
        auto color = providerColor(who);
        float y = b.top + who * (h + 12);
        float body = h - (past.empty() ? 0.f : 24.f);
        float inset = 16, right = x + w - inset, top = y + body * .085f;
        glassui::well(x, y, w, h, 14);
        label(ui::provider(who), x + inset, top, w - 205, 28, p.ink, 17, true);
        label((observed ? W{} : L"≈ ") + num(usage.total), right - 164, top - 2, 164, 32, color, 21, true, 2);
        label(model.label, x + inset, top + 28, w - 2 * inset, 20, p.muted, 13);
        float bar = y + body * .515f;
        float length = w - 2 * inset;
        float split = length * float(usage.input) / float(usage.total);
        rect(x + inset, bar, length, 5, 2.5f, p.edge);
        rect(x + inset, bar, split - 1, 5, 2.5f, color);
        rect(x + inset + split + 1, bar, length - split - 1, 5, 2.5f, p.ink);
        float labels = bar + max(9.f, body * .083f);
        float half = length * .5f;
        dot(x + inset + 3.5f, labels + 10, 3.5f, color);
        dot(right - 3.5f, labels + 10, 3.5f, p.ink);
        label(tr(L"Input incl. cache", L"輸入（含快取）"), x + inset + 13, labels, half - 13, 19, p.muted, 13);
        label(tr(L"Output", L"輸出"), x + w / 2, labels, half - 13, 19, p.muted, 13, false, 2);
        label(num(usage.input), x + inset, labels + 19, half, 25, p.ink, 17, true);
        label(num(usage.output), x + w / 2, labels + 19, half, 25, p.ink, 17, true, 2);
        if (!past.empty())
            label(tr(L"Local history  ", L"本機紀錄  ") + past, x + inset, y + h - 29, length, 20, p.muted, 12);
    }
}
void bulb(float w, float h, bool over, bool on, bool focus) {
    auto &p = ui::colors;
    bool lit = over || on;
    Color gold = pref.light ? 0x996000 : 0xffd56a;
    Color stroke = ui::contrast ? p.ink : lit ? gold : p.muted;
    Color bg = ui::contrast ? p.surface : lit ? (pref.light ? 0xfff6d8 : 0x3d341f) : p.surface;
    rect(1, 1, w - 2, h - 2, 7, bg, 1, focus ? p.accent : lit ? stroke : p.edge, focus ? 2.f : 1.f);
    float x = w / 2, y = h / 2 - 2;
    if (over && !ui::contrast)
        for (float r = 14; r >= 7; --r)
            dot(x, y, r, 0xffc23a, .065f);
    if (lit)
        for (int i = -2; i <= 2; i++) {
            Transform rotate(Mat::Rotation(45.f * i, {x, y}));
            line(x, y - 9, x, y - (over ? 12.f : 11.f), stroke, 1.6f);
        }
    // A single outline keeps the neck open where it joins the glass.
    ComPtr<ID2D1PathGeometry> path;
    verify(factory->CreatePathGeometry(&path));
    ComPtr<ID2D1GeometrySink> pen;
    verify(path->Open(&pen));
    pen->BeginFigure({x - 2.8f, y + 6.5f}, D2D1_FIGURE_BEGIN_FILLED);
    pen->AddBezier({{x - 2.8f, y + 4}, {x - 6, y + 3.5f}, {x - 6, y}});
    pen->AddBezier({{x - 6, y - 8}, {x + 6, y - 8}, {x + 6, y}});
    pen->AddBezier({{x + 6, y + 3.5f}, {x + 2.8f, y + 4}, {x + 2.8f, y + 6.5f}});
    pen->EndFigure(D2D1_FIGURE_END_CLOSED);
    verify(pen->Close());
    if (lit && !ui::contrast)
        rt->FillGeometry(path.Get(), brush(over ? 0xffe77c : 0xffca48));
    rt->DrawGeometry(path.Get(), brush(stroke), 1.6f);
    line(x - 2.7f, y + 9, x + 2.7f, y + 9, stroke, 1.65f);
    line(x - 1.6f, y + 11.5f, x + 1.6f, y + 11.5f, stroke, 1.65f);
}
void drawButton(HWND b, View &v, float a, float h) {
    int id = GetDlgCtrlID(b);
    auto &p = ui::colors;
    bool choice = id <= 310 || (id >= 322 && id <= 331) || (id >= 336 && id <= 343);
    auto state = SendMessageW(b, BM_GETSTATE, 0, 0);
    bool on = (choice && (state & BST_CHECKED)) || (id == 347 && v.detail == 1), focus = b == GetFocus(),
         over = GetPropW(b, L"Hot") != nullptr || (state & BST_PUSHED);
    wchar_t txt[120]{};
    GetWindowTextW(b, txt, 120);
    if (v.guide.active() && id < 350) {
        focus = over = false;
        if (id == 330 || id == 331)
            on = id == (v.photoPage() ? 331 : 330);
        if (id == 347) {
            on = false;
            wcscpy_s(txt, tr(L"View prompt", L"提示詞預覽").c_str());
        }
    }
    rect(0, 0, a + 1, h + 1, 0, p.surface);
    if (id >= 350 && id <= 352) {
        bool enabled = IsWindowEnabled(b);
        bool primary = enabled && (id == 351 || (id == 352 && v.guide.index + 1 == tour::Count));
        if (primary && !ui::contrast) {
            rect(1, 1, a - 2, h - 2, 8, over ? 0xffdf91 : tour::gold, 1, focus ? p.ink : 0xc98912,
                 focus ? 2.f : 1.f);
            label(txt, 3, 0, a - 6, h, tour::darkInk, 16, true, 1);
        } else {
            rect(1, 1, a - 2, h - 2, 8, over && enabled ? p.selected : p.surface, 1, focus ? p.accent : p.edge,
                 focus ? 2.f : 1.f);
            label(txt, 3, 0, a - 6, h, enabled ? p.ink : p.muted, 14, enabled, 1);
        }
    } else if ((id == 344 || id == 345) && IsWindowEnabled(b) && !ui::contrast) {
        Color fill = providerColor(id - 344);
        rect(1, 1, a - 2, h - 2, 14, fill, over ? .84f : 1.f, p.ink, focus ? 2.f : 0.f);
        label(txt, 4, 0, a - 8, h, pref.light ? 0xffffff : 0x102026, 14, true, 1);
    } else
        manager::buttonFace(1, 1, a - 2, h - 2, txt, on, IsWindowEnabled(b) != 0, false, over, focus, false);
    if (on && id <= 310) {
        line(9, h / 2, 12, h / 2 + 3, p.accent, 1.7f);
        line(12, h / 2 + 3, 17, h / 2 - 3, p.accent, 1.7f);
    }
}
void drawWalkthrough(HWND w, View &v, const Layout &g, float width, float height) {
    // Render the real controls at their current positions while the native
    // controls stay hidden. No edits, focus changes or clicks are simulated.
    for (auto child = GetWindow(w, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        int id = GetDlgCtrlID(child);
        if (!visibleInCreator(v, id) || id == 320 || id == 321)
            continue;
        RECT r{};
        GetWindowRect(child, &r);
        MapWindowPoints(nullptr, w, reinterpret_cast<POINT *>(&r), 2);
        Transform offset(Mat::Translation(r.left / v.scale, r.top / v.scale));
        drawButton(child, v, (r.right - r.left) / v.scale, (r.bottom - r.top) / v.scale);
    }
    auto bounds = g.editor(v.photoPage());
    wchar_t text[2048]{};
    GetDlgItemTextW(w, 320, text, 2048);
    W prompt = v.photoPage() == v.imageMode ? W(text) : v.drafts[v.photoPage()];
    if (prompt.empty())
        prompt = v.photoPage()
                     ? tr(L"Keep the original colors.", L"請保留原圖的配色。")
                     : tr(L"A lilac cloud companion with a tiny star.", L"一隻頭上有小星星的淡紫色雲朵精靈。");
    label(prompt, bounds.left + 10, bounds.top + 8, bounds.right - bounds.left - 20,
          min(48.f, bounds.bottom - bounds.top - 16), ui::colors.ink, 15, false, 0, true);
    tour::overlay(g, v.guide, width, height);
}
void repaint(HWND w, View &v, HDC dc) {
    auto &p = ui::colors;
    RECT r{};
    GetClientRect(w, &r);
    if (!r.right || !r.bottom)
        return;
    auto &s = v.background;
    s.begin(r.right, r.bottom, v.scale);
    // Preserve the diagonal reflection continuously from the parent header
    // into the child, with the same origin even at fractional DPI.
    {
        RECT parent{};
        GetClientRect(GetParent(w), &parent);
        auto body = manager::editorRect(parent.right, parent.bottom, v.scale);
        Transform shift(Mat::Translation(-body.left / v.scale, -body.top / v.scale));
        glassui::sheet(parent.right / v.scale, parent.bottom / v.scale, 17);
    }
    Layout g(r.right / v.scale, r.bottom / v.scale);
    float width = r.right / v.scale;
    int detail = v.guide.active() ? 0 : v.detail;
    glassui::card(g.bounds.left, g.bounds.top, g.inner + 36, g.bounds.bottom - g.bounds.top, 18);
    glassui::card(g.right - 18, g.bounds.top, g.side + 36, g.bounds.bottom - g.bounds.top, 18);
    if (v.photoPage()) {
        float size = g.preview;
        rect(g.left, g.edit, size, size, 8, p.field, 1, p.edge, 1);
        if (v.photo.bitmap) {
            float scale = (size - 8) / max(v.photo.w, v.photo.h);
            float a = scale * v.photo.w, b = scale * v.photo.h;
            v.photo.paint(box(g.left + (size - a) / 2, g.edit + (size - b) / 2, a, b),
                          box(0, 0, float(v.photo.w), float(v.photo.h)));
        } else {
            label(L"PNG · JPG", g.left, g.edit + size / 2 - 22, size, 22, p.muted, 13, true, 1);
            label(L"WebP", g.left, g.edit + size / 2, size, 22, p.muted, 13, false, 1);
        }
        label(tr(L"Reference style", L"造型還原程度"), g.left, g.style - 36, 180, 32, p.ink, 15, true);
    }
    label(tr(L"Creation plan", L"創作方案"), g.left, g.poses - 40, 180, 32, p.ink, 16, true);
    label(to_wstring(v.count) + tr(L" poses", L" 項動作") + (v.mask & 256 ? tr(L" · Sound", L" · 內建音效") : L""),
          g.left + 180, g.poses - 40, g.inner - 180, 32, p.muted, 13, false, 2);
    if (v.plan != 3) {
        label(v.plan == 0   ? tr(L"Idle, blink, lift and success", L"待機、瞇眼、拎起與完工")
              : v.plan == 1 ? tr(L"Core poses, work and interactions", L"基本動作、工作與雙人互動")
                            : tr(L"Includes celebrations and reminders", L"包含慶祝與閒置提醒"),
              g.left, g.poses + 51, g.inner, 26, p.muted, 14);
    }
    label(tr(L"Prompt language", L"提示詞語言"), g.left, g.actions, g.inner - 210, 34, p.ink, 14, true);
    bool actual = jobs::measured(v.plan, v.mask, v.photoPage());
    W title = detail == 1   ? tr(L"Full prompt", L"完整提示詞")
              : detail == 3 ? tr(L"Results", L"處理結果")
              : actual      ? tr(L"Tokens · 1 run each", L"Tokens · 各實測 1 次")
                            : tr(L"Estimated tokens", L"預估 Token 用量");
    label(title, g.right, g.tabs, g.side - 122, 36, p.ink, 17, true);
    if (!detail)
        usageCards(g, v, actual);
    if (v.photoPage() == v.imageMode)
        label(tr(L"Prompt ≈ ", L"提示詞約 ") + num(v.estimated) + L" tokens", g.right, g.actions - 90,
              g.side - 122, 34, p.muted, 13);
    for (int i = 0; i < 2; i++) {
        if (i && !detail)
            continue;
        bool focused = GetFocus() == GetDlgItem(w, 320 + i);
        auto b = i ? g.promptBox() : g.editor(v.photoPage());
        rect(b.left, b.top, b.right - b.left, b.bottom - b.top, 8, p.field, 1, focused ? p.accent : p.edge,
             focused ? 2.f : 1.f);
    }
    if (!v.guide.active())
        label(!v.status.empty() ? v.status
              : v.copied
                  ? (v.photoPage() ? tr(L"Paste text, then attach the image.", L"請先貼上提示詞，再附上圖片。")
                                   : tr(L"Prompt copied.", L"已複製完整提示詞。"))
                  : tr(L"Review the draft and send it yourself.", L"僅填入草稿，由你確認後送出。"),
              g.right, g.actions + 36, g.side, 30, p.accent, 12, true, 1, true);
    label(tr(L"Drafts and images are saved locally.", L"草稿與參考圖會儲存在本機。"), g.left, g.actions + 38,
          g.inner, 24, p.muted, 12, false, 1);
    if (v.guide.active())
        drawWalkthrough(w, v, g, width, r.bottom / v.scale);
    s.finish();
    glassui::flatten(s, p.surface);
    BitBlt(dc, 0, 0, s.w, s.h, s.dc, 0, 0, SRCCOPY);
}
LRESULT CALLBACK control(HWND b, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR data) {
    auto &v = *reinterpret_cast<View *>(data);
    int id = GetDlgCtrlID(b);
    if (m == WM_PAINT || m == WM_PRINTCLIENT) {
        PAINTSTRUCT ps{};
        HDC dc = m == WM_PAINT ? BeginPaint(b, &ps) : HDC(wp);
        try {
            RECT rc{};
            GetClientRect(b, &rc);
            auto &s = v.button;
            s.begin(rc.right, rc.bottom, v.scale);
            drawButton(b, v, rc.right / v.scale, rc.bottom / v.scale);
            s.finish();
            BitBlt(dc, 0, 0, s.w, s.h, s.dc, 0, 0, SRCCOPY);
        } catch (...) {
        }
        if (m == WM_PAINT)
            EndPaint(b, &ps);
        return 0;
    }
    if (m == WM_ERASEBKGND)
        return 1;
    if (id >= 350 && id <= 352 && v.guide.active()) {
        auto key = m == WM_GETDLGCODE && lp ? reinterpret_cast<MSG *>(lp)->wParam : wp;
        if (key == VK_LEFT || key == VK_RIGHT) {
            if (m == WM_GETDLGCODE)
                return DLGC_WANTMESSAGE;
            if (m == WM_KEYDOWN) {
                if (!(lp & (1LL << 30)))
                    SendMessageW(GetParent(b), WM_COMMAND, key == VK_LEFT ? 350 : 351, 0);
                return 0;
            }
        }
    }
    if (m == WM_SETCURSOR) {
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
        return TRUE;
    }
    if (m == WM_MOUSEMOVE && !GetPropW(b, L"Hot")) {
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, b, 0};
        TrackMouseEvent(&track);
        SetPropW(b, L"Hot", HANDLE(1));
        InvalidateRect(b, nullptr, FALSE);
    }
    if (m == WM_MOUSELEAVE || m == WM_NCDESTROY) {
        RemovePropW(b, L"Hot");
        InvalidateRect(b, nullptr, FALSE);
    }
    auto result = DefSubclassProc(b, m, wp, lp);
    if (m == WM_ENABLE || m == BM_SETCHECK || m == BM_SETSTATE || m == WM_SETFOCUS || m == WM_KILLFOCUS ||
        m == WM_SETTEXT)
        InvalidateRect(b, nullptr, FALSE);
    return result;
}
// Multiline Win32 edits do not support EM_SETCUEBANNER. Paint a hint only;
// the control's text, undo buffer, clipboard and prompt stay untouched.
LRESULT CALLBACK notesHint(HWND edit, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR data) {
    auto &v = *reinterpret_cast<View *>(data);
    if (m == WM_IME_STARTCOMPOSITION || m == WM_IME_ENDCOMPOSITION) {
        v.composing = m == WM_IME_STARTCOMPOSITION;
        InvalidateRect(edit, nullptr, TRUE);
    }
    auto result = DefSubclassProc(edit, m, wp, lp);
    if (m == WM_SETTEXT)
        updateScroll(edit);
    if ((m == WM_PAINT || m == WM_PRINTCLIENT) && v.imageMode && !v.composing && !GetWindowTextLengthW(edit)) {
        auto dc = m == WM_PRINTCLIENT ? HDC(wp) : GetDC(edit);
        if (dc) {
            int saved = SaveDC(dc);
            RECT r{};
            SendMessageW(edit, EM_GETRECT, 0, LPARAM(&r));
            SelectObject(dc, v.font);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, rgb(ui::colors.muted));
            auto hint = tr(L"Optional details, e.g. keep the ears and add a blue scarf.",
                           L"補充造型細節（選填）\n例如，保留耳朵，改戴藍色圍巾。");
            DrawTextW(dc, hint.c_str(), -1, &r, DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL);
            RestoreDC(dc, saved);
            if (m == WM_PAINT)
                ReleaseDC(edit, dc);
        }
    }
    return result;
}
W compose(HWND w, bool full = false) {
    wchar_t idea[2048]{};
    GetDlgItemTextW(w, 320, idea, 2048);
    int mask = 0;
    for (int j = 0; j < 9; j++)
        if (IsDlgButtonChecked(w, 302 + j))
            mask |= 1 << j;
    bool chinese = !IsDlgButtonChecked(w, 322);
    W conceptText = idea;
    if (auto v = view(w); v && v->imageMode) {
        conceptText = referenceIdea(v->style, chinese, full);
        if (*idea)
            conceptText += (chinese ? W(L"\r\n補充描述　") : W(L"\r\nNotes  ")) + idea;
    }
    auto &v = *view(w);
    if (v.plan == 0)
        mask = 368;
    if (v.plan == 1 || v.plan == 2)
        mask = 511;
    auto result = full ? prompt(conceptText, mask, chinese) : summaryText(conceptText, mask, chinese);
    int count = 1;
    for (int i = 0; i < 8; i++)
        if (mask & (1 << i))
            count++;
    if (v.plan == 1 || v.plan == 2) {
        W actions;
        for (auto &k : keys) {
            if (v.plan == 1 &&
                set<S>{"typing", "tap", "blink", "carried", "landing", "guidance", "wait", "success",
                       "work.desktop", "work.machine", "work.sweep", "work.write", "meeting.0", "wave", "mini"}
                        .count(k) == 0 &&
                k != "idle")
                continue;
            if (!actions.empty())
                actions += L", ";
            actions += wide(k);
        }
        count = v.plan == 1 ? 16 : 37;
        if (full) {
            auto begin = result.find(chinese ? L"指定動作與聲音" : L"Requested poses and sounds");
            auto end = result.find(L"\r\n\r\n", begin);
            result.replace(
                begin, end - begin,
                (chinese ? L"指定動作與聲音  " : L"Requested poses and sounds  ") + actions +
                    L", builtin audio cues" +
                    (chinese
                         ? L"\r\n優先製作待機、瞇眼、拎起和完工。缺少延伸動作時列出替代動作，勿宣稱有專屬圖格。"
                         : L"\r\nPrioritize idle, blink, carried and success. Report any missing frames and their "
                           L"fallbacks."));
        } else
            result += v.plan == 2 ? (chinese ? L"\r\n完整方案涵蓋全部 37 項動作。"
                                             : L"\r\nFull plan includes all 37 poses.")
                                  : (chinese ? L"\r\n另含打字、觸碰、迷你、揮手、落地、引導與等待。"
                                             : L"\r\nAlso typing, tap, mini, wave, landing, guidance and wait.");
    }
    if (!full) {
        v.mask = mask;
        v.count = count;
        auto raw = compose(w, true);
        // Character-weighted approximation for the embedded, mostly JSON prompt.
        // Neither attachment tokens nor model output are included.
        double units = 0;
        for (auto ch : raw)
            units += ch < 128 ? .29 : 1.13;
        v.estimated = int(round(units / 10)) * 10;
    }
    return result;
}

bool copyPrompt(HWND w, const W &value) {
    size_t bytes = (value.size() + 1) * sizeof(wchar_t);
    auto mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!mem)
        return false;
    auto buffer = GlobalLock(mem);
    if (buffer) {
        memcpy(buffer, value.c_str(), bytes);
        GlobalUnlock(mem);
        if (OpenClipboard(w)) {
            bool ok = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, mem);
            CloseClipboard();
            if (ok)
                return true;
        }
    }
    GlobalFree(mem);
    return false;
}
void tourStep(HWND w, View &v, int index) {
    auto &t = v.guide;
    RECT r{};
    GetClientRect(w, &r);
    float width = r.right / v.scale;
    Layout g(width, r.bottom / v.scale);
    auto help = manager::guideSlot(width + 2 * manager::creatorInset);
    t.from = t.active() ? tour::cursorAt(t, g, ms()) : P{help.left + 18 - manager::creatorInset, 0};
    KillTimer(w, tour::timer);
    t.index = index;
    t.start = 0;
    if (t.active()) {
        BOOL animate = TRUE;
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
        if (animate && SetTimer(w, tour::timer, 20, nullptr))
            t.start = ms();
    }
    HWND old = GetFocus();
    layout(w, v);
    if (t.active()) {
        if (old != GetDlgItem(w, 350) && old != GetDlgItem(w, 351) && old != GetDlgItem(w, 352))
            old = nullptr;
        SetFocus(old && IsWindowEnabled(old) ? old : GetDlgItem(w, index + 1 == tour::Count ? 352 : 351));
    } else
        SetFocus(GetDlgItem(w, 320));
    InvalidateRect(GetParent(w), nullptr, FALSE);
}
void suspend() {
    if (auto v = view(page); v && v->guide.active()) {
        KillTimer(page, tour::timer);
        v->guide = {};
    }
    ShowWindow(page, SW_HIDE);
    SetFocus(GetParent(page));
}
void back(HWND w) {
    if (w == page && active())
        manager::navigate(manager::Section::Modules);
}
jobs::Ticket &ticket(View &v, int who, bool cn, const W &full) {
    auto &items = jobs::list;
    for (auto &t : items)
        if (t.id == v.lastTicket && v.lastFull == full && t.anchor.empty() && !t.cancelled && !t.cutoff &&
            t.poses < 0 && (who < 0 || t.who < 0 || t.who == who) && fs::exists(t.dir() / L"request.md")) {
            t.who = who;
            return t;
        }
    if (items.size() >= 60) {
        auto end =
            find_if(items.rbegin(), items.rend(), [](auto &t) { return t.cancelled || t.settled() || t.closed; });
        require(end != items.rend(), "60 active drafts. Cancel or finish one in Creations.");
        items.erase(next(end).base());
    }
    auto t = jobs::prepare(who, v.plan, v.mask, cn, full, v.imageMode && v.photo.w ? &v.photo : nullptr);
    v.lastTicket = t.id;
    v.lastFull = full;
    items.insert(items.begin(), move(t));
    return items.front();
}
INT_PTR CALLBACK dialog(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    auto v = view(w);
    if (m == WM_INPUT) {
        draft::Guard::observe(reinterpret_cast<HRAWINPUT>(lp));
        return FALSE;
    }
    if (m == WM_NCDESTROY) {
        KillTimer(w, tour::timer);
        if (page == w)
            page = nullptr;
        SetWindowLongPtrW(w, DWLP_USER, 0);
        delete v;
        return FALSE;
    }
    if (v) {
        if (m == WM_ERASEBKGND)
            return TRUE;
        if (m == WM_PAINT || m == WM_PRINTCLIENT) {
            PAINTSTRUCT ps{};
            HDC dc = m == WM_PAINT ? BeginPaint(w, &ps) : HDC(wp);
            try {
                repaint(w, *v, dc);
            } catch (...) {
            }
            if (m == WM_PAINT)
                EndPaint(w, &ps);
            return TRUE;
        }
        if (m == WM_CTLCOLOREDIT || m == WM_CTLCOLORSTATIC) {
            SetTextColor(HDC(wp), rgb(ui::colors.ink));
            SetBkColor(HDC(wp), rgb(ui::colors.field));
            return INT_PTR(v->fill);
        }
        if (m == WM_SETTINGCHANGE && v->ready) {
            appearance(w, *v);
            RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
        }
    }

    auto detail = [&](int mode) {
        v->detail = mode;
        v->report = mode == 3;
        SetDlgItemTextW(
            w, 347, mode ? tr(L"Back to usage", L"回到用量").c_str() : tr(L"View prompt", L"提示詞預覽").c_str());
        ShowWindow(GetDlgItem(w, 321), mode ? SW_SHOWNA : SW_HIDE);
        InvalidateRect(GetDlgItem(w, 347), nullptr, FALSE);
        InvalidateRect(w, nullptr, FALSE);
    };
    auto refresh = [&] {
        if (v->report)
            detail(0);
        auto text = compose(w);
        if (v->detail == 1)
            text = compose(w, true);
        SetDlgItemTextW(w, 321, text.c_str());
        if (v->detail)
            updateScroll(GetDlgItem(w, 321));
    };
    auto put = [&](int i, W s) {
        if (i == 321) {
            detail(3);
            v->copied = false;
            InvalidateRect(w, nullptr, FALSE);
        }
        SetDlgItemTextW(w, i, s.c_str());
        if (i == 321)
            updateScroll(GetDlgItem(w, i));
    };
    try {
        if (m == WM_INITDIALOG || (m == languageChanged && v && v->ready)) {
            if (m == WM_INITDIALOG) {
                v = new View;
                SetWindowLongPtrW(w, DWLP_USER, LONG_PTR(v));
                SetDialogDpiChangeBehavior(w, DDC_DISABLE_ALL, DDC_DISABLE_ALL);
                appearance(w, *v);
                for (int j = 302; j <= 323; j++)
                    if (j <= 311 || j >= 322)
                        SetWindowSubclass(GetDlgItem(w, j), control, 1, DWORD_PTR(v));
                SendDlgItemMessageW(w, 321, EM_SETLIMITTEXT, 131072, 0);
                SetWindowSubclass(GetDlgItem(w, 320), notesHint, 1, DWORD_PTR(v));
                SendDlgItemMessageW(w, 320, EM_SETLIMITTEXT, 2047, 0);
            }
            SetWindowTextW(w, tr(L"Create & share", L"創作與分享").c_str());
            int i = 302;
            for (auto s :
                 {tr(L"Computer", L"操作電腦"), tr(L"Writing", L"寫作"), tr(L"Machine", L"操作機器"),
                  tr(L"Sweeping", L"大掃除"), tr(L"Lift", L"拎起"), tr(L"Blink", L"瞇眼"), tr(L"Success", L"完工"),
                  tr(L"Together", L"雙人互動"), tr(L"Sounds", L"音效"), tr(L"Copy prompt", L"複製提示詞")})
                put(i++, s);
            for (int j : {347, 350, 351, 352})
                SetWindowSubclass(GetDlgItem(w, j), control, 1, DWORD_PTR(v));
            put(350, tr(L"Previous", L"上一步"));
            put(351, tr(L"Next", L"下一步"));
            put(352, tr(L"Close guide", L"關閉說明"));
            detail(v->detail);
            i = 340;
            for (auto label : {tr(L"Light", L"輕量"), tr(L"Standard", L"標準"), tr(L"Full", L"完整"),
                               tr(L"Custom", L"自訂"), tr(L"Draft in Codex", L"交給 Codex"),
                               tr(L"Draft in Claude", L"交給 Claude"), tr(L"Creations  ▾", L"創作紀錄  ▾")}) {
                SetWindowSubclass(GetDlgItem(w, i), control, 1, DWORD_PTR(v));
                put(i++, label);
            }
            i = 330;
            for (auto a :
                 {tr(L"Text concept", L"文字創作"), tr(L"Reference image", L"參考圖片"),
                  tr(L"Open file", L"選擇圖片"), tr(L"Paste", L"貼上圖片"), tr(L"Remove", L"移除"),
                  tr(L"Copy image", L"複製圖片"), tr(L"Faithful", L"忠於原圖"), tr(L"Chibi", L"日系 Q 版"),
                  tr(L"Pixel art", L"像素風格"), tr(L"Freestyle", L"自由發揮")}) {
                SetWindowSubclass(GetDlgItem(w, i), control, 1, DWORD_PTR(v));
                put(i++, a);
            }
            if (m == languageChanged) {
                v->status.clear();
                InvalidateRect(w, nullptr, FALSE);
                return TRUE;
            }
            jobs::restoreJobs();
            CheckRadioButton(w, 340, 343, 341);
            for (int who : {0, 1}) {
                v->installed[who] = testing || !draft::appPath(who).empty();
                EnableWindow(GetDlgItem(w, 344 + who), v->installed[who]);
            }
            if (!testing)
                SetTimer(w, 91, 2500, nullptr);
            CheckRadioButton(w, 330, 331, 330);
            CheckRadioButton(w, 336, 339, 336);
            for (int j : {334, 335})
                EnableWindow(GetDlgItem(w, j), FALSE);
            put(320,
                tr(L"A lilac cloud companion with a tiny star on its head.", L"一隻頭上有小星星的淡紫色雲朵精靈"));
            put(323, L"繁體中文");
            CheckRadioButton(w, 322, 323, zh() ? 323 : 322);
            for (int j : {302, 303, 306, 308, 310})
                CheckDlgButton(w, j, BST_CHECKED);
            layout(w, *v);
            refresh();
            v->ready = true;
            return TRUE;
        }
        if (!v || !v->ready)
            return FALSE;
        if (manager::processing && (m == WM_CLOSE || m == WM_COMMAND))
            return TRUE;
        if (m == WM_TIMER && wp == tour::timer) {
            auto &t = v->guide;
            if (!t.active() || ms() - t.start >= tour::duration) {
                KillTimer(w, tour::timer);
                t.start = 0;
            }
            if (t.active())
                InvalidateRect(w, nullptr, FALSE);
            return TRUE;
        }
        if (v->guide.active() && (m == WM_COMMAND || m == WM_CLOSE)) {
            if (m == WM_COMMAND && HIWORD(wp) != BN_CLICKED)
                return TRUE;
            int action = m == WM_CLOSE ? IDCANCEL : LOWORD(wp);
            int step = v->guide.index;
            if (action == IDCANCEL || action == 352)
                tourStep(w, *v, -1);
            else if (action == 350 && step > 0)
                tourStep(w, *v, step - 1);
            else if ((action == 351 || action == IDOK) && step + 1 < tour::Count)
                tourStep(w, *v, step + 1);
            return TRUE;
        }
        if (m == WM_CLOSE) {
            back(w);
            return TRUE;
        }
        if (m == WM_TIMER && wp == 91) {
            if (!manager::processing && IsWindowVisible(w)) {
                jobs::tick();
                InvalidateRect(w, nullptr, FALSE);
            }
            return TRUE;
        }
        if (m != WM_COMMAND)
            return FALSE;
        int id = LOWORD(wp);
        if (id == guideCommand && HIWORD(wp) == BN_CLICKED) {
            tourStep(w, *v, 0);
            return TRUE;
        }
        if (id == 347 && HIWORD(wp) == BN_CLICKED) {
            detail(v->detail ? 0 : 1);
            refresh();
            return TRUE;
        }
        if (id == IDCANCEL) {
            back(w);
            return TRUE;
        }
        if ((id == 320 || id == 321) && (HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS)) {
            InvalidateRect(w, nullptr, FALSE);
            return FALSE;
        }
        if (id >= 340 && id <= 343 && HIWORD(wp) == BN_CLICKED) {
            v->plan = id - 340;
            CheckRadioButton(w, 340, 343, id);
            v->copied = false;
            v->status.clear();
            layout(w, *v);
            refresh();
            return TRUE;
        }
        auto handoff = [&](jobs::Ticket t, bool cn) {
            const int who = t.who;
            if (testing || who < 0 || who > 1)
                return;
            auto text = jobs::brief(t, cn);
            HWND parent = GetParent(w);
            auto why = draft::Result::Unavailable;
            if (!fs::is_regular_file(t.dir() / L"request.md") ||
                (t.image && !fs::is_regular_file(t.dir() / L"reference.png")))
                why = draft::Result::Missing;
            else {
                draft::Guard guard(w);
                if (guard.armed && draft::activate(who, parent, &why)) {
                    why = manager::background(
                        tr(L"Preparing draft…", L"正在準備草稿…"),
                        [&] { return draft::fill(who, text, parent, guard); }, false);
                }
            }
            for (auto &entry : jobs::list)
                if (entry.id == t.id) {
                    entry.manual = why != draft::Result::Ready;
                    if (!entry.manual && entry.who < 0 && entry.anchor.empty())
                        entry.who = who;
                }
            jobs::save();
            v->status = draft::explain(why);
            put(321, v->status + L"\r\n\r\n" + text +
                         (why == draft::Result::Ready
                              ? L""
                              : tr(L"\r\n\r\nCreations → Retry draft or copy the draft with paths.",
                                   L"\r\n\r\n可由「創作紀錄」重試填入，或複製含路徑的草稿。")));
        };
        if ((id == 344 || id == 345) && HIWORD(wp) == BN_CLICKED) {
            int who = id - 344;
            if (testing || !v->installed[who])
                return TRUE;
            if (v->imageMode && !v->photo.w) {
                v->status = tr(L"Choose or paste an image first.", L"請先選擇或貼上參考圖片。");
                InvalidateRect(w, nullptr, FALSE);
                return TRUE;
            }
            auto full = compose(w, true);
            bool cn = !IsDlgButtonChecked(w, 322);
            auto &t = ticket(*v, who, cn, full);
            t.manual = true;
            jobs::save();
            handoff(t, cn);
            return TRUE;
        }
        if (id == 346 && HIWORD(wp) == BN_CLICKED) {
            jobs::tick();
            if (jobs::list.empty()) {
                v->status = tr(L"No local creations yet.", L"目前沒有創作紀錄。");
                InvalidateRect(w, nullptr, FALSE);
                return TRUE;
            }
            HMENU menu = CreatePopupMenu();
            int i = 0;
            for (auto &t : jobs::list) {
                auto sub = CreatePopupMenu();
                auto summary = (t.who < 0 ? tr(L"Manual", L"手動")
                                : t.who   ? W(L"Claude")
                                          : W(L"Codex")) +
                               L"  " + t.id.substr(0, 6) + L"   " + jobs::state(t);
                if (t.total >= 0)
                    summary += L"   " + to_wstring(t.total) + L" tokens" +
                               (t.incomplete ? tr(L" (partial)", L"（部分）") : L"");
                int base = 100 + i * 7;
                if (t.turns) {
                    auto usage = to_wstring(t.turns) + tr(L" turns · failed/stopped ", L" 輪 · 失敗或中止 ") +
                                 to_wstring(t.failures) + tr(L" · ", L" 次 · ") + to_wstring(t.failedCost) +
                                 L" tokens";
                    AppendMenuW(sub, MF_STRING | MF_GRAYED, 0, usage.c_str());
                }
                if (t.anchor.empty() && !t.cancelled && !t.cutoff && t.poses < 0) {
                    for (int provider : {0, 1})
                        if (t.who < 0 || provider == t.who)
                            AppendMenuW(sub, MF_STRING | (v->installed[provider] ? 0 : MF_GRAYED),
                                        base + 5 + provider,
                                        provider ? tr(L"Retry Claude draft", L"重試填入 Claude").c_str()
                                                 : tr(L"Retry Codex draft", L"重試填入 Codex").c_str());
                }
                AppendMenuW(sub, MF_STRING, base, tr(L"Open folder", L"開啟創作資料夾").c_str());
                AppendMenuW(sub, MF_STRING | (t.cancelled ? MF_GRAYED : 0), base + 1,
                            tr(L"Copy draft with paths", L"複製含路徑的草稿").c_str());
                AppendMenuW(sub, MF_STRING | (t.poses < 0 ? MF_GRAYED : 0), base + 2,
                            tr(L"Import and preview…", L"匯入並預覽…").c_str());
                AppendMenuW(sub, MF_STRING | ((t.cutoff || t.cancelled || t.anchor.empty()) ? MF_GRAYED : 0),
                            base + 3, tr(L"End tracking here", L"結算至目前為止").c_str());
                AppendMenuW(sub, MF_STRING | ((t.cancelled || t.cutoff) ? MF_GRAYED : 0), base + 4,
                            tr(L"Cancel tracking…", L"取消追蹤…").c_str());
                AppendMenuW(menu, MF_POPUP, UINT_PTR(sub), summary.c_str());
                i++;
            }
            RECT r{};
            GetWindowRect(GetDlgItem(w, id), &r);
            int pick = TrackPopupMenu(menu, TPM_RIGHTALIGN | TPM_RETURNCMD | TPM_NONOTIFY, r.right, r.bottom, 0, w,
                                      nullptr) -
                       100;
            DestroyMenu(menu);
            if (pick < 0 || pick / 7 >= int(jobs::list.size()))
                return TRUE;
            auto t = jobs::list[pick / 7];
            if (pick % 7 >= 5) {
                t.who = pick % 7 - 5;
                handoff(t, !IsDlgButtonChecked(w, 322));
            } else if (pick % 7 == 0) {
                if (fs::is_directory(t.dir()))
                    ShellExecuteW(w, L"open", t.dir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                else
                    put(321, tr(L"Folder not found.", L"找不到創作資料夾。"));
            } else if (pick % 7 == 1) {
                v->status = copyPrompt(w, jobs::brief(t, !IsDlgButtonChecked(w, 322)))
                                ? tr(L"Draft copied. Check the paths before sending.",
                                     L"已複製草稿，請確認路徑再自行送出。")
                                : tr(L"Clipboard busy.", L"剪貼簿忙碌中。");
                InvalidateRect(w, nullptr, FALSE);
            } else if (pick % 7 >= 3) {
                bool cancel = pick % 7 == 4;
                if (cancel && MessageBoxW(w,
                                          tr(L"Stop tracking? Files will be kept. The agent will keep running.",
                                             L"確定取消追蹤？創作檔案會保留，不會中止 AI 工作。")
                                              .c_str(),
                                          L"AI Monitor", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES)
                    return TRUE;
                for (auto &item : jobs::list)
                    if (item.id == t.id) {
                        item.cancelled = cancel;
                        item.closed = !cancel;
                        item.cutoff = epoch();
                        item.revisions[0] = item.revisions[1] = 0;
                    }
                jobs::save();
                if (!demo && !cancel)
                    logs::scan();
            } else if (t.poses >= 0 && t.stamp == jobs::stamp(t)) {
                back(w);
                manager::importFile(t.output());
            }
            return TRUE;
        }
        if (id >= 330 && id <= 339 && HIWORD(wp) == BN_CLICKED) {
            if (id <= 331) {
                bool mode = id == 331;
                if (mode == v->imageMode)
                    return TRUE;
                wchar_t draft[2048]{};
                GetDlgItemTextW(w, 320, draft, 2048);
                v->drafts[v->imageMode] = draft;
                v->imageMode = mode;
                CheckRadioButton(w, 330, 331, id);
                put(320, v->drafts[mode]);
                layout(w, *v);
            } else if (id >= 336) {
                v->style = id - 336;
                CheckRadioButton(w, 336, 339, id);
            } else {
                try {
                    if (id == 332) {
                        auto path = reference::choose(w);
                        if (path.empty())
                            return TRUE;
                        v->photo = reference::decode(bytes(path, reference::limit));
                    } else if (id == 333)
                        v->photo = reference::paste(w);
                    else if (id == 334)
                        v->photo = Sprite{};
                    else {
                        if (!v->photo.w)
                            return TRUE;
                        require(reference::copyImage(w, v->photo), "Clipboard");
                        v->status = tr(L"Image copied. Paste it alongside the prompt.",
                                       L"圖片已複製，請和提示詞貼在同一則訊息。");
                        v->copied = false;
                        InvalidateRect(w, nullptr, FALSE);
                        return TRUE;
                    }
                } catch (...) {
                    v->status = id == 335   ? tr(L"Cannot copy image. Try again.", L"無法複製圖片，請再試一次。")
                                : id == 333 ? tr(L"Cannot paste. Copy an image or open a file.",
                                                 L"無法貼上，請先複製圖片或選擇檔案。")
                                            : tr(L"Cannot open. Try PNG or JPEG under 32 MB.",
                                                 L"無法讀取，請改用 32 MB 以內的 PNG 或 JPG。");
                    InvalidateRect(w, nullptr, FALSE);
                    return TRUE;
                }
                v->lastTicket.clear();
                for (int j : {334, 335})
                    EnableWindow(GetDlgItem(w, j), v->photo.w != 0);
                InvalidateRect(w, nullptr, FALSE);
            }
            v->status.clear();
            v->copied = false;
            refresh();
            InvalidateRect(w, nullptr, FALSE);
            return TRUE;
        }
        if (id == 320 && HIWORD(wp) == EN_CHANGE) {
            updateScroll(GetDlgItem(w, 320));
            if (v->imageMode)
                InvalidateRect(GetDlgItem(w, 320), nullptr, TRUE);
        }
        bool copy = id == 311 || id == IDOK;
        if (copy || (id == 320 && HIWORD(wp) == EN_CHANGE) || (id >= 302 && id <= 310) || id == 322 || id == 323) {
            v->status.clear();
            v->copied = false;
            refresh();
            if (copy) {
                auto full = compose(w, true);
                auto &t = ticket(*v, -1, !IsDlgButtonChecked(w, 322), full);
                t.manual = true;
                jobs::save();
                v->copied = copyPrompt(w, t.tag() + L" " + full + L"\r\n\r\n" +
                                              (!IsDlgButtonChecked(w, 322)
                                                   ? L"請將完成的檔案命名為 companion.aimon-pet。"
                                                   : L"Name the completed file companion.aimon-pet."));
                if (!v->copied)
                    put(321, tr(L"Clipboard busy. Please retry.", L"剪貼簿忙碌中，請再按一次「複製提示詞」。"));
            }
            InvalidateRect(w, nullptr, FALSE);
            return TRUE;
        }
        if (id == advancedCommand) {
            if (!advanced(w))
                return TRUE;
            auto file = saveDestination(w, true, L"AIMonitor-Creator-v1.zip");
            if (!file.empty()) {
                auto r = res(301);
                require(saveFile(file, S((char *)r.data, r.size)), "Cannot save kit");
                put(321, tr(L"Developer templates saved to ", L"開發範本已儲存至 ") + file.wstring());
            }
            return TRUE;
        }
        return FALSE;
    } catch (const exception &e) {
        if (v && v->guide.active())
            tourStep(w, *v, -1);
        put(321, wide(e.what()));
        return TRUE;
    }
}
void fit() {
    if (page && view(page))
        layout(page, *view(page));
}
void open(HWND parent) {
    bool fresh = !page;
    if (fresh)
        page = CreateDialogParamW(inst, MAKEINTRESOURCEW(300), parent, dialog, 0);
    require(page && view(page) && view(page)->ready, "Cannot open creator");
    // WM_INITDIALOG already laid out a newly created page. On reuse, apply
    // any size and opacity changes while the draft is still hidden.
    if (!fresh) {
        SetLayeredWindowAttributes(page, 0, manager::editorOpacity(), LWA_ALPHA);
        fit();
    }
    ShowWindow(page, SW_SHOWNA);
    RedrawWindow(page, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    SetFocus(GetDlgItem(page, 320));
    SendDlgItemMessageW(page, 320, EM_SETSEL, -1, 0);
}
} // namespace creator
