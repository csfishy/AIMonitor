namespace CodexUsageTray;

internal static class CompanionSoundTests
{
    internal static void Run()
    {
        // Record the scheduler's output without using an audio device.
        List<CompanionCue?> heard = [];
        CompanionSounds sounds = new(heard.Add);
        sounds.Request(CompanionCue.Flight);
        sounds.Flush(0);
        sounds.Request(CompanionCue.Return);
        sounds.Flush(1500);
        Check(heard.Count == 0, "A flight played while muted.");

        sounds.Enabled = true;
        sounds.Request(CompanionCue.Flight);
        sounds.Request(CompanionCue.Flight);
        sounds.Flush(1);
        sounds.Request(CompanionCue.Flight);
        sounds.Flush(50);
        sounds.Work(80, new(WorkKind.Desktop, 0));
        sounds.Flush(80);
        Check(heard.SequenceEqual([CompanionCue.Flight]), "Simultaneous flights restarted the cue.");

        sounds.Request(CompanionCue.Helper);
        sounds.Request(CompanionCue.Helper);
        sounds.Flush(980);
        Check(heard.SequenceEqual([CompanionCue.Flight, CompanionCue.Helper]),
            "The main flight masked a helper's pop or simultaneous helpers played twice.");
        sounds.Work(2100, new(WorkKind.Desktop, 2100));
        sounds.Flush(2100);
        sounds.Work(4200, new(WorkKind.Desktop, 4200));
        sounds.Flush(4200);
        Check(heard.SequenceEqual([CompanionCue.Flight, CompanionCue.Helper, CompanionCue.Desktop]), "Work audio repeated too fast.");
        sounds.Request(CompanionCue.Hop);
        sounds.Request(CompanionCue.Completed);
        sounds.Request(CompanionCue.Flight);
        sounds.Flush(4300);
        sounds.Request(CompanionCue.Sway);
        sounds.Flush(4400);
        Check(heard.Count == 4 && heard[^1] == CompanionCue.Completed, "A completion chime was interrupted.");
        sounds.Request(CompanionCue.Shuffle);
        sounds.Enabled = false;
        sounds.Enabled = true;
        sounds.Flush(10000);
        Check(heard.Count == 5 && heard[^1] == null, "Disabling sounds left a playing or pending cue.");

        foreach (WorkKind job in Enum.GetValues<WorkKind>())
        {
            heard.Clear();
            for (int ms = 0; ms <= 3000; ms += 40)
            {
                sounds.Work(ms, new(job, ms));
                sounds.Flush(ms);
            }
            Check(heard.Count == 1 && heard[0].ToString() == job.ToString(), $"Wrong sound for {job}.");
            sounds.Stop();
        }
        heard.Clear();
        sounds.Work(0, new(WorkKind.Original, 0), claude: true);
        sounds.Flush(0);
        Check(heard.SequenceEqual([CompanionCue.Write]), "Poka used a keyboard sound for its pencil.");
        sounds.Stop();
        foreach (var (kind, cue) in new[] { (MeetingKind.CarryBox, CompanionCue.Carry),
            (MeetingKind.Clean, CompanionCue.Sweep), (MeetingKind.OperateMachine, CompanionCue.Machine) })
        {
            heard.Clear();
            sounds.Cooperate(400, new(kind, false, .17));
            sounds.Flush(400);
            Check(heard.Count == 0, "Both partners played the shared effect.");
            sounds.Cooperate(410, new(kind, true, .17));
            sounds.Flush(410);
            Check(heard.SequenceEqual([cue]), $"Wrong cooperation sound for {kind}.");
            sounds.Stop();
        }

        foreach (CompanionCue cue in Enum.GetValues<CompanionCue>())
        {
            byte[] wave = CompanionFoley.Render(cue);
            Check(wave.AsSpan(0, 4).SequenceEqual("RIFF"u8) && wave.AsSpan(8, 8).SequenceEqual("WAVEfmt "u8)
                && BitConverter.ToInt32(wave, 24) == 24000 && BitConverter.ToInt16(wave, 34) == 16
                && BitConverter.ToInt32(wave, 40) == wave.Length - 44, $"Invalid WAV for {cue}.");
            var pcm = System.Runtime.InteropServices.MemoryMarshal.Cast<byte, short>(wave.AsSpan(44));
            int peak = 0;
            foreach (short value in pcm) peak = Math.Max(peak, Math.Abs((int)value));
            Check(peak is > 500 and < 24000 && pcm[0] == 0 && pcm[^1] == 0,
                $"Silent, clipped or abrupt audio for {cue}.");
        }
    }

