using Accessibility;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;

namespace CodexUsageTray;

internal static class CompanionPlacement
{
    internal static Rectangle? Adjacent(Rectangle area, Size size, IReadOnlyList<Rectangle> occupied,
        IEnumerable<Rectangle> neighbors, Rectangle? origin, Func<Rectangle, bool> clear,
        bool overlapBodies = false)
    {
        Rectangle? best = null;
        double maxStep = size.Width * .32;
        double nearest = maxStep * maxStep;
        foreach (Rectangle other in neighbors)
        {
            int spacing = overlapBodies ? (int)Math.Round(size.Width * (double)CompanionLayout.JoinedSpacing / CompanionFamily.Width) : 0;
            int center = other.Left + other.Width / 2 - size.Width / 2;
            foreach (int x in overlapBodies ? new[] { center - spacing, center + spacing } : new[] { other.Left - size.Width, other.Right })
            {
                Rectangle slot = new(x, other.Bottom - size.Height, size.Width, size.Height);
                double dx = origin.HasValue ? slot.X - origin.Value.X : 0;
                double dy = origin.HasValue ? slot.Y - origin.Value.Y : 0;
                double distance = dx * dx + dy * dy;
                Rectangle footprint = overlapBodies ? CompanionLayout.BodyCore(slot) : slot;
                if (distance > nearest || !area.Contains(slot) || occupied.Any(footprint.IntersectsWith) || !clear(slot))
                    continue;
                if (origin == null) return slot;
                nearest = distance;
                best = slot;
            }
        }
        return best;
    }
    internal static readonly Point NoSpace = new(int.MinValue, int.MinValue);

    // Keep one short-lived snapshot for all companions in the same UI update.
    private static readonly List<Rectangle> _windows = [];
    private static long _nextScan;
    private static Rectangle[] _icons = [];
    private static Task<Rectangle[]>? _iconScan;
    private static long _nextIconScan;

    internal static Rectangle? PopupBounds =>
        Application.OpenForms.OfType<UsagePopup>().FirstOrDefault(popup => popup.Visible)?.Bounds;

    internal static Point Find(Rectangle workArea, Size size, IReadOnlyList<Rectangle> occupied,
        Point? prefer = null)
    {
        if (PopupBounds is Rectangle popup)
            occupied = [.. occupied, popup];

        IReadOnlyList<Rectangle> obstacles = VisibleWindows();
        if (!obstacles.Any(window => window.Contains(workArea)))
            obstacles = [.. obstacles, .. DesktopIcons()];

        return Choose(workArea, size, occupied, obstacles, Cursor.Position, prefer);
    }

    internal static bool IsObstructed(Rectangle bounds) =>
        CoversPopup(bounds) ||
        VisibleWindows().Any(bounds.IntersectsWith) || DesktopIcons().Any(bounds.IntersectsWith);

    internal static bool CoversPopup(Rectangle bounds) => PopupBounds?.IntersectsWith(bounds) == true;

