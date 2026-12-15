using System.Windows;
using System.Windows.Media;
using Brushes = System.Windows.Media.Brushes;

namespace CodexUsageTray;

internal enum CompletionKind { Confetti, Stars, Hearts, VictoryHop }

internal sealed partial class CompanionArt
{
    internal const int CelebrationDuration = 1450;

    internal void DrawCelebration(DrawingContext dc, CompletionKind kind, Pose pose, double center,
        double ground, double size, bool facesLeft, double progress, bool blink = false)
    {
        double fade = Math.Sin(Math.PI * progress);
        double lift = kind == CompletionKind.VictoryHop
            ? 24 * Math.Abs(Math.Sin(2 * Math.PI * progress)) * fade
            : 7 * fade;
        dc.PushClip(new RectangleGeometry(new Rect(0, 116, CompanionFamily.Width, CompanionFamily.Height - 116)));
        // Reduce the jump scale slightly so the doll stays fully below the result card.
        Draw(dc, pose, center, ground - lift, size - lift * .8, facesLeft, blink: blink);
        dc.PushTransform(new TranslateTransform(center, ground));
        dc.PushTransform(new ScaleTransform(size / 128, size / 128));
        switch (kind)
        {
            case CompletionKind.Confetti:
                for (int i = 0; i < 18; i++)
                {
                    double angle = i * 2.4;
                    double x = Math.Cos(angle) * (30 + (43 + i % 5 * 6) * progress);
                    double y = -58 - Math.Abs(Math.Sin(angle)) * 54 * fade + 24 * progress * progress;
                    Particle(Fold, x, y, .38 * fade, angle * 40 + progress * 240, ColorFor(i));
                }
                break;
            case CompletionKind.Stars:
                for (int i = 0; i < 9; i++)
                {
                    double angle = Math.Tau * i / 9;
                    double radius = 45 + 44 * progress;
                    Particle(Star, Math.Cos(angle) * radius, -65 + Math.Sin(angle) * radius * .61,
                        (i % 2 == 0 ? 7 : 4) * fade, 65 * progress, ColorFor(i));
                }
                break;
            case CompletionKind.Hearts:
                for (int i = 0; i < 6; i++)
                {
                    double rise = (progress - i * .065) / .68;
                    if (rise is <= 0 or >= 1) continue;
                    double x = (i % 2 == 0 ? -1 : 1) * (47 + 31 * rise);
                    Particle(Heart, x, -48 - 64 * rise, Math.Sin(Math.PI * rise) * .82,
                        13 * Math.Sin(rise * 6 + i), i % 2 == 0 ? Rose : _accent);
                }
                break;
            case CompletionKind.VictoryHop:
                for (int i = 0; i < 6; i++)
                {
                    double puff = (progress * 2 + i * .105) % 1;
                    double x = (i % 2 == 0 ? -1 : 1) * (49 + 31 * puff);
                    dc.PushOpacity(fade * (1 - puff));
                    Wisp(dc, x, -8 - 17 * puff, 6 + 12 * puff);
                    dc.Pop();
                    Particle(Star, x, -27 - 26 * puff, 4 * Math.Sin(Math.PI * puff) * fade,
                        35 * puff, ColorFor(i));
                }
                break;
        }
        dc.Pop();
        dc.Pop();
        dc.Pop();

        System.Windows.Media.Brush ColorFor(int index) => (index % 4) switch
        {
            0 => _accent,
            1 => Honey,
            2 => Rose,
            _ => Brushes.FloralWhite
        };

        void Particle(Geometry shape, double x, double y, double scale, double angle, System.Windows.Media.Brush brush)
        {
            dc.PushTransform(new TranslateTransform(x, y));
            dc.PushTransform(new RotateTransform(angle));
            dc.PushTransform(new ScaleTransform(scale, scale));
            dc.DrawGeometry(brush, null, shape);
            dc.Pop();
            dc.Pop();
            dc.Pop();
        }
    }
}
