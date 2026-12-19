#pragma once
// Coordinates are logical page units.
namespace creator::tour {
enum Step {
    Text,
    Brief,
    Image,
    Load,
    Notes,
    Style,
    Plan,
    Usage,
    Draft,
    Manual,
    Result,
    Count
};
constexpr float cardHeight = 282, bodyHeight = 109, bodyFont = 16, padding = 20;
constexpr Color gold = 0xffce60, darkInk = 0x272010;
constexpr UINT_PTR timer = 92;
constexpr LL duration = 460;
struct State {
    int index = -1;
    P from{};
    LL start = 0;
    bool active() const { return index >= 0; }
    bool image() const { return index >= Image; }
};
struct Tip {
    W title, body;
};
Tip tip(int step) {
    switch (step) {
    case Text:
        return {tr(L"Start with words", L"從文字創作開始"),
                tr(L"Choose Text concept to design a companion without an image. This tour only demonstrates the "
                   L"steps.",
                   L"沒有參考圖也可以創作。先選「文字創作」，用幾句話描述你想要的精靈。導覽只示範操作。")};
    case Brief:
        return {
            tr(L"Describe your companion", L"寫下造型提示詞"),
            tr(L"Describe the shape, colors and personality. Try a shy lilac cloud with a tiny star on its head.",
               L"在這裡輸入外型、顏色與個性。例如「一隻害羞的淡紫色雲朵精靈，頭上有顆小星星」。")};
    case Image:
        return {tr(L"Start from an image", L"換用參考圖片"),
                tr(L"Choose Reference image to work from a picture. The two modes keep separate drafts.",
                   L"有喜歡的造型時，改選「參考圖片」。兩種模式各自保留文字，切換時不用重新輸入。")};
    case Load:
        return {tr(L"Choose or paste an image", L"加入參考圖片"),
                tr(L"Open a PNG, JPG or WebP file, or paste an image from the clipboard. Check the thumbnail "
                   L"before continuing.",
                   L"按「選擇圖片」開啟 PNG、JPG 或 WebP，也可以貼上剪貼簿裡的圖片。左邊會顯示縮圖。")};
    case Notes:
        return {tr(L"Add optional notes", L"補充造型細節"),
                tr(L"Use this box for details to keep or change, such as keeping the original ears and adding a "
                   L"blue scarf.",
                   L"在圖片右邊補充要保留或調整的細節，例如「保留原本的耳朵，加一條藍色圍巾」。也可以留白。")};
    case Style:
        return {tr(L"Choose a reference style", L"選擇造型還原程度"),
                tr(L"Faithful keeps the original look. Try Chibi, Pixel art or Freestyle for a different "
                   L"interpretation.",
                   L"希望接近原圖就選「忠於原圖」，也可以改成日系 Q 版、像素風格，或讓 AI 自由發揮。")};
    case Plan:
        return {tr(L"Choose a plan", L"選擇創作方案"),
                tr(L"Both modes offer Light (4 poses), Standard (16), Full (37) and Custom. Pick a prompt "
                   L"language below.",
                   L"文字和圖片都能選輕量（4 項動作）、標準（16 項）、完整（37 "
                   L"項），或自訂動作與音效。再選擇提示詞語言。")};
    case Usage:
        return {tr(L"Compare token usage", L"比較預估用量"),
                tr(L"Input includes cache. Full image mode shows one run per model. Other plans estimate input "
                   L"and output by pose count.",
                   L"比較兩款模型的輸入（含快取）與輸出。圖片完整方案各有一次實測，其他方案依動作數推估。")};
    case Draft:
        return {
            tr(L"Draft in Codex or Claude", L"交給 Codex 或 Claude"),
            tr(L"Choose an app to fill in the draft. Check the folder, instructions and any image path, then send "
               L"it yourself.",
               L"選一個桌面程式填入草稿。請確認工作資料夾與提示詞，有使用參考圖時也要確認圖片路徑，再自行送出。")};
    case Manual:
        return {
            tr(L"Copy manually if needed", L"也可以手動複製"),
            tr(L"If drafting fails, paste the full prompt first. If using an image, paste it separately "
               L"before sending.",
               L"若無法自動填入，先複製完整提示詞並貼到對話，若有參考圖，再按「複製圖片」並貼上，確認後送出。")};
    default:
        return {
            tr(L"Review and import", L"匯入完成的精靈"),
            tr(L"When companion.aimon-pet is ready, open Creations. After validation, import and preview it, then "
               L"apply it in Companions.",
               L"產生 companion.aimon-pet 後，打開「創作紀錄」。驗證通過就能匯入並預覽，再到「精靈模組」套用。")};
    }
}
struct Scene {
    BoxF focus, card;
    P pointer;
};
Scene scene(const Layout &g, int step) {
    BoxF f{};
    auto image = g.editor(true);
    float tab = (g.inner - 8) / 2;
    switch (step) {
    case Text:
        f = box(g.left, g.tabs, tab, 38);
        break;
    case Brief:
        f = g.editor(false);
        break;
    case Plan:
        f = box(g.left, g.poses - 39, g.inner, 205.f);
        break;
    case Usage:
        f = g.promptBox();
        break;
    case Draft:
        f = box(g.right, g.actions - 46, g.side, 38);
        break;
    case Image:
        f = box(g.left + tab + 8, g.tabs, tab, 38);
        break;
    case Load:
        f = box(image.left, g.edit, (image.right - image.left + 8) * 2 / 3 - 8, 34);
        break;
    case Notes:
        f = image;
        break;
    case Style:
        f = box(g.left, g.style - 36, g.inner, 73);
        break;
    case Manual:
        f = box(g.right, g.actions, g.side, 34);
        break;
    default:
        f = box(g.right + g.side - 116, g.tabs, 116, 36);
        break;
    }
    bool onLeft = f.left < g.right - 1;
    float width = min(416.f, onLeft ? g.side + 16 : g.inner);
    float x = onLeft ? g.right + (g.side - width) / 2 : g.left + (g.inner - width) / 2;
    float y = (g.bounds.top + g.bounds.bottom - cardHeight) / 2;
    // Keep the demonstration cursor off button captions and editable text.
    P pointer = {f.left + (f.right - f.left) * .79f, f.bottom - 4};
    switch (step) {
    case Brief:
    case Notes:
        pointer = {f.left + (f.right - f.left) * .36f, f.top + min(82.f, (f.bottom - f.top) * .7f)};
        break;
    case Plan:
        pointer = {g.left + g.inner * .47f, g.poses + 32};
        break;
    case Style:
        pointer = {g.left + g.inner * .22f, g.style + 32};
        break;
    case Load:
    case Draft:
        pointer.x = f.left + (f.right - f.left) * .48f;
        break;
    case Usage:
        pointer = {f.left + (f.right - f.left) * .54f, f.top + (f.bottom - f.top) * .35f};
        break;
    default:
        break;
    }
    return {f, box(x, y, width, cardHeight), pointer};
}
P cursorAt(const State &t, const Layout &g, LL now) {
    P to = scene(g, t.index).pointer;
    float f = t.start ? clamp(float(now - t.start) / duration, 0.f, 1.f) : 1.f;
    float k = f * f * (3 - 2 * f);
    return {t.from.x + (to.x - t.from.x) * k, t.from.y + (to.y - t.from.y) * k - 60 * k * (1 - k)};
}
void overlay(const Layout &g, const State &t, float width, float height) {
    auto &p = ui::colors;
    auto [f, b, target] = scene(g, t.index);
    f.left -= 5;
    f.top -= 5;
    f.right += 5;
    f.bottom += 5;
    auto shade = [](float x, float y, float w, float h) {
        rect(x, y, w, h, 0, 0x040d18, pref.light ? .58f : .73f);
    };
    shade(0, 0, width, f.top);
    shade(0, f.bottom, width, height - f.bottom);
    shade(0, f.top, f.left, f.bottom - f.top);
    shade(f.right, f.top, width - f.right, f.bottom - f.top);
    rect(f.left, f.top, f.right - f.left, f.bottom - f.top, 9, p.accent, .04f, p.accent, 2.3f);
    P point = cursorAt(t, g, ms());
    {
        Transform offset(Mat::Translation(point.x, point.y));
        dot(0, 0, 14, p.accent, .22f);
        rt->DrawEllipse(Ellipse({0, 0}, 10, 10), brush(p.accent), 1.7f);
        poly({{-2, -3}, {-2, 26}, {5, 20}, {11, 32}, {18, 28}, {12, 17}, {23, 16}}, 0x091525);
        poly({{0, 1}, {0, 22}, {6, 17}, {12, 29}, {15, 27}, {9, 15}, {18, 15}}, 0xffffff);
    }
    float x = b.left, y = b.top, w = b.right - x;
    Color banner = ui::contrast ? p.ink : gold, ink = ui::contrast ? p.surface : darkInk;
    for (int i = 12; i > 0; i -= 2)
        rect(x - i, y + 5 - i, w + 2 * i, cardHeight + 2 * i, 15.f + i, 0x000000, .07f);
    rect(x, y, w, cardHeight, 14, p.surface, 1, banner, 2);
    rect(x, y, w, 52, 14, banner);
    rect(x, y + 32, w, 20, 0, banner);
    // Match the light bulb in the creator header.
    float cx = x + 27, cy = y + 24;
    dot(cx, cy, 6.4f, ink);
    rect(cx - 3, cy + 4, 6, 4, 1, ink);
    rect(cx - 2.7f, cy + 9.5f, 5.4f, 2, 1, ink);
    for (int i = -2; i <= 2; i++) {
        Transform turn(Mat::Rotation(45.f * i, {cx, cy}));
        line(cx, cy - 8.5f, cx, cy - 12, ink, 1.8f);
    }
    auto content = tip(t.index);
    label(tr(L"Walkthrough", L"操作指南"), x + 48, y, 165, 52, ink, 17, true);
    label(to_wstring(t.index + 1) + L" / " + to_wstring(Count), x + w - 106, y, 86, 52, ink, 16, true, 2);
    float span = w - 2 * padding;
    float step = (span + 4) / float(Count);
    for (int i = 0; i < Count; i++)
        rect(x + padding + i * step, y + 67, step - 4, 5, 2.5f,
             i <= t.index ? (pref.light && !ui::contrast ? 0xb16b00 : banner) : p.edge);
    label(content.title, x + padding, y + 81, span, 32, p.ink, 20, true);
    label(content.body, x + padding, y + 111, span, bodyHeight, p.ink, bodyFont, false, 0, true);
}
} // namespace creator::tour
