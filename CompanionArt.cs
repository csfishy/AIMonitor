using System.Globalization;
using System.Text.RegularExpressions;
using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using Brush = System.Windows.Media.Brush;
using Brushes = System.Windows.Media.Brushes;
using Color = System.Windows.Media.Color;
using Pen = System.Windows.Media.Pen;
using Point = System.Windows.Point;

namespace CodexUsageTray;

internal enum Pose { Work, Tap, Blink, Helper, Carry, Paper, Success, Worried, Wave }

/// <summary>Shared, immutable resources for all the instances of a species.</summary>
internal sealed partial class CompanionArt
{
    private readonly BitmapSource[] _frames;
    private readonly CroppedBitmap _check;
    private readonly Int32Rect _checkBounds;
    private readonly Brush _mist;
    private readonly Brush _accent;
    private readonly Brush? _glowFade;
    private static readonly Geometry Star = Geometry.Parse("M0,-1 Q.1,-.1 1,0 Q.1,.1 0,1 Q-.1,.1 -1,0 Q-.1,-.1 0,-1 Z");
    private static readonly Geometry Paper = Geometry.Parse("M-18,-7 L17,-4 -7,10 -9,3 Z");
    private static readonly Geometry Fold = Geometry.Parse("M-9,3 L17,-4 -6,6 -7,10 Z");
    private static readonly Typeface Bold = new(new System.Windows.Media.FontFamily("Segoe UI, Microsoft JhengHei UI"),
        FontStyles.Normal, FontWeights.SemiBold, FontStretches.Normal);
    private static readonly Typeface Regular = new("Segoe UI, Microsoft JhengHei UI");

    internal CompanionArt(bool claude)
    {
        string name = claude ? "Poka" : "Moku";
        // Transparent gutters in the two hand-aligned 1254px atlases vary slightly by row.
        int[] x = claude ? [0, 404, 814, 1254] : [0, 411, 833, 1254];
        _frames = LoadFrames(name, x, [0, 410, 818, 1254]);
        _checkBounds = claude ? new(218, 280, 72, 61) : new(210, 273, 73, 62);
        _check = new CroppedBitmap(_frames[(int)Pose.Success], _checkBounds);
        _check.Freeze();
        _workFrames = LoadFrames(name + "Work", [0, 418, 836, 1254], [0, 418, 836, 1254]);
        _hobbyFrames = LoadFrames(name + "Hobbies", [0, 418, 836, 1254], [0, 418, 836, 1254]);
        _claude = claude;

        Color tint = claude ? Color.FromRgb(255, 164, 100) : Color.FromRgb(92, 226, 198);
        _accent = Solid(tint);
        var mist = new RadialGradientBrush();
        mist.GradientStops.Add(new GradientStop(Color.FromArgb(225, 255, 249, 234), 0));
        mist.GradientStops.Add(new GradientStop(Color.FromArgb(120, tint.R, tint.G, tint.B), .45));
        mist.GradientStops.Add(new GradientStop(Color.FromArgb(0, tint.R, tint.G, tint.B), 1));
        mist.Freeze();
        _mist = mist;
        if (claude)
        {
            // Feather the glow where a flame reaches the top edge of its sprite cell.
            var fade = new LinearGradientBrush(Colors.Transparent, Colors.White, new Point(0, 0), new Point(0, .04));
            fade.Freeze();
            _glowFade = fade;
        }
    }

    private static BitmapSource[] LoadFrames(string name, int[] x, int[] y)
    {
        var assembly = typeof(CompanionArt).Assembly;
        string resource = assembly.GetManifestResourceNames().Single(path => path.EndsWith($".{name}.png", StringComparison.Ordinal));
        using Stream input = assembly.GetManifestResourceStream(resource)!;
        BitmapSource atlas = BitmapFrame.Create(input, BitmapCreateOptions.PreservePixelFormat, BitmapCacheOption.OnLoad);
        atlas.Freeze();
        var frames = new BitmapSource[9];
        for (int i = 0; i < frames.Length; i++)
        {
            int col = i % 3, row = i / 3;
            var tile = new CroppedBitmap(atlas, new Int32Rect(x[col], y[row],
                x[col + 1] - x[col], y[row + 1] - y[row]));
            tile.Freeze();
            frames[i] = tile;
        }
        return frames;
    }

