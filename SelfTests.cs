using System.Net;
using System.Net.Http;
using System.Net.Http.Headers;

namespace CodexUsageTray;

internal static class SelfTests
{
    /// <summary>
    /// Runs deterministic checks and, when requested, reads live Codex data.
    /// </summary>
    /// <returns>Zero when every check succeeds; otherwise one.</returns>
    internal static async Task<int> RunAsync(bool liveTest)
    {
        try
        {
            DateTimeOffset now = DateTimeOffset.Now;
            long reset = now.AddHours(1).ToUnixTimeSeconds();

            UsageSnapshot both = Parse(
                Window(25, CodexRateLimitReader.FiveHourMinutes, reset),
                Window(60, CodexRateLimitReader.WeeklyMinutes, reset),
                now);
            Check(both.FiveHour.RemainingPercent == 75, "Five-hour remaining percentage was incorrect.");
            Check(both.Weekly.RemainingPercent == 40, "Weekly remaining percentage was incorrect.");

            UsageSnapshot single = Parse(
                Window(10, CodexRateLimitReader.FiveHourMinutes, reset),
                null,
                now);
            Check(single.FiveHour.State == LimitState.Available, "Single five-hour window was not available.");
            Check(single.Weekly.State == LimitState.Unavailable, "Missing weekly window was not unavailable.");

            UsageSnapshot weeklyOnly = Parse(
                Window(15, CodexRateLimitReader.WeeklyMinutes, reset),
                null,
                now);
            Check(weeklyOnly.FiveHour.State == LimitState.Unavailable, "Missing five-hour window was not unavailable.");
            Check(weeklyOnly.Weekly.State == LimitState.Available, "Single weekly window was not available.");

            UsageSnapshot reversed = Parse(
                Window(30, CodexRateLimitReader.WeeklyMinutes, reset),
                Window(40, CodexRateLimitReader.FiveHourMinutes, reset),
                now);
            Check(reversed.FiveHour.RemainingPercent == 60, "Reversed five-hour window was misclassified.");
            Check(reversed.Weekly.RemainingPercent == 70, "Reversed weekly window was misclassified.");

            UsageSnapshot clamped = Parse(
                Window(-10, CodexRateLimitReader.FiveHourMinutes, reset),
                Window(150, CodexRateLimitReader.WeeklyMinutes, reset),
                now);
            Check(clamped.FiveHour.RemainingPercent == 100, "Negative usage was not clamped.");
            Check(clamped.Weekly.RemainingPercent == 0, "Excess usage was not clamped.");

            ExpectThrows<CodexUsageException>(
                () => CodexRateLimitReader.ParseUsageResponse("{", now),
                "Malformed JSON was accepted.");
            ExpectThrows<CodexUsageException>(
                () => CodexRateLimitReader.ThrowIfProtocolError(
                    """{"id":2,"error":{"message":"denied"}}"""),
                "Protocol error was accepted.");

            TestWeeklyDailyRates(now);
            TestWeeklyEndOfDayTarget(now);
            TestWeeklyLeft(now);
            TestUsageHistoryPersistence(now);
            TestPlotHistorySelection(now);
            TestUsagePrediction(now);
            TestHistoryCsv(now);
            TestPopupReopen();
            TestDesktopTasks();
            TestClaudeTasks();
            string tooltip = TrayApplicationContext.FormatTooltip(both, single);
            Check(tooltip.Contains("Codex 7d 40%") && tooltip.Contains("Claude 5h 90%")
                && tooltip.Contains(now.AddHours(1).ToLocalTime().ToString("MM/dd HH:mm")) && tooltip.Length <= 63,
                "The system-tray tooltip did not include both quotas and reset times.");
            TestTrayBars(both, single);
            TestAppDataMigration();
            await TestClaudeQuotaAsync().ConfigureAwait(false);

            using (CancellationTokenSource timeout = new(TimeSpan.FromMilliseconds(20)))
            {
                await ExpectThrowsAsync<OperationCanceledException>(
                    () => CodexRateLimitReader.WaitForResponseAsync(
                        new BlockingTextReader(),
                        2,
                        timeout.Token),
                    "Cancellation did not stop a pending protocol read.").ConfigureAwait(false);
            }

            TestAlertPersistence(now);
            TestStartupRegistration();
            TestDuplicateMutex();

            if (liveTest)
            {
                DesktopTaskScan claudeLocal = new ClaudeTaskReader().Scan(CancellationToken.None);
                Console.WriteLine($"Claude Code records: {claudeLocal.Tasks.Count} completed, "
                    + $"{claudeLocal.Tasks.Count(task => task.Total.HasValue)} measured.");
                DesktopTaskScan local = new DesktopTaskReader().Scan(CancellationToken.None);
                int measured = local.Tasks.Count(task => task.Total.HasValue);
                Check(measured > 0, "No measured task was found in the live Codex Desktop records.");
                Console.WriteLine($"Desktop records: {local.Tasks.Count} completed, {measured} measured, "
                    + $"{local.UnreadableFiles} files unavailable.");
                UsageSnapshot live = await new CodexRateLimitReader().FetchAsync().ConfigureAwait(false);
                Check(live.FiveHour.State == LimitState.Available || live.Weekly.State == LimitState.Available,
                    "The live Codex smoke read returned no available usage window.");
                Console.WriteLine("Live Codex quota read succeeded.");
            }

            Console.WriteLine("Self-tests passed.");
            return 0;
        }
        catch (Exception exception)
        {
            Console.Error.WriteLine($"Self-test failed: {exception.Message}");
            return 1;
        }
    }

