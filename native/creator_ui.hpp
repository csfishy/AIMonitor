#pragma once
#include "reference.hpp"
namespace creator {
bool advanced(HWND w) {
    auto menu = CreatePopupMenu();
    require(menu != nullptr, "Cannot create menu");
    auto title = tr(L"Export developer templates (.zip)…", L"匯出開發範本 (.zip)…");
    AppendMenuW(menu, MF_STRING, 1, title.c_str());
    RECT anchor{};
    GetWindowRect(GetDlgItem(w, 312), &anchor);
    int choice = TrackPopupMenu(menu, TPM_RIGHTALIGN | TPM_RETURNCMD | TPM_NONOTIFY, anchor.right, anchor.bottom,
                                0, w, nullptr);
    DestroyMenu(menu);
    return choice == 1;
}
// Read the exact offline kit shipped with this build. No user files or account data.
W kitJson(int bits) {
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
        result += kitJson(bits);
    }
    return result;
}
} // namespace creator
#include <uxtheme.h>
#pragma comment(lib, "uxtheme.lib")
namespace creator {
constexpr int width = 880, guideHeight = 122, height = 500 + guideHeight;
struct View {
    float scale = 1, headerScale = 1;
    Surface background, button;
    HFONT font{};
    HBRUSH fill{};
    bool ready = false, report = false, copied = false;
    bool imageMode = false;
    int style = 0;
    W drafts[2], status;
    Sprite photo;
    int extra() const { return imageMode ? 104 : 0; }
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
COLORREF rgb(Color c) {
    return RGB(c >> 16, (c >> 8) & 255, c & 255);
}
void appearance(HWND w, View &v) {
    ui::theme();
    if (v.fill)
        DeleteObject(v.fill);
    v.fill = CreateSolidBrush(rgb(ui::colors.field));
    BOOL dark = !pref.light && !ui::contrast;

    for (int id : {320, 321})
        SetWindowTheme(GetDlgItem(w, id), dark ? L"DarkMode_Explorer" : nullptr, nullptr);
}
void layout(HWND w, View &v) {
    RECT r{};
    auto parent = GetParent(w);
    GetClientRect(parent, &r);
    if (!r.right || !r.bottom)
        return;
    float previous = v.scale;
    v.scale = min(r.right / float(width), r.bottom / float(height + v.extra()));
    auto px = [&](int x) { return int(round(x * v.scale)); };
    int marginX = (r.right - px(width)) / 2, marginY = (r.bottom - px(height + v.extra())) / 2;
    SetWindowPos(w, nullptr, 0, 0, r.right, r.bottom, SWP_NOZORDER | SWP_NOACTIVATE);
    auto place = [&](int id, int a, int b, int c, int d) {
        MoveWindow(GetDlgItem(w, id), marginX + px(a), marginY + px(b + guideHeight), px(c), px(d), FALSE);
    };
    v.headerScale = manager::centerZoom(r.right, r.bottom, GetDpiForWindow(parent) / 96.f);
    auto logicalWidth = r.right / v.headerScale;
    auto placeHeader = [&](int id, BoxF slot) {
        auto unit = [&](float x) { return int(round(x * v.headerScale)); };
        MoveWindow(GetDlgItem(w, id), unit(slot.left), unit(slot.top), unit(slot.right) - unit(slot.left),
                   unit(slot.bottom) - unit(slot.top), FALSE);
    };
    placeHeader(317, manager::pageSlot(logicalWidth));
    placeHeader(312, manager::toolSlot(logicalWidth));
    int d = v.extra();
    place(330, 40, 76, 184, 34);
    place(331, 232, 76, 184, 34);
    for (int i = 332; i <= 339; i++)
        ShowWindow(GetDlgItem(w, i), v.imageMode ? SW_SHOWNA : SW_HIDE);
    if (v.imageMode) {
        place(332, 150, 120, 92, 32);
        place(333, 248, 120, 88, 32);
        place(334, 342, 120, 74, 32);
        place(320, 160, 165, 246, 48);
        for (int i = 0; i < 4; i++)
            place(336 + i, 40 + 96 * i, 256, 88, 35);
        place(335, 676, 399 + d, 164, 34);
    } else
        place(320, 52, 131, 352, 61);
    for (int i = 0; i < 9; i++)
        place(302 + i, 40 + i % 3 * 128, 249 + d + i / 3 * 45, 120, 36);
    place(323, 212, 399 + v.extra(), 100, 34);
    place(322, 320, 399 + v.extra(), 96, 34);
    place(321, 476, 123, 352, 220 + d);
    place(311, 464, 399 + d, v.imageMode ? 204 : 376, 34);
    if (!v.font || round(15 * previous) != px(15)) {
        auto old = v.font;
        v.font = CreateFontW(-px(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        for (int id : {320, 321})
            SendDlgItemMessageW(w, id, WM_SETFONT, WPARAM(v.font), FALSE);
        if (old)
            DeleteObject(old);
    }
    RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}
// Fixed line breaks keep the instructions readable at the smallest supported window size.
struct Step {
    W title;
    array<W, 3> lines;
};
array<Step, 4> instructions(bool photo = false) {
    if (photo) {
        auto a = instructions();
        if (zh()) {
            a[0] = {L"選擇參考圖片",
                    {L"選取或貼上圖片，選擇造型", L"還原程度，也能補充描述。", L"圖片只在本機預覽。"}};
            a[1] = {L"貼上文字與圖片",
                    {L"先貼上提示詞，暫時別送出。", L"再複製圖片，貼到同一則", L"訊息，確認圖文後一起送出。"}};
        } else {
            a[0] = {L"Choose a reference",
                    {L"Open or paste an image.", L"Pick a style and add notes.", L"Preview stays on this PC."}};
            a[1] = {L"Send both to an AI",
                    {L"Copy and paste the prompt.", L"Then copy and paste the", L"image into the same message."}};
        }
        return a;
    }
    if (zh())
        return {{{L"設計角色", {L"在「文字創作」描述外型、", L"配色和個性，再勾選動作、", L"音效與提示詞語言。"}},
                 {L"交給 AI 製作", {L"按「複製完整提示詞」，", L"貼到能製圖和打包檔案的", L"AI 對話中，再送出。"}},
                 {L"取得精靈模組",
                  {L"儲存 AI 交付的 .aimon-pet", L"檔案，無須解壓縮。若只拿到", L"圖片，請 AI 繼續打包。"}},
                 {L"匯入並套用",
                  {L"回到精靈管理中心，按", L"「匯入模組」選取檔案，再按", L"「套用至 Codex」或 Claude。"}}}};
    return {{{L"Design your companion",
              {L"Describe its look and colors.", L"Choose poses, sounds and", L"your prompt language."}},
             {L"Send to an AI",
              {L"Click Copy full prompt. Paste", L"and send it to an AI that can", L"draw and package files."}},
             {L"Save the pack",
              {L"Save the .aimon-pet file as is.", L"Only got an image? Ask the", L"AI to finish packaging it."}},
             {L"Import and apply",
              {L"Go back to the center. Click", L"Import pack, select the file,",
               L"then Apply to Codex or Claude."}}}};
}
void drawGuide(bool copied, bool photo) {
    auto &p = ui::colors;
    rect(22, 68, 836, guideHeight - 14, 12, p.surface, 1, p.edge, 1);
    auto steps = instructions(photo);
    for (int i = 0; i < 4; ++i) {
        float x = 22 + 209.f * i;
        if (i)
            line(x, 83, x, 161, p.edge);
        bool next = copied && i == 1;
        dot(x + 25, 91, 11, next ? p.accent : p.selected);
        label(to_wstring(i + 1), x + 14, 80, 22, 22, next ? p.field : p.accent, 13, true, 1);
        label(steps[i].title, x + 43, 78, 162, 26, next ? p.accent : p.ink, 14, true);
        for (int j = 0; j < 3; j++)
            label(steps[i].lines[j], x + 13, 106 + 19.f * j, 185, 19, p.muted, 13);
    }
}
void repaint(HWND w, View &v, HDC dc) {
    auto &p = ui::colors;
    RECT r{};
    GetClientRect(w, &r);
    if (!r.right || !r.bottom)
        return;
    auto &s = v.background;
    s.begin(r.right, r.bottom, v.scale);
    rect(0, 0, r.right / v.scale + 1, r.bottom / v.scale + 1, 0, p.field);
    rt->SetTransform(Mat::Scale(v.headerScale, v.headerScale));
    manager::pageHeader(r.right / v.headerScale, tr(L"Create & share", L"創作與分享"),
                        tr(L"Offline  ·  No data sent to AI services", L"離線創作  ·  不會傳送資料給 AI 服務"));
    rt->SetTransform(Mat::Scale(v.scale, v.scale) *
                     Mat::Translation(float((r.right - int(round(width * v.scale))) / 2),
                                      float((r.bottom - int(round((height + v.extra()) * v.scale))) / 2)));
    drawGuide(v.copied, v.imageMode);
    Mat body;
    rt->GetTransform(&body);
    rt->SetTransform(Mat::Translation(0, guideHeight) * body);
    for (float x : {22.f, 446.f})
        rect(x, 68, 412, 383 + float(v.extra()), 12, p.surface, 1, p.edge, 1);
    if (v.imageMode) {
        rect(40, 120, 100, 100, 8, p.field, 1, p.edge, 1);
        if (v.photo.bitmap) {
            float scale = 94.f / max(v.photo.w, v.photo.h);
            float a = scale * v.photo.w, b = scale * v.photo.h;
            v.photo.paint(box(90 - a / 2, 170 - b / 2, a, b), box(0, 0, float(v.photo.w), float(v.photo.h)));
        } else {
            label(L"PNG · JPG", 40, 147, 100, 22, p.muted, 13, true, 1);
            label(L"WebP", 40, 169, 100, 22, p.muted, 13, false, 1);
        }
        label(tr(L"Reference style", L"造型還原程度"), 40, 222, 200, 32, p.ink, 15, true);
        label(tr(L"Optional notes above", L"上方可補充描述（選填）"), 208, 222, 208, 32, p.muted, 12, false, 2);
    }
    label(tr(L"Poses & sounds", L"動作與音效"), 40, 209 + float(v.extra()), 230, 36, p.ink, 16, true);
    label(tr(L"Multiple choice", L"可複選"), 267, 209 + float(v.extra()), 149, 36, p.muted, 12, false, 2);
    label(tr(L"Prompt language", L"提示詞語言"), 40, 399 + float(v.extra()), 168, 34, p.ink, 14, true);
    label(v.report ? tr(L"Results", L"處理結果") : tr(L"Prompt preview", L"提示詞預覽"), 464, 76, 240, 35, p.ink,
          16, true);
    if (v.copied)
        label(tr(L"Copied", L"已複製"), 704, 76, 136, 35, p.accent, 13, true, 2);
    for (int i = 0; i < 2; i++) {
        bool focused = GetFocus() == GetDlgItem(w, 320 + i);
        bool ref = !i && v.imageMode;
        rect(ref ? 150 : 40.f + i * 424.f,
             i     ? 112.f
             : ref ? 158
                   : 120,
             ref ? 266.f : 376.f,
             i     ? 242 + float(v.extra())
             : ref ? 62
                   : 83,
             8, p.field, 1, focused ? p.accent : p.edge, focused ? 2.f : 1.f);
    }
    label(v.imageMode ? (!v.status.empty() ? v.status
                         : v.copied        ? tr(L"Paste the prompt first, then attach your image.",
                                                L"先貼上提示詞，接著附上圖片再送出。")
                                           : tr(L"Includes pack specs. Attach the image separately.",
                                                L"已附模組規格，參考圖片請另外貼上。"))
          : v.copied
              ? tr(L"Paste into your AI chat and send to start creating.",
                   L"請貼到 AI 對話中並送出，讓 AI 開始製作。")
              : tr(L"✓  Pack specs and build instructions included", L"✓  自動附上 AIMonitor 模組規格與製作指引"),
          464, 358 + float(v.extra()), 376, 34, p.accent, 13, true, 1);
    label(
        demo
            ? tr(L"Have the .aimon-pet file? Import and apply it in the regular app. Demo changes are temporary.",
                 L"已取得 .aimon-pet 檔案？請在一般模式的精靈管理中心匯入並套用。示範模式不會儲存設定。")
            : tr(L"Have the .aimon-pet file? Return to the center, import it and apply it to your next companion.",
                 L"已取得 .aimon-pet 檔案？回到精靈管理中心匯入並套用，新出現的精靈就會換上你的造型。"),
        22, 459 + float(v.extra()), 836, 30, p.muted, 13, false, 1);
    s.finish();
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
            auto &p = ui::colors;
            bool choice = id <= 310 || (id >= 322 && id <= 331) || id >= 336;
            auto state = SendMessageW(b, BM_GETSTATE, 0, 0);
            bool on = choice && (state & BST_CHECKED), focus = b == GetFocus(),
                 over = GetPropW(b, L"Hot") != nullptr || (state & BST_PUSHED);
            wchar_t txt[120]{};
            GetWindowTextW(b, txt, 120);
            bool header = id == 312 || id == 317;
            float scale = header ? v.headerScale : v.scale;
            s.begin(rc.right, rc.bottom, scale);
            float a = rc.right / scale, h = rc.bottom / scale;
            rect(0, 0, a + 1, h + 1, 0, header ? p.field : p.surface);
            if (id == 317 && !ui::contrast) {
                Color fill = pref.light ? (over ? 0xffd5d9 : 0xffebed) : (over ? 0x64303b : 0x47252d);
                Color edge = pref.light ? 0xd64858 : 0xff8191;
                rect(1, 1, a - 2, h - 2, 7, fill, 1, edge, focus ? 2.f : 1.f);
                label(txt, 4, 0, a - 8, h, pref.light ? 0xa31c32 : 0xffb3bc, 13, true, 1);
            } else
                manager::buttonFace(1, 1, a - 2, h - 2, txt, on, IsWindowEnabled(b) != 0, id == 311, over, focus,
                                    false);
            if (on && id <= 310) {
                line(9, h / 2, 12, h / 2 + 3, p.accent, 1.7f);
                line(12, h / 2 + 3, 17, h / 2 - 3, p.accent, 1.7f);
            }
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
    return full ? prompt(conceptText, mask, chinese) : summaryText(conceptText, mask, chinese);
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
void back(HWND w) {
    auto parent = GetParent(w);
    ShowWindow(w, SW_HIDE);
    SetFocus(parent);
    InvalidateRect(parent, nullptr, FALSE);
}
INT_PTR CALLBACK dialog(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    auto v = view(w);
    if (m == WM_NCDESTROY) {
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

    auto put = [&](int i, W s) {
        if (i == 321) {
            v->report = true;
            v->copied = false;
            InvalidateRect(w, nullptr, FALSE);
        }
        SetDlgItemTextW(w, i, s.c_str());
    };
    try {
        if (m == WM_INITDIALOG) {
            v = new View;
            SetWindowLongPtrW(w, DWLP_USER, LONG_PTR(v));
            SetDialogDpiChangeBehavior(w, DDC_DISABLE_ALL, DDC_DISABLE_ALL);
            appearance(w, *v);
            for (int j = 302; j <= 323; j++)
                if (j <= 312 || j == 317 || j >= 322)
                    SetWindowSubclass(GetDlgItem(w, j), control, 1, DWORD_PTR(v));
            SendDlgItemMessageW(w, 321, EM_SETLIMITTEXT, 131072, 0);
            SetWindowTextW(w, tr(L"Create & share", L"創作與分享").c_str());
            SendDlgItemMessageW(w, 320, EM_SETLIMITTEXT, 2047, 0);
            int i = 302;
            for (auto s : {tr(L"Computer", L"操作電腦"), tr(L"Writing", L"寫作"), tr(L"Machine", L"操作機器"),
                           tr(L"Sweeping", L"大掃除"), tr(L"Lift", L"拎起"), tr(L"Blink", L"瞇眼"),
                           tr(L"Success", L"完工"), tr(L"Together", L"雙人互動"), tr(L"Sounds", L"音效"),
                           tr(L"Copy full prompt", L"複製完整提示詞"), tr(L"Advanced  ▾", L"進階功能  ▾")})
                put(i++, s);
            i = 330;
            for (auto a :
                 {tr(L"Text concept", L"文字創作"), tr(L"Reference image", L"參考圖片"),
                  tr(L"Open file", L"選擇圖片"), tr(L"Paste", L"貼上圖片"), tr(L"Remove", L"移除"),
                  tr(L"Copy image", L"複製圖片"), tr(L"Faithful", L"忠於原圖"), tr(L"Chibi", L"日系 Q 版"),
                  tr(L"Pixel art", L"像素風格"), tr(L"Freestyle", L"自由發揮")}) {
                SetWindowSubclass(GetDlgItem(w, i), control, 1, DWORD_PTR(v));
                put(i++, a);
            }
            CheckRadioButton(w, 330, 331, 330);
            CheckRadioButton(w, 336, 339, 336);
            for (int j : {334, 335})
                EnableWindow(GetDlgItem(w, j), FALSE);
            put(320,
                tr(L"A lilac cloud companion with a tiny star on its head.", L"一隻頭上有小星星的淡紫色雲朵精靈"));
            put(323, L"繁體中文");
            put(317, tr(L"Back to Center", L"回到精靈管理中心"));
            CheckRadioButton(w, 322, 323, zh() ? 323 : 322);
            for (int j : {302, 303, 306, 308, 310})
                CheckDlgButton(w, j, BST_CHECKED);
            layout(w, *v);
            SetDlgItemTextW(w, 321, compose(w).c_str());
            v->ready = true;
            return TRUE;
        }
        if (!v || !v->ready)
            return FALSE;
        if (manager::processing && (m == WM_CLOSE || m == WM_COMMAND))
            return TRUE;
        if (m == WM_CLOSE) {
            back(w);
            return TRUE;
        }
        if (m != WM_COMMAND)
            return FALSE;
        int id = LOWORD(wp);
        if (id == IDCANCEL || id == 317) {
            back(w);
            return TRUE;
        }
        if ((id == 320 || id == 321) && (HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS)) {
            InvalidateRect(w, nullptr, FALSE);
            return FALSE;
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
                for (int j : {334, 335})
                    EnableWindow(GetDlgItem(w, j), v->photo.w != 0);
                InvalidateRect(w, nullptr, FALSE);
            }
            v->status.clear();
            v->report = v->copied = false;
            SetDlgItemTextW(w, 321, compose(w).c_str());
            InvalidateRect(w, nullptr, FALSE);
            return TRUE;
        }
        bool copy = id == 311 || id == IDOK;
        if (copy || (id == 320 && HIWORD(wp) == EN_CHANGE) || (id >= 302 && id <= 310) || id == 322 || id == 323) {
            v->status.clear();
            v->report = false;
            v->copied = false;
            SetDlgItemTextW(w, 321, compose(w).c_str());
            if (copy) {
                v->copied = copyPrompt(w, compose(w, true));
                if (!v->copied)
                    put(321,
                        tr(L"Clipboard busy. Please retry.", L"剪貼簿忙碌中，請再按一次「複製完整提示詞」。"));
            }
            InvalidateRect(w, nullptr, FALSE);
            return TRUE;
        }
        if (id == 312) {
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
        put(321, wide(e.what()));
        return TRUE;
    }
}
void fit() {
    if (page && view(page))
        layout(page, *view(page));
}
void open(HWND parent) {
    if (!page)
        page = CreateDialogParamW(inst, MAKEINTRESOURCEW(300), parent, dialog, 0);
    require(page && view(page) && view(page)->ready, "Cannot open creator");
    manager::down = manager::hover = 0;
    fit();
    ShowWindow(page, SW_SHOW);
    SetFocus(GetDlgItem(page, 320));
    SendDlgItemMessageW(page, 320, EM_SETSEL, -1, 0);
}
} // namespace creator
