using System.Text;

namespace CodexUsageTray;

internal sealed partial class UsagePopup
{
    private void DrawHistoryPage(Graphics graphics, PanelLayout layout, PanelPalette palette)
    {
        DrawHistory(graphics, layout.Chart, ActiveHistory, ActiveQuota.Weekly, _allHistory, palette, _provider);
        Rectangle metrics = new(layout.Chart.Left, layout.Chart.Bottom + 3, layout.Chart.Width, 17);
        DateTimeOffset now = DateTimeOffset.Now;
        Ink(graphics, FormatWeeklyDailyRates(ActiveQuota.Weekly, now, Language), metrics, palette.Muted, 11);
        metrics.Offset(0, 16);
        Ink(graphics, $"{FormatWeeklyEndOfDayTarget(ActiveQuota.Weekly, now, Language)} · {FormatWeeklyLeft(ActiveQuota.Weekly, now, Language)}",
            metrics, palette.Muted, 11);
    }

    private void DrawHistory(Graphics graphics, Rectangle bounds, IReadOnlyList<UsageHistoryPoint> history,
        LimitReading reading, bool allHistory, PanelPalette palette, UsageProvider provider)
    {
        Box(graphics, bounds, 5, palette.Surface, palette.Edge);
        DateTimeOffset now = DateTimeOffset.Now;
        DateTimeOffset end = reading.ResetsAt ?? now;
        DateTimeOffset start = end.AddDays(-7);
        UsageHistoryPoint[] points = SelectPlotHistory(history, start, end, allHistory);
        if (points.Length == 0)
        {
            string empty = history.Count == 0 ? T($"No {provider} weekly quota samples yet", $"尚無 {provider} 的每週額度紀錄")
                : T($"No {provider} samples in this window", $"這個週期沒有 {provider} 的額度紀錄");
            Ink(graphics, empty, bounds, palette.Muted, 12,
                alignment: StringAlignment.Center);
            return;
        }

        Rectangle plot = new(bounds.Left + 35, bounds.Top + 17, bounds.Width - 44, bounds.Height - 35);
        DateTimeOffset from = allHistory ? points[0].RecordedAt : start;
        DateTimeOffset to = allHistory && points[^1].RecordedAt > end ? points[^1].RecordedAt : end;
        double span = Math.Max(60, (to - from).TotalSeconds);
        float X(DateTimeOffset time) => plot.Left + (float)((time - from).TotalSeconds / span * plot.Width);
        float Y(double remaining) => plot.Bottom - (float)(Math.Clamp(remaining, 0, 100) / 100d * plot.Height);

        using Pen grid = new(palette.Edge);
        foreach (int percent in new[] { 100, 50, 0 })
        {
            int y = (int)Y(percent);
            graphics.DrawLine(grid, plot.Left, y, plot.Right, y);
            Ink(graphics, $"{percent}%", new Rectangle(bounds.Left + 3, y - 6, 26, 12),
                palette.Muted, 9, alignment: StringAlignment.Far);
        }

        Ink(graphics, $"{from.ToLocalTime():MM/dd}", new Rectangle(plot.Left, plot.Bottom + 2, 64, 12), palette.Muted, 9);
        Ink(graphics, $"{to.ToLocalTime():MM/dd}", new Rectangle(plot.Right - 64, plot.Bottom + 2, 64, 12),
            palette.Muted, 9, alignment: StringAlignment.Far);
        System.Drawing.Drawing2D.GraphicsState state = graphics.Save();
        graphics.SetClip(plot);
        using Pen pacing = new(palette.Muted) { DashStyle = System.Drawing.Drawing2D.DashStyle.Dot };
        graphics.DrawLine(pacing, X(start), Y(100), X(end), Y(0));
        using Pen series = new(palette.Accent, 2);
        UsageHistoryPoint[] seriesData = allHistory ? points : [new UsageHistoryPoint(start, 100), .. points];
        PointF[] samples = seriesData.Select(point => new PointF(X(point.RecordedAt), Y(point.RemainingPercent))).ToArray();
        if (samples.Length > 1) graphics.DrawLines(series, samples);
        else if (samples.Length == 1)
        {
            using SolidBrush marker = new(palette.Accent);
            graphics.FillEllipse(marker, samples[0].X - 2, samples[0].Y - 2, 4, 4);
        }

        using Pen predicted = new(palette.Warning) { DashStyle = System.Drawing.Drawing2D.DashStyle.Dash };
        DateTimeOffset zero = points[^1].RemainingPercent == 0 ? end : PredictZeroAt(seriesData) ?? end;
        graphics.DrawLine(predicted, samples[^1], new PointF(X(zero), plot.Bottom));
        float today = Math.Clamp(X(now), plot.Left, plot.Right);
        graphics.DrawLine(grid, today, plot.Top, today, plot.Bottom);
        if (reading.RemainingPercent is int current)
        {
            using Pen remaining = new(palette.Accent) { DashStyle = System.Drawing.Drawing2D.DashStyle.Dot };
            graphics.DrawLine(remaining, plot.Left, Y(current), plot.Right, Y(current));
        }

        graphics.Restore(state);
        Ink(graphics, T($"{provider} weekly quota", $"{provider} 每週額度"), new Rectangle(plot.Left, bounds.Top + 2, 150, 13),
            palette.Muted, 10);
        if (reading.RemainingPercent is int percentLeft)
        {
            Ink(graphics, T($"Current {percentLeft}%", $"目前剩餘 {percentLeft}%"), new Rectangle(plot.Right - 110, bounds.Top + 2, 110, 13),
                palette.Accent, 10, alignment: StringAlignment.Far);
        }
    }