    internal static Point Choose(Rectangle workArea, Size size, IReadOnlyList<Rectangle> occupied,
        IReadOnlyList<Rectangle> windows, Point cursor, Point? prefer = null, bool avoidCursor = true)
    {
        if (size.Width <= 0 || size.Height <= 0 ||
            size.Width > workArea.Width || size.Height > workArea.Height)
        {
            return NoSpace;
        }

        // Work in integer top-left coordinates. Subtracting forbidden regions preserves
        // narrow, exact-fit slots that a grid or random point sampling would miss.
        Rectangle range = new(workArea.X, workArea.Y,
            workArea.Width - size.Width + 1, workArea.Height - size.Height + 1);
        List<Rectangle> available = [range];
        foreach (Rectangle other in occupied)
        {
            Remove(available, other, size);
        }
        if (available.Count == 0)
        {
            return NoSpace;
        }

        List<Rectangle> desktop = [.. available];
        foreach (Rectangle window in windows)
        {
            Remove(desktop, window, size);
            if (desktop.Count == 0)
            {
                break;
            }
        }

        if (desktop.Count == 0)
        {
            // On a maximized desktop choose the closest available left/right columns.
            // A preferred point already in a side slot will stay put on later checks.
            int left = available.Min(rect => rect.Left);
            int right = available.Max(rect => rect.Right) - 1;
            foreach (Rectangle slot in available)
            {
                if (slot.Left == left)
                {
                    desktop.Add(new Rectangle(left, slot.Top, 1, slot.Height));
                }
                if (slot.Right - 1 == right && right != left)
                {
                    desktop.Add(new Rectangle(right, slot.Top, 1, slot.Height));
                }
            }
        }

        List<Rectangle> clear = [.. desktop];
        if (avoidCursor) Remove(clear, new Rectangle(cursor.X - 48, cursor.Y - 48, 96, 96), size);
        List<Rectangle> candidates = clear.Count > 0 ? clear : desktop;
        if (prefer is Point prior)
        {
            return candidates.Select(slot => new Point(
                    Math.Clamp(prior.X, slot.Left, slot.Right - 1),
                    Math.Clamp(prior.Y, slot.Top, slot.Bottom - 1)))
                .MinBy(point => (long)(point.X - prior.X) * (point.X - prior.X)
                    + (long)(point.Y - prior.Y) * (point.Y - prior.Y));
        }

        Rectangle choice = candidates[Random.Shared.Next(candidates.Count)];
        return new Point(Random.Shared.Next(choice.Left, choice.Right),
            Random.Shared.Next(choice.Top, choice.Bottom));
    }

    private static void Remove(List<Rectangle> slots, Rectangle obstacle, Size size)
    {
        if (obstacle.Width <= 0 || obstacle.Height <= 0)
        {
            return;
        }

        Rectangle forbidden = Rectangle.FromLTRB(obstacle.Left - size.Width + 1,
            obstacle.Top - size.Height + 1, obstacle.Right, obstacle.Bottom);
        for (int i = slots.Count - 1; i >= 0; --i)
        {
            Rectangle slot = slots[i];
            Rectangle cut = Rectangle.Intersect(slot, forbidden);
            if (cut.Width <= 0 || cut.Height <= 0)
            {
                continue;
            }

            slots.RemoveAt(i);
            if (slot.Top < cut.Top)
                slots.Add(Rectangle.FromLTRB(slot.Left, slot.Top, slot.Right, cut.Top));
            if (slot.Bottom > cut.Bottom)
                slots.Add(Rectangle.FromLTRB(slot.Left, cut.Bottom, slot.Right, slot.Bottom));
            if (slot.Left < cut.Left)
                slots.Add(Rectangle.FromLTRB(slot.Left, cut.Top, cut.Left, cut.Bottom));
            if (slot.Right > cut.Right)
                slots.Add(Rectangle.FromLTRB(cut.Right, cut.Top, slot.Right, cut.Bottom));
        }
    }

    private static List<Rectangle> VisibleWindows()
    {
        long now = Environment.TickCount64;
        if (now < _nextScan)
        {
            return _windows;
        }

        _nextScan = now + 350;
        _windows.Clear();
        StringBuilder name = new(128);
        EnumWindows((handle, _) =>
        {
            if (!IsWindowVisible(handle) || IsIconic(handle))
            {
                return true;
            }

            GetWindowThreadProcessId(handle, out uint process);
            const int extendedStyle = -20;
            const int toolOrNoActivate = 0x80 | 0x08000000;
            if (process == Environment.ProcessId ||
                (GetWindowLongW(handle, extendedStyle) & toolOrNoActivate) != 0)
            {
                return true;
            }

            GetClassNameW(handle, name, name.Capacity);
            const int cloakedAttribute = 14;
            if (name.ToString() is "WorkerW" or "Progman" or "Shell_TrayWnd" or "Shell_SecondaryTrayWnd" ||
                (DwmGetWindowAttribute(handle, cloakedAttribute, out int cloaked, sizeof(int)) == 0 && cloaked != 0))
            {
                return true;
            }

            if (GetWindowRect(handle, out NativeRect rect) && rect.Right > rect.Left && rect.Bottom > rect.Top)
            {
                _windows.Add(Rectangle.FromLTRB(rect.Left, rect.Top, rect.Right, rect.Bottom));
            }
            return true;
        }, 0);
        return _windows;
    }

