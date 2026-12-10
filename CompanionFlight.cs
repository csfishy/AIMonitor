using System.Windows.Media;

namespace CodexUsageTray;

/// <summary>Fly a small click-through patch of mist or a paper plane along a quadratic arc.</summary>
internal sealed class CompanionFlight : IDisposable
{
    private const int Side = 184;
    private readonly CompanionArt _art;
    private readonly Point _start;
    private readonly Point _end;
    private readonly bool _plane;
    private readonly CompanionOverlay _window;
    private readonly int _pixels;
    private readonly double _arc;
    private double _progress;

    internal CompanionFlight(CompanionArt art, Point start, Point end, double scale, bool plane)
    {
        _art = art;
        _start = start;
        _end = end;
        _plane = plane;
        _pixels = (int)Math.Round(Side * scale);
        _arc = Math.Min(180 * scale, Math.Abs(end.X - start.X) * .2 + Math.Abs(end.Y - start.Y) * .12);
        _window = new CompanionOverlay(Side, Side, Draw, passThrough: true);
    }

    private Point At(double t) => new(
        (int)Math.Round(_start.X + (_end.X - _start.X) * t),
        (int)Math.Round(_start.Y + (_end.Y - _start.Y) * t - 4 * _arc * t * (1 - t)));

    internal void Show(double progress)
    {
        _progress = progress * (2 - progress);
        Point current = At(_progress);
        _window.Present(new Rectangle(current.X - _pixels / 2, current.Y - _pixels / 2, _pixels, _pixels));
    }

    private void Draw(DrawingContext dc)
    {
        const double mid = Side / 2d;
        Point current = At(_progress);
        Point previous = At(_progress - .01);
        double direction = Math.Atan2(current.Y - previous.Y, current.X - previous.X);
        for (int i = 4; i > 0; i--)
        {
            double distance = i * 14 * Math.Min(1, _progress * 10);
            double x = mid - Math.Cos(direction) * distance;
            double y = mid - Math.Sin(direction) * distance;
            dc.PushOpacity((5 - i) * .12);
            if (_plane) _art.Sparks(dc, x, y, 4, _progress);
            else _art.Wisp(dc, x, y + 4 * Math.Sin(i + _progress * 9), 27 - i * 4);
            dc.Pop();
        }
        if (_plane) _art.Plane(dc, mid, mid, direction * 180 / Math.PI + 12);
        else _art.Mist(dc, mid, mid, 14 + 18 * _progress, _progress * 2);
    }

    public void Dispose() => _window.Close();
}