    private static void TestAppDataMigration()
    {
        string root = Path.Combine(Path.GetTempPath(), $"AiMonitor-Migration-{Guid.NewGuid():N}");
        string legacy = Path.Combine(root, "CodexMonitor");
        string current = Path.Combine(root, "AiMonitor");
        try
        {
            Directory.CreateDirectory(legacy);
            Directory.CreateDirectory(current);
            File.WriteAllText(Path.Combine(legacy, AppData.Appearance), "old appearance");
            File.WriteAllText(Path.Combine(legacy, AppData.CodexHistory), "codex history");
            File.WriteAllText(Path.Combine(legacy, AppData.ClaudeHistory), "claude history");
            File.WriteAllText(Path.Combine(legacy, AppData.Alerts), "old alerts");
            File.WriteAllText(Path.Combine(legacy, "unrelated.txt"), "unrelated");
            File.WriteAllText(Path.Combine(current, AppData.Appearance), "new appearance");

            AppData.MigrateLegacyFiles(root);
            AppData.MigrateLegacyFiles(root);

            Check(File.ReadAllText(Path.Combine(current, AppData.Appearance)) == "new appearance"
                && File.ReadAllText(Path.Combine(current, AppData.CodexHistory)) == "codex history"
                && File.ReadAllText(Path.Combine(current, AppData.ClaudeHistory)) == "claude history"
                && File.ReadAllText(Path.Combine(current, AppData.Alerts)) == "old alerts"
                && File.Exists(Path.Combine(legacy, AppData.ClaudeHistory))
                && !File.Exists(Path.Combine(current, "unrelated.txt")),
                "The data-folder migration did not preserve the existing preferences and histories.");
        }
        finally
        {
            if (Directory.Exists(root)) Directory.Delete(root, recursive: true);
        }
    }

    private static void TestClaudeTasks()
    {
        const string transcript = """
            {"type":"user","uuid":"ask","message":{"role":"user","content":"Claude fixture"},"origin":{"kind":"human"}}
            {"type":"assistant","uuid":"tool","parentUuid":"ask","message":{"id":"call-a","stop_reason":"tool_use","usage":{"input_tokens":20,"cache_read_input_tokens":80,"cache_creation_input_tokens":10,"output_tokens":5}}}
            {"type":"assistant","uuid":"tool2","parentUuid":"tool","message":{"id":"call-a","stop_reason":"tool_use","usage":{"input_tokens":20,"cache_read_input_tokens":80,"cache_creation_input_tokens":10,"output_tokens":10}}}
            {"type":"user","uuid":"tool-result","parentUuid":"tool2","message":{"role":"user","content":[{"type":"tool_result","content":"Tool result"}]}}
            {"type":"assistant","uuid":"done","parentUuid":"tool-result","timestamp":"2026-12-10T08:00:00Z","message":{"id":"call-b","stop_reason":"end_turn","usage":{"input_tokens":6,"cache_read_input_tokens":40,"output_tokens":4}}}
            {"type":"user","uuid":"ask2","parentUuid":"done","message":{"role":"user","content":"Running"}}
            {"type":"assistant","uuid":"running","parentUuid":"ask2","timestamp":"2026-12-10T08:01:00Z","message":{"id":"call-c","stop_reason":"tool_use","usage":{"input_tokens":100,"output_tokens":20}}}
            """;
        string directory = Path.Combine(Path.GetTempPath(), $"CodexMonitor-ClaudeTasks-{Guid.NewGuid():N}");
        try
        {
            string project = Path.Combine(directory, "projects", "fixture");
            Directory.CreateDirectory(project);
            File.WriteAllText(Path.Combine(project, "session.jsonl"), transcript);
            File.WriteAllText(Path.Combine(project, "fork.jsonl"), transcript);
            DesktopTaskScan scan = new ClaudeTaskReader(directory).Scan(CancellationToken.None);
            Check(scan.Tasks.Count == 1 && scan.Tasks[0].Prompt == "Claude fixture"
                && scan.Tasks[0].Total is { Input: 156, Cached: 120, CacheWrite: 10, Output: 14, Total: 170 },
                "Claude tasks did not respect completion, prompt boundaries, cache categories or duplicated responses.");
        }
        finally
        {
            if (Directory.Exists(directory)) Directory.Delete(directory, recursive: true);
        }
    }

