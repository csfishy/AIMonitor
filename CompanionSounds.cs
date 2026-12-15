using System.Runtime.InteropServices;

namespace CodexUsageTray;

internal enum CompanionCue
{
    Flight, Return, Guidance, Helper, Original, Desktop, Machine, Sweep, Write, Water, Bake, Carry,
    Completed, Hop, Sway, Shuffle
}

/// <summary>All families share one sound channel. Resolve simultaneous events once per animation tick.</summary>
internal sealed class CompanionSounds(Action<CompanionCue?>? output = null)
{
    private readonly Action<CompanionCue?> _output = output ?? CompanionAudio.Play;
    private CompanionCue? _pending;
    private long _busyUntil, _workDue;
    private int _priority;
    private bool _enabled;

    internal bool Enabled
    {
        get => _enabled;
        set
        {
            _enabled = value;
            if (!value) Stop();
        }
    }

    internal void Stop()
    {
        _pending = null;
        if (_priority != 0) _output(null);
        _priority = 0;
        _busyUntil = _workDue = 0;
    }

    private static int Priority(CompanionCue cue) => cue switch
    {
        CompanionCue.Completed => 5,
        CompanionCue.Flight or CompanionCue.Return or CompanionCue.Guidance => 4,
        CompanionCue.Helper => 3,
        CompanionCue.Hop or CompanionCue.Sway or CompanionCue.Shuffle => 2,
        _ => 1
    };

    internal void Request(CompanionCue cue)
    {
        if (_enabled && (_pending == null || Priority(cue) > Priority(_pending.Value)))
            _pending = cue;
    }

    internal bool CanWork(long now) => _enabled && now >= _workDue && _pending == null;

    internal void Work(long now, WorkFrame frame, bool claude = false)
    {
        if (!CanWork(now)) return;

        // Match the first stroke of each motion in DrawWork, even after a long pause.
        (CompanionCue cue, int period, int offset) = frame.Kind switch
        {
            // Poka writes with a pencil in the original pose. Moku uses a laptop.
            WorkKind.Original when claude => (CompanionCue.Write, 800, 0),
            WorkKind.Original => (CompanionCue.Original, 400, 200),
            WorkKind.Desktop => (CompanionCue.Desktop, 2100, 0),
            WorkKind.Machine => (CompanionCue.Machine, 1040, 0),
            WorkKind.Sweep => (CompanionCue.Sweep, 1300, 70),
            WorkKind.Write => (CompanionCue.Write, 2400, 0),
            WorkKind.Water => (CompanionCue.Water, 2900, 950),
            WorkKind.Bake => (CompanionCue.Bake, 1020, 0),
            _ => throw new ArgumentOutOfRangeException(nameof(frame))
        };
        if (frame.Elapsed % period - offset is >= 0 and < 125) Request(cue);
    }

    internal void Cooperate(long now, MeetingPose meeting)
    {
        if (!CanWork(now) || !meeting.LeftPartner || meeting.Progress is < .14 or > .22) return;
        switch (meeting.Kind)
        {
            case MeetingKind.CarryBox: Request(CompanionCue.Carry); break;
            case MeetingKind.OperateMachine: Request(CompanionCue.Machine); break;
            case MeetingKind.Clean: Request(CompanionCue.Sweep); break;
        }
    }

    internal void Flush(long now)
    {
        if (_pending is not CompanionCue cue) return;
        _pending = null;
        int priority = Priority(cue);
        // A result can be dismissed immediately. Let the return replace the fading
        // tail of the chime once its final note has sounded.
        bool chimeTail = cue == CompanionCue.Return && _priority == Priority(CompanionCue.Completed)
            && _busyUntil - now <= 620;
        if (now < _busyUntil && priority <= _priority && !chimeTail) return;

        _priority = priority;
        _busyUntil = now + (cue switch
        {
            CompanionCue.Completed => 1200,
            CompanionCue.Return => 780,
            CompanionCue.Guidance => 480,
            CompanionCue.Helper => 400,
            CompanionCue.Hop or CompanionCue.Sway or CompanionCue.Shuffle => 1550,
            _ => 950
        });
        // Long sessions and multiple helpers should not turn into a continuous loop.
        _workDue = Math.Max(_workDue, priority == 1 ? now + Random.Shared.Next(6500, 9501) : _busyUntil);
        _output(cue);
    }
}

/// <summary>Keep synthesis and Windows audio device startup off the animation thread.</summary>
internal static class CompanionAudio
{
    private const uint Async = 1, NoDefault = 2, Memory = 4;
    private static readonly Dictionary<CompanionCue, byte[]> Clips = [];
    private static int _request;

    internal static void Play(CompanionCue? cue)
    {
        int request = Interlocked.Increment(ref _request);
        _ = Task.Run(() =>
        {
            lock (Clips)
            {
                if (request != Volatile.Read(ref _request)) return;
                byte[]? wave = null;
                if (cue is CompanionCue sound && !Clips.TryGetValue(sound, out wave))
                {
                    byte[] data = CompanionFoley.Render(sound);
                    // SND_ASYNC keeps reading after the call. Root the fixed buffers for the process lifetime.
                    wave = GC.AllocateArray<byte>(data.Length, pinned: true);
                    data.CopyTo(wave, 0);
                    Clips.Add(sound, wave);
                }
                if (request != Volatile.Read(ref _request)) return;
                try
                {
                    // A null buffer stops playback. Missing audio devices return false without a default beep.
                    PlaySoundW(wave, 0, wave == null ? 0 : Async | Memory | NoDefault);
                }
                catch (Exception ex) when (ex is DllNotFoundException or EntryPointNotFoundException)
                {
                    // Some Windows installations omit multimedia services.
                }
            }
        });
    }

    [DllImport("winmm.dll", ExactSpelling = true)]
    private static extern bool PlaySoundW(byte[]? sound, nint module, uint flags);
}
