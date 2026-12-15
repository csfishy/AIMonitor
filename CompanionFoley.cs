namespace CodexUsageTray;

/// <summary>Short, deterministic sound effects. All timings below are in milliseconds.</summary>
internal static class CompanionFoley
{
    private const int Rate = 24000;
    private const int SamplesPerMs = Rate / 1000;

    internal static byte[] Render(CompanionCue cue)
    {
        int length = cue switch
        {
            CompanionCue.Return => 780,
            CompanionCue.Guidance => 480,
            CompanionCue.Helper => 380,
            CompanionCue.Completed => 1080,
            CompanionCue.Hop or CompanionCue.Sway or CompanionCue.Shuffle => 1550,
            CompanionCue.Original or CompanionCue.Desktop or CompanionCue.Write => 620,
            _ => 820
        };
        var samples = new float[length * SamplesPerMs];
        var random = new Random(207);
        switch (cue)
        {
            case CompanionCue.Flight:
                Brush(0, 520, 320, 1650, .086);
                Tone(0, 245, 290, .085, 620);
                Bell(110, 440, 660, .113);
                Bell(194, 475, 880, .124);
                Bell(277, 540, 1319, .085);
                Bell(405, 405, 1760, .038);
                break;
            case CompanionCue.Return:
                Brush(0, 615, 1590, 310, .067);
                Bell(0, 355, 1319, .062);
                Bell(95, 390, 988, .074);
                Bell(216, 410, 659, .086);
                Tone(314, 284, 553, .052, -282);
                Bell(554, 226, 494, .059);
                break;
            case CompanionCue.Guidance:
                Brush(0, 245, 680, 2380, .061);
                Bell(45, 270, 784, .079);
                Bell(168, 312, 1175, .096);
                break;
            case CompanionCue.Helper:
                Tone(0, 126, 510, .082, 660);
                Bell(43, 235, 1047, .092);
                Bell(111, 269, 1568, .064);
                break;
            case CompanionCue.Original: // Two soft laptop taps
                Key(0, 580, .085);
                Key(400, 673, .078);
                break;
            case CompanionCue.Desktop: // Deeper key switches in a typing burst
                Key(0, 348, .091);
                Key(92, 393, .074);
                Key(171, 285, .078);
                Key(321, 328, .094);
                Key(454, 263, .086);
                break;
            case CompanionCue.Machine:
                for (int i = 0; i < 2; i++)
                {
                    int stroke = i * 520;
                    Tone(stroke, 180, 215 + i * 40, .078, -110);
                    Tone(stroke, 106, 578, .044, -160);
                    Brush(stroke + 22, 220, 1510, 860, .068);
                    Key(stroke + 201, 808, .044);
                }
                break;
            case CompanionCue.Sweep:
                Brush(0, 510, 450, 2390, .065);
                Brush(74, 420, 2440, 600, .045);
                Brush(525, 295, 1650, 440, .046);
                break;
            case CompanionCue.Write:
                // Soft pencil scratches with spaces between the strokes.
                Brush(0, 130, 2050, 3460, .048);
                Brush(132, 105, 3090, 1880, .046);
                Brush(267, 155, 1820, 3350, .045);
                Brush(439, 75, 3340, 1840, .04);
                Brush(519, 98, 2130, 3450, .045);
                break;
            case CompanionCue.Water:
                Brush(0, 810, 1920, 1410, .036);
                for (int i = 0; i < 12; i++)
                    Tone(i * 57 + random.Next(37), 125, random.Next(560, 1440), .041, 415);
                break;
            case CompanionCue.Bake:
                Brush(0, 326, 750, 1630, .043);
                Bell(294, 310, 1047, .049);
                Tone(295, 184, 2425, .019);
                Brush(350, 389, 1350, 665, .042);
                Bell(555, 260, 1319, .041);
                Tone(556, 127, 2700, .019);
                break;
            case CompanionCue.Carry:
                for (int i = 0; i < 2; i++)
                {
                    int step = i * 400;
                    Brush(step, 98, 720, 300, .105);
                    Tone(step, 181, 285 + 39 * i, .093, -120);
                    Tone(step + 7, 114, 576 + 77 * i, .043);
                    Brush(step + 150, 249, 500, 870, .018);
                }
                break;
            case CompanionCue.Completed:
                Bell(0, 540, 523, .15);
                Bell(116, 552, 659, .14);
                Bell(232, 606, 784, .15);
                Bell(415, 665, 1047, .17);
                Bell(419, 630, 523, .081);
                Bell(560, 500, 1568, .035);
                break;
            case CompanionCue.Hop:
                Tone(132, 290, 355, .084, 630);
                Bell(404, 430, 880, .077);
                Tone(795, 270, 426, .094, 810);
                Bell(1030, 520, 1175, .079);
                break;
            case CompanionCue.Sway:
                Bell(145, 565, 784, .049);
                Bell(515, 605, 988, .075);
                Bell(885, 665, 880, .073);
                Bell(1240, 305, 1175, .04);
                break;
            case CompanionCue.Shuffle:
                Brush(0, 405, 350, 1920, .095);
                Tone(415, 212, 587, .095, -213);
                Brush(584, 428, 1940, 460, .095);
                Tone(1025, 235, 698, .088, -175);
                Bell(1160, 390, 1047, .045);
                break;
            default:
                throw new ArgumentOutOfRangeException(nameof(cue));
        }
        return Wave(samples);

        void Key(int at, double hz, double gain)
        {
            Tone(at, 87, hz, gain, -90);
            Brush(at, 19, 2250, 830, gain * 1.6);
            Tone(at + 3, 55, hz * 2.52, gain * .48);
            Brush(at + 49, 22, 1370, 3150, gain * .91);
        }

        void Bell(int at, int duration, double hz, double gain)
        {
            Tone(at, duration, hz, gain);
            Tone(at, duration / 2, hz * 2.006, gain * .29);
            Tone(at, duration / 3, hz * 4.18, gain * .078);
        }

        void Tone(int at, int duration, double hz, double gain, double slide = 0)
        {
            int count = duration * SamplesPerMs;
            int ramp = Math.Min(7 * SamplesPerMs, count / 30);
            double phase = 0;
            for (int i = 0; i < count; i++)
            {
                double t = (double)i / (count - 1);
                double edge = Math.Min(1, Math.Min(i, count - 1 - i) / (double)ramp);
                samples[at * SamplesPerMs + i] += (float)(gain * edge * Math.Exp(-5 * t) * Math.Sin(phase));
                phase += Math.Tau * (hz + slide * t) / Rate;
            }
        }

        // A moving band-pass filter shapes noise into air, paper, or the brush of a broom.
        void Brush(int at, int duration, double fromHz, double toHz, double gain)
        {
            int count = duration * SamplesPerMs;
            double low = 0, band = 0;
            for (int i = 0; i < count; i++)
            {
                double t = (double)i / (count - 1);
                double frequency = fromHz + (toHz - fromHz) * t;
                double f = 2 * Math.Sin(Math.PI * frequency / Rate);
                low += f * band;
                band += f * (random.NextDouble() * 2 - 1 - low - .75 * band);
                samples[at * SamplesPerMs + i] += (float)(gain * Math.Sin(Math.PI * t) * band);
            }
        }
    }

    private static byte[] Wave(float[] samples)
    {
        int bytes = samples.Length * sizeof(short);
        using var stream = new MemoryStream(44 + bytes);
        using var writer = new BinaryWriter(stream);
        writer.Write("RIFF"u8);
        writer.Write(36 + bytes);
        writer.Write("WAVEfmt "u8);
        writer.Write(16);
        writer.Write((short)1); // PCM
        writer.Write((short)1); // mono
        writer.Write(Rate);
        writer.Write(Rate * sizeof(short));
        writer.Write((short)sizeof(short));
        writer.Write((short)16);
        writer.Write("data"u8);
        writer.Write(bytes);
        foreach (float sample in samples)
            writer.Write((short)(Math.Clamp(sample, -1, 1) * short.MaxValue));
        return stream.GetBuffer();
    }
}
