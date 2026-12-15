using System.Windows.Media;

namespace CodexUsageTray;

/// <summary>One main turn, its helpers, and the result that stays until acknowledged.</summary>
internal sealed class CompanionFamily : IDisposable
{
    internal const int Width = 244, Height = 252;
    private const int Travel = 780, Arrival = 530, Goodbye = 590;
    private const double Center = Width / 2d, Ground = 248;
    private readonly CompanionArt _art;
    private readonly bool _greeting;
    private readonly Func<UiLanguage> _language;
    private readonly Func<Point> _tray;
    private readonly Dictionary<string, Helper> _helpers = [];
    private readonly Dictionary<string, long> _childTokens = [];
    private readonly long _started = Environment.TickCount64;
    private long _turnStarted;
    private readonly int _offset = Random.Shared.Next(3200);
    private readonly CompanionWork _work;
    private MeetingPose? _meeting;
    private static readonly CompletionKind[] Celebrations = Enum.GetValues<CompletionKind>();
    private CompletionKind? _celebration;
    private int _reminders;
    private long _reminderStarted;
    private long _idleDrawDue;
    private readonly HoverBlink _mainBlink = new();
    private HoverBlink? _hovered;
    private static readonly ReminderKind[] Reminders = Enum.GetValues<ReminderKind>();
    private int _firstReminder;
    private ReminderKind CurrentReminder => Reminders[(_firstReminder + _reminders - 1) % Reminders.Length];
    private bool _hasFlown, _completionPending, _guidancePending;
    private DrawingGroup? _report;
    private (AgentActivity, UiLanguage, int, double?) _reportKey;
    private double? _reportPointer;
    private long? _idleSince;
    private CompanionOverlay? _window;
    private CompanionOverlay? _reportWindow;
    private CompanionFlight? _flight;
    private AgentActivity _main;
    private bool _hasMain;
    private Rectangle _from;
    private long _arrival, _finished, _steer, _wave, _goodbye, _walking, _nextMove, _frame;
    private bool _wasObstructed;
    private bool _atRest;
    private bool _facesLeft;
    private UiLanguage _drawnLanguage;

    internal Rectangle Bounds { get; private set; }
    internal Rectangle CurrentBounds { get; private set; }
    internal Rectangle ReportBounds { get; private set; }
    internal Rectangle ReportAnchor { get; private set; }
    internal bool BodyVisible => _window?.IsVisible == true;
    internal bool WantsReport(long now) => _finished != 0 && _goodbye == 0
        && _window?.IsVisible == true && now - _arrival >= Arrival;
    internal bool Moving => _walking != 0 || _flight != null || _goodbye != 0;
    internal bool Held => _window?.Held == true || _reportWindow?.Held == true;
    internal long? IdleSince => _goodbye == 0 ? _idleSince : null;
    internal string? ConversationId => _main.ConversationId;
    internal bool IsClaude => _main.IsClaude;
    private long CelebrationStart => Math.Max(_finished, _arrival + Arrival);
    private bool Reminding(long now) => _reminders > 0 && now - _reminderStarted < 1550;
    private bool Dozing(long now) => now - _started > 45000 && (now - _started) % 45000 < 1350;

    internal bool CanMeet(long now) => !_greeting && _hasMain
        && (_finished == 0 || now - CelebrationStart >= 1600 && _helpers.Count == 0)
        && _main.Phase != AgentPhase.Waiting && _steer == 0 && (_wave == 0 || now - _wave >= 670)
        && _arrival != 0 && now - _arrival >= Arrival && !Bounds.IsEmpty && !Moving && !Held
        && !Reminding(now);
    internal Action<Point>? Dragged { get; set; }
    internal Action? Dropped { get; set; }

    internal CompanionFamily(CompanionArt art, bool claude, bool greeting, Func<UiLanguage> language, Func<Point> tray)
    {
        _art = art;
        _greeting = greeting;
        _language = language;
        _tray = tray;
        _work = new CompanionWork(_started);
        _turnStarted = _started;
        _main = new AgentActivity("", claude, AgentPhase.Started);
    }