    internal static void CheckFamily(CompanionArt art)
    {
        List<CompanionCue?> heard = [];
        CompanionSounds sounds = new(heard.Add) { Enabled = true };
        // Use actual window and animation transitions offscreen, with a silent recording sink.
        Point origin = new(SystemInformation.VirtualScreen.Left - 600, SystemInformation.VirtualScreen.Top);
        using var family = new CompanionFamily(art, false, false, () => UiLanguage.English, () => origin);
        family.Place(new Rectangle(origin, new Size(CompanionFamily.Width, CompanionFamily.Height)), walk: false);
        family.Accept(new("first", false, AgentPhase.Started));
        family.Accept(new("child", false, AgentPhase.Started, "first"));
        Tick(Environment.TickCount64);
        long start = Environment.TickCount64;
        Tick(start + 1000);
        Tick(start + 1050);
        Check(heard.SequenceEqual([CompanionCue.Flight, CompanionCue.Helper]),
            "An early helper did not pop once during the reveal.");
        family.Accept(new("first", false, AgentPhase.Completed), start + 1080);
        Tick(start + 1400);
        family.Accept(new("first", false, AgentPhase.Completed), start + 1700);
        Tick(start + 3500);
        Check(heard.Count == 3 && heard[^1] == CompanionCue.Completed, "Fast completion was lost or replayed.");
        Check(!family.TryRemind(start + 45000, null, sounds) && family.TryRemind(start + 47000, null, sounds),
            "First reminder was not synchronized with the celebration.");
        Tick(start + 47000);
        Check(family.TryRemind(start + 122000, null, sounds), "Missing second reminder.");
        Tick(start + 122000);
        Check(heard.Count == 5 && heard[3] != heard[4]
            && heard.Skip(3).All(c => c is CompanionCue.Hop or CompanionCue.Sway or CompanionCue.Shuffle),
            "The two different idle actions did not have distinct sounds.");

        family.Accept(new("next", false, AgentPhase.Started), start + 129000);
        family.Accept(new("next", false, AgentPhase.Waiting), start + 129050);
        Tick(start + 130000);
        family.Accept(new("next", false, AgentPhase.Interrupted), start + 130250);
        Tick(start + 131000);
        Check(heard.Count == 5, "A paused or interrupted turn played a success sound.");
        family.Accept(new("chat", false, AgentPhase.Started), start + 132000);
        family.Accept(new("chat", false, AgentPhase.ReplyEnded), start + 133000);
        Tick(start + 133100);
        Check(heard.Count == 6 && heard[^1] == CompanionCue.Completed,
            "A continued conversation missed its completion chime.");

        family.Dismiss(start + 133110);
        Tick(start + 133680);
        Check(heard.Count == 6, "Return sound played before the goodbye wave ended.");
        Tick(start + 133710);
        Tick(start + 133850);
        Tick(start + 134420);
        Check(heard.Count == 7 && heard[^1] == CompanionCue.Return,
            "Quick dismissal missed the return sound or replayed it during flight.");

        using var working = new CompanionFamily(art, false, false, () => UiLanguage.English, () => origin);
        working.Place(new Rectangle(origin, new Size(CompanionFamily.Width, CompanionFamily.Height)), walk: false);
        working.Accept(new("job", false, AgentPhase.Started));
        sounds.Stop();
        heard.Clear();
        working.Tick(Environment.TickCount64, null, sounds);
        long launch = Environment.TickCount64;
        sounds.Flush(launch);
        working.Accept(new("job", false, AgentPhase.Steered), launch + 100);
        Step(1000);
        Check(heard.SequenceEqual([CompanionCue.Flight]), "Guidance sounded before the paper plane.");
        Step(1350);
        Step(1550);
        Step(2000);
        Check(heard.SequenceEqual([CompanionCue.Flight, CompanionCue.Guidance]), "Paper plane should sound once.");
        working.Accept(new("helper", false, AgentPhase.Started, "job"), launch + 2100);
        Step(2200);
        working.Accept(new("helper", false, AgentPhase.Steered, "job"), launch + 2700);
        Step(2710);
        Step(2750);
        Check(heard.Count == 4 && heard[^1] == CompanionCue.Guidance, "Helper guidance did not sound once.");
        sounds.Enabled = false;
        working.Accept(new("job", false, AgentPhase.Steered), launch + 3500);
        Step(3550);
        sounds.Enabled = true;
        Step(3600);
        Check(heard.Count == 5 && heard[^1] == null, "Muted guidance replayed after enabling sounds.");

        void Step(int ms)
        {
            working.Tick(launch + ms, null, sounds);
            sounds.Flush(launch + ms);
        }

        void Tick(long now)
        {
            family.Tick(now, null, sounds);
            sounds.Flush(now);
        }
    }

    private static void Check(bool success, string message)
    {
        if (!success) throw new InvalidOperationException(message);
    }
}