    private static void TestTrayBars(UsageSnapshot codex, UsageSnapshot claude)
    {
        using Bitmap bitmap = TrayIconRenderer.DrawBars(codex.Weekly, claude.FiveHour);
        string? previews = Environment.GetEnvironmentVariable("CODEXMONITOR_TEST_PREVIEWS");
        if (!string.IsNullOrEmpty(previews))
        {
            Directory.CreateDirectory(previews);
            using Bitmap sample = new(112, 112);
            using Graphics graphics = Graphics.FromImage(sample);
            graphics.Clear(Color.FromArgb(27, 29, 34));
            graphics.InterpolationMode = System.Drawing.Drawing2D.InterpolationMode.NearestNeighbor;
            graphics.PixelOffsetMode = System.Drawing.Drawing2D.PixelOffsetMode.Half;
            graphics.DrawImage(bitmap, new Rectangle(8, 8, 96, 96));
            sample.Save(Path.Combine(previews, "tray-icon.png"));
        }
        Color upper = bitmap.GetPixel(5, 8);
        Color lower = bitmap.GetPixel(5, 22);
        Check(upper.G > upper.R && lower.R > lower.G && bitmap.GetPixel(5, 16).A == 0,
            "The tray icon did not draw distinct upper Codex and lower Claude bars.");
        Check(bitmap.GetPixel(12, 8) == upper && bitmap.GetPixel(14, 8) != upper
            && bitmap.GetPixel(24, 22) == lower && bitmap.GetPixel(26, 22) != lower,
            "The two tray fills did not reflect their own remaining percentages.");
        using Bitmap missing = TrayIconRenderer.DrawBars(codex.Weekly, UsageSnapshot.Initial().Weekly);
        Check(missing.GetPixel(7, 22) != missing.GetPixel(12, 22)
            && missing.GetPixel(5, 8) == upper, "An unavailable Claude quota changed the Codex bar.");
    }

    private static async Task TestClaudeQuotaAsync()
    {
        string directory = Path.Combine(Path.GetTempPath(), $"CodexMonitor-Claude-{Guid.NewGuid():N}");
        Directory.CreateDirectory(directory);
        try
        {
            string credentials = Path.Combine(directory, ".credentials.json");
            await File.WriteAllTextAsync(credentials, """{"claudeAiOauth":{"accessToken":"fixture"}}""")
                .ConfigureAwait(false);
            ClaudeQuotaFixture handler = new();
            using ClaudeUsageReader reader = new(directory, handler);
            UsageSnapshot quota = await reader.FetchAsync(CancellationToken.None).ConfigureAwait(false);
            Check(quota.FiveHour.RemainingPercent == 74 && quota.Weekly.RemainingPercent == 30
                && quota.Weekly.ResetsAt == new DateTimeOffset(2026, 12, 10, 12, 0, 0, TimeSpan.Zero),
                "Claude quota did not invert utilization or parse the reset timestamp.");
            await ExpectThrowsAsync<ClaudeUsageException>(() => reader.FetchAsync(CancellationToken.None),
                "Claude HTTP 429 was not reported.").ConfigureAwait(false);
            await ExpectThrowsAsync<ClaudeUsageException>(() => reader.FetchAsync(CancellationToken.None),
                "Claude did not enter retry backoff.").ConfigureAwait(false);
            Check(handler.RequestCount == 2, "Claude was queried again during retry backoff.");

            await File.WriteAllTextAsync(credentials, """{"claudeAiOauth":{"accessToken":"fixture","expiresAt":1}}""")
                .ConfigureAwait(false);
            ClaudeQuotaFixture expiredHandler = new();
            using ClaudeUsageReader expired = new(directory, expiredHandler);
            await ExpectThrowsAsync<ClaudeUsageException>(() => expired.FetchAsync(CancellationToken.None),
                "An expired Claude sign-in was accepted.").ConfigureAwait(false);
            Check(expiredHandler.RequestCount == 0, "The expired credential was sent to Anthropic.");
        }
        finally
        {
            Directory.Delete(directory, recursive: true);
        }
    }

    private sealed class ClaudeQuotaFixture : HttpMessageHandler
    {
        internal int RequestCount { get; private set; }

        protected override Task<HttpResponseMessage> SendAsync(
            HttpRequestMessage request, CancellationToken cancellationToken)
        {
            RequestCount++;
            Check(request.Method == HttpMethod.Get
                && request.RequestUri == new Uri("https://api.anthropic.com/api/oauth/usage")
                && request.Headers.Authorization is { Scheme: "Bearer", Parameter: "fixture" },
                "Claude quota must send its saved credential only to the usage endpoint.");
            return Task.FromResult(RequestCount == 1
                ? new HttpResponseMessage(HttpStatusCode.OK)
                {
                    Content = new StringContent("""
                        {"five_hour":{"utilization":25.5,"resets_at":null},
                         "seven_day":{"utilization":70,"resets_at":"2026-12-10T12:00:00Z"}}
                        """),
                }
                : new HttpResponseMessage(HttpStatusCode.TooManyRequests)
                {
                    Headers = { RetryAfter = new RetryConditionHeaderValue(TimeSpan.FromMinutes(10)) },
                });
        }
    }