    private static bool Terminal(AgentActivity activity) =>
        activity.Phase is AgentPhase.Completed or AgentPhase.Interrupted or AgentPhase.Failed or AgentPhase.ReplyEnded;

    internal void Accept(AgentActivity change) => Accept(change, Environment.TickCount64);

    internal void Accept(AgentActivity change, long now)
    {
        if (change.ParentId != null)
        {
            if (!change.IsClaude && change.Tokens is long tokens)
                _childTokens[change.Id] = tokens;
            if (!_helpers.TryGetValue(change.Id, out var helper))
            {
                if (change.Phase != AgentPhase.Started) return;
                _helpers.Add(change.Id, helper = new Helper(now));
            }
            helper.Accept(change, now);
        }
        else
        {
            if (change.Phase == AgentPhase.Started && (!_hasMain || change.Id != _main.Id))
            {
                if (_arrival != 0 && now >= _arrival && _steer != 0) EndFlight();
                _finished = _steer = _wave = _reminderStarted = 0;
                _turnStarted = now;
                _idleSince = null;
                _celebration = null;
                _completionPending = _guidancePending = false;
                _meeting = null;
                _reminders = 0;
                if (_hovered != _mainBlink) OnSpriteHovered(null);
                _helpers.Clear();
                _childTokens.Clear();
                _report = null;
                ShowReport(Rectangle.Empty);
            }
            _hasMain = true;
            _main = change;
            if (Terminal(change) && _finished == 0)
            {
                _idleSince ??= System.Diagnostics.Stopwatch.GetTimestamp();
                _finished = now;
                if (change.Phase is AgentPhase.Completed or AgentPhase.ReplyEnded)
                {
                    _celebration = Celebrations[Random.Shared.Next(Celebrations.Length)];
                    _completionPending = _window != null;
                }
                _firstReminder = Random.Shared.Next(Reminders.Length);
                foreach (var assistant in _helpers.Values) assistant.Return(now);
            }
            if (change.Phase == AgentPhase.Steered && _finished == 0)
            {
                _steer = Math.Max(now, _arrival + Arrival);
                _guidancePending = true;
            }
        }
        _atRest = false;
    }

    internal void Place(Rectangle next, bool walk)
    {
        long now = Environment.TickCount64;
        _nextMove = now + 3200;
        _wasObstructed = false;
        _atRest = false;
        bool first = Bounds.IsEmpty;
        Bounds = next;
        if (first)
        {
            SetCurrentBounds(next);
            _arrival = 0;
            _window = new CompanionOverlay(Width, Height, Draw)
            {
                SpriteHovered = OnSpriteHovered,
                SpriteAt = _art.SpriteAt,
                Clicked = Click,
                Dragged = delta => Dragged?.Invoke(delta),
                Dropped = () => Dropped?.Invoke()
            };
            Fly(returning: false, plane: false);
        }
        else if (walk)
        {
            _from = CurrentBounds;
            _walking = now;
        }
        else
        {
            SetCurrentBounds(next);
            _window!.Present(next);
        }
    }

    private void Fly(bool returning, bool plane)
    {
        Point start = _tray();
        Point end = new(Bounds.Left + Bounds.Width / 2, Bounds.Top + (int)(Bounds.Height * .74));
        _flight?.Dispose();
        _flight = new CompanionFlight(_art, returning ? end : start, returning ? start : end,
            Bounds.Width / (double)Width, plane);
    }

    internal bool ShouldRelocate()
    {
        if (_finished != 0 || _greeting || _steer != 0 || Environment.TickCount64 < _nextMove
            || Bounds.Contains(Cursor.Position)) return false;
        bool obstructed = CompanionPlacement.IsObstructed(Bounds);
        bool move = _wasObstructed && obstructed;
        _wasObstructed = obstructed;
        if (move) _nextMove = Environment.TickCount64 + 2400;
        return move;
    }

    internal void DragTo(Rectangle next)
    {
        _walking = 0;
        _atRest = false;
        _nextMove = Environment.TickCount64 + 10000;
        Bounds = next;
        SetCurrentBounds(next);
        _window!.Present(next);
    }

