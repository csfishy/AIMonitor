#pragma once
#include <emmintrin.h>
#include <execution>
// Optics for the token bar's existing premultiplied Direct2D surface. No screen sampling.
namespace tokenbar {
constexpr Color white = 0xffffff, night = 0x071322, mist = 0xe3edf6;
Color accent(int who) {
    return who ? 0xffb881 : 0x6effe2;
}
ComPtr<ID2D1LinearGradientBrush> gradient(P from, P to, initializer_list<D2D1_GRADIENT_STOP> stops) {
    ComPtr<ID2D1GradientStopCollection> colors;
    verify(rt->CreateGradientStopCollection(stops.begin(), UINT(stops.size()), &colors));
    ComPtr<ID2D1LinearGradientBrush> paint;
    verify(rt->CreateLinearGradientBrush(LinearGradientBrushProperties(from, to), colors.Get(), &paint));
    return paint;
}
void glass(float w, float h, float radius, bool dock, bool contrast, bool light = false) {
    auto inset = [&](float d) {
        return RoundedRect(box(d, d, w - 2 * d, h - 2 * d), max(0.f, radius - d), max(0.f, radius - d));
    };
    // Optional reading tint for busy backgrounds. Leave the hit-test margin unchanged.
    if (contrast)
        rt->FillRoundedRectangle(inset(1.f), brush(0x071629, .78f));
    auto tint = gradient({0, 0}, {0, h},
                         {{0, ColorF(light ? 0xf7ffff : 0x122437, .38f)},
                          {.18f, ColorF(light ? 0xeff6ff : 0x0b1422, .28f)},
                          {.55f, ColorF(light ? 0xe6f6ff : 0x081321, .23f)},
                          {.82f, ColorF(light ? 0xe7f3ff : 0x081424, .21f)},
                          {1, ColorF(light ? 0xd3edff : 0x0e1d30, .37f)}});
    rt->FillRoundedRectangle(inset(.7f), tint.Get());
    // A diagonal reflection in the material and two very thin, opposing light edges.
    auto reflection = gradient({0, 0}, {w * .83f, dock ? w * .92f : h * .57f},
                               {{0, ColorF(0xf0ffff, .20f)},
                                {.18f, ColorF(white, .015f)},
                                {.45f, ColorF(white, .068f)},
                                {.455f, ColorF(white, .004f)},
                                {.86f, ColorF(white, 0.f)},
                                {1, ColorF(0xc5eaff, .061f)}});
    rt->FillRoundedRectangle(inset(1.8f), reflection.Get());
    auto edge = gradient({0, 0}, {w * .52f, h},
                         {{0, ColorF(white, .98f)},
                          {.16f, ColorF(0xc4faff, .55f)},
                          {.36f, ColorF(white, .12f)},
                          {.67f, ColorF(0xdefaff, .48f)},
                          {.83f, ColorF(white, .36f)},
                          {1, ColorF(white, .91f)}});
    auto bevel = gradient({0, 0}, {w, h * .18f},
                          {{0, ColorF(0xaffff2, .30f)},
                           {.14f, ColorF(white, .035f)},
                           {.66f, ColorF(white, .035f)},
                           {.91f, ColorF(0xcabaff, .20f)},
                           {1, ColorF(0xd2f6ff, .06f)}});
    rt->DrawRoundedRectangle(inset(.65f), brush(0x021527, .36f), .95f);
    rt->DrawRoundedRectangle(inset(1.45f), edge.Get(), 1.25f);
    rt->DrawRoundedRectangle(inset(3.1f), bevel.Get(), 1.75f);
    rt->DrawRoundedRectangle(inset(4.35f), brush(white, .045f), .8f);
}
// Let the rail show through the numerals. Concentrate the quota colour at
// the edge and catch the same upper-left light as the surrounding glass.
void quotaLens(float r, Color tint) {
    const P from{-r * .6f, -r * .8f}, to{r * .6f, r * .8f};
    auto wash = gradient(from, to,
                         {{0, ColorF(mist, .22f)}, {.28f, ColorF(mist, .055f)},
                          {.29f, ColorF(night, .14f)}, {.51f, ColorF(night, .21f)},
                          {.74f, ColorF(tint, .14f)}, {1, ColorF(tint, .46f)}});
    rt->FillEllipse(Ellipse({0, 0}, r, r), wash.Get());
    auto glint = gradient(from, to, {{0, ColorF(white, .55f)}, {.28f, ColorF(white, 0.f)},
                                     {.82f, ColorF(white, 0.f)}, {1, ColorF(white, .18f)}});
    rt->DrawEllipse(Ellipse({0, 0}, r - .8f, r - .8f), glint.Get(), .75f);
}
void lens(float x, float y, float w, float h, float radius, Color tint, float alpha) {
    auto shape = RoundedRect(box(x, y, w, h), radius, radius);
    rt->FillRoundedRectangle(shape, brush(tint, alpha));
    auto rim = gradient({x, y}, {x + w * .15f, y + h},
                        {{0, ColorF(white, .63f)}, {.44f, ColorF(white, .09f)}, {1, ColorF(white, .28f)}});
    rt->DrawRoundedRectangle(shape, rim.Get(), 1);
}

// A narrow, feathered shadow is generated from our own glyphs and strokes.
// Two separable box passes give a tent filter with zero padding.
// Only increase alpha inside the material. Fully transparent pixels must remain
// transparent for Win32 hit testing on the unused part of the desktop.
struct InkShadow {
    static constexpr size_t largeFrame = 1'000'000;
    vector<unsigned char> mask, temp;
    vector<unsigned short> columns;
    void prepare(size_t count) {
        if (mask.size() < count) {
            mask.resize(count);
            temp.resize(count);
        }
    }
    void apply(Surface &s, float dpi, int readingWidth, int threshold = 128, bool light = false) {
        int w = s.w, h = s.h, r = clamp(int(lround(dpi * 2.5f)), 1, 8);
        if (w <= 2 * r || h <= 2 * r)
            return;
        size_t count = size_t(w) * h;
        prepare(count);
        // x64 always includes SSE2. Work in 16-pixel groups without changing
        // the alpha threshold, the zero padding or the rounding between passes.
        using Byte = unsigned char;
        auto load = [](const void *p) { return _mm_loadu_si128(static_cast<const __m128i *>(p)); };
        auto save = [](void *p, __m128i v) { _mm_storeu_si128(static_cast<__m128i *>(p), v); };
        auto alpha = [&](const DWORD *p) { return _mm_srli_epi32(load(p), 24); };
        const auto zero = _mm_setzero_si128(), cutoff = _mm_set1_epi8(char(threshold));
        // Keep ordinary windows serial. For large surfaces each pass owns
        // disjoint rows or columns and completes before the next pass starts.
        auto ranges = [=](int n, auto work) {
            if (count < largeFrame) {
                work(0, n);
                return;
            }
            constexpr int jobs[] = {0, 1, 2, 3};
            for_each(execution::par, begin(jobs), end(jobs), [&](int i) { work(n * i / 4, n * (i + 1) / 4); });
        };
        ranges(h, [&](int first, int last) {
            for (int y = first; y < last; ++y) {
                auto src = s.row(y);
                auto dst = mask.data() + size_t(y) * w;
                int x = 0;
                for (; x + 16 <= w; x += 16) {
                    auto p = src + x;
                    auto a = _mm_packs_epi32(alpha(p), alpha(p + 4));
                    auto b = _mm_packs_epi32(alpha(p + 8), alpha(p + 12));
                    auto ink = _mm_subs_epu8(_mm_packus_epi16(a, b), cutoff);
                    save(dst + x, _mm_add_epi8(ink, ink));
                }
                for (; x < w; ++x)
                    dst[x] = Byte(max(0, int(src[x] >> 24) - threshold) * 2);
            }
        });

        // For d=3..17, ceil(2^17/d) fits in 16 bits and the largest
        // possible error is < 255*17/2^17 < 1/17, so division is exact.
        const unsigned d = 2 * r + 1, reciprocal = ((1u << 17) + d - 1) / d;
        const auto factor = _mm_set1_epi16(short(reciprocal));
        auto empty = [&](const __m128i &v) { return _mm_movemask_epi8(_mm_cmpeq_epi8(v, zero)) == 0xffff; };
        auto horizontal = [&](const Byte *src) {
            // The two 16-byte loads cover all 16 + 2*r bytes, including r=8.
            if (empty(_mm_or_si128(load(src), load(src + 2 * r))))
                return zero;
            auto lo = zero, hi = zero;
            for (int k = 0; k <= 2 * r; ++k) {
                auto t = load(src + k);
                lo = _mm_add_epi16(lo, _mm_unpacklo_epi8(t, zero));
                hi = _mm_add_epi16(hi, _mm_unpackhi_epi8(t, zero));
            }
            return _mm_packus_epi16(_mm_srli_epi16(_mm_mulhi_epu16(lo, factor), 1),
                                    _mm_srli_epi16(_mm_mulhi_epu16(hi, factor), 1));
        };
        auto single = [&](const Byte *src, int n) {
            unsigned sum = 0;
            for (int k = 0; k < n; ++k)
                sum += src[k];
            return Byte((sum * reciprocal) >> 17);
        };
        for (int pass = 0; pass < 2; ++pass) {
            ranges(h, [&](int first, int last) {
                for (int y = first; y < last; ++y) {
                    auto src = mask.data() + y * w;
                    auto dst = temp.data() + y * w;
                    int x = 0;
                    for (; x < r; ++x)
                        dst[x] = single(src, x + r + 1);
                    for (; x + 16 <= w - r; x += 16)
                        save(dst + x, horizontal(src + x - r));
                    for (; x < w; ++x)
                        dst[x] = single(src + x - r, min(w, x + r + 1) - x + r);
                }
            });
            // Keep the vertical window in 16-bit lanes, subtracting the
            // outgoing row and adding the incoming row before division.
            columns.assign(w, 0);
            ranges((w + 63) / 64, [&](int first, int last) {
                int limit = min(w, last * 64);
                for (int y = -r; y < h; ++y) {
                    auto add = y + r < h ? temp.data() + (y + r) * w : nullptr;
                    auto sub = y > r ? temp.data() + (y - r - 1) * w : nullptr;
                    auto dst = y >= 0 ? mask.data() + y * w : nullptr;
                    auto sums = columns.data();
                    int x = first * 64;
                    for (; x + 16 <= limit; x += 16) {
                        auto a = add ? load(add + x) : zero;
                        auto b = sub ? load(sub + x) : zero;
                        auto left = _mm_sub_epi16(_mm_unpacklo_epi8(a, zero), _mm_unpacklo_epi8(b, zero));
                        auto right = _mm_sub_epi16(_mm_unpackhi_epi8(a, zero), _mm_unpackhi_epi8(b, zero));
                        auto lo = _mm_add_epi16(load(sums + x), left);
                        auto hi = _mm_add_epi16(load(sums + x + 8), right);
                        save(sums + x, lo);
                        save(sums + x + 8, hi);
                        if (dst)
                            save(dst + x, _mm_packus_epi16(_mm_srli_epi16(_mm_mulhi_epu16(lo, factor), 1),
                                                           _mm_srli_epi16(_mm_mulhi_epu16(hi, factor), 1)));
                    }
                    for (; x < limit; ++x) {
                        sums[x] += (add ? add[x] : 0) - (sub ? sub[x] : 0);
                        if (dst)
                            dst[x] = Byte((sums[x] * reciprocal) >> 17);
                    }
                }
            });
        }
        // Composite a reading tint *behind* the ink and only on the detail sheet.
        // The narrow pointer bridge has alpha < 24, so its opacity never changes.
        ranges(h, [&](int first, int last) {
            for (int y = first; y < last; ++y) {
                auto pixels = s.row(y);
                for (int x = 0; x < w; ++x) {
                    size_t i = size_t(y) * w + x;
                    if (x >= readingWidth && x + 16 <= w && empty(load(mask.data() + i))) {
                        x += 15;
                        continue;
                    }
                    DWORD a = pixels[x] >> 24;
                    if (a < 24 || a == 255 || (!mask[i] && x >= readingWidth))
                        continue;
                    DWORD shade = min(112, mask[i] * 2);
                    if (x < readingWidth)
                        shade += (255 - shade) * 146 / 255;
                    // Premultiplied, blue-black ink underneath the existing pixel.
                    DWORD ink = (255 - a) * shade / 255;
                    pixels[x] +=
                        light ? ink * 0x01010101u : (ink << 24) | ((ink / 32) << 16) | ((ink / 15) << 8) | (ink / 8);
                }
            }
        });
    }
};
inline InkShadow shadow;
} // namespace tokenbar
