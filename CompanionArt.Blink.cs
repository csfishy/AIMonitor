using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;

namespace CodexUsageTray;

internal sealed partial class CompanionArt
{
    private readonly Dictionary<BitmapSource, DrawingGroup> _closedEyes = [];
    private readonly record struct Eyes(int NearX, int NearY, int FarX, int FarY);

    private void RegisterBlinks()
    {
        // The closed-eye frame supplies this species' original painted eyelids.
        var donor = new FormatConvertedBitmap(_frames[(int)Pose.Blink], PixelFormats.Bgra32, null, 0);
        Eyes closed = _claude ? new(213, 262, 288, 262) : new(203, 280, 271, 275);
        byte[] near = ReadEye(donor, closed.NearX, closed.NearY);
        byte[] far = ReadEye(donor, closed.FarX, closed.FarY);

        void Pair(BitmapSource sprite, Eyes cloud, Eyes flame, bool focused = false)
        {
            Eyes eyes = _claude ? flame : cloud;
            var target = new FormatConvertedBitmap(sprite, PixelFormats.Bgra32, null, 0);
            var lids = new DrawingGroup();
            using (var dc = lids.Open())
            {
                AddLid(dc, near, target, eyes.NearX, eyes.NearY, focused ? .55 : 0);
                AddLid(dc, far, target, eyes.FarX, eyes.FarY, focused ? -.65 : 0);
            }
            lids.Freeze();
            _closedEyes.Add(sprite, lids);
        }

        // Frames with eyes already closed need no overlay.
        Pair(_frames[(int)Pose.Work], new(203, 275, 265, 273), new(217, 262, 281, 266), focused: true);
        Pair(_frames[(int)Pose.Tap], new(211, 274, 273, 272), new(207, 260, 271, 265), focused: true);
        Pair(_frames[(int)Pose.Helper], new(236, 210, 285, 201), new(227, 191, 280, 178));
        Pair(_frames[(int)Pose.Carry], new(282, 178, 334, 172), new(216, 175, 270, 166), focused: true);
        Pair(_frames[(int)Pose.Paper], new(224, 242, 278, 237), new(230, 223, 290, 216));
        Pair(_frames[(int)Pose.Success], new(210, 216, 276, 211), new(218, 217, 291, 210));
        Pair(_frames[(int)Pose.Wave], new(196, 229, 257, 214), new(199, 233, 266, 211));
        Pair(_workFrames[0], new(209, 263, 268, 259), new(188, 248, 248, 248), focused: true);
        Pair(_workFrames[1], new(209, 263, 268, 259), new(188, 248, 248, 248), focused: true);
        Pair(_workFrames[3], new(216, 233, 267, 224), new(172, 239, 230, 233), focused: true);
        Pair(_workFrames[4], new(212, 227, 265, 221), new(172, 239, 230, 233), focused: true);
        Pair(_workFrames[6], new(218, 230, 276, 222), new(190, 220, 253, 211));
        Pair(_hobbyFrames[0], new(208, 242, 267, 249), new(209, 227, 272, 222));
        Pair(_hobbyFrames[1], new(208, 242, 267, 249), new(203, 225, 267, 224));
        Pair(_hobbyFrames[3], new(210, 260, 269, 256), new(210, 256, 272, 253), focused: true);
        Pair(_hobbyFrames[4], new(210, 260, 269, 256), new(206, 256, 268, 254), focused: true);
        if (_claude) Pair(_hobbyFrames[5], default, new(204, 219, 269, 214));
        Pair(_hobbyFrames[6], new(216, 232, 276, 230), new(204, 218, 271, 210));
        Pair(_hobbyFrames[8], new(216, 232, 276, 230), new(200, 215, 267, 206));
    }

    private const int EyeRadius = 21, EyeSide = 2 * EyeRadius + 1;

    private static byte[] ReadEye(BitmapSource sprite, int x, int y)
    {
        byte[] pixels = new byte[EyeSide * EyeSide * 4];
        sprite.CopyPixels(new Int32Rect(x - EyeRadius, y - EyeRadius, EyeSide, EyeSide), pixels, EyeSide * 4, 0);
        return pixels;
    }

    private static void AddLid(DrawingContext dc, byte[] closed, BitmapSource sprite, int eyeX, int eyeY, double browSlope)
    {
        byte[] open = ReadEye(sprite, eyeX, eyeY);
        byte[] pixels = new byte[open.Length];
        for (int y = 0; y < EyeSide; y++)
        for (int x = 0; x < EyeSide; x++)
        {
            int dx = x - EyeRadius, dy = y - EyeRadius;
            // Cover the open iris and catchlight, leaving the painted brow above it.
            double ellipse = 1 - dx * dx / (16d * 16) - dy * dy / (19d * 19);
            double lid = Math.Clamp(ellipse * 6, 0, 1);
            if (browSlope != 0)
                lid *= Math.Clamp(dy + 12 - browSlope * dx, 0, 1);
            int pos = (y * EyeSide + x) * 4;
            // Isolate the closed lash from the artist's original blink. The pixels
            // just above and below the stroke supply the local skin brightness.
            int upper = (9 * EyeSide + x) * 4, lower = (33 * EyeSide + x) * 4;
            double skinGreen = (closed[upper + 1] + closed[lower + 1]) * .5;
            double lash = Math.Abs(dy) <= 9
                ? Math.Clamp((skinGreen - closed[pos + 1] - 12) / 92, 0, 1) : 0;
            double alpha = lash + (1 - lash) * lid;
            if (alpha == 0) continue;

            // Sample beside the iris, below the eyebrows. Matching the face in this
            // frame avoids bringing the donor pose's cheeks or eyebrow into the blink.
            int skinRow = Math.Clamp(y, EyeRadius - 4, EyeRadius + 7) * EyeSide;
            int first = (skinRow + 3) * 4, last = (skinRow + EyeSide - 4) * 4;
            double across = Math.Clamp((x - 3d) / (EyeSide - 7), 0, 1);
            for (int c = 0; c < 3; c++)
            {
                double skin = open[first + c] * (1 - across) + open[last + c] * across;
                pixels[pos + c] = (byte)Math.Clamp(Math.Round(
                    (closed[pos + c] * lash + skin * (1 - lash) * lid) / alpha), 0, 255);
            }
            pixels[pos + 3] = (byte)Math.Round(255 * alpha);
        }
        var image = BitmapSource.Create(EyeSide, EyeSide, 96, 96, PixelFormats.Bgra32, null, pixels, EyeSide * 4);
        image.Freeze();
        dc.DrawImage(image, new Rect(eyeX - EyeRadius, eyeY - EyeRadius, EyeSide, EyeSide));
    }

    private void DrawClosedEyes(DrawingContext dc, BitmapSource sprite, double x, double y, double scale)
    {
        if (!_closedEyes.TryGetValue(sprite, out var eyes)) return;
        dc.PushTransform(new TranslateTransform(x, y));
        dc.PushTransform(new ScaleTransform(scale, scale));
        dc.DrawDrawing(eyes);
        dc.Pop();
        dc.Pop();
    }
}