    internal static UsageHistoryPoint[] SelectPlotHistory(
        IReadOnlyList<UsageHistoryPoint> history,
        DateTimeOffset windowStart,
        DateTimeOffset windowEnd,
        bool includeAllHistory)
    {
        IEnumerable<UsageHistoryPoint> selected = includeAllHistory
            ? history
            : history.Where(point => point.RecordedAt >= windowStart && point.RecordedAt <= windowEnd);
        return selected
            .OrderBy(point => point.RecordedAt)
            .ToArray();
    }

    /// <summary>
    /// Builds a CSV export of retained weekly remaining-percentage samples.
    /// </summary>
    /// <param name="history">Chronologically ordered weekly remaining-percentage samples.</param>
    /// <returns>The CSV document.</returns>
    internal static string BuildHistoryCsv(IReadOnlyList<UsageHistoryPoint> history)
    {
        StringBuilder csv = new("recordedAt,remainingPercent");
        csv.AppendLine();
        for (int index = 0; index < history.Count; index++)
        {
            csv.Append(FormattableString.Invariant(
                $"{history[index].RecordedAt:O},{history[index].RemainingPercent}"));
            csv.AppendLine();
        }

        return csv.ToString();
    }

    /// <summary>
    /// Copies the rendered weekly graph to the Windows clipboard as PNG data.
    /// </summary>
    private void CopyPlotToClipboard()
    {
        try
        {
            using Bitmap bitmap = new(LayoutPanel().Chart.Width, LayoutPanel().Chart.Height);
            using (Graphics graphics = Graphics.FromImage(bitmap))
            {
                DrawHistory(
                    graphics,
                    new Rectangle(Point.Empty, bitmap.Size),
                    ActiveHistory,
                    ActiveQuota.Weekly,
                    _allHistory, CurrentPalette(), _provider);
            }

            using MemoryStream png = new();
            bitmap.Save(png, System.Drawing.Imaging.ImageFormat.Png);
            png.Position = 0;
            DataObject clipboardData = new();
            clipboardData.SetData(DataFormats.Bitmap, true, bitmap);
            clipboardData.SetData("PNG", false, png);
            Clipboard.SetDataObject(clipboardData, true);
        }
        catch (Exception exception) when (
            exception is IOException
            or ArgumentException
            or System.Runtime.InteropServices.ExternalException)
        {
            MessageBox.Show(
                T($"Could not copy the graph: {exception.Message}", "無法複製圖表，請稍後再試。"),
                "AI Monitor",
                MessageBoxButtons.OK,
                MessageBoxIcon.Error);
        }
    }

