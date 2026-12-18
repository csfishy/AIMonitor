#pragma once
namespace creator {
W referenceIdea(int style, bool chinese, bool full) {
    static const W zhStyle[] = {L"忠於原圖，保留輪廓、比例與配色。", L"日系 Q 版，圓潤大頭、短手短腳。",
                                L"像素風格，使用一致的像素格與有限色盤。", L"自由發揮，重新詮釋造型與畫風。"};
    static const W enStyle[] = {L"Faithful to the image. Preserve silhouette, proportions and colors.",
                                L"Japanese chibi with a round head and tiny limbs.",
                                L"Pixel art with a consistent grid and limited palette.",
                                L"Freestyle. Reinterpret the design and rendering style."};
    W s = chinese ? L"請以附圖為角色參考。" + zhStyle[style]
                  : L"Use the attached image as character reference. " + enStyle[style];
    s += chinese ? L"\r\n每個動作都要保留角色的招牌特徵與主色。"
                 : L"\r\nKeep signature features and main colors consistent across poses.";
    if (full)
        s += chinese ? L"\r\n若缺少圖片或主角不明，請先向我確認。忽略背景和圖中文字。先確立正面及側面造型，逐格重"
                       L"繪透明 PNG，請勿拉伸原圖或把原始附件放進模組。"
                     : L"\r\nAsk first if the image is missing or the subject is unclear. Ignore backgrounds and "
                       L"text in the image. Establish front and side views. Redraw transparent PNG frames without "
                       L"stretching or bundling the source.";
    return s;
}
namespace reference {
constexpr size_t limit = 32 * 1024 * 1024;
Sprite convert(IWICBitmapSource *source) {
    UINT w, h;
    verify(source->GetSize(&w, &h));
    require(w && h && uint64_t(w) * h <= 64000000 && max(w, h) <= 32768, "Image dimensions");
    ComPtr<IWICBitmapScaler> scaler;
    auto edge = max(w, h);
    if (edge > 4096) {
        w = max(1u, w * 4096 / edge);
        h = max(1u, h * 4096 / edge);
        verify(wic->CreateBitmapScaler(&scaler));
        verify(scaler->Initialize(source, w, h, WICBitmapInterpolationModeFant));
        source = scaler.Get();
    }
    ComPtr<IWICFormatConverter> cv;
    verify(wic->CreateFormatConverter(&cv));
    verify(cv->Initialize(source, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                          WICBitmapPaletteTypeCustom));
    Sprite result;
    result.w = w;
    result.h = h;
    result.pixels.resize(w * h);
    verify(cv->CopyPixels(nullptr, w * 4, w * h * 4, (BYTE *)result.pixels.data()));
    result.upload();
    return result;
}
Sprite decode(S raw) {
    require(!raw.empty() && raw.size() <= limit, "Image size");
    ComPtr<IWICStream> stream;
    verify(wic->CreateStream(&stream));
    verify(stream->InitializeFromMemory((BYTE *)raw.data(), DWORD(raw.size())));
    ComPtr<IWICBitmapDecoder> decoder;
    verify(wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder));
    ComPtr<IWICBitmapFrameDecode> frame;
    verify(decoder->GetFrame(0, &frame));
    ComPtr<IWICMetadataQueryReader> meta;
    if (SUCCEEDED(frame->GetMetadataQueryReader(&meta))) {
        PROPVARIANT tag{};
        int orientation = 1;
        if (SUCCEEDED(meta->GetMetadataByName(L"/app1/ifd/{ushort=274}", &tag)) && tag.vt == VT_UI2)
            orientation = tag.uiVal;
        PropVariantClear(&tag);
        if (orientation >= 2 && orientation <= 8) {
            constexpr int rotations[] = {0, 0, 8, 2, 16, 1 | 8, 1, 3 | 8, 3};
            ComPtr<IWICBitmapFlipRotator> rotated;
            verify(wic->CreateBitmapFlipRotator(&rotated));
            verify(rotated->Initialize(frame.Get(), WICBitmapTransformOptions(rotations[orientation])));
            return convert(rotated.Get());
        }
    }
    return convert(frame.Get());
}
W choose(HWND w) {
    wchar_t path[32768]{};
    OPENFILENAMEW o{sizeof(o)};
    o.hwndOwner = w;
    o.lpstrFile = path;
    o.nMaxFile = 32768;
    o.lpstrFilter = L"PNG, JPEG, WebP\0*.png;*.jpg;*.jpeg;*.webp\0";
    o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_DONTADDTORECENT;
    return GetOpenFileNameW(&o) ? W(path) : W();
}
struct Clipboard {
    Clipboard(HWND w) { require(OpenClipboard(w) != 0, "Clipboard unavailable"); }
    ~Clipboard() { CloseClipboard(); }
};
UINT pngFormat() {
    static UINT f = RegisterClipboardFormatW(L"PNG");
    return f;
}
Sprite readPng(HGLOBAL mem) {
    auto n = GlobalSize(mem);
    require(n && n <= limit, "Invalid clipboard size");
    S raw(n, '\0');
    auto data = GlobalLock(mem);
    require(data != nullptr, "Clipboard unavailable");
    memcpy(raw.data(), data, n);
    GlobalUnlock(mem);
    return decode(move(raw));
}
Sprite paste(HWND w) {
    Clipboard clip(w);
    if (auto mem = GetClipboardData(pngFormat())) {
        try {
            return readPng(mem);
        } catch (...) { /* Try the standard Windows bitmap below. */
        }
    }
    auto bitmap = (HBITMAP)GetClipboardData(CF_BITMAP);
    require(bitmap != nullptr, "No image");
    ComPtr<IWICBitmap> source;
    verify(wic->CreateBitmapFromHBITMAP(bitmap, nullptr, WICBitmapIgnoreAlpha, &source));
    return convert(source.Get());
}
S encode(const Sprite &img) {
    Surface buffer;
    buffer.resize(img.w, img.h);
    copy(img.pixels.begin(), img.pixels.end(), buffer.bits);
    return buffer.png();
}
// Fallback for applications that only accept an opaque Windows bitmap.
S dib(const Sprite &img) {
    BITMAPINFOHEADER header{};
    header.biSize = sizeof(header);
    header.biWidth = img.w;
    header.biHeight = -img.h;
    header.biPlanes = 1;
    header.biBitCount = 32;
    header.biSizeImage = DWORD(img.pixels.size() * 4);
    S data(sizeof(header) + header.biSizeImage, '\0');
    memcpy(data.data(), &header, sizeof(header));
    auto out = data.data() + sizeof(header);
    for (DWORD p : img.pixels) {
        DWORD pixel = (p & 0xffffff) + (255 - (p >> 24)) * 0x010101u;
        memcpy(out, &pixel, 4);
        out += 4;
    }
    return data;
}
struct Payload {
    HGLOBAL mem;
    explicit Payload(const S &data) : mem(GlobalAlloc(GMEM_MOVEABLE, data.size())) {
        auto dest = mem ? GlobalLock(mem) : nullptr;
        if (!dest) {
            if (mem)
                GlobalFree(mem);
            throw bad_alloc();
        }
        memcpy(dest, data.data(), data.size());
        GlobalUnlock(mem);
    }
    Payload(const Payload &) = delete;
    Payload &operator=(const Payload &) = delete;
    ~Payload() {
        if (mem)
            GlobalFree(mem);
    }
    bool send(UINT format) {
        if (!format || !SetClipboardData(format, mem))
            return false;
        mem = nullptr;
        return true;
    }
};
bool copyImage(HWND w, const Sprite &img) {
    Payload png(encode(img)), bitmap(dib(img));
    Clipboard clip(w);
    if (!EmptyClipboard())
        return false;
    bool ok = png.send(pngFormat());
    return bitmap.send(CF_DIB) || ok;
}
} // namespace reference
} // namespace creator