    private static void TestDesktopTasks()
    {
        const string desktopLog = """
            {"type":"session_meta","payload":{"originator":"Codex Desktop","source":"vscode"}}
            {"type":"event_msg","payload":{"type":"task_started","turn_id":"first"}}
            {"type":"event_msg","payload":{"type":"item_completed","item":{"type":"UserMessage","content":[{"type":"text","text":"First task"}]}}}
            {"type":"token_usage_record","payload":{"turn_id":"first","turn_token_usage":{"input_tokens":100,"cached_input_tokens":40,"output_tokens":10,"reasoning_output_tokens":4},"thread_token_usage":{"input_tokens":100,"cached_input_tokens":40,"output_tokens":10,"reasoning_output_tokens":4}}}
            {"type":"token_usage_record","payload":{"turn_id":"first","turn_token_usage":{"input_tokens":300,"cached_input_tokens":120,"output_tokens":30,"reasoning_output_tokens":8},"thread_token_usage":{"input_tokens":300,"cached_input_tokens":120,"output_tokens":30,"reasoning_output_tokens":8}}}
            {"type":"event_msg","timestamp":"2026-12-07T01:00:00Z","payload":{"type":"task_complete","turn_id":"first"}}
            {"type":"event_msg","payload":{"type":"task_started","turn_id":"second"}}
            {"type":"event_msg","payload":{"type":"user_message","message":"Second task"}}
            {"type":"event_msg","payload":{"type":"token_count","info":{"total_token_usage":{"input_tokens":365,"cached_input_tokens":125,"output_tokens":45,"reasoning_output_tokens":9}}}}
            {"type":"event_msg","timestamp":"2026-12-07T01:02:00Z","payload":{"type":"task_complete","turn_id":"second"}}
            {"type":"event_msg","payload":{"type":"task_started","turn_id":"unknown"}}
            {"type":"event_msg","payload":{"type":"user_message","message":"No counters"}}
            {"type":"event_msg","timestamp":"2026-12-07T01:03:00Z","payload":{"type":"task_complete","turn_id":"unknown"}}
            {"type":"event_msg","payload":{"type":"task_started","turn_id":"unfinished"}}
            {"type":"event_msg","payload":{"type":"user_message","message":"Still running"}}
            {"type":"event_msg","payload":
            """;
        const string childLog = """
            {"type":"session_meta","payload":{"originator":"Codex Desktop","source":{"subagent":{"thread_spawn":{}}}}}
            {"type":"event_msg","payload":{"type":"task_started","turn_id":"child","root_turn_id":"first"}}
            {"type":"token_usage_record","payload":{"turn_id":"child","root_turn_id":"first","turn_token_usage":{"input_tokens":19,"output_tokens":1}}}
            {"type":"event_msg","timestamp":"2026-12-07T00:59:00Z","payload":{"type":"task_complete","turn_id":"child"}}
            """;

        string directory = Path.Combine(Path.GetTempPath(), $"CodexMonitor-{Guid.NewGuid():N}");
        string sessions = Path.Combine(directory, "sessions");
        string archived = Path.Combine(directory, "archived_sessions");
        Directory.CreateDirectory(sessions);
        Directory.CreateDirectory(archived);
        try
        {
            File.WriteAllText(Path.Combine(sessions, "desktop.jsonl"), desktopLog);
            File.WriteAllText(Path.Combine(sessions, "cli.jsonl"),
                desktopLog.Replace("Codex Desktop", "codex_cli_rs", StringComparison.Ordinal));
            File.WriteAllText(Path.Combine(archived, "child.jsonl"), childLog);
            using (Stream output = File.Create(Path.Combine(archived, "child.jsonl.zst")))
            using (Stream compressed = new ZstdSharp.CompressionStream(output))
            using (StreamWriter writer = new(compressed))
            {
                writer.Write(childLog);
            }

            DesktopTaskReader reader = new(directory);
            DesktopTaskScan scan = reader.Scan(CancellationToken.None);
            Check(scan.UnreadableFiles == 0 && scan.Tasks.Count == 3 && scan.Tasks[0].Total is null,
                "Desktop task filtering or unavailable-token handling failed.");
            Check(scan.Tasks[1] is { Prompt: "Second task", Total.Total: 80 },
                "Legacy counters did not subtract the preceding turn.");
            Check(scan.Tasks[2] is { Prompt: "First task", Main.Total: 330, Child.Total: 20, Total.Total: 350 },
                "The final turn snapshot or linked agent counts were incorrect.");

            File.Delete(Path.Combine(archived, "child.jsonl"));
            scan = reader.Scan(CancellationToken.None);
            Check(scan.Tasks[2].Child?.Total == 20, "Compressed-only child records were not read.");
        }
        finally
        {
            Directory.Delete(directory, recursive: true);
        }
    }

    /// <summary>
    /// Verifies the graph history selector switches between current-window and all-data modes.
    /// </summary>
    /// <param name="now">The timestamp used for deterministic history samples.</param>
    private static void TestPlotHistorySelection(DateTimeOffset now)
    {
        DateTimeOffset windowStart = now.AddDays(-7);
        DateTimeOffset windowEnd = now;
        UsageHistoryPoint oldPoint = new(now.AddDays(-8), 90);
        UsageHistoryPoint currentPoint = new(now.AddDays(-1), 70);
        UsageHistoryPoint[] history = [currentPoint, oldPoint];

        UsageHistoryPoint[] weekly = UsagePopup.SelectPlotHistory(
            history,
            windowStart,
            windowEnd,
            includeAllHistory: false);
        UsageHistoryPoint[] all = UsagePopup.SelectPlotHistory(
            history,
            windowStart,
            windowEnd,
            includeAllHistory: true);

        Check(weekly.Length == 1 && weekly[0] == currentPoint, "Weekly plot history selection was incorrect.");
        Check(all.Length == 2 && all[0] == oldPoint, "All-data plot history selection was incorrect.");
    }