    private static SolidColorBrush Solid(Color color)
    {
        SolidColorBrush brush = new(color);
        brush.Freeze();
        return brush;
    }

    internal void Draw(DrawingContext dc, Pose pose, double center, double ground, double size, bool left = false,
        bool blink = false, Vector? gaze = null, double gazeStrength = 0)
    {
        if (left) dc.PushTransform(new ScaleTransform(-1, 1, center, 0));
        BitmapSource sprite = _frames[(int)pose];
        double width = size * sprite.PixelWidth / sprite.PixelHeight;
        if (_glowFade != null) dc.PushOpacityMask(_glowFade);
        double x = center - width / 2, y = ground - size, scale = size / sprite.PixelHeight;
        dc.DrawImage(sprite, new Rect(x, y, width, size));
        if (_glowFade != null) dc.Pop();
        if (pose == Pose.Success && left)
        {
            Rect area = new(x + _checkBounds.X * scale, y + _checkBounds.Y * scale,
                _checkBounds.Width * scale, _checkBounds.Height * scale);
            dc.PushTransform(new ScaleTransform(-1, 1, area.Left + area.Width / 2, 0));
            dc.DrawImage(_check, area);
            dc.Pop();
        }
        if (pose == Pose.Success && blink) DrawClosedEyes(dc, x, y, scale);
        if (gaze is Vector direction) DrawGazeEyes(dc, pose, x, y, scale, direction, gazeStrength);
        if (left) dc.Pop();
    }

    internal void Mist(DrawingContext dc, double x, double y, double radius, double time)
    {
        for (int i = 0; i < 10; i++)
        {
            double angle = 2.4 * i + time * (i % 2 == 0 ? 1.8 : -1.2);
            double reach = radius * (.16 + .048 * i);
            double size = radius * (.56 + .15 * Math.Sin(i + time * 5));
            Point center = new(x + reach * Math.Cos(angle), y + reach * Math.Sin(angle) * .8);
            dc.DrawEllipse(_mist, null, center, size, size);
        }
        Sparks(dc, x, y, radius, time);
    }

    internal void Wisp(DrawingContext dc, double x, double y, double radius) =>
        dc.DrawEllipse(_mist, null, new Point(x, y), radius, radius);

    internal void Sparks(DrawingContext dc, double x, double y, double radius, double time)
    {
        for (int i = 0; i < 7; i++)
        {
            double angle = i * 2.4 + time * .6;
            double size = 1.2 + 2.4 * Math.Abs(Math.Sin(i + time * 4));
            dc.PushTransform(new TranslateTransform(x + radius * Math.Cos(angle), y + radius * .8 * Math.Sin(angle)));
            dc.PushTransform(new ScaleTransform(size, size * 1.5));
            dc.DrawGeometry(i % 2 == 0 ? _accent : Brushes.FloralWhite, null, Star);
            dc.Pop();
            dc.Pop();
        }
    }

    internal void Plane(DrawingContext dc, double x, double y, double degrees)
    {
        dc.PushTransform(new TranslateTransform(x, y));
        dc.PushTransform(new RotateTransform(degrees));
        dc.DrawGeometry(Brushes.WhiteSmoke, new Pen(Brushes.SlateGray, .7), Paper);
        dc.DrawGeometry(_accent, null, Fold);
        dc.Pop();
        dc.Pop();
    }

