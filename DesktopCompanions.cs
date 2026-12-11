using System.Collections.Concurrent;
using System.Runtime.InteropServices;

namespace CodexUsageTray;

/// <summary>Owns the live reader and all desktop windows for one enabled period.</summary>
internal sealed class DesktopCompanions : IDisposable
{
    private readonly NotifyIcon _icon;
    private readonly Func<UiLanguage> _language;
    private readonly Func<int> _idleLimit;
    private readonly CompanionMeetings _meetings = new();
    private readonly List<(string Id, Rectangle Bounds)> _ready = [];
    private readonly HashSet<string> _idle = [];
    private readonly ConcurrentQueue<AgentActivity> _incoming = new();
    private readonly AgentActivityMonitor _monitor;
    private readonly Dictionary<string, CompanionFamily> _families = [];
    private readonly Dictionary<bool, CompanionArt> _art = [];
    private readonly System.Windows.Forms.Timer _timer = new() { Interval = 100 };
    private long _layoutDue, _meetingDue, _nextReminder;
    private bool _suspended;
    private bool _disposed;

    internal DesktopCompanions(NotifyIcon icon, Func<UiLanguage> language, Func<int>? idleLimit = null)
    {
        _icon = icon;
        _language = language;
        _idleLimit = idleLimit ?? (() => PanelAppearance.DefaultIdleCompanions);
        _monitor = new AgentActivityMonitor(_incoming.Enqueue);
        _timer.Tick += Tick;
    }

    internal void Start(bool welcome)
    {
        _monitor.Start();
        _timer.Start();
        if (!welcome) return;

        // Only a manual switch-on plays the greeting. It never creates task history.
        Accept(new AgentActivity("welcome-moku", false, AgentPhase.Started), true);
        Accept(new AgentActivity("welcome-poka", true, AgentPhase.Started), true);
        Tick(this, EventArgs.Empty);
    }

    private void Accept(AgentActivity change, bool greeting = false)
    {
        _meetingDue = 0;
        string key = change.ParentId ?? change.Id;
        if (change.Phase == AgentPhase.Detached)
        {
            if (_families.Remove(key, out var lost)) lost.Dispose();
            return;
        }
        if (!_families.TryGetValue(key, out var family))
        {
            // A helper is drawn beside its main companion. If that family was already dismissed
            // or trimmed, a window of its own would stand apart and never see the main finish.
            if (change.Phase != AgentPhase.Started || change.ParentId != null) return;
            string? previous = FindPreviousTurn(_families, change);
            if (previous != null)
            {
                family = _families[previous];
                _families.Remove(previous);
            }
            else
            {
                if (!_art.TryGetValue(change.IsClaude, out var art))
                    _art[change.IsClaude] = art = new CompanionArt(change.IsClaude);
                family = new CompanionFamily(art, change.IsClaude, greeting, _language, () => CompanionPlacement.TrayOrigin(_icon));
                CompanionFamily created = family;
                family.Dragged = delta => Drag(created, delta);
                family.Dropped = () => Snap(created);
                if (!_suspended) Place(family, besideWorker: !greeting && Random.Shared.Next(4) == 0);
            }
            _families.Add(key, family);
        }
        bool wasIdle = family.IdleSince != null;
        family.Accept(change);
        if (!greeting && change.ParentId == null &&
            (change.Phase == AgentPhase.Started || (!wasIdle && family.IdleSince != null)))
        {
            TrimIdle(_families, _idleLimit());
            _layoutDue = 0;
        }
    }

    internal static string? FindPreviousTurn(Dictionary<string, CompanionFamily> families, AgentActivity change)
    {
        if (change.ConversationId is not { Length: > 0 } conversation) return null;
        return families.Where(pair => pair.Value.IdleSince.HasValue && pair.Value.IsClaude == change.IsClaude
                && pair.Value.ConversationId == conversation)
            .OrderByDescending(pair => pair.Value.IdleSince).Select(pair => pair.Key).FirstOrDefault();
    }

    // Only run on additions. Lowering the setting while reading a result leaves it onscreen.
    internal static void TrimIdle(Dictionary<string, CompanionFamily> families, int limit)
    {
        if (families.Count <= limit) return;
        var excess = families.Where(pair => pair.Value.IdleSince != null)
            .OrderByDescending(pair => pair.Value.IdleSince).Skip(limit).ToArray();
        foreach (var (key, family) in excess)
        {
            families.Remove(key);
            family.Dispose();
        }
    }

