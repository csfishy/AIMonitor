#pragma once
// Offline visual checks. Only demo pixels and vector backgrounds are used.
namespace glassTest {
int alphaAt(const Surface &s, int x, int y) {
    return int(s.row(y)[x] >> 24);
}
int median(const Surface &s) {
    int hist[256]{};
    for (int y = 0; y < s.h; ++y)
        for (int x = 0; x < s.w; ++x)
            ++hist[alphaAt(s, x, y)];
    int n = s.w * s.h / 2;
    for (int i = 0; i < 256; i++)
        if ((n -= hist[i]) < 0)
            return i;
    return 255;
}
void example(const Surface &source, const wchar_t *file, int paper = 0) {
    Sprite pane;
    pane.w = source.w;
    pane.h = source.h;
    source.copyPixels(pane.pixels);
    pane.upload();
    Surface desktop;
    desktop.begin(source.w + 96, source.h + 96);
    float w = float(desktop.w), h = float(desktop.h);
    if (paper) {
        bool dark = paper < 0;
        rt->Clear(ColorF(dark ? 0x101a2b : 0xfafcff));
        for (int i = 0; i * 26 < h; ++i)
            label(i % 3 ? L"設計審查    工作摘要    介面設計討論    已完成的工作項目    本週進度    交付項目    "
                          L"會議紀錄    每週報告"
                        : L"Design review     UI notes and revisions     Weekly project summary     Checklists "
                          L"and implementation",
                  18, i * 26.f, w - 32, 24, dark ? 0x94abc7 : 0x445975, 14);
    } else {
        auto sky = tokenbar::gradient(
            {0, 0}, {w, h},
            {{0, ColorF(0x172d53)}, {.42f, ColorF(0x497fb9)}, {.8f, ColorF(0x92eee9)}, {1, ColorF(0xfee1ba)}});
        rt->FillRectangle(box(0, 0, w, h), sky.Get());
        auto tide = tokenbar::gradient({.88f * w, .34f * h}, {.16f * w, .9f * h},
                                       {{0, ColorF(0x93e4e6)}, {.54f, ColorF(0x3574a9)}, {1, ColorF(0x142748)}});
        rt->FillEllipse(Ellipse({1.25f * w, .98f * h}, 1.45f * w, .58f * h), tide.Get());
        auto shore =
            tokenbar::gradient({.1f * w, .52f * h}, {.7f * w, h}, {{0, ColorF(0x325f95)}, {1, ColorF(0x111e44)}});
        rt->FillEllipse(Ellipse({-.06f * w, 1.02f * h}, 1.05f * w, .46f * h), shore.Get());
    }
    pane.paint(box(48, 48, float(source.w), float(source.h)), box(0, 0, float(source.w), float(source.h)));
    desktop.finish();
    if (!saveFile(file, desktop.png()))
        throw runtime_error("Cannot save glass example");
}
} // namespace glassTest
