using System.Diagnostics;
using System.Globalization;
using System.Runtime.InteropServices;
using System.Text.RegularExpressions;
using System.Windows.Automation;

namespace CodexUsageTray;

/// <summary>One quota window as the Claude desktop app shows it.</summary>
internal sealed record DesktopUsageReading(bool Weekly, LimitReading Reading);

/// <summary>
/// Reads the usage button in the Claude desktop app's Code composer, for example
/// "Usage: Weekly · all models: 31%, Resets Sun 11:00 AM". It needs no credentials,
/// so it still works after the Claude Code CLI sign-in has expired.
/// </summary>
internal static partial class ClaudeDesktopUsageReader
{
    internal const string FallbackMessage =
        "Read from the Claude desktop app. Open Claude Code to renew full quota.";

    private static readonly string[] ResetFormats =
        ["h:mm tt", "h tt", "H:mm", "MMM d h:mm tt", "MMM d, h:mm tt", "MMM d"];

    [GeneratedRegex(@"^\s*Usage:\s*(?<window>.+?):\s*(?<used>\d{1,3}(?:\.\d+)?)\s*%(?:\s*used)?\s*(?:,\s*Resets\s+(?<reset>.+?))?\s*$",
        RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)]
    private static partial Regex Label();

    /// <summary>Reads the usage label from a visible Claude desktop window, or returns null.</summary>
    internal static DesktopUsageReading? TryRead()
    {
        var buttons = new AndCondition(
            new PropertyCondition(AutomationElement.ControlTypeProperty, ControlType.Button),
            new PropertyCondition(AutomationElement.IsOffscreenProperty, false));
        foreach (Process process in Process.GetProcessesByName("claude"))
        {
            using (process)
            {
                try
                {
                    nint window = process.MainWindowHandle;
                    if (window == 0 || IsIconic(window) || !IsWindowVisible(window)) continue;
                    foreach (AutomationElement button in AutomationElement.FromHandle(window)
                        .FindAll(TreeScope.Descendants, buttons))
                    {
                        string name = button.Current.Name;
                        if (name.StartsWith("Usage:", StringComparison.OrdinalIgnoreCase)
                            && Parse(name, DateTimeOffset.Now) is DesktopUsageReading reading)
                            return reading;
                    }
                }
                catch (Exception error) when (error is ElementNotAvailableException or COMException
                    or InvalidOperationException or ArgumentException or UnauthorizedAccessException
                    or TimeoutException or System.ComponentModel.Win32Exception)
                {
                    // The window closed or Chromium rebuilt its tree; try the next window.
                }
            }
        }
        return null;
    }

    /// <summary>Parses a usage label; the percentage shown by the desktop app is the amount used.</summary>
    internal static DesktopUsageReading? Parse(string label, DateTimeOffset now)
    {
        Match match = Label().Match(label);
        if (!match.Success || !double.TryParse(match.Groups["used"].Value, NumberStyles.Float,
                CultureInfo.InvariantCulture, out double used))
            return null;

        string[] window = match.Groups["window"].Value.Split('·', 2, StringSplitOptions.TrimEntries);
        bool weekly;
        if (window[0].Equals("Weekly", StringComparison.OrdinalIgnoreCase)
            && (window.Length == 1 || window[1].Equals("all models", StringComparison.OrdinalIgnoreCase)))
            weekly = true;
        else if (window.Length == 1 && (window[0].Equals("5-hour", StringComparison.OrdinalIgnoreCase)
            || window[0].Equals("Session", StringComparison.OrdinalIgnoreCase)
            || window[0].Equals("Current session", StringComparison.OrdinalIgnoreCase)))
            weekly = false;
        else return null;

        int remaining = (int)Math.Floor(100 - Math.Clamp(used, 0, 100));
        DateTimeOffset? reset = match.Groups["reset"].Success ? ParseReset(match.Groups["reset"].Value, now) : null;
        return new DesktopUsageReading(weekly, new LimitReading(LimitState.Available, remaining, reset));
    }

    private static DateTimeOffset? ParseReset(string text, DateTimeOffset now)
    {
        text = text.Trim().TrimEnd('.');
        CultureInfo english = CultureInfo.GetCultureInfo("en-US");
        // .NET rejects a weekday that disagrees with its default date, so take it off first.
        DayOfWeek? weekday = null;
        string[] words = text.Split(' ', 2, StringSplitOptions.RemoveEmptyEntries);
        if (words.Length == 2)
        {
            int index = Array.FindIndex(english.DateTimeFormat.AbbreviatedDayNames,
                name => words[0].StartsWith(name, StringComparison.OrdinalIgnoreCase));
            if (index >= 0)
            {
                weekday = (DayOfWeek)index;
                text = words[1];
            }
        }

        foreach (string format in ResetFormats)
        {
            if (!DateTime.TryParseExact(text, format, english, DateTimeStyles.AllowWhiteSpaces, out DateTime parsed))
                continue;

            DateTime local = now.ToLocalTime().DateTime;
            DateTime candidate;
            if (weekday is DayOfWeek day)
            {
                // A weekday without a date means its next occurrence, including later today.
                if (format.StartsWith("MMM", StringComparison.Ordinal)) continue;
                int days = ((int)day - (int)local.DayOfWeek + 7) % 7;
                candidate = local.Date.AddDays(days) + parsed.TimeOfDay;
                if (candidate <= local) candidate = candidate.AddDays(7);
            }
            else if (format.StartsWith("MMM", StringComparison.Ordinal))
            {
                candidate = new DateTime(local.Year, parsed.Month, parsed.Day) + parsed.TimeOfDay;
                if (candidate < local.Date) candidate = candidate.AddYears(1);
            }
            else
            {
                candidate = local.Date + parsed.TimeOfDay;
                if (candidate <= local) candidate = candidate.AddDays(1);
            }

            return new DateTimeOffset(candidate, TimeZoneInfo.Local.GetUtcOffset(candidate));
        }
        return null;
    }

    [DllImport("user32.dll")] private static extern bool IsIconic(nint handle);
    [DllImport("user32.dll")] private static extern bool IsWindowVisible(nint handle);
}