    private void Tick(object? sender, EventArgs args)
    {
        if (_disposed) return;
        while (_incoming.TryDequeue(out var change)) Accept(change);
        long now = Environment.TickCount64;
        bool checkPlacement = now >= _layoutDue;
        if (checkPlacement && _families.Count != 0)
        {
            _layoutDue = now + 800;
            // Windows reports exclusive Direct3D sessions and presentation mode separately.
            _suspended = SHQueryUserNotificationState(out int state) == 0 && state is 3 or 4;
        }
        if (now >= _meetingDue || checkPlacement)
        {
            _meetingDue = now + 120;
            _ready.Clear();
            _idle.Clear();
            if (!_suspended && _families.Count > 1)
            {
                foreach (var (id, family) in _families)
                {
                    if (!family.CanMeet(now)) continue;
                    _ready.Add((id, family.CurrentBounds));
                    if (family.IdleSince != null) _idle.Add(id);
                }
            }
            _meetings.Update(now, _ready, _idle);
        }
        int interval = 125;
        bool newBodyWindow = false;
        Point pointer = Cursor.Position;
        CompanionFamily? looking = _suspended ? null : CompanionUnderPointer(now, pointer);
        List<string>? finished = null;
        foreach (var (key, family) in _families)
        {
            if (family.Expired(now))
            {
                (finished ??= []).Add(key);
                continue;
            }
            if (_suspended)
            {
                if (!family.Bounds.IsEmpty) family.Defer();
                continue;
            }
            if (checkPlacement) Place(family);
            MeetingPose? meeting = _meetings.For(key, now);
            if (now >= _nextReminder && family.TryRemind(now, meeting))
                _nextReminder = now + 2200;
            bool visible = family.BodyVisible;
            family.TrackPointer(now, meeting == null && family == looking ? pointer : null);
            interval = Math.Min(interval, family.Tick(now, meeting));
            newBodyWindow |= !visible && family.BodyVisible;
        }
        if (finished != null)
        {
            foreach (string key in finished)
            {
                _families[key].Dispose();
                _families.Remove(key);
            }
            _layoutDue = 0;
        }
        if (!_suspended) ArrangeReports(now, newBodyWindow);
        if (_timer.Interval != interval) _timer.Interval = interval;
    }

    private CompanionFamily? CompanionUnderPointer(long now, Point pointer)
    {
        if (_families.Values.Any(family => family.Held || family.ReportBounds.Contains(pointer))
            || CompanionPlacement.PopupBounds?.Contains(pointer) == true)
            return null;
        CompanionFamily? closest = null;
        double best = 1;
        foreach (var (key, family) in _families)
        {
            if (!family.CanGaze(now) || _meetings.For(key, now).HasValue) continue;
            double distance = CompanionGaze.Distance(family.CurrentBounds, pointer);
            if (distance >= best) continue;
            closest = family;
            best = distance;
        }
        return closest;
    }

    private void ArrangeReports(long now, bool raise = false)
    {
        var reports = _families.Values.Where(family => family.WantsReport(now)).ToArray();
        if (reports.Length == 0) return;
        List<Rectangle> occupied = _families.Values
            .Where(family => !family.CurrentBounds.IsEmpty)
            .Select(family => CompanionLayout.BodyForReport(family.CurrentBounds)).ToList();
        if (CompanionPlacement.PopupBounds is Rectangle popup) occupied.Add(popup);
        foreach (var family in reports.OrderByDescending(family => family.Held)
            .ThenByDescending(family => !family.ReportBounds.IsEmpty))
        {
            Rectangle body = family.CurrentBounds;
            Screen screen = Screen.FromRectangle(body);
            Rectangle previous = family.ReportBounds;
            // Keep a shifted card stable until its owner moves or the space becomes occupied.
            Rectangle report = family.ReportAnchor == body && !previous.IsEmpty
                && screen.WorkingArea.Contains(previous) && !occupied.Any(previous.IntersectsWith)
                ? previous : CompanionLayout.FindReport(screen.WorkingArea, body, occupied);
            if (!report.IsEmpty)
            {
                Rectangle spacing = report;
                spacing.Inflate(Math.Max(1, report.Width / 40), Math.Max(1, report.Height / 20));
                occupied.Add(spacing);
            }
            family.ShowReport(report);
            if (raise) family.RaiseReport();
        }
    }

    private List<Rectangle> Occupied(CompanionFamily current)
    {
        List<Rectangle> result = [];
        foreach (var family in _families.Values)
        {
            if (family == current || family.Bounds.IsEmpty) continue;
            result.Add(family.Bounds);
            if (!family.ReportBounds.IsEmpty) result.Add(family.ReportBounds);
            if (family.Moving) result.Add(Rectangle.Union(family.CurrentBounds, family.Bounds));
        }
        return result;
    }

    private List<Rectangle> OccupiedBodies(CompanionFamily current)
    {
        List<Rectangle> result = [];
        foreach (var family in _families.Values)
        {
            if (family == current || family.Bounds.IsEmpty) continue;
            Rectangle core = CompanionLayout.BodyCore(family.CurrentBounds);
            if (family.Moving) core = Rectangle.Union(core, CompanionLayout.BodyCore(family.Bounds));
            result.Add(core);
        }
        return result;
    }