    private void SetCurrentBounds(Rectangle bounds)
    {
        CurrentBounds = bounds;
        _facesLeft = FacesLeft(bounds, Screen.FromRectangle(bounds).Bounds);
    }

    internal static bool FacesLeft(Rectangle companion, Rectangle screen) =>
        companion.Left + companion.Width / 2 >= screen.Left + screen.Width / 2;

    private void Click()
    {
        long now = Environment.TickCount64;
        if (_finished != 0 || _greeting) Dismiss(now);
        else _wave = now;
    }

    private void OnSpriteHovered(System.Windows.Rect? sprite)
    {
        HoverBlink? target = null;
        if (sprite is { } bounds && !Held && _goodbye == 0)
        {
            var center = new System.Windows.Point(bounds.X + bounds.Width / 2, bounds.Y + bounds.Height / 2);
            target = _mainBlink;
            foreach (var helper in _helpers.Values)
            {
                if (!helper.DrawnBounds.Contains(center) || bounds.Height > helper.DrawnBounds.Height * 1.2) continue;
                target = helper.Blink;
                break;
            }
        }
        if (HoverBlink.Switch(ref _hovered, target)) _window?.Redraw();
    }

    internal void Dismiss(long now)
    {
        if (_goodbye != 0) return;
        EndFlight();
        _steer = 0;
        _walking = 0;
        _goodbye = now;
        ShowReport(Rectangle.Empty);
        _atRest = false;
    }

    internal bool Expired(long now) => (_goodbye != 0 && now - _goodbye >= Goodbye + Travel)
        || (_greeting && now - _started > 6500);

    internal bool TryRemind(long now, MeetingPose? meeting, CompanionSounds sounds)
    {
        if (_celebration == null || Held || Moving || meeting.HasValue || Bounds.IsEmpty ||
            _reminders >= 2 || Reminding(now) || now - CelebrationStart < (_reminders == 0 ? 45000 : 120000))
            return false;
        _reminders++;
        _reminderStarted = now;
        _idleDrawDue = now;
        sounds.Request(CurrentReminder switch
        {
            ReminderKind.Hop => CompanionCue.Hop,
            ReminderKind.Sway => CompanionCue.Sway,
            ReminderKind.Shuffle => CompanionCue.Shuffle,
            _ => throw new InvalidOperationException()
        });
        return true;
    }

