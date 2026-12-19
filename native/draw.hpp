#pragma once
using Color = unsigned;
using namespace D2D1;
using BoxF = D2D1_RECT_F;
using P = D2D1_POINT_2F;
using Mat = D2D1::Matrix3x2F;
BoxF box(float x, float y, float w, float h) {
    return {x, y, x + w, y + h};
}
bool hit(BoxF r, float x, float y) {
    return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}
void verify(HRESULT hr) {
    if (FAILED(hr))
        throw runtime_error(format("Graphics error 0x{:08x}", (unsigned)hr));
}
ComPtr<ID2D1Factory> factory;
ComPtr<IDWriteFactory> fonts;
thread_local ComPtr<IWICImagingFactory> wic;
thread_local bool deferTextures = false;
ComPtr<ID2D1DCRenderTarget> dcTarget;
ComPtr<ID2D1RenderTarget> rt;
ComPtr<ID2D1SolidColorBrush> ink;
void graphics() {
    verify(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()));
    verify(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                               reinterpret_cast<IUnknown **>(fonts.GetAddressOf())));
    verify(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)));
    auto props =
        RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                               PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
    verify(factory->CreateDCRenderTarget(&props, &dcTarget));
    rt = dcTarget;
    rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    verify(rt->CreateSolidColorBrush(ColorF(0u), &ink));
}
struct Surface {
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bmp{};
    HGDIOBJ old{};
    DWORD *bits = nullptr;
    int w = 0, h = 0, stride = 0; // Visible dimensions and row stride in pixels.
    Surface() = default;
    Surface(const Surface &) = delete;
    DWORD *row(int y) const { return bits + size_t(y) * stride; }
    void copyPixels(vector<DWORD> &out) const {
        out.resize(size_t(w) * h);
        for (int y = 0; y < h; ++y)
            copy_n(row(y), w, out.data() + size_t(y) * w);
    }
    bool allocate(int width, int height, HANDLE section, int pitch = 0, int rows = 0) {
        BITMAPINFO bi{};
        auto &b = bi.bmiHeader;
        b.biSize = sizeof(b);
        b.biWidth = max(width, pitch);
        b.biHeight = -max(height, rows);
        b.biPlanes = 1;
        b.biBitCount = 32;
        void *data = nullptr;
        auto next = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &data, section, 0);
        if (!next)
            return false;
        auto previous = SelectObject(dc, next);
        if (!previous || previous == HGDI_ERROR) {
            DeleteObject(next);
            return false;
        }
        if (bmp)
            DeleteObject(bmp);
        else
            old = previous;
        bmp = next;
        bits = static_cast<DWORD *>(data);
        w = width;
        h = height;
        stride = b.biWidth;
        return true;
    }
    void resize(int width, int height) {
        if ((width != w || height != h) && !allocate(width, height, nullptr))
            throw runtime_error("DIB");
    }
    void begin(int width, int height, float scale = 1) {
        resize(width, height);
        RECT rect{0, 0, w, h};
        verify(dcTarget->BindDC(dc, &rect));
        rt->BeginDraw();
        rt->SetTransform(Mat::Scale(scale, scale));
        rt->Clear(ColorF(0, 0.f));
    }
    void finish() { verify(rt->EndDraw()); }
    void present(HWND target, int x, int y) {
        SIZE size{w, h};
        POINT at{x, y}, origin{};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        // Never show an unpainted popup if the compositor rejects a frame.
        if (!target || !UpdateLayeredWindow(target, nullptr, &at, &size, dc, &origin, 0, &blend, ULW_ALPHA))
            return;
        if (!IsWindowVisible(target)) {
            ShowWindow(target, SW_SHOWNOACTIVATE);
            if (panel && IsWindowVisible(panel))
                SetWindowPos(panel, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
        }
    }
    ~Surface() {
        if (bmp) {
            SelectObject(dc, old);
            DeleteObject(bmp);
        }
        DeleteDC(dc);
    }
    S png(RECT r = {}) {
        if (IsRectEmpty(&r))
            r = {0, 0, w, h};
        ComPtr<IStream> stream;
        verify(CreateStreamOnHGlobal(nullptr, TRUE, &stream));
        ComPtr<IWICBitmapEncoder> encoder;
        verify(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder));
        verify(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache));
        ComPtr<IWICBitmapFrameEncode> frame;
        verify(encoder->CreateNewFrame(&frame, nullptr));
        verify(frame->Initialize(nullptr));
        UINT width = r.right - r.left, height = r.bottom - r.top;
        verify(frame->SetSize(width, height));
        auto fmt = GUID_WICPixelFormat32bppBGRA;
        verify(frame->SetPixelFormat(&fmt));
        vector<DWORD> data;
        data.reserve(width * height);
        for (int y = r.top; y < r.bottom; y++)
            for (int x = r.left; x < r.right; x++) {
                DWORD p = row(y)[x], a = p >> 24;
                if (a && a < 255)
                    p = (a << 24) | min(255ul, ((p >> 16) & 255) * 255 / a) << 16 |
                        min(255ul, ((p >> 8) & 255) * 255 / a) << 8 | min(255ul, (p & 255) * 255 / a);
                data.push_back(p);
            }
        verify(frame->WritePixels(height, width * 4, width * height * 4, (BYTE *)data.data()));
        verify(frame->Commit());
        verify(encoder->Commit());
        STATSTG st{};
        stream->Stat(&st, STATFLAG_NONAME);
        HGLOBAL mem{};
        GetHGlobalFromStream(stream.Get(), &mem);
        S result((char *)GlobalLock(mem), st.cbSize.LowPart);
        GlobalUnlock(mem);
        return result;
    }
};
ID2D1SolidColorBrush *brush(Color c, float a = 1) {
    ink->SetColor(ColorF(c, a));
    return ink.Get();
}
void rect(float x, float y, float w, float h, float rad, Color c, float a = 1, Color edge = 0, float stroke = 0) {
    if (w <= 0 || h <= 0)
        return;
    auto r = RoundedRect(box(x, y, w, h), rad, rad);
    if (a > 0)
        rt->FillRoundedRectangle(r, brush(c, a));
    if (stroke > 0)
        rt->DrawRoundedRectangle(r, brush(edge), stroke);
}
void dot(float x, float y, float r, Color c, float a = 1, float ry = 0) {
    if (r > 0 && a > 0)
        rt->FillEllipse(Ellipse({x, y}, r, ry ? ry : r), brush(c, a));
}
void line(float x, float y, float X, float Y, Color c, float thick = 1, float a = 1) {
    rt->DrawLine({x, y}, {X, Y}, brush(c, a), thick);
}
void poly(initializer_list<P> points, Color c, float a = 1) {
    ComPtr<ID2D1PathGeometry> g;
    factory->CreatePathGeometry(&g);
    ComPtr<ID2D1GeometrySink> sink;
    g->Open(&sink);
    sink->BeginFigure(*points.begin(), D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLines(points.begin() + 1, UINT(points.size() - 1));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    sink->Close();
    rt->FillGeometry(g.Get(), brush(c, a));
}
void label(W s, float x, float y, float w, float h, Color c, float size = 12, bool bold = false, int align = 0,
           bool wrap = false) {
    if (s.empty() || w <= 0 || h <= 0)
        return;
    static map<tuple<float, bool, int, bool>, ComPtr<IDWriteTextFormat>> styles;
    auto &f = styles[{size, bold, align, wrap}];
    if (!f) {
        verify(fonts->CreateTextFormat(L"Segoe UI", nullptr,
                                       bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                                       DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"zh-TW", &f));
        f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        f->SetTextAlignment(align == 2   ? DWRITE_TEXT_ALIGNMENT_TRAILING
                            : align == 1 ? DWRITE_TEXT_ALIGNMENT_CENTER
                                         : DWRITE_TEXT_ALIGNMENT_LEADING);
        f->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
        DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER};
        ComPtr<IDWriteInlineObject> ellipsis;
        fonts->CreateEllipsisTrimmingSign(f.Get(), &ellipsis);
        f->SetTrimming(&trim, ellipsis.Get());
    }
    rt->DrawTextW(s.c_str(), (UINT)s.size(), f.Get(), box(x, y, w, h), brush(c), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
struct Transform {
    Mat old;
    Transform(Mat m) {
        rt->GetTransform(&old);
        rt->SetTransform(m * old);
    }
    ~Transform() { rt->SetTransform(old); }
};
struct Clip {
    Clip(BoxF bounds) { rt->PushAxisAlignedClip(bounds, D2D1_ANTIALIAS_MODE_ALIASED); }
    ~Clip() { rt->PopAxisAlignedClip(); }
};
struct Sprite {
    ComPtr<ID2D1Bitmap> bitmap;
    int w = 0, h = 0;
    vector<DWORD> pixels;
    void upload() {
        if (deferTextures)
            return;
        auto props =
            BitmapProperties(PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
        verify(rt->CreateBitmap(SizeU(w, h), pixels.data(), w * 4, props, &bitmap));
    }
    void load(int id, unsigned alphaFloor = 0) { loadBytes(res(id), alphaFloor); }
    void loadBytes(Resource resource, unsigned alphaFloor = 0) {
        ComPtr<IWICStream> stream;
        verify(wic->CreateStream(&stream));
        verify(stream->InitializeFromMemory(resource.data, resource.size));
        ComPtr<IWICBitmapDecoder> d;
        verify(wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad, &d));
        ComPtr<IWICBitmapFrameDecode> f;
        verify(d->GetFrame(0, &f));
        ComPtr<IWICFormatConverter> cv;
        verify(wic->CreateFormatConverter(&cv));
        verify(cv->Initialize(f.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                              WICBitmapPaletteTypeCustom));
        UINT x, y;
        verify(cv->GetSize(&x, &y));
        if (!x || !y || x > 4096 || y > 4096)
            throw runtime_error("Image size");
        w = x;
        h = y;
        pixels.resize(w * h);
        verify(cv->CopyPixels(nullptr, w * 4, w * h * 4, (BYTE *)pixels.data()));
        // A layered window receives mouse hits even on almost invisible pixels.
        if (alphaFloor)
            for (auto &pixel : pixels)
                if ((pixel >> 24) < alphaFloor)
                    pixel = 0;
        upload();
    }
    void paint(BoxF dst, BoxF src, float a = 1) {
        rt->DrawBitmap(bitmap.Get(), dst, a, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, src);
    }
};
