using System.Windows;
using System.Windows.Media;

namespace CodexUsageTray;

internal enum ReminderKind { Hop, Sway, Shuffle }

internal sealed partial class CompanionArt
{
    private static readonly RectangleGeometry BelowReport =
        new(new Rect(0, 116, CompanionFamily.Width, CompanionFamily.Height - 116));

    internal void DrawIdle(DrawingContext dc, double x, double ground, double size, bool left,
        double time, ReminderKind? reminder, double progress, bool hoverBlink = false)
    {
        double breath = Math.Sin(time * 2.5) * 1.05;
        double lift = 4 * Math.Pow(Math.Max(0, Math.Sin(time * .77)), 12);
        double lean = 0;
        if (reminder.HasValue)
        {
            double envelope = Math.Sin(Math.PI * progress);
            switch (reminder)
            {
                case ReminderKind.Hop:
                    lift += 16 * Math.Abs(Math.Sin(progress * Math.Tau)) * envelope;
                    break;
                case ReminderKind.Sway:
                    lift += 8 * envelope;
                    lean = 10 * Math.Sin(progress * 4 * Math.PI) * envelope;
                    break;
                case ReminderKind.Shuffle:
                    x += 13 * Math.Sin(progress * Math.Tau) * envelope;
                    lean = 6 * Math.Sin(progress * Math.Tau);
                    break;
            }
        }
        dc.PushClip(BelowReport);
        if (lean != 0) dc.PushTransform(new RotateTransform(lean, x, ground - 40));
        bool blink = hoverBlink || time % 5.2 < .23;
        Draw(dc, Pose.Success, x, ground - lift, size + breath - lift * .65, left, blink);
        if (reminder.HasValue && progress is > .12 and < .86)
        {
            dc.PushOpacity(Math.Sin(progress * Math.PI) * .8);
            Sparks(dc, x, ground - 70, 58, progress * 2);
            dc.Pop();
        }
        if (lean != 0) dc.Pop();
        dc.Pop();
    }

}
