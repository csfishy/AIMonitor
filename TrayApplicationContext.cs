namespace CodexUsageTray;

internal sealed class TrayApplicationContext : ApplicationContext
{
    private readonly CodexRateLimitReader _reader = new();
    private readonly ClaudeUsageReader _claudeReader = new();
    private readonly DesktopTaskReader _taskReader = new();
    private readonly ClaudeTaskReader _claudeTaskReader = new();
    private readonly AlertStateStore _alertStateStore = new();
    private readonly UsageHistoryStore _usageHistoryStore = new();
    private readonly UsageHistoryStore _claudeHistoryStore = new(Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
        "CodexMonitor", "claude-usage-history.json"));
    private readonly StartupRegistration _startupRegistration = new();
    private readonly CancellationTokenSource _shutdown = new();
    private readonly NotifyIcon _trayIcon = new();
    private readonly ContextMenuStrip _menu = new();
    private readonly ToolStripMenuItem _startupItem = new("Start with Windows");
    private readonly UsagePopup _popup = new();
    private readonly System.Windows.Forms.Timer _pollTimer = new() { Interval = 300_000 };
    private readonly System.Windows.Forms.Timer _taskTimer = new() { Interval = 15_000 };
    private UsageSnapshot _snapshot = UsageSnapshot.Initial();
    private UsageSnapshot _claudeSnapshot = UsageSnapshot.Initial();
    private Icon? _renderedIcon;
    private DateTimeOffset _lastClaudeAttempt;
    private bool _refreshing;
    private bool _refreshingClaude;
    private bool _scanningTasks;

    /// <summary>
    /// Creates the combined tray icon, its menu, and the periodic refresh loop.
    /// </summary>
    internal TrayApplicationContext()
    {
        ToolStripMenuItem refreshItem = new("Refresh");
        ToolStripMenuItem exitItem = new("Exit");
        refreshItem.Click += async (_, _) => await Task.WhenAll(RefreshQuotasAsync(), RefreshTasksAsync());
        exitItem.Click += (_, _) => ExitThread();
        _startupItem.CheckOnClick = true;
        _startupItem.Checked = ReadStartupEnabled();
        _startupItem.Click += (_, _) => SetStartupEnabled(_startupItem.Checked);
        _menu.Items.AddRange([refreshItem, _startupItem, new ToolStripSeparator(), exitItem]);

        _trayIcon.ContextMenuStrip = _menu;
        _trayIcon.MouseClick += (_, eventArgs) =>
        {
            if (eventArgs.Button == MouseButtons.Left)
            {
                ShowPopup();
            }
        };

        UpdateTray();
        _pollTimer.Tick += async (_, _) => await RefreshQuotasAsync();
        _pollTimer.Start();
        _taskTimer.Tick += async (_, _) =>
        {
            if (_popup.Visible)
            {
                await RefreshTasksAsync();
            }
        };
        _taskTimer.Start();
        _ = RefreshQuotasAsync();
    }

    /// <summary>
    /// Reads the current per-user startup-registration state without preventing launch on registry errors.
    /// </summary>
    /// <returns><see langword="true"/> when startup registration is enabled.</returns>
    private bool ReadStartupEnabled()
    {
        try
        {
            return _startupRegistration.IsEnabled();
        }
        catch
        {
            return false;
        }
    }

    /// <summary>
    /// Applies the requested per-user startup-registration state.
    /// </summary>
    /// <param name="enabled">Whether the application should start with Windows.</param>
    private void SetStartupEnabled(bool enabled)
    {
        try
        {
            _startupRegistration.SetEnabled(enabled);
            _startupItem.Checked = _startupRegistration.IsEnabled();
        }
        catch (Exception exception)
        {
            _startupItem.Checked = ReadStartupEnabled();
            MessageBox.Show(
                $"Could not update Windows startup: {exception.Message}",
                "CodexMonitor",
                MessageBoxButtons.OK,
                MessageBoxIcon.Error);
        }
    }

    /// <summary>
    /// Shows the combined popup and requests a fresh snapshot.
    /// </summary>
    private void ShowPopup()
    {
        _popup.UpdateSnapshot(_snapshot, _refreshing, _usageHistoryStore.Points);
        _popup.UpdateClaudeSnapshot(_claudeSnapshot, _refreshingClaude, _claudeHistoryStore.Points);
        _popup.ShowNearTaskbar();
        _ = RefreshCodexAsync();
        if (DateTimeOffset.UtcNow - _lastClaudeAttempt >= TimeSpan.FromMinutes(1))
        {
            _ = RefreshClaudeAsync();
        }

        _ = RefreshTasksAsync();
    }

    private Task RefreshQuotasAsync() => Task.WhenAll(RefreshCodexAsync(), RefreshClaudeAsync());

    private async Task RefreshTasksAsync()
    {
        if (_scanningTasks || _shutdown.IsCancellationRequested)
        {
            return;
        }

        _scanningTasks = true;
        CancellationToken token = _shutdown.Token;
        try
        {
            await Task.WhenAll(ScanCodexTasksAsync(token), ScanClaudeTasksAsync(token));
        }
        finally
        {
            _scanningTasks = false;
        }
    }

    private async Task ScanCodexTasksAsync(CancellationToken token)
    {
        _popup.BeginTaskScan(UsageProvider.Codex);
        IProgress<DesktopTaskScan> progress = new Progress<DesktopTaskScan>(scan =>
        {
            if (!token.IsCancellationRequested)
            {
                _popup.UpdateTasks(scan, scanning: true);
            }
        });

        try
        {
            DesktopTaskScan scan = await Task.Run(() => _taskReader.Scan(token, progress.Report), token);
            if (!token.IsCancellationRequested)
            {
                _popup.UpdateTasks(scan, scanning: false);
            }
        }
        catch (OperationCanceledException) when (token.IsCancellationRequested)
        {
        }
        catch (Exception exception)
        {
            if (!token.IsCancellationRequested)
            {
                _popup.ShowTaskScanError(exception.Message);
            }
        }
    }

    private async Task ScanClaudeTasksAsync(CancellationToken token)
    {
        _popup.BeginTaskScan(UsageProvider.Claude);
        try
        {
            DesktopTaskScan scan = await Task.Run(() => _claudeTaskReader.Scan(token), token);
            if (!token.IsCancellationRequested)
            {
                _popup.UpdateTasks(scan, scanning: false, UsageProvider.Claude);
            }
        }
        catch (OperationCanceledException) when (token.IsCancellationRequested)
        {
        }
        catch (Exception exception)
        {
            if (!token.IsCancellationRequested)
            {
                _popup.ShowTaskScanError(exception.Message, UsageProvider.Claude);
            }
        }
    }

    /// <summary>
    /// Fetches and applies one snapshot while preventing overlapping requests.
    /// </summary>
    private async Task RefreshCodexAsync()
    {
        if (_refreshing || _shutdown.IsCancellationRequested)
        {
            return;
        }

        _refreshing = true;
        _popup.UpdateSnapshot(_snapshot, refreshing: true, _usageHistoryStore.Points);
        try
        {
            _snapshot = await _reader.FetchAsync(_shutdown.Token);
            _usageHistoryStore.Record(_snapshot.Weekly, _snapshot.RefreshedAt);
            UpdateTray();
            ShowLowUsageAlerts(_snapshot);
        }
        catch (OperationCanceledException) when (_shutdown.IsCancellationRequested)
        {
            return;
        }
        catch (Exception exception)
        {
            _snapshot = UsageSnapshot.Error(exception.Message);
            UpdateTray();
        }
        finally
        {
            _refreshing = false;
            if (!_shutdown.IsCancellationRequested)
            {
                _popup.UpdateSnapshot(_snapshot, refreshing: false, _usageHistoryStore.Points);
            }
        }
    }

    private async Task RefreshClaudeAsync()
    {
        if (_refreshingClaude || _shutdown.IsCancellationRequested)
        {
            return;
        }

        _refreshingClaude = true;
        _lastClaudeAttempt = DateTimeOffset.UtcNow;
        CancellationToken token = _shutdown.Token;
        _popup.UpdateClaudeSnapshot(_claudeSnapshot, refreshing: true, _claudeHistoryStore.Points);
        try
        {
            _claudeSnapshot = await _claudeReader.FetchAsync(token);
            _claudeHistoryStore.Record(_claudeSnapshot.Weekly, _claudeSnapshot.RefreshedAt);
        }
        catch (OperationCanceledException) when (token.IsCancellationRequested)
        {
        }
        catch (ClaudeUsageException exception)
        {
            if (exception.CanKeepPrevious)
            {
                DateTimeOffset now = DateTimeOffset.Now;
                _claudeSnapshot = _claudeSnapshot with
                {
                    FiveHour = RemoveExpiredWindow(_claudeSnapshot.FiveHour, now),
                    Weekly = RemoveExpiredWindow(_claudeSnapshot.Weekly, now),
                    ErrorMessage = exception.Message,
                };
            }
            else
            {
                _claudeSnapshot = UsageSnapshot.Error(exception.Message);
            }
        }
        finally
        {
            _refreshingClaude = false;
            if (!token.IsCancellationRequested)
            {
                _popup.UpdateClaudeSnapshot(_claudeSnapshot, refreshing: false, _claudeHistoryStore.Points);
                UpdateTray();
            }
        }
    }

    private static LimitReading RemoveExpiredWindow(LimitReading reading, DateTimeOffset now) =>
        reading.ResetsAt is DateTimeOffset reset && reset <= now
            ? new LimitReading(LimitState.Unavailable, null, null)
            : reading;

    private void UpdateTray()
    {
        Icon icon = TrayIconRenderer.Render(TrayWindow(_snapshot).Reading, TrayWindow(_claudeSnapshot).Reading);
        Icon? previous = _renderedIcon;
        _renderedIcon = icon;
        _trayIcon.Icon = icon;
        _trayIcon.Text = FormatTooltip(_snapshot, _claudeSnapshot);
        _trayIcon.Visible = true;
        previous?.Dispose();
    }

    private static (string Name, LimitReading Reading) TrayWindow(UsageSnapshot snapshot) =>
        snapshot.Weekly.State == LimitState.Available || snapshot.FiveHour.State != LimitState.Available
            ? ("7d", snapshot.Weekly)
            : ("5h", snapshot.FiveHour);

    internal static string FormatTooltip(UsageSnapshot codex, UsageSnapshot claude) =>
        $"{FormatTrayWindow("Codex", codex)}\n{FormatTrayWindow("Claude", claude)}";

    private static string FormatTrayWindow(string provider, UsageSnapshot snapshot)
    {
        (string name, LimitReading reading) = TrayWindow(snapshot);
        if (reading.State != LimitState.Available || reading.RemainingPercent is not int remaining)
        {
            return $"{provider} N/A";
        }

        string reset = reading.ResetsAt is DateTimeOffset time
            ? $" · {time.ToLocalTime():MM/dd HH:mm}"
            : string.Empty;
        string stale = snapshot.ErrorMessage is null ? string.Empty : "*";
        return $"{provider} {name} {remaining}%{stale}{reset}";
    }

    /// <summary>
    /// Shows each low-usage balloon at most once for its reset cycle.
    /// </summary>
    /// <param name="snapshot">The newly fetched usage snapshot.</param>
    private void ShowLowUsageAlerts(UsageSnapshot snapshot)
    {
        ShowLowUsageAlert(_trayIcon, "five-hour", "5-hour", snapshot.FiveHour);
        ShowLowUsageAlert(_trayIcon, "weekly", "weekly", snapshot.Weekly);
    }

    /// <summary>
    /// Shows one native warning balloon when persistence indicates it is due.
    /// </summary>
    /// <param name="icon">The owning tray icon.</param>
    /// <param name="windowKey">The persistence key for the limit window.</param>
    /// <param name="displayName">The user-facing limit-window name.</param>
    /// <param name="reading">The normalized limit reading.</param>
    private void ShowLowUsageAlert(
        NotifyIcon icon,
        string windowKey,
        string displayName,
        LimitReading reading)
    {
        if (!_alertStateStore.ShouldAlert(windowKey, reading))
        {
            return;
        }

        icon.ShowBalloonTip(
            5_000,
            $"Codex {displayName} limit low",
            $"{reading.RemainingPercent}% remains until this limit resets.",
            ToolTipIcon.Warning);
    }

    /// <summary>
    /// Stops polling, hides the tray icons, and releases all owned resources.
    /// </summary>
    protected override void ExitThreadCore()
    {
        _pollTimer.Stop();
        _taskTimer.Stop();
        _shutdown.Cancel();
        _trayIcon.Visible = false;
        _pollTimer.Dispose();
        _taskTimer.Dispose();
        _popup.Dispose();
        _trayIcon.Dispose();
        _menu.Dispose();
        _renderedIcon?.Dispose();
        _claudeReader.Dispose();
        _shutdown.Dispose();
        base.ExitThreadCore();
    }
}
