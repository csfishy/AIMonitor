#pragma once
namespace manager {
enum class Section {
    General,
    Bar,
    Modules,
    Create
};
void open(Section section = Section::Modules);
void refreshBarSettings();
} // namespace manager
void togglePets();
void localizePets();
POINT anchor();
namespace ui {
POINT corner{};
POINT panelOrigin() {
    return {corner.x - lround(panelWidth * scale), corner.y - lround(panelHeight() * scale)};
}
void redraw() {
    draw();
    auto pos = panelOrigin();
    screen.present(panel, pos.x, pos.y);
}
void layout(RECT r, float dpi) {
    const long pad = lround(8 * dpi);
    // Reserve enough room for the expanded panel without changing scale on a click.
    scale = min({dpi, (r.right - r.left - 2 * pad) / panelWidth, (r.bottom - r.top - 2 * pad) / expandedHeight});
    corner = {r.right - pad, r.bottom - pad};
}
void show() {
    auto p = anchor();
    layout(workArea(p), dpiAt(p));
    details = None;
    dialog = 0;
    focus = Settings;
    hover = down = None;
    hoverRow = -1;
    reading.move();
    redraw();
    SetForegroundWindow(panel);
    SetFocus(panel);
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
    RECT r{pix(chartArea.left), pix(chartArea.top), pix(chartArea.right), pix(chartArea.bottom)};
    if (dialog || details != History || r.right > screen.w || r.bottom > screen.h)
        return;
    // Clipboard images must not depend on the reader's background color.
    int w = r.right - r.left, h = r.bottom - r.top;
    Surface chart;
    chart.resize(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            chart.bits[y * w + x] = glassui::opaque(screen.bits[(y + r.top) * screen.w + r.left + x], colors.field);
    auto bytes = chart.png();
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
    vector<DWORD> pixels(w * h + 10);
    BITMAPINFOHEADER bi{40, w, -h, 1, 32, BI_RGB};
    memcpy(pixels.data(), &bi, 40);
    copy_n(chart.bits, w * h, pixels.data() + 10);
    put(CF_DIB, pixels.data(), pixels.size() * 4);
    CloseClipboard();
    flash(tr(L"Copied", L"已複製"));
}
void toggleDetail(Action id) {
    details = details == id ? None : id;
    focus = id;
    hover = down = None;
    hoverRow = -1;
    reading.move();
    if (tasksVisible() && panel)
        logs::scan();
}
void act(Action id) {
    switch (id) {
    case BarSettings:
        manager::open(manager::Section::Bar);
        break;
    case BarAutoHide:
    case BarQuota:
        if (id == BarAutoHide)
            pref.barAutoHide = !pref.barAutoHide;
        else
            pref.barQuota = !pref.barQuota;
        save();
        tokenbar::refresh();
        manager::refreshBarSettings();
        break;
    case BarEnable:
    case CodexSync:
    case ClaudeSync:
        if (id == BarEnable)
            pref.tokenBar = !pref.tokenBar;
        if (id == CodexSync)
            pref.syncCodexPins = !pref.syncCodexPins;
        if (id == ClaudeSync)
            pref.syncClaudeCodePins = !pref.syncClaudeCodePins;
        save();
        tokenbar::configure();
        manager::refreshBarSettings();
        break;
    case RestoreHidden:
        pins::store.hidden.clear();
        pins::store.dirty = true;
        pins::store.saveLocal();
        tokenbar::refresh();
        break;
    case ImportPins:
        pins::store.importClaude();
        flash(pins::store.cached[1].empty() ? tr(L"No Claude pins to keep", L"目前沒有可保留的 Claude 釘選")
                                            : tr(L"Saved to local pins", L"已加入本機釘選"));
        tokenbar::refresh();
        break;
    case Settings:
        manager::open(manager::Section::General);
        break;
    case Codex:
    case Claude:
        which = id == Claude;
        hoverRow = -1;
        break;
    case Tasks:
    case History:
        toggleDetail(id);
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
        if (id == HelpA && pref.claudeStatusLine) {
            post(statusLine::setup);
            break;
        }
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
    case IntegratedChat:
        pref.integratedChat = !pref.integratedChat;
        if (!pref.integratedChat) integrated::close();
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
    if (id >= Light && id <= Idle) {
        save();
        tokenbar::refresh();
    }
}
void slide(float y) {
    if (tasksVisible() && down == Scroll) {
        int n = int(rows[which].size());
        if (n > 6) {
            float h = max(22.f, 1008.f / n);
            offset[which] = clamp(int(round((y - taskArea.top - h / 2) * (n - 6) / (168 - h))), 0, n - 6);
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
            act(Confirm);
        else if (details != None)
            toggleDetail(details);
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
    else if (tasksVisible() && n &&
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
    } else if (!dialog && (k == VK_LEFT || k == VK_RIGHT)) {
        if (focus == Codex || focus == Claude) {
            focus = d < 0 ? Codex : Claude;
            act(focus);
        } else {
            focus = d < 0 ? Tasks : History;
            if (details != None && details != focus)
                toggleDetail(focus);
        }
    }
}
int taskWheel[2]{};
void scrollTasks(int delta) {
    auto &remainder = taskWheel[which];
    remainder += delta;
    constexpr int perRow = WHEEL_DELTA / 3;
    if (int steps = remainder / perRow) {
        remainder %= perRow;
        offset[which] -= steps;
        clampRows();
        hoverRow = -1;
    }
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
        if ((a == VK_SPACE || a == VK_RETURN || a == VK_ESCAPE) && (b & (1L << 30)))
            return 0;
        key(int(a));
        break;
    case WM_RBUTTONUP: {
        float x = GET_X_LPARAM(b) / scale, y = GET_Y_LPARAM(b) / scale;
        if (tasksVisible() && hit(taskArea, x, y)) {
            int index = offset[which] + int((y - taskArea.top) / rowHeight);
            if (index < int(rows[which].size()))
                tokenbar::menu(which, rows[which][index].session);
        }
        break;
    }
    case WM_MOUSEWHEEL:
        if (tasksVisible())
            scrollTasks(GET_WHEEL_DELTA_WPARAM(a));
        break;
    case WM_MOUSELEAVE:
        reading.move();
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
        int row = id == TaskList ? offset[which] + int((y - taskArea.top) / rowHeight) : -1;
        if (row >= int(rows[which].size()))
            row = -1;
        if (m == WM_MOUSEMOVE) {
            TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, w};
            TrackMouseEvent(&t);
            SetCursor(LoadCursor(nullptr, id == None ? IDC_ARROW : IDC_HAND));
            bool readingChanged = !dialog && reading.move(x, y);
            if (down != None)
                slide(y);
            else if (id == hover && row == hoverRow && !readingChanged)
                return 0;
        }
        hover = id;
        hoverRow = row;
        keyboard = false;
        if (m == WM_LBUTTONDOWN && id != None) {
            SetCapture(w);
            focus = down = id;
            slide(y);
            if (id == TaskList)
                selected[which] = row;
        }
        if (m == WM_LBUTTONUP) {
            auto prev = down;
            down = None;
            ReleaseCapture();
            if (prev == id)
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
    tokenbar::historyChanged();
    manager::refreshBarSettings();
    if (panel && IsWindowVisible(panel))
        ui::redraw();
}
