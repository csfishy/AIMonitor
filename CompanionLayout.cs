namespace CodexUsageTray;

internal static class CompanionLayout
{
    internal const int ReportHeight = 116;
    internal const int JoinedSpacing = 86;
    internal const int BodyCoreWidth = 78;

    // The inner body stays reachable. Only the outer part of the sprite may overlap.
    internal static Rectangle BodyCore(Rectangle window) =>
        Map(window, (CompanionFamily.Width - BodyCoreWidth) / 2, 146, BodyCoreWidth, 96);

    internal static bool AreTogether(Rectangle a, Rectangle b)
    {
        if (a.IsEmpty || b.IsEmpty) return false;
        double scale = (a.Width + b.Width) / (2d * CompanionFamily.Width);
        double dx = Math.Abs((a.Left + a.Width / 2d) - (b.Left + b.Width / 2d));
        double dy = Math.Abs(a.Bottom - b.Bottom);
        return dx <= 138 * scale && dy <= 56 * scale;
    }

    // Also leave room for the head and the reaching poses when placing a result card.
    internal static Rectangle BodyForReport(Rectangle window) => Map(window, 8, 106, 228, 146);

    internal static Rectangle ReportAbove(Rectangle window) =>
        Map(window, 0, -10, CompanionFamily.Width, ReportHeight);

    internal static Rectangle FindReport(Rectangle area, Rectangle owner, IReadOnlyList<Rectangle> occupied)
    {
        Rectangle preferred = ReportAbove(owner);
        // Prefer the same row when the card only needs to slide a short distance.
        Rectangle row = new(area.Left, preferred.Top, area.Width, preferred.Height);
        if (area.Contains(row))
        {
            Point aligned = CompanionPlacement.Choose(row, preferred.Size, occupied, [], Point.Empty,
                preferred.Location, avoidCursor: false);
            if (aligned != CompanionPlacement.NoSpace && Math.Abs(aligned.X - preferred.X) <= preferred.Width * .8)
                return new Rectangle(aligned, preferred.Size);
        }
        Point point = CompanionPlacement.Choose(area, preferred.Size, occupied, [], Point.Empty,
            preferred.Location, avoidCursor: false);
        return point == CompanionPlacement.NoSpace ? Rectangle.Empty : new Rectangle(point, preferred.Size);
    }

    private static Rectangle Map(Rectangle bounds, int x, int y, int width, int height)
    {
        if (bounds.IsEmpty) return Rectangle.Empty;
        return Rectangle.FromLTRB(
            bounds.X + Scale(x, bounds.Width, CompanionFamily.Width),
            bounds.Y + Scale(y, bounds.Height, CompanionFamily.Height),
            bounds.X + Scale(x + width, bounds.Width, CompanionFamily.Width),
            bounds.Y + Scale(y + height, bounds.Height, CompanionFamily.Height));
    }

    private static int Scale(int value, int physical, int logical) =>
        (int)Math.Round(value * (double)physical / logical);
}