    /// <summary>
    /// Verifies the downloadable weekly time-series CSV.
    /// </summary>
    /// <param name="now">The timestamp used for deterministic history samples.</param>
    private static void TestHistoryCsv(DateTimeOffset now)
    {
        string csv = UsagePopup.BuildHistoryCsv(
        [
            new UsageHistoryPoint(now.AddMinutes(-5), 80),
            new UsageHistoryPoint(now, 75),
        ]);
        Check(
            csv.StartsWith(
                "recordedAt,remainingPercent",
                StringComparison.Ordinal),
            "Usage-history CSV header was incorrect.");
        Check(csv.Contains(",75", StringComparison.Ordinal), "Usage-history CSV data was incorrect.");
    }

    /// <summary>
    /// Verifies the zero-usage prediction from declining weekly samples.
    /// </summary>
    /// <param name="now">The timestamp used for deterministic history samples.</param>
    private static void TestUsagePrediction(DateTimeOffset now)
    {
        UsageHistoryPoint[] declining =
        [
            new UsageHistoryPoint(now.AddHours(-2), 80),
            new UsageHistoryPoint(now, 60),
        ];
        Check(
            UsagePopup.PredictZeroAt(declining) == now.AddHours(6),
            "Weekly zero prediction was incorrect.");
        Check(
            UsagePopup.PredictZeroAt(
            [
                new UsageHistoryPoint(now.AddHours(-1), 60),
                new UsageHistoryPoint(now, 60),
            ]) is null,
            "Flat weekly history produced a zero prediction.");
    }

    /// <summary>
    /// Verifies weekly usage-history retention and persistence.
    /// </summary>
    /// <param name="now">The timestamp used to create retained and expired samples.</param>
    private static void TestUsageHistoryPersistence(DateTimeOffset now)
    {
        string directory = Path.Combine(Path.GetTempPath(), $"CodexUsageTray-{Guid.NewGuid():N}");
        string path = Path.Combine(directory, "usage-history.json");
        try
        {
            UsageHistoryStore store = new(path);
            LimitReading reading = new(LimitState.Available, 80, now.AddDays(1));
            store.Record(reading, now.AddDays(-8));
            store.Record(reading with { RemainingPercent = 55 }, now);

            Check(store.Points.Count == 1, "Expired weekly usage history was retained.");
            Check(store.Points[0].RemainingPercent == 55, "Weekly usage history value was incorrect.");
            Check(new UsageHistoryStore(path).Points.Count == 1, "Weekly usage history was not persisted.");
        }
        finally
        {
            if (Directory.Exists(directory))
            {
                Directory.Delete(directory, recursive: true);
            }
        }
    }

    /// <summary>
    /// Verifies weekly per-day rates and unavailable reset handling.
    /// </summary>
    /// <param name="now">The timestamp used for deterministic rate calculations.</param>
    private static void TestWeeklyDailyRates(DateTimeOffset now)
    {
        LimitReading reading = new(LimitState.Available, 55, now.AddDays(4));
        Check(
            UsagePopup.FormatWeeklyDailyRates(reading, now)
                == "Per day: 15.0% used · 13.8% left",
            "Weekly per-day rates were incorrect.");
        Check(
            UsagePopup.FormatWeeklyDailyRates(reading with { ResetsAt = null }, now)
                == "Per-day rates unavailable",
            "Missing weekly reset time did not make per-day rates unavailable.");
    }

    /// <summary>
    /// Verifies the allowance target at the next whole-day weekly boundary.
    /// </summary>
    /// <param name="now">The timestamp used for deterministic target calculations.</param>
    private static void TestWeeklyEndOfDayTarget(DateTimeOffset now)
    {
        LimitReading reading = new(LimitState.Available, 55, now.AddDays(5).AddHours(11));
        Check(
            UsagePopup.FormatWeeklyEndOfDayTarget(reading, now)
                == "End of day: 71.4% left in 11h",
            "Weekly end-of-day target was incorrect.");
        Check(
            UsagePopup.FormatWeeklyEndOfDayTarget(reading with { ResetsAt = now.AddDays(5) }, now)
                == "End of day: 71.4% left now",
            "Whole-day weekly target was not due now.");
        Check(
            UsagePopup.FormatWeeklyEndOfDayTarget(reading with { ResetsAt = null }, now)
                == "End of day target unavailable",
            "Missing weekly reset time did not make the end-of-day target unavailable.");
    }

    /// <summary>
    /// Verifies the weekly allowance remaining above the next whole-day target.
    /// </summary>
    /// <param name="now">The timestamp used for deterministic target calculations.</param>
    private static void TestWeeklyLeft(DateTimeOffset now)
    {
        LimitReading reading = new(LimitState.Available, 55, now.AddDays(5).AddHours(11));
        double? left = UsagePopup.CalculateWeeklyLeft(reading, now);
        Check(left is < 0, "Weekly allowance left was not negative.");
        Check(
            UsagePopup.FormatWeeklyLeft(reading, now) == "Left: -16.4%",
            "Weekly allowance left was incorrect.");
        Check(
            UsagePopup.ResolvePacingColor(left) == Color.Red,
            "Negative weekly allowance left did not produce red pacing text.");
        Check(
            UsagePopup.ResolvePacingColor(0) == Color.LimeGreen,
            "Non-negative weekly allowance left did not produce green pacing text.");
        Check(
            UsagePopup.ResolvePacingColor(null) == Color.Gray,
            "Unavailable weekly allowance left did not produce gray pacing text.");
        Check(
            UsagePopup.FormatWeeklyLeft(reading with { RemainingPercent = null }, now)
                == "Left unavailable",
            "Missing weekly percentage did not make allowance left unavailable.");
    }

