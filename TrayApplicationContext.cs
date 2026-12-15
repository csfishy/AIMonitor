namespace CodexUsageTray;

internal sealed class TrayApplicationContext : ApplicationContext
{
    private readonly CodexRateLimitReader _reader = new();
    private readonly ClaudeUsageReader _claudeReader = new(renew: ClaudeCliRenewal.RunAsync);
    private readonly DesktopTaskReader _taskReader = new();
    private readonly ClaudeTaskReader _claudeTaskReader = new();
    private readonly AlertStateStore _alertStateStore = new();
    private readonly UsageHistoryStore _usageHistoryStore = new();
    private readonly UsageHistoryStore _claudeHistoryStore = new(AppData.FilePath(AppData.ClaudeHistory));
    private readonly StartupRegistration _startupRegistration = new();
    private readonly CancellationTokenSource _shutdown = new();
    private readonly NotifyIcon _trayIcon = new();
    private readonly ContextMenuStrip _menu = new();
    private readonly ToolStripMenuItem _startupItem = new();
    private readonly ToolStripMenuItem _refreshItem = new();
    private readonly ToolStripMenuItem _exitItem = new();
    private readonly UsagePopup _popup = new();
    private readonly System.Windows.Forms.Timer _pollTimer = new() { Interval = 300_000 };
    private readonly System.Windows.Forms.Timer _taskTimer = new() { Interval = 15_000 };
    // The desktop usage label is only present while the Code tab is on screen, so sample it
    // often while the API is failing and remember the last value it showed.
    private readonly System.Windows.Forms.Timer _desktopUsageTimer = new() { Interval = 20_000 };
    private DesktopUsageReading? _lastDesktopUsage;
    private DateTimeOffset _lastDesktopUsageAt;
    private bool _readingDesktopUsage;
    private string? _claudeApiError;
    private UsageSnapshot _snapshot = UsageSnapshot.Initial();
    private UsageSnapshot _claudeSnapshot = UsageSnapshot.Initial();
    private Icon? _renderedIcon;
    private DateTimeOffset _lastClaudeAttempt;
    private bool _refreshing;
    private bool _refreshingClaude;
    private bool _scanningTasks;
    private DesktopCompanions? _companions;

    /// <summary>
    /// Creates the combined tray icon, its menu, and the periodic refresh loop.
    /// </summary>
    internal TrayApplicationContext()
    {
        _popup.LanguageChanged += UpdateLanguage;
        UpdateLanguage();
        _refreshItem.Click += async (_, _) => await Task.WhenAll(RefreshQuotasAsync(), RefreshTasksAsync());
        _exitItem.Click += (_, _) => ExitThread();
        _startupItem.CheckOnClick = true;
        _startupItem.Checked = ReadStartupEnabled();
        _startupItem.Click += (_, _) => SetStartupEnabled(_startupItem.Checked);
        _menu.Items.AddRange([_refreshItem, _startupItem, new ToolStripSeparator(), _exitItem]);

        _popup.QuotaRefreshRequested += provider =>
        {
            _ = provider == UsageProvider.Codex ? RefreshCodexAsync() : RefreshClaudeAsync();
        };
        _trayIcon.ContextMenuStrip = _menu;
        _trayIcon.MouseClick += (_, eventArgs) =>
        {
            if (eventArgs.Button == MouseButtons.Left)
            {
                ShowPopup();
            }
        };

        UpdateTray();
        _popup.DesktopCompanionsChanged += () => UpdateCompanions(welcome: true);
        _popup.CompanionSoundsChanged += () => _companions?.SetSounds(_popup.CompanionSounds);
        UpdateCompanions(welcome: false);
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
        _desktopUsageTimer.Tick += async (_, _) => await SampleDesktopUsageAsync();
        _desktopUsageTimer.Start();
        _ = RefreshQuotasAsync();
    }