    /// <summary>
    /// Saves the retained weekly time-series data to a user-selected CSV file.
    /// </summary>
    private void DownloadHistoryCsv()
    {
        using SaveFileDialog dialog = new()
        {
            AddExtension = true,
            DefaultExt = "csv",
            FileName = $"{_provider.ToString().ToLowerInvariant()}-usage-history-{DateTime.Now:yyyy-MM-dd}.csv",
            Filter = T("CSV files (*.csv)|*.csv|All files (*.*)|*.*", "CSV 檔案 (*.csv)|*.csv|所有檔案 (*.*)|*.*"),
            Title = T($"Download {_provider} usage history", $"下載 {_provider} 額度歷史"),
        };
        DialogResult choice;
        _dialogOpen = true;
        try { choice = dialog.ShowDialog(this); }
        finally { _dialogOpen = false; }
        if (choice != DialogResult.OK)
        {
            return;
        }

        try
        {
            File.WriteAllText(dialog.FileName, BuildHistoryCsv(ActiveHistory));
        }
        catch (Exception exception) when (
            exception is IOException
            or UnauthorizedAccessException)
        {
            MessageBox.Show(
                T($"Could not save the history: {exception.Message}", "無法儲存額度歷史，請確認儲存位置後再試。"),
                "AI Monitor",
                MessageBoxButtons.OK,
                MessageBoxIcon.Error);
        }
    }

    /// <summary>
    /// Predicts when weekly remaining usage reaches zero from its average observed decline.
    /// </summary>
    /// <param name="history">Chronologically ordered weekly remaining-percentage samples.</param>
    /// <returns>The predicted zero timestamp, or null without a measurable decline.</returns>
    internal static DateTimeOffset? PredictZeroAt(IReadOnlyList<UsageHistoryPoint> history)
    {
        if (history.Count < 2)
        {
            return null;
        }

        UsageHistoryPoint latest = history[^1];
        UsageHistoryPoint? baseline = history.FirstOrDefault(
            point => point.RecordedAt < latest.RecordedAt
                && point.RemainingPercent > latest.RemainingPercent);
        if (baseline is null)
        {
            return null;
        }

        double elapsedSeconds = (latest.RecordedAt - baseline.RecordedAt).TotalSeconds;
        double usedPercent = baseline.RemainingPercent - latest.RemainingPercent;
        double secondsToZero = elapsedSeconds / usedPercent * latest.RemainingPercent;
        return latest.RecordedAt.AddSeconds(secondsToZero);
    }

    internal static string FormatWeeklyDailyRates(LimitReading reading, DateTimeOffset now, UiLanguage language = UiLanguage.English)
    {
        UiText words = new(language);
        if (reading.State != LimitState.Available
            || reading.RemainingPercent is not int remainingPercent
            || reading.ResetsAt is not DateTimeOffset resetsAt)
        {
            return words.Pick("Per-day rates unavailable", "無法計算每日額度");
        }

        double windowDays = TimeSpan.FromMinutes(CodexRateLimitReader.WeeklyMinutes).TotalDays;
        double daysLeft = Math.Clamp((resetsAt - now).TotalDays, 0, windowDays);
        double daysElapsed = windowDays - daysLeft;
        if (daysElapsed <= 0 || daysLeft <= 0)
        {
            return words.Pick("Per-day rates unavailable", "無法計算每日額度");
        }

        double remaining = Math.Clamp(remainingPercent, 0, 100);
        double usedPerDay = (100 - remaining) / daysElapsed;
        double leftPerDay = remaining / daysLeft;
        return words.Pick(FormattableString.Invariant($"Per day: {usedPerDay:F1}% used · {leftPerDay:F1}% left"),
            FormattableString.Invariant($"每日：已用 {usedPerDay:F1}% · 尚可使用 {leftPerDay:F1}%"));
    }

