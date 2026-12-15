using System.Windows.Media;
using System.Windows.Media.Imaging;

namespace CodexUsageTray;

internal static class CompanionBlinkTests
{
    internal static void CheckHover()
    {
        var main = new HoverBlink();
        var helper = new HoverBlink();
        HoverBlink? target = null;
        HoverBlink.Switch(ref target, main);
        for (int frame = 0; frame < 600; frame++)
        {
            if (HoverBlink.Switch(ref target, main) || !main.IsClosed || helper.IsClosed)
                throw new InvalidOperationException("The hovered sprite should keep its eyes closed without a timer.");
        }
        HoverBlink.Switch(ref target, helper);
        if (main.IsClosed || !helper.IsClosed)
            throw new InvalidOperationException("Moving onto a helper did not transfer the closed-eye pose.");
        HoverBlink.Switch(ref target, null);
        if (helper.IsClosed || main.IsClosed)
            throw new InvalidOperationException("Eyes stayed closed after leaving.");
        HoverBlink.Switch(ref target, helper);
        if (!helper.IsClosed) throw new InvalidOperationException("Immediate re-entry was ignored.");
    }

    internal static void Run(CompanionArt art, bool claude)
    {
        var visual = new DrawingVisual();
        using (var dc = visual.RenderOpen())
        {
            dc.PushTransform(new ScaleTransform(1.5, 1.5));
            art.Draw(dc, Pose.Success, 122, 248, 128);
            art.Draw(dc, Pose.Success, 146, 248, 57, left: true);
            dc.DrawEllipse(System.Windows.Media.Brushes.White, null, new System.Windows.Point(66, 126), 7, 7);
            dc.Pop();
        }
        var drawing = VisualTreeHelper.GetDrawing(visual);
        if (art.SpriteAt(drawing, new(122 * 1.5, 185 * 1.5)) is not { Height: > 180 }
            || art.SpriteAt(drawing, new(146 * 1.5, 220 * 1.5)) is not { Height: < 90 }
            || art.SpriteAt(drawing, new(66 * 1.5, 126 * 1.5)) != null)
            throw new InvalidOperationException("Hover should pick the painted topmost companion, including mini helpers, and ignore empty corners and sparks.");

        foreach (bool left in new[] { false, true })
        {
            foreach (WorkKind job in Enum.GetValues<WorkKind>())
                Compare(job, 70);

            // These atlas frames already show closed eyes. A hover must leave their artwork intact.
            Compare(WorkKind.Original, 2900, alreadyClosed: true);
            Compare(WorkKind.Sweep, 660, alreadyClosed: true);
            Compare(WorkKind.Water, 1900, alreadyClosed: true);
            Compare(WorkKind.Bake, 390, alreadyClosed: true);
            Compare(WorkKind.Write, 1900, alreadyClosed: !claude);
            CheckFrame("completed", false, (dc, blink) =>
                art.DrawIdle(dc, 122, 248, 128, left, 1.1, null, 0, hoverBlink: blink));
            CheckFrame("natural idle blink", true, (dc, blink) =>
                art.DrawIdle(dc, 122, 248, 128, left, 5.25, null, 0, hoverBlink: blink));

            void Compare(WorkKind job, int ms, bool alreadyClosed = false) =>
                CheckFrame($"{job} at {ms} ms", alreadyClosed, (dc, blink) =>
                    art.DrawWork(dc, new(job, ms), 122, 248, 128, left, blink: blink));

            void CheckFrame(string pose, bool alreadyClosed, Action<DrawingContext, bool> draw)
            {
                const int width = CompanionFamily.Width, height = CompanionFamily.Height;
                var original = Render(false);
                var blinking = Render(true);
                int changed = 0;
                for (int y = 0; y < height; y++)
                for (int x = 0; x < width; x++)
                {
                    int offset = 4 * (y * width + x);
                    if (original.AsSpan(offset, 4).SequenceEqual(blinking.AsSpan(offset, 4))) continue;
                    int facingRightX = left ? width - 1 - x : x;
                    if (facingRightX is < 100 or > 162 || y is < 172 or > 215)
                        throw new InvalidOperationException($"Blink changed a pixel outside the eyes in {pose} at ({x},{y}).");
                    changed++;
                }
                if (alreadyClosed ? changed != 0 : changed < 12)
                    throw new InvalidOperationException($"Unexpected blink in {pose} (Claude={claude}, left={left}, changed pixels={changed}).");

                byte[] Render(bool blink)
                {
                    var visual = new DrawingVisual();
                    using (var dc = visual.RenderOpen()) draw(dc, blink);
                    var bitmap = new RenderTargetBitmap(width, height, 96, 96, PixelFormats.Pbgra32);
                    bitmap.Render(visual);
                    var pixels = new byte[width * height * 4];
                    bitmap.CopyPixels(pixels, width * 4, 0);
                    return pixels;
                }
            }
        }
    }
}