    /// <summary>
    /// Verifies that a user close hides the reusable popup instead of disposing it.
    /// </summary>
    private static void TestPopupReopen()
    {
        string directory = Path.Combine(Path.GetTempPath(), $"CodexMonitor-Panel-{Guid.NewGuid():N}");
        try
        {
            PanelAppearanceStore settings = new(Path.Combine(directory, "appearance.json"));
            Check(settings.Load().Opacity == 75, "First use did not default to 75 percent opacity.");
            settings.Save(new PanelAppearance(true, 75));
            using UsagePopup popup = new(settings);
            popup.Location = new Point(80, 80);
            popup.Show();
            Check(popup.Text == "AI Monitor", "The panel title was not updated.");
            DateTimeOffset now = DateTimeOffset.Now;
            UsageSnapshot claude = new(new LimitReading(LimitState.Available, 74, now.AddHours(2)),
                new LimitReading(LimitState.Available, 30, now.AddDays(2)), now, null);
            popup.UpdateClaudeSnapshot(claude, refreshing: false, [new UsageHistoryPoint(now, 30)]);
            UsageSnapshot codex = new(new LimitReading(LimitState.Unavailable, null, null),
                new LimitReading(LimitState.Available, 64, now.AddDays(3)), now, null);
            popup.UpdateSnapshot(codex, refreshing: false,
                [new UsageHistoryPoint(now.AddDays(-2), 95), new UsageHistoryPoint(now.AddDays(-1), 78),
                 new UsageHistoryPoint(now, 64)]);
            Check(popup.AccessibilityObject.Description?.Contains("Claude 5-hour 74% left") == true,
                "The custom panel did not expose Claude quota.");
            TaskTokens tokens = new(300, 120, 30, 8, 330);
            DesktopTask[] tasks = Enumerable.Range(0, 25)
                .Select(index => new DesktopTask($"Finished task {index}", now.AddMinutes(-index), tokens, null)).ToArray();
            popup.UpdateTasks(new DesktopTaskScan(tasks, UnreadableFiles: 0), scanning: false);
            popup.UpdateTasks(new DesktopTaskScan([new DesktopTask("Claude task", now, tokens, null)], 0),
                scanning: false, UsageProvider.Claude);
            AccessibleObject list = PanelChild(popup, "Completed Codex Desktop tasks");
            Check(list.GetChild(0)?.Description?.Contains("330 tokens") == true,
                "The custom task row did not expose its token breakdown.");
            list.GetChild(0)!.DoDefaultAction();
            ReplayPanelKey(popup, Keys.End);
            Check(list.GetSelected()?.Name == "Finished task 24",
                "Keyboard selection did not scroll to the last task.");

            using Bitmap light = popup.DrawFrame(new Size(552, 566), 96);
            Check(light.GetPixel(5, 225).A is >= 190 and <= 193 && light.GetPixel(50, 178).A == 255,
                "The 75 percent setting did not apply only to the panel background.");
            Check(light.GetPixel(490, 222).A == 255 && light.GetPixel(490, 240).A == 255,
                "The tab header and content are not inside the same card.");
            Check(LayeredPanel.Present(popup.Handle, light), "Windows rejected the per-pixel panel frame.");
            PanelChild(popup, "History").DoDefaultAction();
            using Bitmap history = popup.DrawFrame(new Size(552, 566), 96);
            PanelChild(popup, "Claude").DoDefaultAction();
            using Bitmap claudeHistory = popup.DrawFrame(new Size(552, 566), 96);
            Check(light.GetPixel(44, 56) != claudeHistory.GetPixel(44, 56)
                && light.GetPixel(330, 56) != claudeHistory.GetPixel(330, 56),
                "The thicker service-card outline did not move with the selected provider.");
            PanelChild(popup, "Tasks").DoDefaultAction();
            Check(PanelChild(popup, "Claude").State.HasFlag(AccessibleStates.Checked)
                && PanelChild(popup, "Completed Claude Code tasks").GetChild(0)?.Name == "Claude task",
                "Selecting Claude did not switch to its task list.");
            AccessibleObject codexControl = PanelChild(popup, "Codex");
            Point codexPoint = popup.PointToClient(new Point(codexControl.Bounds.Left + 5, codexControl.Bounds.Top + 5));
            PanelChild(popup, "Appearance settings").DoDefaultAction();
            Check(popup.AccessibilityObject.GetChildCount() == 4
                && popup.AccessibilityObject.Description == "Appearance settings",
                "The settings card did not isolate accessible controls.");
            ReplayPanelMouse(popup, 0x0201, codexPoint);
            ReplayPanelMouse(popup, 0x0202, codexPoint);
            codexControl.DoDefaultAction();
            Check(popup.AccessibilityObject.Description == "Appearance settings",
                "The obscured provider card accepted input while the settings card was open.");
            PanelChild(popup, "Dark").DoDefaultAction();
            AccessibleObject opacity = PanelChild(popup, "Panel opacity");
            ReplayPanelKey(popup, Keys.Tab);
            Check(popup.AccessibilityObject.GetFocused()?.Name == "Panel opacity",
                "Tab did not move from the theme buttons to the slider.");
            ReplayPanelKey(popup, Keys.Home);
            Check(settings.Load() == new PanelAppearance(false, 20),
                "Keyboard opacity or dark theme did not persist.");
            using Bitmap dark = popup.DrawFrame(new Size(828, 849), 144);
            Check(dark.GetPixel(7, 338).A is > 51 and < 255 && dark.GetPixel(75, 267).A == 255,
                "Dark mode did not draw both the shield and solid foreground at 150 percent DPI.");

            Rectangle slider = opacity.Bounds;
            Point middle = popup.PointToClient(new Point(slider.Left + slider.Width / 2, slider.Top + slider.Height / 2));
            ReplayPanelMouse(popup, 0x0201, middle);
            Check(opacity.Value != "20%" && settings.Load().Opacity == 20, "Dragging did not preview without saving.");
            ReplayPanelKey(popup, Keys.Escape);
            Check(opacity.Value == "20%" && settings.Load().Opacity == 20 && !popup.Capture,
                "Esc did not cancel the opacity drag.");
            ReplayPanelMouse(popup, 0x0201, middle);
            ReplayPanelMouse(popup, 0x0202, middle);
            Check(settings.Load().Opacity > 20 && !popup.Capture, "Releasing the slider did not save the preview.");

            ReplayPanelKey(popup, Keys.End);
            using Bitmap opaque = popup.DrawFrame(new Size(490, 550), 120);
            using Bitmap highContrast = popup.DrawFrame(new Size(490, 550), 120, testHighContrast: true);
            Check(opaque.GetPixel(6, 278).A == 255 && highContrast.GetPixel(6, 278).A == 255,
                "The solid and high-contrast settings did not render at 125 percent DPI.");
            string? previews = Environment.GetEnvironmentVariable("CODEXMONITOR_TEST_PREVIEWS");
            if (!string.IsNullOrEmpty(previews))
            {
                Directory.CreateDirectory(previews);
                light.Save(Path.Combine(previews, "panel-light.png"));
                history.Save(Path.Combine(previews, "panel-history.png"));
                claudeHistory.Save(Path.Combine(previews, "panel-claude-history.png"));
                dark.Save(Path.Combine(previews, "panel-dark.png"));
                opaque.Save(Path.Combine(previews, "panel-narrow.png"));
                highContrast.Save(Path.Combine(previews, "panel-high-contrast.png"));
            }

            ReplayPanelKey(popup, Keys.Escape);
            Check(PanelChild(popup, "Claude").State.HasFlag(AccessibleStates.Checked),
                "Dismissal did not return to the same provider and tab.");
            PanelChild(popup, "Codex").DoDefaultAction();
            popup.Close();
            Check(!popup.IsDisposed && !popup.Visible, "Closing the popup did not hide the reusable panel.");
            popup.Show();
            PanelChild(popup, "Tasks").DoDefaultAction();
            Check(PanelChild(popup, "Completed Codex Desktop tasks").GetSelected()?.Name == "Finished task 24",
                "Reopening the popup lost the selected task.");
            popup.Hide();
            using UsagePopup reopened = new(settings);
            reopened.Show();
            PanelChild(reopened, "Appearance settings").DoDefaultAction();
            Check(PanelChild(reopened, "Panel opacity").Value == "100%"
                && PanelChild(reopened, "Dark").State.HasFlag(AccessibleStates.Checked),
                "Appearance preferences did not reload in a fresh panel.");
            reopened.Hide();
        }
        finally
        {
            if (Directory.Exists(directory)) Directory.Delete(directory, recursive: true);
        }
    }

