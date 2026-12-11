namespace CodexUsageTray;

internal enum MeetingKind { Wave, Hearts, HighFive, PaperPlane, CarryBox, OperateMachine, Clean }
internal readonly record struct MeetingPose(MeetingKind Kind, bool LeftPartner, double Progress,
    double? SeamOffset = null, double GroundOffset = 0);

/// <summary>Matches nearby companions on the UI thread, using one clock for both actors.</summary>
internal sealed class CompanionMeetings(Random? random = null)
{
    private const int Duration = 2400;
    private const double Reach = 352;
    private readonly Random _random = random ?? Random.Shared;
    private readonly Dictionary<string, Actor> _actors = [];
    private readonly List<(double Distance, Actor A, Actor B)> _nearby = [];

    internal void Update(long now, IReadOnlyList<(string Id, Rectangle Bounds)> ready, IReadOnlySet<string>? idle = null)
    {
        // A missing actor is being dragged, has finished, or otherwise needs its own pose.
        foreach (var actor in _actors.Values) actor.Bounds = Rectangle.Empty;
        foreach (var (id, bounds) in ready)
        {
            if (bounds.Width <= 0 || bounds.Height <= 0) continue;
            if (!_actors.TryGetValue(id, out var actor)) _actors.Add(id, actor = new Actor());
            actor.Bounds = bounds;
            actor.Idle = idle?.Contains(id) == true;
        }
        foreach (var (id, actor) in _actors)
        {
            if (actor.Bounds.IsEmpty) _actors.Remove(id);
            else if (actor.Partner is { } other && (other.Bounds.IsEmpty || now - actor.Start >= Duration
                || DistanceSquared(actor, other) > Reach * Reach))
                actor.Partner = null;
            else if (actor.Partner is { } partner && actor.Kind is MeetingKind kind
                && IsCooperation(kind) && !SideBySide(actor, partner))
                actor.Partner = null;
        }

        // Give a waiting third neighbor a turn before repeating the nearest pair.
        _nearby.Clear();
        for (int i = 0; i < ready.Count; i++)
        {
            if (!_actors.TryGetValue(ready[i].Id, out var a) || a.Next > now) continue;
            for (int j = i + 1; j < ready.Count; j++)
            {
                if (!_actors.TryGetValue(ready[j].Id, out var b) || b.Next > now || a == b) continue;
                double distance = DistanceSquared(a, b);
                if (distance <= Reach * Reach) _nearby.Add((distance, a, b));
            }
        }
        _nearby.Sort(static (x, y) =>
        {
            int order = Math.Min(x.A.Next, x.B.Next).CompareTo(Math.Min(y.A.Next, y.B.Next));
            return order != 0 ? order : x.Distance.CompareTo(y.Distance);
        });
        foreach (var (_, a, b) in _nearby)
        {
            if (a.Next > now || b.Next > now) continue;
            bool left = a.X < b.X || (a.X == b.X && a.Y < b.Y);
            MeetingKind kind = Pick(a, b);
            long next = now + Duration + _random.Next(8500, 15501);
            a.Begin(b, kind, left, now, next);
            b.Begin(a, kind, !left, now, next);
        }
    }

    internal MeetingPose? For(string id, long now)
    {
        if (!_actors.TryGetValue(id, out var actor) || actor.Partner == null
            || now < actor.Start || now - actor.Start >= Duration) return null;
        MeetingKind kind = actor.Kind!.Value;
        double progress = (now - actor.Start) / (double)Duration;
        if (!IsCooperation(kind)) return new MeetingPose(kind, actor.Left, progress);
        return new MeetingPose(kind, actor.Left, progress,
            (actor.Partner.X - actor.X) / 2 * CompanionFamily.Width / actor.Bounds.Width,
            (actor.Partner.Bounds.Bottom - actor.Bounds.Bottom) / 2d * CompanionFamily.Height / actor.Bounds.Height);
    }

    private MeetingKind Pick(Actor a, Actor b)
    {
        // Sideways handoffs only read well at a similar height. Stacked pairs can still greet.
        bool level = !a.Idle && !b.Idle && Math.Abs(a.Y - b.Y) < 80 * Scale(a, b);
        ReadOnlySpan<MeetingKind> kinds = [MeetingKind.Wave, MeetingKind.Hearts, MeetingKind.HighFive, MeetingKind.PaperPlane,
            MeetingKind.CarryBox, MeetingKind.OperateMachine, MeetingKind.Clean];
        Span<MeetingKind> options = stackalloc MeetingKind[7];
        int count = 0;
        bool partners = SideBySide(a, b);
        foreach (var kind in partners ? kinds : level ? kinds[..4] : kinds[..2])
        {
            if (kind != a.Kind && kind != b.Kind) options[count++] = kind;
        }
        // Two new partners may have just used different greetings with other neighbors.
        return count == 0 ? kinds[_random.Next(2)] : options[_random.Next(count)];
    }

    internal static bool IsCooperation(MeetingKind kind) =>
        kind is MeetingKind.CarryBox or MeetingKind.OperateMachine or MeetingKind.Clean;

    private static bool SideBySide(Actor a, Actor b)
    {
        double scale = Scale(a, b);
        double spacing = Math.Abs(a.X - b.X);
        return !a.Idle && !b.Idle && a.Bounds.Size == b.Bounds.Size
            && spacing >= CompanionLayout.BodyCoreWidth * scale && spacing <= (CompanionFamily.Width + 12) * scale
            && Math.Abs(a.Bounds.Bottom - b.Bounds.Bottom) <= 10 * scale;
    }

    private static double Scale(Actor a, Actor b) =>
        (a.Bounds.Width + b.Bounds.Width) / (2d * CompanionFamily.Width);

    private static double DistanceSquared(Actor a, Actor b)
    {
        double dx = a.X - b.X, dy = a.Y - b.Y, scale = Scale(a, b);
        return (dx * dx + dy * dy) / (scale * scale);
    }

    private sealed class Actor
    {
        internal Rectangle Bounds;
        internal Actor? Partner;
        internal MeetingKind? Kind;
        internal bool Left, Idle;
        internal long Start, Next;
        internal double X => Bounds.Left + Bounds.Width / 2d;
        // The upper portion of a family window is reserved for its completion card.
        internal double Y => Bounds.Top + Bounds.Height * (184d / CompanionFamily.Height);

        internal void Begin(Actor partner, MeetingKind kind, bool left, long start, long next)
        {
            Partner = partner;
            Kind = kind;
            Left = left;
            Start = start;
            // A result gets one greeting when it lands or is moved. Leave it still for reading.
            Next = Idle ? long.MaxValue : next;
        }
    }
}
