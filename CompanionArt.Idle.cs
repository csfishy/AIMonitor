using System.Windows;
using System.Windows.Media;
using Point = System.Windows.Point;
using Pen = System.Windows.Media.Pen;
using Color = System.Windows.Media.Color;

namespace CodexUsageTray;

internal sealed partial class CompanionArt
{
    private static readonly Geometry ClosedEye = Geometry.Parse("M-10,-1 Q0,9 10,-1");
    private static readonly SolidColorBrush CloudLid = Solid(Color.FromRgb(243, 225, 191));
    private static readonly SolidColorBrush FlameLid = Solid(Color.FromRgb(255, 211, 161));
    private static readonly Pen Lash = new(Solid(Color.FromRgb(72, 46, 35)), 3.2);
    private static readonly RectangleGeometry BelowReport =
        new(new Rect(0, 116, CompanionFamily.Width, CompanionFamily.Height - 116));

    internal void DrawIdle(DrawingContext dc, double x, double ground, double size, bool left,
        double time, int reminder, double progress)
    {
        double breath = Math.Sin(time * 2.5) * 1.05;
        double lift = 4 * Math.Pow(Math.Max(0, Math.Sin(time * .77)), 12);
        double lean = 0;
        if (reminder >= 0)
        {
            double envelope = Math.Sin(Math.PI * progress);
            switch (reminder)
            {
                case 0:
                    lift += 16 * Math.Abs(Math.Sin(progress * Math.Tau)) * envelope;
                    break;
                case 1:
                    lift += 8 * envelope;
                    lean = 10 * Math.Sin(progress * 4 * Math.PI) * envelope;
                    break;
                case 2:
                    x += 13 * Math.Sin(progress * Math.Tau) * envelope;
                    lean = 6 * Math.Sin(progress * Math.Tau);
                    break;
            }
        }
        dc.PushClip(BelowReport);
        if (lean != 0) dc.PushTransform(new RotateTransform(lean, x, ground - 40));
        bool blink = time % 5.2 < .23;
        Draw(dc, Pose.Success, x, ground - lift, size + breath - lift * .65, left, blink);
        if (reminder >= 0 && progress is > .12 and < .86)
        {
            dc.PushOpacity(Math.Sin(progress * Math.PI) * .8);
            Sparks(dc, x, ground - 70, 58, progress * 2);
            dc.Pop();
        }
        if (lean != 0) dc.Pop();
        dc.Pop();
    }

    private void DrawClosedEyes(DrawingContext dc, double x, double y, double scale)
    {
        dc.PushTransform(new TranslateTransform(x, y));
        dc.PushTransform(new ScaleTransform(scale, scale));
        DrawEye(_claude ? 218 : 210, _claude ? 217 : 216, 16);
        DrawEye(_claude ? 291 : 276, _claude ? 210 : 211, 15);
        dc.Pop();
        dc.Pop();

        void DrawEye(double eyeX, double eyeY, double height)
        {
            dc.DrawEllipse(_claude ? FlameLid : CloudLid, null, new Point(eyeX, eyeY), 13, height);
            dc.PushTransform(new TranslateTransform(eyeX, eyeY));
            dc.DrawGeometry(null, Lash, ClosedEye);
            dc.Pop();
        }
    }
}