    private void Place(CompanionFamily family, bool besideWorker = false)
    {
        if (family.Moving || family.Held) return;
        Rectangle prior = family.Bounds;
        Screen screen = prior.IsEmpty ? Screen.FromPoint(Cursor.Position) : Screen.FromRectangle(prior);
        Size size = PhysicalSize(screen);
        bool valid = !prior.IsEmpty && screen.WorkingArea.Contains(prior) && prior.Size == size;
        if (valid && (_families.Values.Any(other => other != family && !other.Moving && !other.Held
                && CompanionLayout.AreTogether(prior, other.Bounds)) || !family.ShouldRelocate()))
            return;

        var occupied = Occupied(family);
        Point? prefer = valid ? prior.Location : null;
        Rectangle? neighbor = besideWorker ? FindNeighbor(family, screen, size, true) : null;
        Point destination = neighbor?.Location ?? CompanionPlacement.Find(screen.WorkingArea, size, occupied, prefer);
        if (destination == CompanionPlacement.NoSpace)
        {
            foreach (Screen other in Screen.AllScreens)
            {
                if (other.DeviceName == screen.DeviceName) continue;
                size = PhysicalSize(other);
                destination = CompanionPlacement.Find(other.WorkingArea, size, occupied);
                if (destination != CompanionPlacement.NoSpace) break;
            }
        }
        // Wait for space instead of painting over a running task or losing a result.
        if (destination == CompanionPlacement.NoSpace)
        {
            if (!valid) family.Defer();
            return;
        }
        Rectangle next = new(destination, size);
        if (next == prior) return;
        bool clearPath = valid && !occupied.Any(Rectangle.Union(prior, next).IntersectsWith);
        family.Place(next, walk: clearPath);
    }

    private void Snap(CompanionFamily family)
    {
        if (family.Bounds.IsEmpty || family.Moving) return;
        Screen screen = Screen.FromRectangle(family.Bounds);
        if (FindNeighbor(family, screen, family.Bounds.Size, false) is Rectangle next
            && next != family.Bounds)
            family.Place(next, walk: true);
    }

    private Rectangle? FindNeighbor(CompanionFamily family, Screen screen, Size size, bool spawning)
    {
        List<Rectangle> occupied = OccupiedBodies(family);
        long now = Environment.TickCount64;
        IEnumerable<CompanionFamily> candidates = _families.Values.Where(other =>
            other != family && !other.Bounds.IsEmpty && !other.Held && !other.Moving
            && Screen.FromRectangle(other.Bounds).DeviceName == screen.DeviceName
            && (!spawning || other.IdleSince == null && other.CanMeet(now)));
        if (spawning) candidates = candidates.OrderBy(_ => Random.Shared.Next());
        return CompanionPlacement.Adjacent(screen.WorkingArea, size, occupied,
            candidates.Select(other => other.Bounds), spawning ? null : family.Bounds, Clear, overlapBodies: true);

        bool Clear(Rectangle target)
        {
            if (spawning) return !CompanionPlacement.IsObstructed(target);
            Rectangle path = Rectangle.Union(family.Bounds, target);
            // A manual drop may already be over another app. Respect the chosen area and
            // keep the short snap clear of other companions and this app's popup.
            Rectangle bodyPath = Rectangle.Union(CompanionLayout.BodyCore(family.Bounds), CompanionLayout.BodyCore(target));
            return !CompanionPlacement.CoversPopup(path) && !occupied.Any(bodyPath.IntersectsWith);
        }
    }

    private void Drag(CompanionFamily family, Point delta)
    {
        _meetingDue = 0;
        Rectangle current = family.CurrentBounds;
        Screen screen = Screen.FromPoint(Cursor.Position);
        Size size = PhysicalSize(screen);
        Rectangle area = screen.WorkingArea;
        if (area.Width < size.Width || area.Height < size.Height) return;
        int x = Math.Clamp(current.Left + delta.X, area.Left, area.Right - size.Width);
        int y = Math.Clamp(current.Top + delta.Y, area.Top, area.Bottom - size.Height);
        Rectangle next = new(new Point(x, y), size);
        if (!OccupiedBodies(family).Any(CompanionLayout.BodyCore(next).IntersectsWith))
        {
            family.DragTo(next);
            ArrangeReports(Environment.TickCount64);
        }
    }

    private static Size PhysicalSize(Screen screen)
    {
        nint monitor = MonitorFromPoint(new Point(screen.Bounds.Left, screen.Bounds.Top), 2);
        double scale = GetDpiForMonitor(monitor, 0, out uint dpi, out _) == 0 ? dpi / 96d : 1;
        return new Size((int)Math.Round(CompanionFamily.Width * scale), (int)Math.Round(CompanionFamily.Height * scale));
    }

    public void Dispose()
    {
        if (_disposed) return;
        _disposed = true;
        _timer.Dispose();
        _monitor.Dispose();
        foreach (var family in _families.Values) family.Dispose();
        _families.Clear();
    }

    [DllImport("user32.dll")]
    private static extern nint MonitorFromPoint(Point point, uint flags);

    [DllImport("shell32.dll", ExactSpelling = true)]
    private static extern int SHQueryUserNotificationState(out int state);

    [DllImport("shcore.dll")]
    private static extern int GetDpiForMonitor(nint monitor, int type, out uint x, out uint y);
}
