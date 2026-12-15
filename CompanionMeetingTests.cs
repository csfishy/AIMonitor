namespace CodexUsageTray;

internal static class CompanionMeetingTests
{
    internal static void Run()
    {
        CompanionMeetings meetings = new(new Random(41));
        Rectangle left = new(-1000, 0, 244, 252), right = new(-750, 0, 244, 252);
        Rectangle far = new(-320, 0, 244, 252);
        meetings.Update(0, [("a", left), ("b", far)]);
        Check(meetings.For("a", 0) == null, "Distant companions started a meeting.");

        // The nearest two share a timeline even when the participant order changes.
        Rectangle third = new(-460, 0, 244, 252);
        meetings.Update(100, [("c", third), ("b", right), ("a", left)]);
        meetings.Update(500, [("a", left), ("b", right), ("c", third)]);
        Check(meetings.For("a", 1300) is { LeftPartner: true, Progress: .5 } a
            && meetings.For("b", 1300) is { LeftPartner: false, Progress: .5 } b
            && a.Kind == b.Kind && meetings.For("c", 1300) == null,
            "A companion was paired twice, reversed sides or lost synchronization.");
        Check(meetings.For("a", 2500) == null, "The last meeting frame did not expire.");
        meetings.Update(4000, [("a", left), ("b", right), ("c", third)]);
        Check(meetings.For("b", 4000) == null, "The cooldown was skipped.");
        meetings.Update(20000, [("a", left), ("b", right), ("c", third)]);
        Check(meetings.For("c", 20000) != null && meetings.For("a", 20000) == null,
            "A third nearby companion never got a turn.");
        meetings.Update(20120, [("b", right)]);
        Check(meetings.For("b", 20120) == null && meetings.For("c", 20120) == null,
            "A missing companion left its partner performing alone.");

        meetings.Update(20240, []);
        Rectangle scaled = new(-2000, -900, 488, 504);
        Rectangle below = new(-2000, -380, 488, 504);
        meetings.Update(20360, [("a", scaled), ("b", below)]);
        Check(meetings.For("a", 20360) is { Kind: MeetingKind.Wave or MeetingKind.Hearts }
            && meetings.For("b", 20360) != null, "Stacked high-DPI companions missed their greeting.");
        meetings.Update(20480, [("a", scaled), ("b", far)]);
        Check(meetings.For("a", 20480) == null && meetings.For("b", 20480) == null,
            "Separated companions continued their greeting.");

        HashSet<MeetingKind> seen = [];
        MeetingKind? previous = null;
        for (long now = 40000; now <= 1000000; now += 20000)
        {
            meetings.Update(now, [("a", left), ("b", right)]);
            var kind = meetings.For("a", now)?.Kind;
            Check(kind != null && kind != previous, "An eligible pair missed or repeated its last meeting.");
            seen.Add(kind!.Value);
            previous = kind;
        }
        Check(seen.Count == Enum.GetValues<MeetingKind>().Length, "Some meeting animations were unreachable.");

        var idle = new HashSet<string> { "a" };
        meetings.Update(1020000, [], idle);
        meetings.Update(1020120, [("a", left), ("b", right)], idle);
        Check(meetings.For("a", 1020120) is { Kind: MeetingKind.Hearts or MeetingKind.Wave },
            "An idle result should only play greetings that fit below the card.");
        meetings.Update(1050000, [("a", left), ("b", right)], idle);
        Check(meetings.For("a", 1050000) == null, "Idle companions kept animating while reading results.");
        for (int seed = 0; seed < 50; seed++)
        {
            CompanionMeetings pair = new(new Random(seed));
            pair.Update(100, [("a", left), ("b", right)]);
            if (pair.For("a", 100) is not MeetingPose pose || !CompanionMeetings.IsCooperation(pose.Kind)) continue;
            pair.Update(150, [("a", left), ("b", new Rectangle(-710, 0, 244, 252))]);
            Check(pair.For("a", 150) == null && pair.For("b", 150) == null,
                "Companions kept working together after being moved apart.");
            break;
        }
    }

    private static void Check(bool success, string message)
    {
        if (!success) throw new InvalidOperationException(message);
    }
}
