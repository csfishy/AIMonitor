using System.Windows.Media;
using Point = System.Windows.Point;

namespace CodexUsageTray;

internal enum CompanionTouch { None, Head, Body }

internal sealed partial class CompanionArt
{
    internal static CompanionTouch TouchRegion(Point point)
    {
        if (point.X is < 69 or > 180) return CompanionTouch.None;
        return point.Y switch
        {
            >= 118 and < 183 => CompanionTouch.Head,
            >= 183 and <= 244 => CompanionTouch.Body,
            _ => CompanionTouch.None
        };
    }

    internal static void PushTouch(DrawingContext dc, CompanionTouch touch, double x, double ground, double progress)
    {
        double envelope = Math.Sin(progress * Math.PI);
        if (touch == CompanionTouch.Head)
            dc.PushTransform(new RotateTransform(5 * envelope, x, ground - 20));
        else
            dc.PushTransform(new ScaleTransform(1 + .075 * envelope, 1 - .065 * envelope, x, ground));
    }

    internal void DrawTouch(DrawingContext dc, CompanionTouch touch, double x, double ground, double progress)
    {
        double fade = Math.Sin(progress * Math.PI);
        dc.PushOpacity(fade * .85);
        if (touch == CompanionTouch.Head)
        {
            for (int i = 0; i < 2; i++)
            {
                dc.PushTransform(new TranslateTransform(x + (i == 0 ? -1 : 1) * (34 + 15 * progress),
                    ground - 96 - 23 * progress + i * 14));
                dc.PushTransform(new ScaleTransform(.39 + progress * .27, .39 + progress * .27));
                dc.DrawGeometry(i == 0 ? Rose : _accent, null, Heart);
                dc.Pop();
                dc.Pop();
            }
        }
        else
        {
            for (int i = 0; i < 3; i++)
            {
                double y = ground - 32 - i * 10;
                double dx = 42 + i * 5 + 14 * progress;
                Wisp(dc, x - dx, y, 6 + 4 * progress);
                Wisp(dc, x + dx, y, 6 + 4 * progress);
            }
        }
        dc.Pop();
    }
}
