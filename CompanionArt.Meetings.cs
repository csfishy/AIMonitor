using System.Windows.Media;
using Brushes = System.Windows.Media.Brushes;
using Color = System.Windows.Media.Color;
using Pen = System.Windows.Media.Pen;
using Point = System.Windows.Point;

namespace CodexUsageTray;

internal sealed partial class CompanionArt
{
    private static readonly Geometry Heart = Geometry.Parse(
        "M0,10 C-3,8 -12,2 -11,-5 C-10,-11 -3,-11 0,-6 C3,-11 10,-11 11,-5 C12,2 3,8 0,10 Z");
    private static readonly Geometry Echo = Geometry.Parse("M-3,-8 Q3,-1 -3,7");
    private static readonly SolidColorBrush Rose = Solid(Color.FromRgb(255, 111, 145));
    private static readonly SolidColorBrush Honey = Solid(Color.FromRgb(255, 193, 68));
    private static readonly Pen CreamEdge = new(Brushes.FloralWhite, 1.7);

    // Local origin is the doll's feet. Positive X always points at its partner.
    internal void DrawMeeting(DrawingContext dc, MeetingPose meeting, double center, double ground, double size,
        bool belowCard = false, bool blink = false)
    {
        if (CompanionMeetings.IsCooperation(meeting.Kind))
        {
            DrawCooperation(dc, meeting, center, ground, size, blink);
            return;
        }
        double t = meeting.Progress;
        bool first = meeting.LeftPartner;
        dc.PushTransform(new TranslateTransform(center, ground));
        dc.PushTransform(new ScaleTransform((first ? 1 : -1) * size / 128, size / 128));
        switch (meeting.Kind)
        {
            case MeetingKind.Wave:
                // A call and response, with a small answering bounce on the last beat.
                double beat = Math.Clamp((t - (first ? 0 : .21)) / .79, 0, 1);
                double bounce = Math.Abs(Math.Sin(beat * Math.PI * 3));
                double sway = Math.Sin(beat * Math.PI * 6);
                DrawGreeting(dc, 5 * bounce, (belowCard ? 6 : 15) * bounce, 7 * sway, blink);
                for (int i = 0; i < 3; i++)
                {
                    double echo = beat * 3 - i;
                    if (echo is <= 0 or >= 1) continue;
                    dc.PushOpacity(Math.Sin(echo * Math.PI));
                    dc.PushTransform(new TranslateTransform(63 + 30 * echo, -77 - 29 * echo));
                    dc.PushTransform(new ScaleTransform(1 + echo, 1 + echo));
                    dc.DrawGeometry(null, CreamEdge, Echo);
                    dc.DrawEllipse(_accent, null, new Point(5, -6), 2.2, 2.2);
                    dc.Pop();
                    dc.Pop();
                    dc.Pop();
                }
                break;
            case MeetingKind.Hearts:
                double bob = Math.Sin(t * Math.PI * 3);
                DrawGreeting(dc, 3 * bob, 8 * Math.Abs(bob), -5 * bob, blink);
                for (int i = 0; i < 3; i++)
                {
                    double rise = (t - .14 * i - (first ? 0 : .1)) / .61;
                    if (rise is <= 0 or >= 1) continue;
                    double x = 45 + 36 * rise + 12 * Math.Sin(rise * Math.Tau + i * 2);
                    double y = -79 - (belowCard ? 35 : 116) * rise;
                    double scale = Math.Min(1, rise * 6) * (i == 1 ? 1.21 : .78);
                    dc.PushOpacity(Math.Min(1, (1 - rise) * 4));
                    Wisp(dc, x, y, 21 * scale);
                    dc.PushTransform(new TranslateTransform(x, y));
                    dc.PushTransform(new RotateTransform(16 * Math.Sin(7 * rise + i)));
                    dc.PushTransform(new ScaleTransform(scale, scale));
                    dc.DrawGeometry(i == 1 ? _accent : Rose, CreamEdge, Heart);
                    dc.DrawEllipse(Brushes.FloralWhite, null, new Point(-5, -5), 2.1, 1.5);
                    dc.Pop();
                    dc.Pop();
                    dc.Pop();
                    dc.Pop();
                }
                break;
            case MeetingKind.HighFive:
                DrawHighFive(dc, t, blink);
                break;
            case MeetingKind.PaperPlane:
                DrawPlaneExchange(dc, first, t, blink);
                break;
        }
        dc.Pop();
        dc.Pop();
    }

    private void DrawGreeting(DrawingContext dc, double x, double lift, double lean, bool blink)
    {
        dc.PushTransform(new RotateTransform(lean, x, -lift - 36));
        Draw(dc, Pose.Wave, x, -lift, 128, blink: blink);
        dc.Pop();
    }