    // Query only the shell's desktop list view, never the contents of Explorer windows.
    // A slow or unavailable accessibility provider must not stall the animation loop.
    private static Rectangle[] DesktopIcons()
    {
        long now = Environment.TickCount64;
        if (_iconScan == null && now >= _nextIconScan)
        {
            bool first = _nextIconScan == 0;
            _nextIconScan = now + 30_000;
            _iconScan = Task.Run(ReadDesktopIcons);
            if (first)
            {
                Task.WaitAny([_iconScan], 25);
            }
        }
        if (_iconScan is { IsCompleted: true })
        {
            _icons = _iconScan.IsCompletedSuccessfully ? _iconScan.Result : [];
            _iconScan = null;
        }
        return _icons;
    }

    private static Rectangle[] ReadDesktopIcons()
    {
        try
        {
            foreach (string host in new[] { "Progman", "WorkerW" })
            {
                nint parent = 0;
                while ((parent = FindWindowEx(0, parent, host, null)) != 0)
                {
                    nint desktop = FindWindowEx(parent, 0, "SHELLDLL_DefView", null);
                    if (desktop == 0) continue;
                    nint list = FindWindowEx(desktop, 0, "SysListView32", null);
                    if (list != 0 && IsWindowVisible(list))
                    {
                        return ReadIconBounds(list);
                    }
                }
            }
        }
        catch (Exception error) when (error is ExternalException or ArgumentException or InvalidCastException)
        {
            // Explorer may be restarting or the desktop may deny accessibility access.
        }
        return [];
    }

    private static Rectangle[] ReadIconBounds(nint list)
    {
        const uint clientObject = 0xfffffffc;
        Guid accessibleId = typeof(IAccessible).GUID;
        if (AccessibleObjectFromWindow(list, clientObject, ref accessibleId, out var view) != 0)
            return [];

        int count = Math.Min(view.accChildCount, 256);
        if (count <= 0) return [];
        object[] children = new object[count];
        if (AccessibleChildren(view, 0, count, children, out int obtained) < 0)
            return [];

        List<Rectangle> bounds = new(obtained);
        for (int index = 0; index < obtained; index++)
        {
            // MSAA returns either a child ID relative to the view or a full object.
            object child = children[index];
            IAccessible item = child as IAccessible ?? view;
            item.accLocation(out int x, out int y, out int width, out int height, child is int ? child : 0);
            if (width > 0 && height > 0)
                bounds.Add(new Rectangle(x, y, width, height));
        }
        return bounds.ToArray();
    }

