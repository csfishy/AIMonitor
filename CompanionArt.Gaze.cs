using System.Windows;
using System.Windows.Media;
using Point = System.Windows.Point;
using Color = System.Windows.Media.Color;

namespace CodexUsageTray;

internal sealed partial class CompanionArt
{
    private static readonly SolidColorBrush EyeWhite = Solid(Color.FromRgb(249, 237, 208));
    private static readonly SolidColorBrush CloudIris = Solid(Color.FromRgb(51, 83, 65));
    private static readonly SolidColorBrush FlameIris = Solid(Color.FromRgb(94, 56, 34));
    private static readonly SolidColorBrush Pupil = Solid(Color.FromRgb(37, 30, 26));

    internal void DrawCurious(DrawingContext dc, Pose pose, double center, double ground, double size,
        bool left, Vector gaze, double strength)
    {
        // Anchor the feet. The head follows the pointer with a small lean and lift.
        dc.PushTransform(new MatrixTransform(1, 0, -.115 * gaze.X, 1 + .035 * -gaze.Y,
            .115 * gaze.X * ground, .035 * gaze.Y * ground));
        Vector localGaze = new(left ? -gaze.X : gaze.X, gaze.Y);
        Draw(dc, pose, center, ground, size, left, gaze: localGaze, gazeStrength: strength);
        dc.Pop();
    }

    private void DrawGazeEyes(DrawingContext dc, Pose pose, double x, double y, double scale,
        Vector gaze, double strength)
    {
        bool success = pose == Pose.Success;
        Point first = success
            ? (_claude ? new(218, 217) : new(210, 216))
            : (_claude ? new(200, 232) : new(195, 229));
        Point second = success
            ? (_claude ? new(291, 210) : new(276, 211))
            : (_claude ? new(266, 211) : new(257, 214));

        dc.PushTransform(new TranslateTransform(x, y));
        dc.PushTransform(new ScaleTransform(scale, scale));
        DrawEye(first, 12.5, 16.5);
        DrawEye(second, 11.5, 15.5);
        dc.Pop();
        dc.Pop();

        void DrawEye(Point center, double rx, double ry)
        {
            dc.PushOpacity(strength);
            dc.DrawEllipse(EyeWhite, null, center, rx + .8, ry + .8);
            Point iris = new(center.X + gaze.X * 4.7, center.Y + gaze.Y * 5.5);
            dc.DrawEllipse(_claude ? FlameIris : CloudIris, null, iris, 7.8, 10.4);
            dc.DrawEllipse(Pupil, null, iris, 5.1, 7.6);
            dc.DrawEllipse(System.Windows.Media.Brushes.FloralWhite, null, new Point(iris.X - 2.2, iris.Y - 4.1), 2.1, 2.6);
            dc.Pop();
        }
    }
}

internal static class CompanionGaze
{
    internal static double Distance(Rectangle bounds, System.Drawing.Point pointer)
    {
        if (bounds.IsEmpty) return double.PositiveInfinity;
        double x = (pointer.X - bounds.Left) / (double)bounds.Width * CompanionFamily.Width - CompanionFamily.Width / 2d;
        double y = (pointer.Y - bounds.Top) / (double)bounds.Height * CompanionFamily.Height - 175;
        return x * x / (108 * 108d) + y * y / (98 * 98d);
    }

    internal static Vector Direction(Rectangle bounds, System.Drawing.Point pointer) => new(
        Math.Clamp(((pointer.X - bounds.Left) / (double)bounds.Width * CompanionFamily.Width - 122) / 64, -1, 1),
        Math.Clamp(((pointer.Y - bounds.Top) / (double)bounds.Height * CompanionFamily.Height - 172) / 58, -1, 1));

    internal static double Follow(double elapsed) => 1 - Math.Exp(-Math.Clamp(elapsed, 1, 120) / 72);
}
