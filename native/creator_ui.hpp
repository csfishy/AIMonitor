#pragma once
namespace creator {
fs::path choose(HWND w, bool save, W ext, W filename = L"") {
    wchar_t buf[32768]{};
    wcscpy_s(buf, filename.c_str());
    OPENFILENAMEW o{sizeof(o)};
    o.hwndOwner = w;
    o.lpstrFile = buf;
    o.nMaxFile = 32768;
    o.lpstrFilter = !save           ? L"Companion Pack\0manifest.json;*.aimon-pet\0"
                    : ext == L"zip" ? L"ZIP\0*.zip\0"
                    : ext == L"png" ? L"PNG\0*.png\0"
                                    : L"Companion Pack\0*.aimon-pet\0";
    o.lpstrDefExt = ext.c_str();
    o.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (!(save ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o)))
        return {};
    if (save)
        require(lower(fs::path(buf).extension().wstring()) == L"." + ext, "Check filename extension.");
    return buf;
}
// Read the exact offline kit shipped with this build. No user files or account data.
const W &kitJson() {
    static const W appendix = [] {
        auto r = res(301);
        struct Reader {
            mz_zip_archive z{};
            ~Reader() { mz_zip_reader_end(&z); }
        } zip;
        require(mz_zip_reader_init_mem(&zip.z, r.data, r.size, 0) != 0, "Cannot read embedded creator kit");
        W text;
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
            text += L"\r\n\r\n" + wide(name) + L"\r\n" + wide(J::parse(raw).dump());
        }
        require(text.size() < 120000, "Reference exceeds prompt capacity");
        return text;
    }();
    return appendix;
}
W prompt(W idea, int bits, bool chinese, bool includeJson = true) {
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
    if (includeJson) {
        result += chinese ? L"\r\n\r\n下方已附規格與範例，無須向使用者索取工具包。Schema "
                            L"和動作清單供查閱，不放入模組。Starter 與 Luma 僅示範格式，請勿沿用其角色、id "
                            L"或授權。只製作上方指定動作並自行產生對應素材，移除未使用的檔案引用。"
                          : L"\r\n\r\nAll JSON references follow. No kit upload is needed. Keep the schema and "
                            L"action catalog outside the pack. Starter and Luma are format examples only. Do not "
                            L"copy their identity, IDs or licenses. Create assets for the requested actions only "
                            L"and remove unused file references.";
        result += kitJson();
    }
    return result;
}
} // namespace creator
#include <uxtheme.h>
#pragma comment(lib, "uxtheme.lib")
namespace creator {
constexpr int width = 880, height = 605;
struct View {
    float scale = 1;
    Surface background, button;
    HFONT font{};
    HBRUSH fill{};
    bool ready = false, report = false, copied = false;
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
    DwmSetWindowAttribute(w, 20, &dark, sizeof(dark));
    SetLayeredWindowAttributes(w, 0, BYTE(ui::contrast ? 255 : pref.alpha * 255 / 100), LWA_ALPHA);
    for (int id : {320, 321})
        SetWindowTheme(GetDlgItem(w, id), dark ? L"DarkMode_Explorer" : nullptr, nullptr);
}
void layout(HWND w, View &v, POINT pt, float dpi) {
    auto area = workArea(pt);
    RECT border{};
    AdjustWindowRectExForDpi(&border, DWORD(GetWindowLongPtrW(w, GWL_STYLE)), FALSE,
                             DWORD(GetWindowLongPtrW(w, GWL_EXSTYLE)), UINT(96 * dpi));
    int bw = border.right - border.left, bh = border.bottom - border.top;
    v.scale = min({dpi, (area.right - area.left - bw - 8) / float(width),
                   (area.bottom - area.top - bh - 8) / float(height)});
    auto px = [&](int x) { return int(round(x * v.scale)); };
    int Wd = px(width) + bw, Ht = px(height) + bh;
    int x = clamp(int(pt.x) - Wd / 2, int(area.left), max(int(area.left), int(area.right) - Wd));
    int y = clamp(int(pt.y) - Ht / 2, int(area.top), max(int(area.top), int(area.bottom) - Ht));
    SetWindowPos(w, nullptr, x, y, Wd, Ht, SWP_NOZORDER | SWP_NOACTIVATE);
    auto place = [&](int id, int a, int b, int c, int d) {
        MoveWindow(GetDlgItem(w, id), px(a), px(b), px(c), px(d), FALSE);
    };
    place(312, 682, 16, 176, 36);
    place(320, 52, 123, 352, 69);
    for (int i = 0; i < 9; i++)
        place(302 + i, 40 + i % 3 * 128, 249 + i / 3 * 45, 120, 36);
    place(323, 212, 399, 100, 34);
    place(322, 320, 399, 96, 34);
    place(321, 476, 123, 352, 252);
    place(324, 464, 399, 164, 34);
    place(311, 636, 399, 204, 34);
    for (int i = 0; i < 4; i++)
        place(313 + i, 40 + i * 203, 531, 191, 36);
    auto old = v.font;
    v.font = CreateFontW(-px(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                         CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    for (int id : {320, 321})
        SendDlgItemMessageW(w, id, WM_SETFONT, WPARAM(v.font), FALSE);
    if (old)
        DeleteObject(old);
    RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}
void repaint(HWND w, View &v, HDC dc) {
    auto &p = ui::colors;
    RECT r{};
    GetClientRect(w, &r);
    if (!r.right || !r.bottom)
        return;
    auto &s = v.background;
    s.begin(r.right, r.bottom, v.scale);
    rect(0, 0, width + 1, height + 1, 0, p.field);
    label(tr(L"Create & share", L"創作與分享"), 22, 13, 275, 40, p.ink, 23, true);
    dot(319, 34, 4, p.accent);
    label(tr(L"Offline  ·  No data sent to AI services", L"離線創作  ·  不會傳送資料給 AI 服務"), 332, 17, 346, 34,
          p.muted, 13);
    for (float x : {22.f, 446.f})
        rect(x, 68, 412, 383, 12, p.surface, 1, p.edge, 1);
    label(tr(L"Character concept", L"角色構想"), 40, 76, 365, 35, p.ink, 16, true);
    label(tr(L"Poses & sounds", L"動作與音效"), 40, 209, 230, 36, p.ink, 16, true);
    label(tr(L"Multiple choice", L"可複選"), 267, 209, 149, 36, p.muted, 12, false, 2);
    label(tr(L"Prompt language", L"提示詞語言"), 40, 399, 168, 34, p.ink, 14, true);
    label(v.report ? tr(L"Results", L"處理結果") : tr(L"Prompt preview", L"提示詞預覽"), 464, 76, 240, 35, p.ink,
          16, true);
    if (v.copied)
        label(tr(L"Copied", L"已複製"), 704, 76, 136, 35, p.accent, 13, true, 2);
    for (int i = 0; i < 2; i++) {
        bool focused = GetFocus() == GetDlgItem(w, 320 + i);
        rect(40 + i * 424, 112, 376, i ? 274 : 91, 8, p.field, 1, focused ? p.accent : p.edge,
             focused ? 2.f : 1.f);
    }
    rect(22, 465, 836, 120, 12, p.surface, 1, p.edge, 1);
    label(tr(L"Pack tools", L"模組工具"), 40, 473, 262, 28, p.ink, 16, true);
    label(tr(L"Choose manifest.json or an .aimon-pet file after selecting a tool.",
             L"選擇工具後，開啟 manifest.json 或 .aimon-pet 模組檔。"),
          40, 499, 785, 23, p.muted, 13);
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
            bool choice = id <= 310 || id >= 322;
            auto state = SendMessageW(b, BM_GETSTATE, 0, 0);
            bool on = choice && (state & BST_CHECKED), focus = b == GetFocus(),
                 over = GetPropW(b, L"Hot") != nullptr || (state & BST_PUSHED);
            wchar_t txt[120]{};
            GetWindowTextW(b, txt, 120);
            s.begin(rc.right, rc.bottom, v.scale);
            float a = rc.right / v.scale, h = rc.bottom / v.scale;
            rect(0, 0, a + 1, h + 1, 0, id == 312 ? p.field : p.surface);
            manager::buttonFace(1, 1, a - 2, h - 2, txt, on, true, id == 311, over, focus, false);
            if (on && (id <= 310 || id == 324)) {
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
    if (m == BM_SETCHECK || m == BM_SETSTATE || m == WM_SETFOCUS || m == WM_KILLFOCUS || m == WM_SETTEXT)
        InvalidateRect(b, nullptr, FALSE);
    return result;
}
W compose(HWND w) {
    wchar_t idea[2048]{};
    GetDlgItemTextW(w, 320, idea, 2048);
    int mask = 0;
    for (int j = 0; j < 9; j++)
        if (IsDlgButtonChecked(w, 302 + j))
            mask |= 1 << j;
    return prompt(idea, mask, !IsDlgButtonChecked(w, 322), IsDlgButtonChecked(w, 324) == BST_CHECKED);
}

INT_PTR CALLBACK dialog(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    auto v = view(w);
    if (m == WM_NCDESTROY) {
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
        if (m == WM_DPICHANGED && v->ready) {
            auto r = reinterpret_cast<RECT *>(lp);
            layout(w, *v, {(r->left + r->right) / 2, (r->top + r->bottom) / 2}, LOWORD(wp) / 96.f);
            return TRUE;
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
            for (int j = 302; j <= 324; j++)
                if (j <= 316 || j >= 322)
                    SetWindowSubclass(GetDlgItem(w, j), control, 1, DWORD_PTR(v));
            SendDlgItemMessageW(w, 321, EM_SETLIMITTEXT, 131072, 0);
            SetWindowTextW(w, tr(L"Create & share", L"創作與分享").c_str());
            SendDlgItemMessageW(w, 320, EM_SETLIMITTEXT, 2047, 0);
            int i = 302;
            for (auto s :
                 {tr(L"Computer", L"操作電腦"), tr(L"Writing", L"寫作"), tr(L"Machine", L"操作機器"),
                  tr(L"Sweeping", L"大掃除"), tr(L"Lift", L"拎起"), tr(L"Blink", L"瞇眼"), tr(L"Success", L"完工"),
                  tr(L"Together", L"雙人互動"), tr(L"Sounds", L"音效"), tr(L"Copy prompt", L"複製提示詞"),
                  tr(L"Save creator kit", L"儲存創作工具包"), tr(L"Validate", L"驗證模組"),
                  tr(L"Preview", L"試演"), tr(L"Contact sheet", L"動作總覽圖"), tr(L"Build pack", L"打包模組")})
                put(i++, s);
            put(320,
                tr(L"A lilac cloud companion with a tiny star on its head.", L"一隻頭上有小星星的淡紫色雲朵精靈"));
            put(323, L"繁體中文");
            put(324, tr(L"Include JSON", L"附上 JSON 規格"));
            CheckDlgButton(w, 324, BST_CHECKED);
            CheckRadioButton(w, 322, 323, zh() ? 323 : 322);
            for (int j : {302, 303, 306, 308, 310})
                CheckDlgButton(w, j, BST_CHECKED);
            POINT pt = cursor();
            RECT parent{};
            if (GetWindowRect(GetParent(w), &parent))
                pt = {(parent.left + parent.right) / 2, (parent.top + parent.bottom) / 2};
            else {
                auto r = workArea(pt);
                pt = {(r.left + r.right) / 2, (r.top + r.bottom) / 2};
            }
            layout(w, *v, pt, dpiAt(pt));
            SetDlgItemTextW(w, 321, compose(w).c_str());
            v->ready = true;
            return TRUE;
        }
        if (!v || !v->ready)
            return FALSE;
        if (manager::processing && (m == WM_CLOSE || m == WM_COMMAND))
            return TRUE;
        if (m != WM_COMMAND)
            return FALSE;
        int id = LOWORD(wp);
        if (id == IDCANCEL) {
            EndDialog(w, 0);
            return TRUE;
        }
        if ((id == 320 || id == 321) && (HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS)) {
            InvalidateRect(w, nullptr, FALSE);
            return FALSE;
        }
        bool copy = id == 311 || id == IDOK;
        if (copy || (id == 320 && HIWORD(wp) == EN_CHANGE) || (id >= 302 && id <= 310) || id == 322 || id == 323 ||
            id == 324) {
            v->report = false;
            v->copied = false;
            SetDlgItemTextW(w, 321, compose(w).c_str());
            if (copy) {
                auto edit = GetDlgItem(w, 321);
                DWORD before = GetClipboardSequenceNumber();
                SendMessageW(edit, EM_SETSEL, 0, -1);
                SendMessageW(edit, WM_COPY, 0, 0);
                SendMessageW(edit, EM_SETSEL, 0, 0);
                v->copied = before != GetClipboardSequenceNumber();
            }
            InvalidateRect(w, nullptr, FALSE);
            return TRUE;
        }
        if (id == 312) {
            auto file = choose(w, true, L"zip", L"AIMonitor-Creator-v1.zip");
            if (!file.empty()) {
                auto r = res(301);
                require(saveFile(file, S((char *)r.data, r.size)), "Cannot save kit");
                put(321, file.wstring());
            }
            return TRUE;
        }
        if (id < 313 || id > 316)
            return FALSE;
        auto file = choose(w, false, L"");
        if (file.empty())
            return TRUE;
        Project p;
        try {
            manager::background(
                tr(L"Checking pack…", L"正在驗證模組…"),
                [&] {
                    p.load(file);
                    return true;
                },
                false);
        } catch (const exception &) {
            put(321, wide(p.report["errors"].dump(2, 32, false, J::error_handler_t::replace)));
            return TRUE;
        }
        W summary = tr(L"Valid   ", L"驗證通過　") + wide(p.art->id) + L"   v" + wide(p.art->ver) +
                    tr(L"\r\nFallbacks   ", L"\r\n替代動作　") + to_wstring(p.report["missing"].size()) + L"\r\n";
        for (auto &[k, v] : p.report["fallback"].items())
            summary += wide(k) + L" → " + wide(v.get<S>()) + L"\r\n";
        for (auto &j : p.report["warnings"])
            if (!j.contains("resolved"))
                summary += wide(str(j, "file") + " " + str(j, "suggestion")) + L"\r\n";
        put(321, summary);
        if (id == 314) {
            W args = L"--preview-pack \"" + file.wstring() + L"\"";
            require(INT_PTR(ShellExecuteW(w, L"open", exe.c_str(), args.c_str(), nullptr, SW_SHOWNORMAL)) > 32,
                    "Cannot start preview");
        } else if (id >= 315) {
            bool sheet = id == 315;
            auto dest = choose(w, true, sheet ? L"png" : L"aimon-pet",
                               sheet ? L"contact-sheet.png" : wide(p.art->id + "-" + p.art->ver + ".aimon-pet"));
            if (dest.empty())
                return TRUE;
            if (lower(file.filename().wstring()) == L"manifest.json")
                require(!inside(file.parent_path(), dest), "Save outside the project.");
            require(!fs::exists(dest) || !fs::equivalent(file, dest), "Choose a different output.");
            if (sheet) {
                p.art->uploadPending();
                require(saveFile(dest, p.sheet(true)), "Cannot save sheet");
            } else
                manager::background(
                    tr(L"Packing…", L"正在封裝…"),
                    [&] {
                        require(saveFile(dest, packs::zip(p.data)), "Cannot save pack");
                        return true;
                    },
                    false);
            put(321, dest.wstring() + L"\r\n" + summary);
        }
        return TRUE;
    } catch (const exception &e) {
        put(321, wide(e.what()));
        return TRUE;
    }
}
void open(HWND w) {
    require(DialogBoxParamW(inst, MAKEINTRESOURCEW(300), w, dialog, 0) != -1, "Cannot open creator");
}
} // namespace creator