    internal int Tick(long now, MeetingPose? meeting, CompanionSounds sounds)
    {
        if (Bounds.IsEmpty) return 125;
        _frame = now;
        _meeting = meeting.HasValue && CanMeet(now) ? meeting : null;
        if (_arrival == 0)
        {
            // Asset decoding and cold WPF initialization must not shorten the first flight.
            _flight!.Show(0);
            // Restoring a hidden window is not a new arrival.
            if (!_hasFlown) sounds.Request(CompanionCue.Flight);
            _hasFlown = true;
            _arrival = Environment.TickCount64 + Travel;
            if (_steer != 0) _steer = _arrival + Arrival;
            return 16;
        }
        if (now < _arrival)
        {
            _flight!.Show(Math.Clamp(1 - (_arrival - now) / (double)Travel, 0, 1));
            return 16;
        }
        if (!_window!.IsVisible && _goodbye == 0)
        {
            EndFlight();
            _window.Present(CurrentBounds);
        }

        if ((_greeting && now - _arrival > 2400 || !_hasMain && _helpers.Count == 0) && !Held)
            Dismiss(now);
        if (_goodbye != 0 && now - _goodbye >= Goodbye)
        {
            if (_window.IsVisible) _window.Hide();
            if (_flight == null)
            {
                Fly(returning: true, plane: false);
                sounds.Request(CompanionCue.Return);
            }
            _flight!.Show(Math.Clamp((now - _goodbye - Goodbye) / (double)Travel, 0, 1));
            return 16;
        }

        if (_steer != 0 && now >= _steer)
        {
            if (now - _steer < 480)
            {
                if (_flight == null) Fly(returning: false, plane: true);
                if (_guidancePending && _finished == 0) sounds.Request(CompanionCue.Guidance);
                _flight!.Show((now - _steer) / 480d);
            }
            else
            {
                EndFlight();
                if (now - _steer > 1470) _steer = 0;
            }
            _guidancePending = false;
        }

        foreach (var (id, helper) in _helpers)
        {
            if (helper.Departed(now))
            {
                if (_hovered == helper.Blink) OnSpriteHovered(null);
                _helpers.Remove(id);
            }
            else if (_finished == 0)
            {
                if (helper.BeginIntro(now, _arrival)) sounds.Request(CompanionCue.Helper);
                if (helper.GuidancePending)
                {
                    if (helper.PoseAt(now, moving: false) == Pose.Paper) sounds.Request(CompanionCue.Guidance);
                    helper.GuidancePending = false;
                }
            }
        }

        if (_walking != 0)
        {
            double t = Math.Min(1, (now - _walking) / 900d);
            t = t * t * (3 - 2 * t);
            SetCurrentBounds(new Rectangle(
                _from.X + (int)Math.Round((Bounds.X - _from.X) * t),
                _from.Y + (int)Math.Round((Bounds.Y - _from.Y) * t), Bounds.Width, Bounds.Height));
            _window.Present(CurrentBounds);
            if (t == 1) _walking = 0;
        }

        if (_completionPending && now >= CelebrationStart)
        {
            // Even if a turn finished in flight, chime just once when its result appears.
            _completionPending = false;
            if (Successful && _goodbye == 0 && now - CelebrationStart < CompanionArt.CelebrationDuration)
                sounds.Request(CompanionCue.Completed);
        }
        if (sounds.CanWork(now) && _finished == 0 && CanMeet(now))
        {
            if (_meeting is MeetingPose pair)
                sounds.Cooperate(now, pair);
            else if (!Dozing(now))
                sounds.Work(now, _work.At(now), IsClaude);
            foreach (Helper helper in _helpers.Values)
            {
                if (!sounds.CanWork(now)) break;
                if (helper.PoseAt(now, moving: false) == null)
                    sounds.Work(now, helper.Work.At(now), IsClaude);
            }
        }

        bool celebrating = _celebration.HasValue && now - CelebrationStart < CompanionArt.CelebrationDuration;
        bool settled = !celebrating && _meeting == null && _finished != 0 && now - _finished > 1000 && now - _arrival > Arrival
            && _helpers.Count == 0 && !Moving && !Held && _steer == 0;
        bool idleFrame = settled && Successful && now >= _idleDrawDue;
        if (idleFrame) _idleDrawDue = now + (Reminding(now) ? 16 : 108);
        if (!_atRest || !settled || idleFrame)
            _window.Redraw();
        _atRest = settled;
        if (settled) return Reminding(now) ? 16 : 125;
        return celebrating || Moving || now - _arrival < Arrival ? 16 : 40;
    }

    private void EndFlight()
    {
        _flight?.Dispose();
        _flight = null;
    }

    internal void Defer()
    {
        OnSpriteHovered(null);
        _completionPending = false;
        EndFlight();
        _walking = 0;
        _window?.Close();
        _window = null;
        _reportWindow?.Close();
        _reportWindow = null;
        ReportBounds = Rectangle.Empty;
        ReportAnchor = Rectangle.Empty;
        Bounds = CurrentBounds = Rectangle.Empty;
    }