    private static AccessibleObject PanelChild(UsagePopup popup, string name)
    {
        AccessibleObject panel = popup.AccessibilityObject;
        return Enumerable.Range(0, panel.GetChildCount()).Select(panel.GetChild)
            .Single(child => child?.Name == name)!;
    }

    private static void ReplayPanelKey(UsagePopup popup, Keys key)
    {
        Message message = Message.Create(popup.Handle, 0x0100, (IntPtr)(int)key, IntPtr.Zero);
        Check(popup.PreProcessMessage(ref message), $"The panel did not handle {key}.");
    }

    private static void ReplayPanelMouse(UsagePopup popup, uint message, Point point)
    {
        IntPtr coordinates = (IntPtr)((point.Y << 16) | (point.X & 0xffff));
        SendPanelMessage(popup.Handle, message, message == 0x0201 ? new IntPtr(1) : IntPtr.Zero, coordinates);
    }

    [System.Runtime.InteropServices.DllImport("user32.dll", EntryPoint = "SendMessageW")]
    private static extern IntPtr SendPanelMessage(IntPtr window, uint message, IntPtr wParam, IntPtr lParam);
    /// <summary>
    /// Builds and parses a general Codex response containing up to two windows.
    /// </summary>
    /// <param name="primary">The primary window JSON, or null.</param>
    /// <param name="secondary">The secondary window JSON, or null.</param>
    /// <param name="now">The refresh timestamp.</param>
    /// <returns>The normalized usage snapshot.</returns>
    private static UsageSnapshot Parse(string? primary, string? secondary, DateTimeOffset now)
    {
        List<string> properties = [];
        if (primary is not null)
        {
            properties.Add($"\"primary\":{primary}");
        }

        if (secondary is not null)
        {
            properties.Add($"\"secondary\":{secondary}");
        }

        string response =
            "{\"id\":2,\"result\":{\"rateLimitsByLimitId\":{\"codex\":{"
            + string.Join(',', properties)
            + "}}}}";
        return CodexRateLimitReader.ParseUsageResponse(response, now);
    }

