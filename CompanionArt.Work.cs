using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using Brushes = System.Windows.Media.Brushes;
using Point = System.Windows.Point;

namespace CodexUsageTray;

internal enum WorkKind { Original, Desktop, Machine, Sweep, Write, Water, Bake }
internal readonly record struct WorkFrame(WorkKind Kind, long Elapsed);

/// <summary>Choose one job when the companion is created and animate it for the whole task.</summary>
internal sealed class CompanionWork(long started, Random? random = null)
{
    private static readonly WorkKind[] Jobs = Enum.GetValues<WorkKind>();
    private readonly WorkKind _job = Jobs[(random ?? Random.Shared).Next(Jobs.Length)];

    internal WorkFrame At(long now) => new(_job, Math.Max(0, now - started));
}

internal sealed partial class CompanionArt
{
    private readonly bool _claude;
    private readonly BitmapSource[] _workFrames, _hobbyFrames;

    // All effects use local coordinates, with the feet at (0, 0) and props to the right.
    internal void DrawWork(DrawingContext dc, WorkFrame frame, double center, double ground, double size,
        bool left, bool miniature = false, bool blink = false)
    {
        long ms = frame.Elapsed;
        double t = ms / 1000d;
        dc.PushTransform(new TranslateTransform(center, ground));
        dc.PushTransform(new ScaleTransform((left ? -size : size) / 128, size / 128));
        double breath = 1 + Math.Sin(t * 3.6);
        switch (frame.Kind)
        {
            case WorkKind.Original:
                Pose pose = (ms + 650) % 3530 < 135 ? Pose.Blink : ms % 400 < 200 ? Pose.Work : Pose.Tap;
                Draw(dc, pose, 0, -breath, 128, blink: blink);
                break;
            case WorkKind.Desktop:
                // A short reading pause between bursts of typing.
                long key = ms % 2100;
                bool typing = key < 1640;
                Tile(_workFrames[typing && key % 320 < 160 ? 1 : 0], 0, -breath * .45);
                if (typing && !miniature)
                {
                    double tap = key % 320 / 320d;
                    Glint(48 + 10 * tap, -58 - 13 * tap, 4 * Math.Sin(tap * Math.PI));
                    Glint(59 + 9 * tap, -51 - 9 * tap, 2.7 * Math.Sin(tap * Math.PI));
                }
                break;
            case WorkKind.Machine:
                double piston = ms % 1040 / 1040d;
                Tile(_workFrames[piston < .52 ? 3 : 4], 0, -.8 * Math.Abs(Math.Sin(Math.Tau * piston)));
                if (!miniature) MachineEffects(dc, piston);
                break;
            case WorkKind.Sweep:
                double sweep = ms % 1300 / 1300d;
                double swing = Math.Cos(Math.Tau * sweep);
                double travel = miniature ? 0 : 5 * Math.Sin(t * 1.7);
                dc.PushTransform(new RotateTransform(swing * 2.4, 0, -14));
                Tile(_workFrames[swing > 0 ? 6 : 7], travel, -2 * Math.Abs(Math.Sin(Math.Tau * sweep)));
                dc.Pop();
                if (!miniature)
                {
                    for (int i = 0; i < 4; i++)
                    {
                        double p = (sweep + i * .09) % 1;
                        dc.PushOpacity(Math.Sin(Math.PI * p) * .8);
                        Wisp(dc, travel + 41 + 38 * p, -9 - (14 + 4 * i) * p, 4 + 9 * p);
                        dc.Pop();
                    }
                    Glint(67, -32 - 12 * sweep, 5 * Math.Sin(sweep * Math.PI));
                }
                break;
            case WorkKind.Write:
                long line = ms % 2400;
                int pen = line >= 1760 ? 2 : line % 610 < 270 ? 0 : 1;
                Tile(_hobbyFrames[3 + pen], 0, -breath * .55);
                if (pen == 2 && !miniature)
                    Glint(49, -33 - (line - 1760) * .035, 6 * Math.Sin(Math.PI * (line - 1760) / 640));
                break;
            case WorkKind.Water:
                long pour = ms % 2900;
                int can = pour switch { < 720 or >= 2570 => 0, < 1220 or >= 2010 => 1, _ => 2 };
                Tile(_hobbyFrames[can], 0, -breath * .4);
                if (can != 0 && !miniature)
                {
                    for (int i = 0; i < 3; i++)
                    {
                        double drop = (t * 2.7 + i / 3d) % 1;
                        dc.DrawEllipse(Brushes.LightCyan, null, new Point(31 + 10 * drop, -33 + 11 * drop * drop), 1.2, 1.6);
                    }
                    Glint(55, -31 - 12 * (pour - 720) / 1850d, 4 * Math.Sin(Math.PI * (pour - 720) / 1850));
                }
                break;
            case WorkKind.Bake:
                long whisk = ms % 1020;
                int bowl = whisk switch { < 310 => 0, < 470 or >= 850 => 1, _ => 2 };
                Tile(_hobbyFrames[6 + bowl], 0, -breath * .6);
                if (!miniature)
                {
                    for (int i = 0; i < 3; i++)
                    {
                        double p = (whisk / 1020d + i * .16) % 1;
                        double r = (3 - i * .6) * Math.Sin(Math.PI * p);
                        dc.DrawEllipse(Brushes.BlanchedAlmond, null, new Point(20 + p * 37, -26 - 19 * Math.Sin(p * Math.PI)), r, r);
                    }
                }
                break;
        }
        dc.Pop();
        dc.Pop();

        void Tile(BitmapSource image, double x, double y)
        {
            dc.DrawImage(image, new Rect(x - 64, y - 128, 128, 128));
            if (blink) DrawClosedEyes(dc, image, x - 64, y - 128, 128d / image.PixelWidth);
        }

        void Glint(double x, double y, double radius)
        {
            dc.PushTransform(new TranslateTransform(x, y));
            dc.PushTransform(new ScaleTransform(radius, radius * 1.5));
            dc.DrawGeometry(Brushes.LemonChiffon, null, Star);
            dc.Pop();
            dc.Pop();
        }
    }

    private void MachineEffects(DrawingContext dc, double piston)
    {
        // The two plush machines have different gear centers and lamp heights.
        double x = _claude ? 44 : 42, y = _claude ? -26 : -24;
        double angle = piston * Math.Tau;
        for (int i = 0; i < 3; i++)
        {
            double turn = angle + i * Math.Tau / 3;
            dc.DrawEllipse(Brushes.Cornsilk, null, new Point(x + 8 * Math.Cos(turn), y + 8 * Math.Sin(turn)), 1.3, 1.3);
            double p = (piston + i / 3d) % 1;
            dc.PushOpacity(.65 * Math.Sin(p * Math.PI));
            Wisp(dc, x + 5 * Math.Sin(6 * p) + 9 * p, (_claude ? -47 : -56) - 37 * p, 6 + 11 * p);
            dc.Pop();
        }
        if (!_claude) Wisp(dc, 45, -55, 8 + 6 * Math.Sin(angle));
    }
}