    private void Draw(DrawingContext dc)
    {
        long now = _frame;
        bool blink = _mainBlink.IsClosed;
        double time = (now + _offset) / 1000d;
        double entry = Math.Clamp((now - _arrival) / (double)Arrival, 0, 1);
        double exit = _goodbye == 0 ? 0 : Math.Clamp((now - _goodbye - 320) / 270d, 0, 1);
        double reveal = Math.Min(entry, 1 - exit);
        double hop = 0;
        Pose? pose;
        if (_goodbye != 0 || _greeting || (_wave != 0 && now - _wave < 670))
        {
            pose = Pose.Wave;
            hop = 4 * Math.Abs(Math.Sin(time * 6));
        }
        else if (_walking != 0 || Held)
        {
            pose = Pose.Carry;
            hop = 7 * Math.Abs(Math.Sin(time * 13));
        }
        else if (_finished != 0)
        {
            pose = _meeting != null ? null : _main.Phase switch
            {
                AgentPhase.Completed or AgentPhase.ReplyEnded => Pose.Success,
                _ => Pose.Worried
            };
            double t = Math.Min(1, (now - _finished) / 490d);
            hop = 38 * t * (1 - t);
        }
        else if (_steer != 0 && now - _steer >= 480)
        {
            pose = Pose.Paper;
            hop = 5 * Math.Abs(Math.Sin((now - _steer) / 135d));
        }
        else if (_main.Phase == AgentPhase.Waiting)
        {
            pose = Pose.Wave;
            _art.Question(dc);
        }
        else
        {
            pose = null;
        }

        if (reveal > 0)
        {
            double size = 128 * (1 - Math.Pow(1 - reveal, 3)) + Math.Sin(entry * Math.PI) * 5;
            long celebrationElapsed = now - CelebrationStart;
            if (pose is (Pose.Success or Pose.Wave) && _celebration is CompletionKind celebration
                && _goodbye == 0 && celebrationElapsed is >= 0 and < CompanionArt.CelebrationDuration)
                _art.DrawCelebration(dc, celebration, pose.Value, Center, Ground, size, _facesLeft,
                    celebrationElapsed / (double)CompanionArt.CelebrationDuration, blink);
            else if (pose == Pose.Success && Successful)
                _art.DrawIdle(dc, Center, Ground, size, _facesLeft, time,
                    Reminding(now) ? CurrentReminder : null,
                    (now - _reminderStarted) / 1550d, blink);
            else if (pose is Pose special)
                _art.Draw(dc, special, Center, Ground - hop, size, _facesLeft, blink);
            else if (_meeting is MeetingPose meeting)
                _art.DrawMeeting(dc, meeting, Center, Ground, size, belowCard: _finished != 0, blink: blink);
            else
            {
                _art.DrawWork(dc, _work.At(now), Center, Ground, size, _facesLeft, blink: blink);
                if (Dozing(now))
                    _art.Doze(dc, time);
            }
            DrawHelpers(dc, now, time, reveal);
        }
        if (reveal < 1)
        {
            dc.PushOpacity(1 - reveal);
            _art.Mist(dc, Center, 187, 36 + 44 * Math.Sin(reveal * Math.PI), time);
            dc.Pop();
        }
    }

    private bool Successful => _finished != 0 && _main.Phase is AgentPhase.Completed or AgentPhase.ReplyEnded;

    internal void ShowReport(Rectangle bounds)
    {
        if (bounds.IsEmpty)
        {
            if (_reportWindow?.IsVisible == true) _reportWindow.Hide();
            ReportBounds = Rectangle.Empty;
            return;
        }
        _reportWindow ??= new CompanionOverlay(Width, CompanionLayout.ReportHeight, DrawReport)
        {
            Clicked = Click,
            Dragged = delta => Dragged?.Invoke(delta),
            Dropped = () => Dropped?.Invoke()
        };
        bool changed = ReportBounds != bounds || !_reportWindow.IsVisible;
        double? anchor = bounds.Bottom <= CompanionLayout.BodyForReport(CurrentBounds).Top
            ? (CurrentBounds.Left + CurrentBounds.Width / 2d - bounds.Left) * Width / bounds.Width : null;
        bool pointerMoved = anchor != _reportPointer;
        _reportPointer = anchor;
        ReportBounds = bounds;
        ReportAnchor = CurrentBounds;
        if (changed) _reportWindow.Present(bounds, raise: true);
        else if (pointerMoved || _drawnLanguage != _language() || _reportKey.Item1 != ReportActivity())
            _reportWindow.Redraw();
    }

    internal void RaiseReport() => _reportWindow?.Raise();