    /// <summary>
    /// Builds one rate-limit window JSON object.
    /// </summary>
    /// <param name="usedPercent">The reported used percentage.</param>
    /// <param name="durationMinutes">The window duration in minutes.</param>
    /// <param name="reset">The Unix reset timestamp.</param>
    /// <returns>The serialized window.</returns>
    private static string Window(int usedPercent, long durationMinutes, long reset) =>
        $"{{\"usedPercent\":{usedPercent},\"windowDurationMins\":{durationMinutes},\"resetsAt\":{reset}}}";

    /// <summary>
    /// Verifies alert thresholds and deduplication across store instances.
    /// </summary>
    /// <param name="now">The timestamp used to create reset cycles.</param>
    private static void TestAlertPersistence(DateTimeOffset now)
    {
        string directory = Path.Combine(Path.GetTempPath(), $"CodexUsageTray-{Guid.NewGuid():N}");
        string path = Path.Combine(directory, "alerts.json");
        try
        {
            LimitReading low = new(LimitState.Available, 20, now.AddHours(1));
            Check(new AlertStateStore(path).ShouldAlert("five-hour", low), "First low alert was suppressed.");
            Check(!new AlertStateStore(path).ShouldAlert("five-hour", low), "Alert was not persisted.");
            Check(
                new AlertStateStore(path).ShouldAlert(
                    "five-hour",
                    low with { ResetsAt = now.AddHours(2) }),
                "A new reset cycle was suppressed.");
            Check(
                !new AlertStateStore(path).ShouldAlert(
                    "weekly",
                    new LimitReading(LimitState.Available, 21, now.AddDays(1))),
                "An alert above the threshold was emitted.");
        }
        finally
        {
            if (Directory.Exists(directory))
            {
                Directory.Delete(directory, recursive: true);
            }
        }
    }

    /// <summary>
    /// Verifies reversible per-user startup registration with an isolated registry value.
    /// </summary>
    private static void TestStartupRegistration()
    {
        string valueName = $"CodexUsageTray.SelfTest.{Guid.NewGuid():N}";
        StartupRegistration registration = new(valueName);
        try
        {
            registration.SetEnabled(false);
            Check(!registration.IsEnabled(), "Startup registration began enabled.");
            registration.SetEnabled(true);
            Check(registration.IsEnabled(), "Startup registration was not enabled.");
            registration.SetEnabled(false);
            Check(!registration.IsEnabled(), "Startup registration was not disabled.");
        }
        finally
        {
            registration.SetEnabled(false);
        }
    }

    /// <summary>
    /// Verifies that a second named mutex detects an existing application instance.
    /// </summary>
    private static void TestDuplicateMutex()
    {
        string name = $"Local\\CodexUsageTray.SelfTest.{Guid.NewGuid():N}";
        using Mutex first = new(true, name, out bool firstCreated);
        using Mutex second = new(true, name, out bool secondCreated);
        Check(firstCreated && !secondCreated, "The duplicate-instance mutex was not detected.");
        first.ReleaseMutex();
    }

    /// <summary>
    /// Throws when a self-test condition is false.
    /// </summary>
    /// <param name="condition">The condition under test.</param>
    /// <param name="message">The failure message.</param>
    private static void Check(bool condition, string message)
    {
        if (!condition)
        {
            throw new InvalidOperationException(message);
        }
    }

    /// <summary>
    /// Verifies that an action throws the requested exception type.
    /// </summary>
    /// <typeparam name="TException">The expected exception type.</typeparam>
    /// <param name="action">The action under test.</param>
    /// <param name="message">The failure message.</param>
    private static void ExpectThrows<TException>(Action action, string message)
        where TException : Exception
    {
        try
        {
            action();
        }
        catch (TException)
        {
            return;
        }

        throw new InvalidOperationException(message);
    }

    /// <summary>
    /// Verifies that an asynchronous action throws the requested exception type.
    /// </summary>
    /// <typeparam name="TException">The expected exception type.</typeparam>
    /// <param name="action">The asynchronous action under test.</param>
    /// <param name="message">The failure message.</param>
    private static async Task ExpectThrowsAsync<TException>(Func<Task> action, string message)
        where TException : Exception
    {
        try
        {
            await action().ConfigureAwait(false);
        }
        catch (TException)
        {
            return;
        }

        throw new InvalidOperationException(message);
    }

    private sealed class BlockingTextReader : TextReader
    {
        /// <summary>
        /// Waits indefinitely until the supplied cancellation token is canceled.
        /// </summary>
        /// <param name="cancellationToken">The cancellation token under test.</param>
        /// <returns>No line; this operation completes only through cancellation.</returns>
        public override async ValueTask<string?> ReadLineAsync(CancellationToken cancellationToken)
        {
            await Task.Delay(Timeout.InfiniteTimeSpan, cancellationToken).ConfigureAwait(false);
            return null;
        }
    }
}