    internal static Point TrayOrigin(NotifyIcon? icon = null)
    {
        // WinForms exposes neither component of the shell identifier publicly.
        // A hidden icon or a framework layout change falls back to the notification area.
        const BindingFlags fields = BindingFlags.Instance | BindingFlags.NonPublic;
        if (icon is not null &&
            typeof(NotifyIcon).GetField("_window", fields)?.GetValue(icon) is NativeWindow window &&
            window.Handle != 0 &&
            typeof(NotifyIcon).GetField("_id", fields)?.GetValue(icon) is uint id)
        {
            IconIdentifier key = new() { Size = (uint)Marshal.SizeOf<IconIdentifier>(), Window = window.Handle, Id = id };
            if (Shell_NotifyIconGetRect(ref key, out NativeRect iconRect) == 0 &&
                iconRect.Right > iconRect.Left && iconRect.Bottom > iconRect.Top)
            {
                Point center = new((iconRect.Left + iconRect.Right) / 2, (iconRect.Top + iconRect.Bottom) / 2);
                if (Screen.FromPoint(center).Bounds.Contains(center))
                {
                    return center;
                }
            }
        }

        Screen screen = Screen.PrimaryScreen ?? Screen.FromPoint(Point.Empty);
        Rectangle bounds = screen.Bounds;
        Rectangle work = screen.WorkingArea;
        if (work.Left > bounds.Left || work.Right < bounds.Right)
        {
            int x = work.Left > bounds.Left ? (bounds.Left + work.Left) / 2 : (work.Right + bounds.Right) / 2;
            return new Point(x, work.Bottom - 80);
        }
        int y = work.Top > bounds.Top ? (bounds.Top + work.Top) / 2 : (work.Bottom + bounds.Bottom - 1) / 2;
        return new Point(work.Right - 96, y);
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct NativeRect { internal int Left, Top, Right, Bottom; }

    [StructLayout(LayoutKind.Sequential)]
    private struct IconIdentifier
    {
        internal uint Size;
        internal nint Window;
        internal uint Id;
        internal Guid Guid;
    }

    private delegate bool EnumWindowCallback(nint handle, nint state);

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern nint FindWindowEx(nint parent, nint after, string className, string? caption);

    [DllImport("oleacc.dll")]
    private static extern int AccessibleObjectFromWindow(nint hwnd, uint objectId, ref Guid iid,
        [MarshalAs(UnmanagedType.Interface)] out IAccessible accessible);

    [DllImport("oleacc.dll")]
    private static extern int AccessibleChildren(IAccessible parent, int start, int count,
        [Out, MarshalAs(UnmanagedType.LPArray, SizeParamIndex = 2)] object[] children, out int obtained);

    [DllImport("user32.dll")]
    private static extern bool EnumWindows(EnumWindowCallback callback, nint state);

    [DllImport("user32.dll")]
    private static extern bool IsWindowVisible(nint handle);

    [DllImport("user32.dll")]
    private static extern bool IsIconic(nint handle);

    [DllImport("user32.dll")]
    private static extern uint GetWindowThreadProcessId(nint handle, out uint process);

    [DllImport("user32.dll", ExactSpelling = true)]
    private static extern int GetWindowLongW(nint handle, int index);

    [DllImport("user32.dll", CharSet = CharSet.Unicode, ExactSpelling = true)]
    private static extern int GetClassNameW(nint handle, StringBuilder name, int length);

    [DllImport("user32.dll")]
    private static extern bool GetWindowRect(nint handle, out NativeRect rect);

    [DllImport("dwmapi.dll")]
    private static extern int DwmGetWindowAttribute(nint handle, int attribute, out int value, int size);

    [DllImport("shell32.dll", ExactSpelling = true)]
    private static extern int Shell_NotifyIconGetRect(ref IconIdentifier key, out NativeRect rect);
}

internal static class CompanionPlacementTests
{
    internal static void Run()
    {
        Rectangle screen = new(-1200, 80, 1200, 800);
        Size size = new(200, 180);
        Point cursor = new(-640, 360);
        Rectangle openSlot = new(-810, 510, size.Width, size.Height);
        Rectangle[] windows =
        [
            new(screen.Left, screen.Top, screen.Width, openSlot.Top - screen.Top),
            new(screen.Left, openSlot.Bottom, screen.Width, screen.Bottom - openSlot.Bottom),
            new(screen.Left, openSlot.Top, openSlot.Left - screen.Left, size.Height),
            new(openSlot.Right, openSlot.Top, screen.Right - openSlot.Right, size.Height)
        ];
        if (CompanionPlacement.Choose(screen, size, [], windows, cursor) != openSlot.Location)
            throw new InvalidOperationException("Placement missed an exact-fit desktop opening.");

        Rectangle occupied = new(screen.Left, screen.Top, size.Width, screen.Height);
        Point side = CompanionPlacement.Choose(screen, size, [occupied], [screen], cursor, new Point(-200, 550));
        if (side != new Point(-200, 550))
            throw new InvalidOperationException("An unobstructed side slot should remain stable.");

        Point placement = CompanionPlacement.Choose(screen, size, [occupied], [], cursor, cursor);
        Rectangle bounds = new(placement, size);
        if (!screen.Contains(bounds) || bounds.IntersectsWith(occupied) || bounds.Contains(cursor))
            throw new InvalidOperationException("Placement must avoid other families and the cursor.");

        if (CompanionPlacement.Choose(screen, size, [screen], [], cursor) != CompanionPlacement.NoSpace ||
            CompanionPlacement.Choose(screen, new Size(1300, 200), [], [], cursor) != CompanionPlacement.NoSpace)
            throw new InvalidOperationException("Placement must report overflow when no slot fits.");
    }
}