    private void UpdateCompanions(bool welcome)
    {
        if (_popup.DesktopCompanions)
        {
            if (_companions != null) return;
            _companions = new DesktopCompanions(_trayIcon, () => _popup.Language, () => _popup.IdleCompanionLimit);
            _companions.SetSounds(_popup.CompanionSounds);
            _companions.Start(welcome);
        }
        else
        {
            _companions?.Dispose();
            _companions = null;
        }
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
                T($"Could not update Windows startup: {exception.Message}", "無法更新 Windows 開機啟動設定。"),
                "AI Monitor",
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
        catch (Exception)
        {
            if (!token.IsCancellationRequested)
            {
                _popup.ShowTaskScanError();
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
        catch (Exception)
        {
            if (!token.IsCancellationRequested)
            {
                _popup.ShowTaskScanError(UsageProvider.Claude);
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
            _claudeApiError = null;
            _lastDesktopUsage = null;
            _claudeHistoryStore.Record(_claudeSnapshot.Weekly, _claudeSnapshot.RefreshedAt);
        }
        catch (OperationCanceledException) when (token.IsCancellationRequested)
        {
        }
        catch (ClaudeUsageException exception)
        {
            if (token.IsCancellationRequested) return;
            _claudeApiError = exception.Message;
            DateTimeOffset now = DateTimeOffset.Now;
            if (exception.CanKeepPrevious)
            {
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

            // The desktop app shows one quota window without needing the CLI sign-in.
            bool sampled = await ReadDesktopUsageAsync();
            if (!token.IsCancellationRequested) ApplyDesktopUsage(sampled);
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

    /// <summary>Samples the desktop label while the API is failing, and shows it at once.</summary>
    private async Task SampleDesktopUsageAsync()
    {
        if (_refreshingClaude || _readingDesktopUsage || _claudeApiError is null || _shutdown.IsCancellationRequested)
            return;
        DateTimeOffset attempt = _lastClaudeAttempt;
        bool sampled = await ReadDesktopUsageAsync();
        if (attempt == _lastClaudeAttempt && !_refreshingClaude && !_shutdown.IsCancellationRequested)
        {
            UsageSnapshot previous = _claudeSnapshot;
            ApplyDesktopUsage(sampled);
            if (_claudeSnapshot == previous) return;
            _popup.UpdateClaudeSnapshot(_claudeSnapshot, refreshing: false, _claudeHistoryStore.Points);
            UpdateTray();
        }
    }

    /// <summary>Reads the label if the Code tab is visible; returns whether a new value was read.</summary>
    private async Task<bool> ReadDesktopUsageAsync()
    {
        if (_readingDesktopUsage) return false;
        _readingDesktopUsage = true;
        DateTimeOffset attempt = _lastClaudeAttempt;
        try
        {
            DesktopUsageReading? reading = await Task.Run(ClaudeDesktopUsageReader.TryRead);
            if (_shutdown.IsCancellationRequested || attempt != _lastClaudeAttempt)
                return false;
            DateTimeOffset now = DateTimeOffset.Now;
            if (reading == null || !CanUseDesktopReading(reading, sampled: true, now))
                return false;
            // Sample the label often but keep history at the API's five-minute pace.
            if (reading.Weekly && (_claudeHistoryStore.Points.Count == 0
                || now - _claudeHistoryStore.Points[^1].RecordedAt >= TimeSpan.FromMinutes(5)))
                _claudeHistoryStore.Record(reading.Reading, now);
            _lastDesktopUsage = reading;
            _lastDesktopUsageAt = now;
            return true;
        }
        finally
        {
            _readingDesktopUsage = false;
        }
    }

    /// <summary>Shows the last desktop reading, until the window it describes resets.</summary>
    private void ApplyDesktopUsage(bool sampled)
    {
        DateTimeOffset now = DateTimeOffset.Now;
        DesktopUsageReading? desktop = _lastDesktopUsage;
        if (!CanUseDesktopReading(desktop, sampled, now))
        {
            _lastDesktopUsage = null;
            desktop = null;
        }
        _claudeSnapshot = _claudeSnapshot with
        {
            FiveHour = desktop is { Weekly: false } ? desktop.Reading : RemoveExpiredWindow(_claudeSnapshot.FiveHour, now),
            Weekly = desktop is { Weekly: true } ? desktop.Reading : RemoveExpiredWindow(_claudeSnapshot.Weekly, now),
            RefreshedAt = desktop != null ? _lastDesktopUsageAt : _claudeSnapshot.RefreshedAt,
            ErrorMessage = desktop != null ? ClaudeDesktopUsageReader.FallbackMessage : _claudeApiError,
        };
    }

    internal static bool CanUseDesktopReading(DesktopUsageReading? desktop, bool sampled, DateTimeOffset now) =>
        desktop is { Reading.State: LimitState.Available }
        && (desktop.Reading.ResetsAt is DateTimeOffset reset ? reset > now : sampled);

    private static LimitReading RemoveExpiredWindow(LimitReading reading, DateTimeOffset now) =>
        reading.ResetsAt is DateTimeOffset reset && reset > now
            ? reading
            : new LimitReading(LimitState.Unavailable, null, null);

    private string T(string english, string chinese) => new UiText(_popup.Language).Pick(english, chinese);

    private void UpdateLanguage()
    {
        _refreshItem.Text = T("Refresh", "重新整理");
        _startupItem.Text = T("Start with Windows", "隨 Windows 啟動");
        _exitItem.Text = T("Exit", "結束");
        _trayIcon.Text = FormatTooltip(_snapshot, _claudeSnapshot, _popup.Language);
    }

    private void UpdateTray()
    {
        Icon icon = TrayIconRenderer.Render(TrayWindow(_snapshot).Reading, TrayWindow(_claudeSnapshot).Reading);
        Icon? previous = _renderedIcon;
        _renderedIcon = icon;
        _trayIcon.Icon = icon;
        _trayIcon.Text = FormatTooltip(_snapshot, _claudeSnapshot, _popup.Language);
        _trayIcon.Visible = true;
        previous?.Dispose();
    }

    private static (string Name, LimitReading Reading) TrayWindow(UsageSnapshot snapshot) =>
        snapshot.Weekly.State == LimitState.Available || snapshot.FiveHour.State != LimitState.Available
            ? ("7d", snapshot.Weekly)
            : ("5h", snapshot.FiveHour);

    internal static string FormatTooltip(UsageSnapshot codex, UsageSnapshot claude, UiLanguage language = UiLanguage.English)
    {
        UiText words = new(language);
        return $"{FormatTrayWindow("Codex", codex, words)}\n{FormatTrayWindow("Claude", claude, words)}";
    }

    private static string FormatTrayWindow(string provider, UsageSnapshot snapshot, UiText words)
    {
        (string name, LimitReading reading) = TrayWindow(snapshot);
        if (reading.State != LimitState.Available || reading.RemainingPercent is not int remaining)
        {
            return $"{provider} {words.Pick("N/A", "無資料")}";
        }

        string reset = reading.ResetsAt is DateTimeOffset time
            ? $" · {time.ToLocalTime():MM/dd HH:mm}"
            : string.Empty;
        string stale = snapshot.ErrorMessage is null ? string.Empty : "*";
        string window = name == "7d" ? words.Pick("7d", "每週") : words.Pick("5h", "5小時");
        return $"{provider} {window} {remaining}%{stale}{reset}";
    }

    /// <summary>
    /// Shows each low-usage balloon at most once for its reset cycle.
    /// </summary>
    /// <param name="snapshot">The newly fetched usage snapshot.</param>
    private void ShowLowUsageAlerts(UsageSnapshot snapshot)
    {
        ShowLowUsageAlert(_trayIcon, "five-hour", T("5-hour", "5 小時"), snapshot.FiveHour);
        ShowLowUsageAlert(_trayIcon, "weekly", T("weekly", "每週"), snapshot.Weekly);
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
            T($"Codex {displayName} limit low", $"Codex {displayName}額度即將用完"),
            T($"{reading.RemainingPercent}% remains until this limit resets.", $"重置前剩餘 {reading.RemainingPercent}% 額度。"),
            ToolTipIcon.Warning);
    }

    /// <summary>
    /// Stops polling, hides the tray icons, and releases all owned resources.
    /// </summary>
    protected override void ExitThreadCore()
    {
        _pollTimer.Stop();
        _taskTimer.Stop();
        _desktopUsageTimer.Stop();
        _shutdown.Cancel();
        _companions?.Dispose();
        _trayIcon.Visible = false;
        _pollTimer.Dispose();
        _taskTimer.Dispose();
        _desktopUsageTimer.Dispose();
        _popup.Dispose();
        _trayIcon.Dispose();
        _menu.Dispose();
        _renderedIcon?.Dispose();
        _claudeReader.Dispose();
        _shutdown.Dispose();
        base.ExitThreadCore();
    }
}
