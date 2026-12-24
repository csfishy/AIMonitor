#pragma once
// Keep Windows EDIT responsible for wrapping, selection, IME and keyboard navigation.
// Reserve an inset within the client area so no system scroll chrome is painted.
namespace editRail {
struct Style { float scale; unsigned field, accent; };
using Theme = Style(*)(HWND);
struct State {
    Theme theme;
    int grab = -1, wheel = 0;
};
struct Layout {
    int x{}, height{}, first{}, page{}, limit{}, top{}, thumb{};
    bool hit(int px) const { return limit && px >= x; }
};
Layout measure(HWND h, float scale) {
    RECT box{}, area{};
    GetClientRect(h, &area);
    SendMessageW(h, EM_GETRECT, 0, LPARAM(&box));
    Layout r;
    r.x = area.right - int(lround(13 * scale));
    r.height = area.bottom;
    if (r.x <= 0 || r.height < 8 || box.bottom <= box.top) return r;
    auto dc = GetDC(h);
    if (!dc) return r;
    auto old = SelectObject(dc, HFONT(SendMessageW(h, WM_GETFONT, 0, 0)));
    TEXTMETRICW tm{};
    GetTextMetricsW(dc, &tm);
    SelectObject(dc, old);
    ReleaseDC(h, dc);
    if (!tm.tmHeight) return r;
    r.page = max(1, int((box.bottom - box.top) / tm.tmHeight));
    int lines = int(SendMessageW(h, EM_GETLINECOUNT, 0, 0));
    r.limit = max(0, lines - r.page);
    if (!r.limit) return r;
    r.first = int(SendMessageW(h, EM_GETFIRSTVISIBLELINE, 0, 0));
    r.thumb = min(r.height - 1, max(int(lround(22 * scale)), MulDiv(r.height, r.page, lines)));
    r.top = MulDiv(min(r.first, r.limit), r.height - r.thumb, r.limit);
    return r;
}
void draw(HWND h, HDC dc, Style s) {
    if (!dc) return;
    auto r = measure(h, s.scale);
    if (r.x <= 0) return;
    RECT area{};
    GetClientRect(h, &area);
    area.left = r.x;
    auto rgb = [](unsigned c) { return RGB(c >> 16, c >> 8, c); };
    int save = SaveDC(dc);
    SelectObject(dc, GetStockObject(DC_BRUSH));
    SelectObject(dc, GetStockObject(NULL_PEN));
    SetDCBrushColor(dc, rgb(s.field));
    FillRect(dc, &area, HBRUSH(GetStockObject(DC_BRUSH)));
    if (r.limit) {
        int w = max(3, int(lround(5 * s.scale)));
        int x = (area.right + area.left - w) / 2;
        SetDCBrushColor(dc, rgb(((s.field & 0xf8f8f8) >> 3) * 7 + ((s.accent & 0xf8f8f8) >> 3)));
        RoundRect(dc, x, 0, x+w, r.height, w, w);
        SetDCBrushColor(dc, rgb(s.accent));
        RoundRect(dc, x, r.top, x+w, r.top+r.thumb, w, w);
    }
    RestoreDC(dc, save);
}
LRESULT CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR data) {
    auto &state = *reinterpret_cast<State*>(data);
    if (m == WM_NCDESTROY) {
        RemoveWindowSubclass(h, proc, 1);
        delete &state;
        return DefSubclassProc(h,m,wp,lp);
    }
    if (m == WM_SETCURSOR && LOWORD(lp) == HTCLIENT) {
        POINT pt{};
        GetCursorPos(&pt);
        ScreenToClient(h, &pt);
        RECT area{};
        GetClientRect(h, &area);
        if (pt.x >= area.right - lround(13 * state.theme(h).scale)) {
            SetCursor(LoadCursorW(nullptr, IDC_ARROW));
            return TRUE;
        }
    }
    if (m == WM_MOUSEWHEEL) {
        state.wheel += GET_WHEEL_DELTA_WPARAM(wp);
        int steps = state.wheel / WHEEL_DELTA;
        state.wheel %= WHEEL_DELTA;
        if (steps) SendMessageW(h, EM_LINESCROLL, 0, -3 * steps);
        return 0;
    }
    if (m == WM_CAPTURECHANGED || m == WM_CANCELMODE) state.grab = -1;
    if (m == WM_LBUTTONUP && state.grab >= 0) {
        state.grab = -1;
        if (GetCapture() == h) ReleaseCapture();
        return 0;
    }
    if (m == WM_LBUTTONDOWN || m == WM_LBUTTONDBLCLK || (m == WM_MOUSEMOVE && state.grab >= 0)) {
        auto r = measure(h, state.theme(h).scale);
        int y = GET_Y_LPARAM(lp);
        if (m != WM_MOUSEMOVE && r.hit(GET_X_LPARAM(lp))) {
            SetFocus(h);
            if (y < r.top || y >= r.top + r.thumb) {
                SendMessageW(h, EM_LINESCROLL, 0, y < r.top ? -r.page : r.page);
                return 0;
            }
            state.grab = y - r.top;
            SetCapture(h);
            return 0;
        }
        if (state.grab >= 0 && r.limit) {
            int span = r.height - r.thumb;
            int line = MulDiv(clamp(y-state.grab, 0, span), r.limit, span);
            SendMessageW(h, EM_LINESCROLL, 0, line-r.first);
            return 0;
        }
    }
    auto result = DefSubclassProc(h,m,wp,lp);
    if (!IsWindow(h)) return result;
    switch (m) {
    case WM_SIZE: case WM_SETFONT:
        SendMessageW(h, EM_SETMARGINS, EC_RIGHTMARGIN, MAKELPARAM(0,lround(15 * state.theme(h).scale)));
        break;
    case WM_PRINT: case WM_PRINTCLIENT:
        draw(h, HDC(wp), state.theme(h));
        break;
    case WM_PAINT: case WM_SETTEXT: case WM_KEYDOWN: case WM_CHAR: case WM_VSCROLL:
    case EM_LINESCROLL: case EM_SCROLL: case EM_SCROLLCARET: case EM_SETSEL:
    case WM_CUT: case WM_CLEAR: case WM_PASTE: case WM_UNDO: case WM_TIMER:
    case WM_MOUSEMOVE:
        if (m != WM_MOUSEMOVE || (wp & MK_LBUTTON)) {
            auto dc = GetDC(h);
            draw(h, dc, state.theme(h));
            if (dc) ReleaseDC(h, dc);
        }
        break;
    }
    return result;
}
bool attach(HWND h, Theme theme) {
    auto state = make_unique<State>();
    state->theme = theme;
    if (!SetWindowSubclass(h, proc, 1, DWORD_PTR(state.get()))) return false;
    state.release();
    SendMessageW(h, EM_SETMARGINS, EC_RIGHTMARGIN, MAKELPARAM(0,lround(15 * theme(h).scale)));
    return true;
}
}