    private AgentActivity ReportActivity() => _main with { Tokens = _main.Tokens + _childTokens.Values.Sum() };

    private void DrawReport(DrawingContext dc)
    {
        _drawnLanguage = _language();
        var result = ReportActivity();
        var key = (result, _drawnLanguage, ReportBounds.Width, _reportPointer);
        if (_report == null || _reportKey != key)
        {
            _report = new DrawingGroup();
            using (var drawing = _report.Open())
                _art.Report(drawing, result, new UiText(_drawnLanguage),
                    result.Duration ?? TimeSpan.FromMilliseconds(_finished - _turnStarted),
                    ReportBounds.Width / (double)Width, _reportPointer);
            _report.Freeze();
            _reportKey = key;
        }
        dc.DrawDrawing(_report);
    }

    private void DrawHelpers(DrawingContext dc, long now, double time, double reveal)
    {
        int rows = (_helpers.Count + 1) / 2;
        if (rows == 0) return;
        double size = Math.Min(57, 128d / rows);
        int index = 0;
        foreach (Helper helper in _helpers.Values)
        {
            int side = index % 2 == 0 ? 1 : -1;
            double ground = Ground - size * (index / 2);
            double x = Center + side * (63 + size / 2);
            double beat = time * 8 + index * 1.7;
            double intro = Math.Clamp((now - Math.Max(helper.Started, _arrival)) / 380d, 0, 1);
            double leave = helper.Leaving(now);
            double scale = Math.Min(reveal, intro) * (1 - leave);
            x += (Center - x) * leave;
            double bottom = ground - Math.Abs(Math.Sin(beat)) * 3;
            double height = size * scale;
            helper.DrawnBounds = new(x - height / 2, bottom - height, height, height);
            bool blink = helper.Blink.IsClosed;
            if (helper.PoseAt(now, _walking != 0 || Held) is Pose pose)
                _art.Draw(dc, pose, x, bottom, height, _facesLeft, blink);
            else
                _art.DrawWork(dc, helper.Work.At(now), x, bottom, height, _facesLeft, miniature: true, blink: blink);
            if (intro < 1 || leave > 0) _art.Sparks(dc, x, ground - size / 2, size / 2, time);
            index++;
        }
    }

    private sealed class Helper(long started)
    {
        internal HoverBlink Blink { get; } = new();
        internal System.Windows.Rect DrawnBounds { get; set; } = System.Windows.Rect.Empty;
        private long _returnAt, _paperUntil;
        private bool _introduced;
        internal bool GuidancePending { get; set; }
        private AgentPhase _phase;
        internal CompanionWork Work { get; } = new(started);
        internal long Started => started;

        internal bool BeginIntro(long now, long arrival)
        {
            // Helpers can spawn during the main flight. Pop as they become visible in the mist.
            if (_introduced || now < Math.Max(started + 40, arrival + 200)) return false;
            _introduced = true;
            return now - Math.Max(started, arrival) < 380 && Leaving(now) == 0;
        }

        internal void Accept(AgentActivity activity, long now)
        {
            _phase = activity.Phase;
            if (Terminal(activity)) Return(now);
            if (_phase == AgentPhase.Steered)
            {
                _paperUntil = now + 1000;
                GuidancePending = true;
            }
        }

        internal void Return(long now)
        {
            if (_returnAt == 0) _returnAt = Math.Max(started + 600, now);
        }

        internal bool Departed(long now) => _returnAt != 0 && now - _returnAt > 1050;
        internal double Leaving(long now) => _returnAt == 0 ? 0 : Math.Clamp((now - _returnAt - 550) / 500d, 0, 1);

        internal Pose? PoseAt(long now, bool moving)
        {
            if (_returnAt != 0) return _phase is AgentPhase.Failed or AgentPhase.Interrupted ? Pose.Worried : Pose.Success;
            if (_phase == AgentPhase.Waiting) return Pose.Wave;
            if (now < _paperUntil) return Pose.Paper;
            return moving || now - started < 900 ? Pose.Helper : null;
        }
    }

    public void Dispose() => Defer();
}