    private void DrawHighFive(DrawingContext dc, double t, bool blink)
    {
        // The sideways reach peaks only at the top of the leap, clear of helpers below.
        double leap = Math.Max(0, 1 - Math.Pow((t - .48) / .32, 2));
        double reach = leap * leap;
        double landing = Math.Sin(Math.Clamp((t - .8) / .2, 0, 1) * Math.PI);
        DrawGreeting(dc, 53 * reach - 4 * landing, 70 * leap + 7 * landing, 9 * reach - 5 * landing, blink);

        double impact = (t - .4) / .34;
        if (impact is <= 0 or >= 1) return;
        double pulse = Math.Sin(Math.PI * Math.Sqrt(impact));
        dc.PushOpacity(Math.Min(1, pulse * 2));
        Wisp(dc, 97, -129, 25 * pulse);
        dc.PushTransform(new TranslateTransform(104, -128 - 28 * impact));
        dc.PushTransform(new ScaleTransform(pulse, pulse));
        dc.PushTransform(new RotateTransform(12));
        dc.DrawEllipse(Brushes.FloralWhite, CreamEdge, new Point(0, 3), 10, 9);
        dc.DrawEllipse(Rose, null, new Point(0, 3), 6.5, 5.5);
        for (int i = -1; i <= 1; i++)
        {
            Point toe = new(7 * i, -10 + 3 * Math.Abs(i));
            dc.DrawEllipse(Brushes.FloralWhite, CreamEdge, toe, 3.5, 4);
            dc.DrawEllipse(Rose, null, toe, 2.5, 3);
        }
        dc.Pop();
        dc.Pop();
        dc.Pop();
        for (int i = 0; i < 5; i++)
        {
            double angle = .6 + i * .52;
            double distance = 22 + 44 * impact;
            double radius = pulse * (i % 2 == 0 ? 5 : 3);
            dc.PushTransform(new TranslateTransform(108 - distance * Math.Sin(angle), -135 + distance * Math.Cos(angle)));
            dc.PushTransform(new ScaleTransform(radius, 1.6 * radius));
            dc.DrawGeometry(i % 2 == 0 ? Honey : Brushes.FloralWhite, null, Star);
            dc.Pop();
            dc.Pop();
        }
        dc.Pop();
    }

    private void DrawPlaneExchange(DrawingContext dc, bool sender, double t, bool blink)
    {
        double flight = (t - .2) / .58;
        double hop = Math.Max(0, 1 - Math.Pow((t - (sender ? .23 : .78)) / .14, 2));
        if (sender ? flight < 0 : flight >= 1)
            Draw(dc, Pose.Paper, 0, -9 * hop, 128, blink: blink);
        else
            DrawGreeting(dc, 4 * hop, 12 * hop, -6 * hop, blink);

        // The windows can be separated by a gap. Shrink the plane into a little
        // cloud on one side and out of its twin on the other, without clipping it.
        double portal = Math.Max(0, 1 - Math.Abs(flight - (sender ? .41 : .59)) / .2);
        if (portal > 0)
        {
            dc.PushOpacity(portal);
            Wisp(dc, 97, -147, 24);
            Sparks(dc, 97, -147, 17 * portal, t * 7);
            dc.Pop();
        }
        if (!sender) dc.PushTransform(new ScaleTransform(-1, 1));
        for (int i = 7; i >= 0; i--)
        {
            double u = flight - i * .027;
            if (u is < 0 or > 1) continue;
            double scale = Math.Clamp(((sender ? 1 - u : u) - .54) / .12, 0, 1);
            if (scale == 0) continue;
            double x = 26 + 174 * u - (sender ? 0 : 226);
            double y = -50 - 410 * u * (1 - u);
            if (i == 0)
            {
                double angle = Math.Atan2(410 * (2 * u - 1), 174) * 180 / Math.PI;
                dc.PushTransform(new ScaleTransform(scale, scale, x, y));
                Plane(dc, x, y, angle + 10);
                dc.Pop();
            }
            else
            {
                double r = (8 - i) * .36 * scale;
                dc.DrawEllipse(i % 2 == 0 ? _accent : Brushes.FloralWhite, null, new Point(x, y), r, r);
            }
        }
        if (!sender) dc.Pop();
        if (!sender && flight >= 1)
        {
            dc.PushOpacity(Math.Clamp((1 - t) / .14, 0, 1));
            Sparks(dc, 31, -54, 17 + (t - .78) * 120, t * 6);
            dc.Pop();
        }
    }
}
