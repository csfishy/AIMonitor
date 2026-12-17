#pragma once
void togglePets();
void localizePets();
POINT anchor();
namespace ui {
POINT pos{};
void redraw() {
    draw();
    screen.present(panel, pos.x, pos.y);
}
void layout(RECT r, float dpi) {
    const long pad = lround(8 * dpi);
    scale = min({dpi, (r.right - r.left - 2 * pad) / 552.f, (r.bottom - r.top - 2 * pad) / 566.f});
    pos = {r.right - pad - lround(552 * scale), r.bottom - pad - lround(566 * scale)};
}
void show() {
    auto p = anchor();
    layout(workArea(p), dpiAt(p));
    dialog = 0;
    focus = Settings;
    hover = down = None;
    hoverRow = -1;
    redraw();
    SetForegroundWindow(panel);
    SetFocus(panel);
    logs::scan();
}
void save() {
    if (!demo && !testing)
        saveError = !savePrefs();
}
void csv() {
    wchar_t file[MAX_PATH] = L"AI-Monitor.csv";
    OPENFILENAMEW o{sizeof(o)};
    o.hwndOwner = panel;
    o.lpstrFile = file;
    o.nMaxFile = MAX_PATH;
    o.lpstrFilter = L"CSV\0*.csv\0";
    o.lpstrDefExt = L"csv";
    o.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
    fileDialog = true;
    if (GetSaveFileNameW(&o)) {
        S data = "\xEF\xBB\xBFRecordedAt,RemainingPercent\r\n";
        auto &v = hist[which];
        size_t from = 0;
        if (!all)
            for (size_t i = 1; i < v.size(); i++)
                if (v[i].left > v[i - 1].left)
                    from = i;
        for (size_t i = from; i < v.size(); i++)
            data += iso(v[i].at) + "," + to_string(v[i].left) + "\r\n";
        flash(saveFile(file, data) ? tr(L"Saved", L"已儲存") : tr(L"Save failed", L"儲存失敗"));
    }
    fileDialog = false;
}
void copyChart() {
    auto pix = [](float v) { return long(round(v * scale)); };
    RECT r{pix(24), pix(254), pix(528), pix(441)};
    auto bytes = screen.png(r);
    if (!OpenClipboard(panel))
        return;
    EmptyClipboard();
    auto put = [](UINT fmt, const void *p, size_t n) {
        auto h = GlobalAlloc(GMEM_MOVEABLE, n);
        if (!h)
            return;
        void *d = GlobalLock(h);
        if (d) {
            memcpy(d, p, n);
            GlobalUnlock(h);
            if (SetClipboardData(fmt, h))
                return;
        }
        GlobalFree(h);
    };
    put(RegisterClipboardFormatW(L"PNG"), bytes.data(), bytes.size());
    int w = r.right - r.left, h = r.bottom - r.top;
    vector<DWORD> pixels(w * h + 10);
    BITMAPINFOHEADER bi{40, w, -h, 1, 32, BI_RGB};
    memcpy(pixels.data(), &bi, 40);
    for (int y = 0; y < h; y++)
        copy_n(screen.bits + screen.w * (y + r.top) + r.left, w, pixels.data() + 10 + w * y);
    put(CF_DIB, pixels.data(), pixels.size() * 4);
    CloseClipboard();
    flash(tr(L"Copied", L"已複製"));
}
void choosePack(int who, bool reset) {
    fileDialog = true;
    try {
        if (reset)
            packs::selectPack(who, packs::defaults[who]);
        else {
            wchar_t path[32768]{};
            OPENFILENAMEW o{sizeof(o)};
            o.hwndOwner = panel;
            o.lpstrFile = path;
            o.nMaxFile = 32768;
            o.lpstrFilter = L"Companion Pack\0*.aimon-pet;manifest.json\0";
            o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
            if (GetOpenFileNameW(&o)) {
                auto files = packs::collect(path);
                auto art = packs::decode(files, who);
                W msg = tr(L"Apply this third-party pack to ", L"將這個第三方模組套用至 ") + provider(who) +
                        L"?\n\n" + clean(wide(art->name)) + L"  v" + wide(art->ver) + L"\n" +
                        tr(L"Author: ", L"作者：") + clean(wide(art->author)) + L"\n" +
                        tr(L"License: ", L"授權：") + clean(wide(art->license));
                if (MessageBoxW(panel, msg.c_str(), L"AI Monitor", MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2) ==
                    IDYES)
                    packs::selectPack(who, art, &files);
            }
        }
    } catch (const exception &e) {
        W msg = tr(L"Could not apply pack. Current selection preserved.", L"無法套用模組，已保留原有造型。") +
                W(L"\n\n") + clean(wide(e.what()));
        MessageBoxW(panel, msg.c_str(), L"AI Monitor", MB_ICONWARNING);
    }
    fileDialog = false;
}
void act(Action id) {
    switch (id) {
    case Packs:
        loadArt();
        dialog = 4;
        focus = ChooseC;
        break;
    case PackBack:
        dialog = 1;
        focus = Packs;
        break;
    case ChooseC:
    case ChooseA:
    case ResetC:
    case ResetA:
        choosePack(id == ChooseA || id == ResetA, id == ResetC || id == ResetA);
        break;
    case Settings:
        dialog = 1;
        focus = Light;
        break;
    case Codex:
    case Claude:
        which = id == Claude;
        hoverRow = -1;
        break;
    case Tasks:
    case History:
        history = id == History;
        hoverRow = -1;
        break;
    case All:
        all = !all;
        break;
    case Copy:
        copyChart();
        break;
    case CSV:
        csv();
        break;
    case HelpC:
    case HelpA:
        dialog = id == HelpC ? 2 : 3;
        focus = Docs;
        break;
    case Light:
    case Dark:
        pref.light = id == Light;
        break;
    case Chinese:
    case English:
        pref.lang = id == English ? 1 : 2;
        refreshTray();
        localizePets();
        break;
    case Companions:
        pref.pets = !pref.pets;
        togglePets();
        break;
    case OpenConversation:
        pref.navigate = !pref.navigate;
        break;
    case SoundSwitch:
        pref.sound = !pref.sound;
        if (!pref.sound)
            audio.stop();
        else
            audio.play(Flight);
        break;
    case Confirm:
        dialog = 0;
        focus = Settings;
        break;
    case Docs:
        openLink(dialog == 2 ? L"https://learn.chatgpt.com/docs/windows/windows-app"
                             : L"https://code.claude.com/docs/en/overview");
        break;
    case CopyCmd:
        copyText(command());
        flash(tr(L"Copied", L"已複製"));
        break;
    case Retry:
        if (!demo)
            refresh(dialog - 2);
        dialog = 0;
        focus = Settings;
        break;
    default:
        break;
    }
    if (id >= Light && id <= Confirm)
        save();
}
void slide(float x, float y) {
    auto f = clamp((x - 106) / 295, 0.f, 1.f);
    if (down == Opacity)
        pref.alpha = 20 + int(round(f * 80));
    if (down == Idle)
        pref.limit = 1 + int(round(f * 29));
    if (down == Scroll) {
        int n = int(rows[which].size());
        if (n > 6) {
            float h = max(22.f, 1008.f / n);
            offset[which] = clamp(int(round((y - 277 - h / 2) * (n - 6) / (168 - h))), 0, n - 6);
        }
    }
}
void key(int k) {
    int &sel = selected[which], &off = offset[which];
    int n = (int)rows[which].size();
    int d = k == VK_LEFT || k == VK_UP ? -1 : 1;
    keyboard = true;
    if (k == VK_ESCAPE) {
        if (dialog)
            act(dialog == 4 ? PackBack : Confirm);
        else
            ShowWindow(panel, SW_HIDE);
        return;
    }
    if (k == VK_TAB && !targets.empty()) {
        int i = 0, N = int(targets.size());
        while (i < N && targets[i].id != focus)
            i++;
        focus = targets[(i + (GetKeyState(VK_SHIFT) < 0 ? N - 1 : 1)) % N].id;
    } else if (k == VK_SPACE || k == VK_RETURN)
        act(focus);
    else if (k >= VK_LEFT && k <= VK_DOWN && (focus == Idle || focus == Opacity)) {
        if (focus == Idle)
            pref.limit = clamp(pref.limit + d, 1, 30);
        else
            pref.alpha = clamp(pref.alpha + d, 20, 100);
        save();
    } else if (!dialog && !history && n &&
               (k == VK_DOWN || k == VK_UP || k == VK_PRIOR || k == VK_NEXT || k == VK_HOME || k == VK_END)) {
        focus = TaskList;
        sel = clamp(k == VK_HOME  ? 0
                    : k == VK_END ? n - 1
                                  : sel + (k == VK_PRIOR  ? -6
                                           : k == VK_NEXT ? 6
                                                          : d),
                    0, n - 1);
        off = clamp(off, max(0, sel - 5), sel);
        hoverRow = -1;
    } else if (!dialog && (k == VK_LEFT || k == VK_RIGHT))
        act(focus == Codex || focus == Claude ? (d < 0 ? Codex : Claude) : (d < 0 ? Tasks : History));
}
LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
    case WM_ACTIVATE:
        if (LOWORD(a) == WA_INACTIVE && !fileDialog)
            ShowWindow(w, SW_HIDE);
        return 0;
    case WM_CLOSE:
        ShowWindow(w, SW_HIDE);
        return 0;
    case WM_KEYDOWN:
        key(int(a));
        break;
    case WM_MOUSEWHEEL:
        if (!dialog && !history) {
            offset[which] -= GET_WHEEL_DELTA_WPARAM(a) / 40;
            clampRows();
            hoverRow = -1;
        }
        break;
    case WM_MOUSELEAVE:
        hover = None;
        hoverRow = -1;
        break;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_MOUSEMOVE: {
        float x = GET_X_LPARAM(b) / scale, y = GET_Y_LPARAM(b) / scale;
        Action id = None;
        for (auto &t : targets)
            if (hit(t.rect, x, y))
                id = t.id;
        int row = id == TaskList ? offset[which] + int((y - 277) / 28) : -1;
        if (row >= int(rows[which].size()))
            row = -1;
        if (m == WM_MOUSEMOVE) {
            TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, w};
            TrackMouseEvent(&t);
            SetCursor(LoadCursor(nullptr, id == None ? IDC_ARROW : IDC_HAND));
            if (down != None)
                slide(x, y);
            else if (id == hover && row == hoverRow)
                return 0;
        }
        hover = id;
        hoverRow = row;
        keyboard = false;
        if (m == WM_LBUTTONDOWN && id != None) {
            SetCapture(w);
            focus = down = id;
            slide(x, y);
            if (id == TaskList)
                selected[which] = row;
        }
        if (m == WM_LBUTTONUP) {
            auto prev = down;
            down = None;
            ReleaseCapture();
            if (prev == id || prev == Idle || prev == Opacity)
                act(prev);
        }
        break;
    }
    case WM_CAPTURECHANGED:
        down = None;
        return 0;
    default:
        return DefWindowProcW(w, m, a, b);
    }
    if (IsWindowVisible(w))
        redraw();
    return 0;
}
} // namespace ui
void refreshPanel() {
    if (panel && IsWindowVisible(panel))
        ui::redraw();
}
