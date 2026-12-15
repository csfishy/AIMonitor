using System.Windows;
using System.Windows.Media;
using Brushes = System.Windows.Media.Brushes;
using Color = System.Windows.Media.Color;
using Pen = System.Windows.Media.Pen;
using Point = System.Windows.Point;

namespace CodexUsageTray;

internal sealed partial class CompanionArt
{
    private static readonly SolidColorBrush Wood = Solid(Color.FromRgb(201, 145, 88));
    private static readonly SolidColorBrush WoodLight = Solid(Color.FromRgb(255, 211, 150));
    private static readonly SolidColorBrush MachineCase = Solid(Color.FromRgb(94, 157, 147));
    private static readonly Pen PropBorder = new(Solid(Color.FromRgb(68, 59, 50)), 2);
    private static readonly Pen Straw = new(WoodLight, 5);
    private static readonly Pen Metal = new(Brushes.LightSteelBlue, 4);

    private void DrawCooperation(DrawingContext dc, MeetingPose meeting, double center, double ground, double size, bool blink)
    {
        double t = meeting.Progress;
        double move = Math.Min(1, Math.Min(t, 1 - t) * 7);
        double sway = Math.Sin(Math.Tau * t * 3);
        double toward = meeting.LeftPartner ? 1 : -1;
        double seamOffset = meeting.SeamOffset ?? toward * CompanionFamily.Width / 2d;
        double reach = Math.Clamp(Math.Abs(seamOffset) - 43, 0, 53);
        double body = center + toward * reach * move;
        bool left = !meeting.LeftPartner;
        if (meeting.Kind == MeetingKind.Clean && meeting.LeftPartner)
            DrawWork(dc, new WorkFrame(WorkKind.Sweep, (long)(t * 2400)), body, ground, size, left, miniature: true, blink: blink);
        else
            Draw(dc, meeting.Kind == MeetingKind.CarryBox ? Pose.Carry : Pose.Wave,
                body, ground - Math.Abs(sway) * 4 * move, size, left, blink: blink);

        if (move <= 0) return;
        dc.PushOpacity(move);
        // Overlapping windows each draw only their own half around the shared midpoint.
        double seam = center + seamOffset;
        double scale = size / 128;
        Rect half = meeting.LeftPartner
            ? new Rect(0, 0, seam + .25, CompanionFamily.Height)
            : new Rect(seam - .25, 0, CompanionFamily.Width - seam + .25, CompanionFamily.Height);
        dc.PushClip(new RectangleGeometry(half));
        dc.PushTransform(new TranslateTransform(seam, ground + meeting.GroundOffset));
        dc.PushTransform(new ScaleTransform(scale, scale));
        switch (meeting.Kind)
        {
            case MeetingKind.CarryBox:
                double height = -49 - 14 * move + sway * 3;
                dc.DrawRoundedRectangle(Wood, PropBorder, new Rect(-42, height, 84, 46), 5, 5);
                dc.DrawRectangle(WoodLight, null, new Rect(-41, height + 4, 82, 9));
                dc.DrawRoundedRectangle(Brushes.BlanchedAlmond, null, new Rect(-9, height + 16, 18, 16), 3, 3);
                break;
            case MeetingKind.OperateMachine:
                dc.DrawRoundedRectangle(MachineCase, PropBorder, new Rect(-43, -57, 86, 53), 8, 8);
                dc.DrawRoundedRectangle(WoodLight, PropBorder, new Rect(-33, -19, 66, 10), 3, 3);
                var lever = new Point(-19 + 12 * sway, -78);
                dc.DrawLine(Metal, new Point(-26, -39), lever);
                dc.DrawEllipse(Rose, PropBorder, lever, 5, 5);
                dc.PushTransform(new RotateTransform(t * 540, 18, -38));
                for (int tooth = 0; tooth < 8; tooth++)
                {
                    dc.PushTransform(new RotateTransform(tooth * 45, 18, -38));
                    dc.DrawRectangle(Honey, null, new Rect(15, -53, 6, 7));
                    dc.Pop();
                }
                dc.DrawEllipse(Honey, PropBorder, new Point(18, -38), 11, 11);
                dc.DrawEllipse(MachineCase, PropBorder, new Point(18, -38), 4, 4);
                dc.Pop();
                if (t is > .69 and < .85) Sparks(dc, -5, -63, 16, t * 8);
                break;
            case MeetingKind.Clean:
                dc.DrawLine(Metal, new Point(23, -9), new Point(43, -40));
                dc.DrawRoundedRectangle(MachineCase, PropBorder, new Rect(-7, -17, 40, 14), 4, 4);
                dc.DrawLine(Straw, new Point(-49, -48), new Point(-18 + 11 * sway, -10));
                dc.DrawRoundedRectangle(WoodLight, null, new Rect(-28 + 11 * sway, -15, 22, 11), 4, 4);
                for (int i = 0; i < 4; i++)
                {
                    double dust = (t * 3 + i * .16) % 1;
                    dc.PushOpacity(Math.Sin(Math.PI * dust) * .85);
                    dc.DrawEllipse(Brushes.BlanchedAlmond, null, new Point(-32 + dust * 53, -12 - dust * 17), 3 + dust * 2, 3);
                    dc.Pop();
                }
                break;
        }
        dc.Pop();
        dc.Pop();
        dc.Pop();
        dc.Pop();
    }
}