    internal void Report(DrawingContext dc, AgentActivity activity, UiText words, TimeSpan elapsed, double dpi,
        double? pointerX = 122)
    {
        string status = activity.Phase switch
        {
            AgentPhase.Interrupted => words.Pick("Interrupted", "已中斷"),
            AgentPhase.Failed => words.Pick("Failed", "執行失敗"),
            AgentPhase.ReplyEnded => words.Pick("Reply ended", "回覆已結束"),
            _ => words.Pick("Finished", "已完成")
        };
        string provider = activity.IsClaude ? "Claude" : activity.Phase == AgentPhase.ReplyEnded ? "ChatGPT" : "Codex";
        string result = activity.Phase == AgentPhase.ReplyEnded
            ? words.Pick($"See the reply in {provider}.", $"請到 {provider} 聊天視窗查看回覆。")
            : ResultExcerpt(activity.Summary, words);
        string duration = elapsed.TotalHours >= 1
            ? words.Pick($"{(int)elapsed.TotalHours}h {elapsed.Minutes}m", $"{(int)elapsed.TotalHours} 小時 {elapsed.Minutes} 分")
            : elapsed.TotalMinutes >= 1
                ? words.Pick($"{elapsed.Minutes}m {elapsed.Seconds}s", $"{elapsed.Minutes} 分 {elapsed.Seconds} 秒")
                : words.Pick($"{elapsed.Seconds}s", $"{elapsed.Seconds} 秒");
        string tokens = activity.Tokens is long count ? $"  ·  {count:N0} tokens" : "";
        var ink = Solid(Color.FromRgb(32, 40, 53));
        var panel = Solid(Color.FromArgb(250, 255, 253, 247));
        dc.DrawRoundedRectangle(ink, null, new Rect(5, 6, 234, 100), 17, 17);
        if (pointerX is double anchor)
        {
            double arrow = Math.Clamp(anchor, 23, 221);
            StreamGeometry pointer = new();
            using (StreamGeometryContext triangle = pointer.Open())
            {
                triangle.BeginFigure(new Point(arrow - 11, 100), true, true);
                triangle.LineTo(new Point(arrow, 114), true, false);
                triangle.LineTo(new Point(arrow + 11, 100), true, false);
            }
            dc.DrawGeometry(panel, null, pointer);
        }
        dc.DrawRoundedRectangle(panel, new Pen(_accent, 1.5), new Rect(5, 4, 234, 99), 17, 17);
        dc.DrawEllipse(_accent, null, new Point(21, 21), 4, 4);
        Label($"{provider}  ·  {status}", 31, 11, 13, Bold, ink);
        Label("×", 213, 7, 19, Regular, Brushes.SlateGray);
        Label(result, 17, 34, 13, Regular, ink, 2);
        Label(duration + tokens, 17, 79, 11, Regular, Brushes.SlateGray);

        void Label(string text, double x, double y, double size, Typeface face, Brush color, int lines = 1)
        {
            var formatted = new FormattedText(text, CultureInfo.CurrentUICulture, System.Windows.FlowDirection.LeftToRight,
                face, size, color, dpi)
            {
                MaxTextWidth = 210,
                MaxLineCount = lines,
                LineHeight = size + 5,
                Trimming = TextTrimming.CharacterEllipsis
            };
            dc.DrawText(formatted, new Point(x, y));
        }
    }

    internal static string ResultExcerpt(string? text, UiText words)
    {
        if (string.IsNullOrWhiteSpace(text))
            return words.Pick("Open the conversation for details.", "請回到對話查看詳細結果。");

        // Keep link labels and the first result sentence, without exposing raw Markdown paths.
        string plain = Regex.Replace(text, @"\[([^\]]+)\]\([^)]*(?:\)|$)", "$1")
            .Replace("**", "").Replace("`", "").TrimStart(' ', '#', '-', '*', '•');
        Match end = Regex.Match(plain, @"[。！？]|[.!?](?=\s|$)");
        return end.Success && end.Index >= 14 ? plain[..(end.Index + 1)] : plain;
    }

    internal void Doze(DrawingContext dc, double time)
    {
        for (int i = 0; i < 3; i++)
        {
            double t = (time + i / 3d) % 1;
            dc.PushOpacity(Math.Sin(t * Math.PI));
            dc.DrawText(new FormattedText("z", CultureInfo.InvariantCulture, System.Windows.FlowDirection.LeftToRight,
                Bold, 12 + 9 * t, _accent, 1), new Point(164 + 23 * t, 146 - 49 * t));
            dc.Pop();
        }
    }

    internal void Question(DrawingContext dc)
    {
        dc.DrawEllipse(Brushes.Ivory, new Pen(_accent, 2), new Point(165, 128), 14, 14);
        dc.DrawText(new FormattedText("?", CultureInfo.InvariantCulture, System.Windows.FlowDirection.LeftToRight,
            Bold, 18, Brushes.DarkSlateGray, 1), new Point(161, 116));
    }
}