    /// <summary>
    /// Calculates the allowance target at the next whole-day weekly reset boundary.
    /// </summary>
    /// <param name="reading">The normalized weekly limit reading.</param>
    /// <param name="now">The timestamp used for the calculation.</param>
    /// <returns>A short target and countdown description.</returns>
    internal static string FormatWeeklyEndOfDayTarget(LimitReading reading, DateTimeOffset now, UiLanguage language = UiLanguage.English)
    {
        UiText words = new(language);
        if (!TryGetWeeklyDayBoundary(
                reading,
                now,
                out double targetPercent,
                out int minutesUntilBoundary))
        {
            return words.Pick("End of day target unavailable", "無法計算每日目標");
        }

        int hoursUntilBoundary = minutesUntilBoundary / 60;
        int remainingMinutes = minutesUntilBoundary % 60;
        string when = minutesUntilBoundary <= 0
            ? "now"
            : hoursUntilBoundary > 0
                ? remainingMinutes > 0
                    ? $"in {hoursUntilBoundary}h {remainingMinutes}m"
                    : $"in {hoursUntilBoundary}h"
                : $"in {minutesUntilBoundary}m";
        if (words.Chinese)
        {
            string countdown = minutesUntilBoundary == 0 ? "現在"
                : hoursUntilBoundary == 0 ? $"{remainingMinutes} 分鐘後"
                : $"{hoursUntilBoundary} 小時 {remainingMinutes} 分鐘後";
            return FormattableString.Invariant($"每日目標：{countdown}剩餘 {targetPercent:F1}%");
        }
        return FormattableString.Invariant($"End of day: {targetPercent:F1}% left {when}");
    }

    /// <summary>
    /// Calculates the current weekly allowance remaining above the next whole-day target.
    /// </summary>
    /// <param name="reading">The normalized weekly limit reading.</param>
    /// <param name="now">The timestamp used for the calculation.</param>
    /// <returns>The allowance left before reaching the target.</returns>
    internal static string FormatWeeklyLeft(LimitReading reading, DateTimeOffset now, UiLanguage language = UiLanguage.English)
    {
        UiText words = new(language);
        double? left = CalculateWeeklyLeft(reading, now);
        return left is double value
            ? words.Pick(FormattableString.Invariant($"Left: {value:F1}%"), FormattableString.Invariant($"與目標差距：{value:F1}%"))
            : words.Pick("Left unavailable", "無法計算與目標差距");
    }

    /// <summary>
    /// Calculates the numeric weekly allowance remaining above the next whole-day target.
    /// </summary>
    /// <param name="reading">The normalized weekly limit reading.</param>
    /// <param name="now">The timestamp used for the calculation.</param>
    /// <returns>The percentage left, or null when required data is unavailable.</returns>
    internal static double? CalculateWeeklyLeft(LimitReading reading, DateTimeOffset now)
    {
        if (reading.RemainingPercent is not int remainingPercent
            || !TryGetWeeklyDayBoundary(reading, now, out double targetPercent, out _))
        {
            return null;
        }

        return Math.Clamp(remainingPercent, 0, 100) - targetPercent;
    }

    internal static Color ResolvePacingColor(double? left) =>
        left is null ? Color.Gray : left < 0 ? Color.Red : Color.LimeGreen;

    private static bool TryGetWeeklyDayBoundary(LimitReading reading, DateTimeOffset now,
        out double targetPercent, out int minutesUntilBoundary)
    {
        targetPercent = 0;
        minutesUntilBoundary = 0;
        if (reading.State != LimitState.Available || reading.ResetsAt is not DateTimeOffset end)
        {
            return false;
        }

        double daysLeft = Math.Clamp((end - now).TotalDays, 0, 7);
        double wholeDays = Math.Floor(daysLeft);
        targetPercent = wholeDays * 100 / 7;
        minutesUntilBoundary = (int)Math.Round((daysLeft - wholeDays) * TimeSpan.FromDays(1).TotalMinutes);
        return true;
    }

}
