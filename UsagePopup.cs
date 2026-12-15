using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Drawing.Text;

namespace CodexUsageTray;

internal sealed partial class UsagePopup : Form
{
    private const int IdealWidth = 552;
    private const int IdealHeight = 566;
    private const int RowHeight = 28;

    private enum Part { Settings, Codex, Claude, Tasks, History, TaskList, Scroll, AllHistory, Copy, Csv,
        Light, Dark, English, Chinese, Opacity, DesktopCompanions, CompanionSounds, IdleCompanionLimit, Done,
        CodexHelp, ClaudeHelp, GuideDocs, GuideCopy, GuideRetry }

    private readonly record struct Target(Part Part, Rectangle Bounds, string Name, bool Enabled = true);
    private sealed record PanelLayout(Rectangle Surface, Rectangle Codex, Rectangle Claude, Rectangle ContentCard,
        Rectangle Body, Rectangle Rows, Rectangle Chart, Rectangle Settings, Target[] Background, Target[] Targets)
    {
        internal int PageSize => Math.Max(1, Rows.Height / RowHeight);
    }

    private sealed class TaskPane(string provider)
    {
        internal readonly string Provider = provider;
        internal IReadOnlyList<DesktopTask> Rows = [];
        internal bool Scanning = true;
        internal int Unreadable;
        internal bool ScanFailed;
        internal int Offset;
        internal int Selection = -1;
    }

    private readonly PanelAppearanceStore _appearanceStore;
    private readonly System.Windows.Forms.Timer _countdown = new() { Interval = 1_000 };
    private PanelAppearance _appearance;
    private UsageSnapshot _snapshot = UsageSnapshot.Initial();
    private UsageSnapshot _claudeSnapshot = UsageSnapshot.Initial();
    private IReadOnlyList<UsageHistoryPoint> _history = [];
    private IReadOnlyList<UsageHistoryPoint> _claudeHistory = [];
    private readonly TaskPane _codexTasks = new("Codex Desktop");
    private readonly TaskPane _claudeTasks = new("Claude Code");
    private UsageProvider _provider;
    private TaskPane ActiveTasks => _provider == UsageProvider.Claude ? _claudeTasks : _codexTasks;
    private UsageSnapshot ActiveQuota => _provider == UsageProvider.Claude ? _claudeSnapshot : _snapshot;
    private IReadOnlyList<UsageHistoryPoint> ActiveHistory => _provider == UsageProvider.Claude ? _claudeHistory : _history;
    private bool _appearanceSaveFailed;
    private Part _tab = Part.Tasks;
    private bool _settingsOpen;
    private Part? _hover;
    private Part? _pressed;
    private Part? _focus;
    private bool _keyboardFocus;
    private int? _sliderBeforeDrag;
    private int _scrollGrab;
    private bool _allHistory;
    private bool _refreshing;
    private bool _refreshingClaude;
    private bool _dialogOpen;
    private bool _ready;

    internal UiLanguage Language => _appearance.Language;
    internal event Action? LanguageChanged;
    internal bool DesktopCompanions => _appearance.DesktopCompanions;
    internal bool CompanionSounds => _appearance.CompanionSounds;
    // A transient slider preview must never dismiss result cards if a task starts mid-drag.
    internal int IdleCompanionLimit => _pressed == Part.IdleCompanionLimit && _sliderBeforeDrag is int saved
        ? saved : _appearance.IdleCompanionLimit;
    internal event Action? DesktopCompanionsChanged;
    internal event Action? CompanionSoundsChanged;
    private string CompanionDescription => T("Show a companion for each active agent.", "AI 執行任務時，在桌面顯示互動精靈。");
    private string CompanionSoundsDescription => CompanionSounds && !DesktopCompanions
        ? T("Enable desktop companions to hear sounds.", "啟用桌面互動後，精靈才會播放音效。")
        : T("Cues for arrival, work, finish and reminders.", "飛出、工作、完工或提醒時播放音效。");
    private string IdleLimitDescription => T("At task start or finish, close the oldest extras first.",
        "任務開始或結束時，超過上限就先收起最早完成的精靈。");
    private UiText Words => new(Language);
    private string T(string english, string chinese) => Words.Pick(english, chinese);

    internal UsagePopup(PanelAppearanceStore? appearanceStore = null)
    {
        _appearanceStore = appearanceStore ?? new PanelAppearanceStore();
        _appearance = _appearanceStore.Load();
        Text = "AI Monitor";
        AccessibleName = Text;
        AutoScaleMode = AutoScaleMode.None;
        ClientSize = new Size(IdealWidth, IdealHeight);
        FormBorderStyle = FormBorderStyle.None;
        ShowInTaskbar = false;
        StartPosition = FormStartPosition.Manual;
        TopMost = true;
        SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.Selectable, true);
        _countdown.Tick += (_, _) => Present();
        _ready = true;
    }

    protected override CreateParams CreateParams
    {
        get
        {
            CreateParams parameters = base.CreateParams;
            parameters.ExStyle |= 0x00080000 | 0x00000080;
            return parameters;
        }
    }

    internal void ShowNearTaskbar()
    {
        Screen screen = Screen.FromPoint(Cursor.Position);
        Rectangle work = screen.WorkingArea;
        if (!Visible)
        {
            Location = new Point(work.Right - 40, work.Bottom - 40);
            _ = Handle;
        }

        float dpi = DeviceDpi / 96f;
        Size = new Size(Math.Min((int)Math.Round(IdealWidth * dpi), work.Width - 16),
            Math.Min((int)Math.Round(IdealHeight * dpi), work.Height - 16));
        Location = new Point(work.Right - Width - 8, work.Bottom - Height - 8);
        Show();
        Activate();
        Present();
    }

    internal void UpdateSnapshot(UsageSnapshot snapshot, bool refreshing, IReadOnlyList<UsageHistoryPoint> history)
    {
        _snapshot = snapshot;
        _refreshing = refreshing;
        _history = history.ToArray();
        if (_setupGuide == UsageProvider.Codex) AccessibilityNotifyClients(AccessibleEvents.DescriptionChange, -1);
        Present();
    }

    internal void UpdateClaudeSnapshot(UsageSnapshot snapshot, bool refreshing,
        IReadOnlyList<UsageHistoryPoint>? history = null)
    {
        _claudeSnapshot = snapshot;
        _refreshingClaude = refreshing;
        if (history is not null) _claudeHistory = history.ToArray();
        if (_setupGuide == UsageProvider.Claude) AccessibilityNotifyClients(AccessibleEvents.DescriptionChange, -1);
        Present();
    }

    internal void BeginTaskScan(UsageProvider provider)
    {
        TaskPane pane = provider == UsageProvider.Claude ? _claudeTasks : _codexTasks;
        if (pane.Rows.Count == 0)
        {
            pane.Scanning = true;
            pane.ScanFailed = false;
            if (provider == _provider) Present();
        }
    }

    internal void UpdateTasks(DesktopTaskScan scan, bool scanning, UsageProvider provider = UsageProvider.Codex)
    {
        TaskPane pane = provider == UsageProvider.Claude ? _claudeTasks : _codexTasks;
        if (scanning && scan.Tasks.Count < pane.Rows.Count)
        {
            return;
        }

        if (!pane.Rows.SequenceEqual(scan.Tasks))
        {
            DesktopTask? selected = pane.Selection >= 0 ? pane.Rows[pane.Selection] : null;
            DesktopTask? first = pane.Offset < pane.Rows.Count ? pane.Rows[pane.Offset] : null;
            pane.Rows = scan.Tasks;
            pane.Selection = FindTask(pane, selected);
            pane.Offset = first is null || pane.Offset == 0 ? 0 : Math.Max(0, FindTask(pane, first));
            pane.Offset = Math.Min(pane.Offset, Math.Max(0, pane.Rows.Count - LayoutPanel().PageSize));
            if (provider == _provider && !OverlayOpen) AccessibilityNotifyClients(AccessibleEvents.Reorder, -1);
        }

        pane.Scanning = scanning;
        pane.Unreadable = scan.UnreadableFiles;
        pane.ScanFailed = false;
        if (provider == _provider) Present();
    }

    private static int FindTask(TaskPane pane, DesktopTask? old)
    {
        if (old is not null)
        {
            for (int index = 0; index < pane.Rows.Count; index++)
            {
                DesktopTask task = pane.Rows[index];
                if (task.CompletedAt == old.CompletedAt && task.Prompt == old.Prompt) return index;
            }
        }

        return -1;
    }

    private string TaskStatus(TaskPane pane)
    {
        int count = pane.Rows.Count;
        if (pane.ScanFailed) return T("Could not read local tasks. Try refreshing.", "無法讀取本機任務，請嘗試重新整理。");
        if (pane.Scanning) return count == 0
            ? T($"Scanning local {pane.Provider} records…", $"正在讀取本機的 {pane.Provider} 紀錄…")
            : T($"Scanning local records… {count:N0} completed", $"正在讀取本機紀錄…已找到 {count:N0} 筆完成的任務");
        if (pane.Unreadable > 0) return T($"{count:N0} completed · {pane.Unreadable:N0} records unavailable",
            $"已完成 {count:N0} 筆 · {pane.Unreadable:N0} 份紀錄無法讀取");
        return count == 0 ? T($"No completed {pane.Provider} tasks found.", $"找不到已完成的 {pane.Provider} 任務。")
            : T($"{count:N0} completed · Select a task for its token breakdown", $"已完成 {count:N0} 筆 · 選取任務可查看用量明細");
    }

    internal void ShowTaskScanError(UsageProvider provider = UsageProvider.Codex)
    {
        TaskPane pane = provider == UsageProvider.Claude ? _claudeTasks : _codexTasks;
        pane.ScanFailed = true;
        pane.Scanning = false;
        if (provider == _provider) Present();
    }

    protected override void OnVisibleChanged(EventArgs e)
    {
        base.OnVisibleChanged(e);
        if (!_ready) return;
        _countdown.Enabled = Visible;
        if (Visible) Present();
        else
        {
            ResetPointer(cancel: true);
            if (_settingsOpen) _focus = Part.Settings;
            _settingsOpen = false;
            if (!_keepGuideOnHide) _setupGuide = null;
            _keepGuideOnHide = false;
        }
    }

    protected override void OnDeactivate(EventArgs e)
    {
        base.OnDeactivate(e);
        if (!_dialogOpen) Hide();
    }

    protected override void OnFormClosing(FormClosingEventArgs e)
    {
        if (e.CloseReason == CloseReason.UserClosing)
        {
            e.Cancel = true;
            Hide();
            return;
        }

        base.OnFormClosing(e);
    }

    protected override void OnDpiChanged(DpiChangedEventArgs e)
    {
        base.OnDpiChanged(e);
        Present();
    }

    protected override void OnResize(EventArgs e)
    {
        base.OnResize(e);
        Present();
    }

    protected override void OnSystemColorsChanged(EventArgs e)
    {
        base.OnSystemColorsChanged(e);
        Present();
    }

    protected override void WndProc(ref Message message)
    {
        base.WndProc(ref message);
        if (message.Msg is 0x001A or 0x031A) Present();
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        if (!Present() && _ready && ClientSize.Width > 0 && ClientSize.Height > 0)
        {
            using Bitmap frame = DrawFrame(ClientSize, DeviceDpi);
            e.Graphics.DrawImageUnscaled(frame, Point.Empty);
        }
    }

    protected override void OnPaintBackground(PaintEventArgs e) { }

    protected override void Dispose(bool disposing)
    {
        if (disposing)
        {
            ResetPointer(cancel: false);
            _countdown.Dispose();
        }

        base.Dispose(disposing);
    }

    private bool Present()
    {
        if (!_ready || !Visible || !IsHandleCreated || ClientSize.Width < 1 || ClientSize.Height < 1)
        {
            return false;
        }

        using Bitmap frame = DrawFrame(ClientSize, DeviceDpi);
        return LayeredPanel.Present(Handle, frame);
    }

    private static float SurfaceScale(Size size, int dpi) =>
        Math.Min(dpi / 96f, Math.Min(size.Width / 352f, size.Height / 450f));

    private Point LogicalPoint(Point point)
    {
        float scale = SurfaceScale(ClientSize, DeviceDpi);
        return new Point((int)(point.X / scale), (int)(point.Y / scale));
    }

    private PanelLayout LayoutPanel() => LayoutPanel(ClientSize, DeviceDpi, SystemInformation.HighContrast);

    private PanelLayout LayoutPanel(Size size, int dpi, bool highContrast)
    {
        float scale = SurfaceScale(size, dpi);
        int width = (int)(size.Width / scale);
        int height = (int)(size.Height / scale);
        int cardWidth = (width - 42) / 2;
        Rectangle codex = new(14, 55, cardWidth, 138);
        Rectangle claude = new(28 + cardWidth, 55, cardWidth, 138);
        Rectangle contentCard = new(14, 203, width - 28, height - 257);
        Rectangle body = Rectangle.FromLTRB(contentCard.Left, contentCard.Top + 42,
            contentCard.Right, contentCard.Bottom);
        Rectangle rows = new(body.X + 9, body.Y + 32, body.Width - 22,
            Math.Max(RowHeight, ((body.Height - 88) / RowHeight) * RowHeight));
        Rectangle chart = new(body.X + 10, body.Y + 9, body.Width - 20, Math.Max(55, body.Height - 83));
        List<Target> targets =
        [
            new(Part.Settings, new Rectangle(width - 48, 12, 34, 34), T("Appearance settings", "外觀與語言設定")),
            new(Part.Codex, codex, "Codex"),
            new(Part.Claude, claude, "Claude"),
            new(Part.Tasks, new Rectangle(contentCard.X + 10, contentCard.Y + 5, 82, 33), T("Tasks", "任務")),
            new(Part.History, new Rectangle(contentCard.X + 93, contentCard.Y + 5, 82, 33), T("History", "額度歷史")),
        ];
        if (_tab == Part.Tasks)
        {
            targets.Add(new(Part.TaskList, rows, T($"Completed {ActiveTasks.Provider} tasks", $"已完成的 {ActiveTasks.Provider} 任務")));
            if (ActiveTasks.Rows.Count > rows.Height / RowHeight)
            {
                targets.Add(new(Part.Scroll, new Rectangle(rows.Right, rows.Y, 12, rows.Height), T("Task scrollbar", "任務捲軸")));
            }
        }
        else
        {
            int bottom = body.Bottom - 35;
            targets.Add(new(Part.AllHistory, new Rectangle(body.X + 10, bottom, 82, 26), T("All data", "所有資料")));
            targets.Add(new(Part.Copy, new Rectangle(body.X + 98, bottom, 82, 26), T("Copy PNG", "複製 PNG")));
            targets.Add(new(Part.Csv, new Rectangle(body.X + 186, bottom, 104, 26), T("Download CSV", "下載 CSV")));
        }
        AddSetupEntry(targets, codex, UsageProvider.Codex);
        AddSetupEntry(targets, claude, UsageProvider.Claude);
        Rectangle settings = Rectangle.Empty;
        Target[] background = targets.ToArray();
        Target[] active = background;
        if (_settingsOpen)
        {
            int card = Math.Min(388, width - 36);
            const int settingsHeight = 428;
            settings = new Rectangle((width - card) / 2, (height - settingsHeight) / 2, card, settingsHeight);
            // Keep the card within the smallest supported height by sharing one row for theme and language.
            int choiceWidth = (card / 2 - 30) / 2;
            int themeX = settings.Left + 16;
            int languageX = settings.Left + card / 2 + 8;
            Rectangle Choice(int x) => new(x, settings.Y + 76, choiceWidth, 29);
            active =
            [
                new(Part.Light, Choice(themeX), T("Light", "淺色"), !highContrast),
                new(Part.Dark, Choice(themeX + choiceWidth + 6), T("Dark", "深色"), !highContrast),
                new(Part.English, Choice(languageX), "English"),
                new(Part.Chinese, Choice(languageX + choiceWidth + 6), "繁體中文"),
                new(Part.Opacity, new Rectangle(settings.X + 16, settings.Y + 136, settings.Width - 77, 30),
                    T("Panel opacity", "面板不透明度"), !highContrast),
                new(Part.DesktopCompanions, new Rectangle(settings.X + 10, settings.Y + 172, settings.Width - 20, 48),
                    T("Desktop companions", "啟用桌面互動")),
                new(Part.CompanionSounds, new Rectangle(settings.X + 10, settings.Y + 224, settings.Width - 20, 48),
                    T("Companion sounds", "精靈音效")),
                new(Part.IdleCompanionLimit, new Rectangle(settings.X + 16, settings.Y + 306, settings.Width - 77, 30),
                    T("Idle companion limit", "閒置主精靈上限")),
                new(Part.Done, new Rectangle(settings.Right - 91, settings.Bottom - 45, 75, 30), T("Done", "完成")),
            ];
        }

        else if (_setupGuide is UsageProvider guide)
        {
            int card = Math.Min(422, width - 36);
            settings = new Rectangle((width - card) / 2, (height - 287) / 2, card, 287);
            active = SetupGuideTargets(settings, guide);
        }

        return new PanelLayout(new Rectangle(0, 0, width, height), codex, claude, contentCard,
            body, rows, chart, settings, background, active);
    }

    private PanelPalette CurrentPalette() => PanelPalette.Create(_appearance.Light, SystemInformation.HighContrast);

    internal Bitmap DrawFrame(Size size, int dpi, bool? testHighContrast = null)
    {
        bool highContrast = testHighContrast ?? SystemInformation.HighContrast;
        PanelPalette palette = PanelPalette.Create(_appearance.Light, highContrast);
        PanelLayout layout = LayoutPanel(size, dpi, highContrast);
        Bitmap frame = new(size.Width, size.Height, PixelFormat.Format32bppPArgb);
        using Graphics graphics = Graphics.FromImage(frame);
        graphics.ScaleTransform(SurfaceScale(size, dpi), SurfaceScale(size, dpi));
        graphics.SmoothingMode = SmoothingMode.AntiAlias;
        graphics.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
        int alpha = highContrast ? 255 : (255 * _appearance.Opacity + 50) / 100;
        Box(graphics, Rectangle.Inflate(layout.Surface, -1, -1), 12,
            Color.FromArgb(alpha, palette.Surface), palette.Edge);
        // Keep the title and status ink readable over any desktop background.
        Box(graphics, new Rectangle(14, 12, 175, 33), 7, palette.Field);
        Ink(graphics, "AI Monitor", new Rectangle(23, 12, 158, 33), palette.Ink, 19, bold: true);

        DrawQuota(graphics, layout.Codex, "Codex", _snapshot, palette, palette.Accent, highContrast,
            Part.Codex, _provider == UsageProvider.Codex);
        DrawQuota(graphics, layout.Claude, "Claude", _claudeSnapshot, palette,
            highContrast ? palette.Accent : palette.Warning, highContrast, Part.Claude,
            _provider == UsageProvider.Claude);
        Box(graphics, layout.ContentCard, 9, palette.Field, palette.Edge);
        using (Pen divider = new(palette.Edge))
        {
            int headerBottom = layout.Body.Top - 4;
            graphics.DrawLine(divider, layout.ContentCard.Left + 10, headerBottom,
                layout.ContentCard.Right - 10, headerBottom);
        }
        switch (_tab)
        {
            case Part.Tasks: DrawTasks(graphics, layout, palette); break;
            case Part.History: DrawHistoryPage(graphics, layout, palette); break;
        }

        foreach (Target target in layout.Background)
        {
            if (target.Part is Part.TaskList or Part.Scroll or Part.Codex or Part.Claude) continue;
            if (target.Part is Part.Tasks or Part.History) DrawTab(graphics, target, palette);
            else DrawButton(graphics, target, palette, target.Part == Part.AllHistory && _allHistory);
        }

        Rectangle status = new(14, layout.Body.Bottom + 7, layout.Body.Width, 38);
        Box(graphics, status, 7, palette.Field);
        DrawStatus(graphics, new Rectangle(status.X + 9, status.Y + 2, status.Width - 18, 17),
            "Codex", _snapshot, _refreshing, palette);
        DrawStatus(graphics, new Rectangle(status.X + 9, status.Y + 19, status.Width - 18, 17),
            "Claude", _claudeSnapshot, _refreshingClaude, palette);
        if (OverlayOpen)
        {
            Box(graphics, Rectangle.Inflate(layout.Surface, -1, -1), 12,
                Color.FromArgb(highContrast ? 110 : 158, Color.Black));
            if (_setupGuide is UsageProvider guide) DrawSetupGuide(graphics, layout.Settings, palette, guide);
            else DrawAppearance(graphics, layout, palette, highContrast);
            foreach (Target target in layout.Targets)
            {
                if (target.Part is Part.Opacity or Part.IdleCompanionLimit) continue;
                if (target.Part is Part.DesktopCompanions or Part.CompanionSounds)
                {
                    DrawCompanionSwitch(graphics, target, palette);
                    continue;
                }
                bool selected = target.Part == Part.Light && _appearance.Light || target.Part == Part.Dark && !_appearance.Light
                    || target.Part == Part.English && !Words.Chinese || target.Part == Part.Chinese && Words.Chinese;
                DrawButton(graphics, target, palette, selected);
            }
        }
        return frame;
    }

    private void DrawQuota(Graphics graphics, Rectangle bounds, string name, UsageSnapshot snapshot,
        PanelPalette palette, Color accent, bool highContrast, Part part, bool selected)
    {
        bool highlighted = selected || _hover == part || _pressed == part;
        Color fill = _pressed == part ? palette.Selected : palette.Field;
        Box(graphics, bounds, 9, fill, highlighted ? accent : palette.Edge, edgeWidth: selected ? 3 : 1);
        if (_keyboardFocus && _focus == part) FocusOutline(graphics, Rectangle.Inflate(bounds, -5, -5), palette);
        Ink(graphics, name, new Rectangle(bounds.X + 11, bounds.Y + 8, bounds.Width - 22, 22), accent, 16, bold: true);
        if (!HasQuota(snapshot))
        {
            DrawUnavailableQuota(graphics, bounds, palette, part == Part.Codex ? UsageProvider.Codex : UsageProvider.Claude);
            return;
        }

        DrawQuotaWindow(graphics, bounds, 33, T("5-hour", "5 小時"), snapshot.FiveHour, palette, accent, highContrast);
        DrawQuotaWindow(graphics, bounds, 83, T("Weekly", "每週"), snapshot.Weekly, palette, accent, highContrast);
    }

    private void DrawQuotaWindow(Graphics graphics, Rectangle card, int top, string name,
        LimitReading reading, PanelPalette palette, Color accent, bool highContrast)
    {
        Rectangle headline = new(card.X + 11, card.Y + top, card.Width - 22, 18);
        int? percent = reading.State == LimitState.Available ? reading.RemainingPercent : null;
        Ink(graphics, name, headline, palette.Ink, 12, bold: true);
        Ink(graphics, percent is int value ? T($"{value}% left", $"剩餘 {value}%") : T("N/A", "無資料"), headline, palette.Ink, 12,
            alignment: StringAlignment.Far);
        Rectangle track = new(headline.X, headline.Bottom + 2, headline.Width, 5);
        Box(graphics, track, 2, highContrast ? palette.Selected : palette.Edge, highContrast ? palette.Edge : null);
        if (percent is > 0)
        {
            track.Width = Math.Max(2, (track.Width * Math.Clamp(percent.Value, 0, 100)) / 100);
            Box(graphics, track, 2, accent);
        }

        Ink(graphics, percent.HasValue ? FormatReset(reading.ResetsAt) : T("Reset unavailable", "無重置時間"),
            new Rectangle(headline.X, track.Bottom + 3, headline.Width, 16), palette.Muted, 11);
    }

    private string FormatReset(DateTimeOffset? reset)
    {
        if (reset is null) return T("Reset unavailable", "無重置時間");
        TimeSpan remaining = reset.Value - DateTimeOffset.Now;
        if (remaining <= TimeSpan.Zero) return T("Reset due now", "已到重置時間");
        string countdown = remaining.TotalDays >= 1
            ? T($"{remaining.Days}d {remaining.Hours}h", $"{remaining.Days} 天 {remaining.Hours} 小時")
            : T($"{remaining.Hours}h {remaining.Minutes}m", $"{remaining.Hours} 小時 {remaining.Minutes} 分鐘");
        return $"{reset.Value.ToLocalTime():MM/dd HH:mm} · {countdown}";
    }

    private void DrawStatus(Graphics graphics, Rectangle bounds, string name, UsageSnapshot snapshot,
        bool refreshing, PanelPalette palette)
    {
        Ink(graphics, Status(name, snapshot, refreshing), bounds,
            snapshot.ErrorMessage is not null && !refreshing ? palette.Warning : palette.Muted, 11);
    }

    private string Status(string name, UsageSnapshot snapshot, bool refreshing)
    {
        if (refreshing) return $"{name} · {T("Refreshing…", "正在更新…")}";
        bool available = snapshot.Weekly.State == LimitState.Available || snapshot.FiveHour.State == LimitState.Available;
        string updated = snapshot.RefreshedAt.ToLocalTime().ToString("HH:mm:ss");
        if (snapshot.ErrorMessage is string error)
        {
            string previous = available ? T($"Last read {updated}. ", $"上次更新 {updated}。") : string.Empty;
            return $"{name} · {previous}{Words.QuotaError(error)}";
        }

        return available ? $"{name} · {T($"Updated {updated}", $"已更新 {updated}")}"
            : $"{name} · {T("Waiting for quota", "等待額度資料")}";
    }

    private void DrawButton(Graphics graphics, Target target, PanelPalette palette, bool selected)
    {
        bool active = target.Enabled && (_hover == target.Part || _pressed == target.Part);
        Color fill = selected || active ? palette.Selected : palette.Field;
        Color edge = target.Enabled && (selected || _pressed == target.Part || _focus == target.Part)
            ? palette.Accent : palette.Edge;
        if (target.Enabled && _pressed == target.Part) fill = edge;
        Box(graphics, target.Bounds, 6, fill, edge);
        if (target.Enabled && _focus == target.Part)
        {
            FocusOutline(graphics, Rectangle.Inflate(target.Bounds, -3, -3), palette);
        }

        Color ink = !target.Enabled ? palette.Muted : _pressed == target.Part ? palette.Surface : palette.Ink;
        if (target.Part == Part.Settings) DrawGear(graphics, target.Bounds, ink);
        else Ink(graphics, target.Part is Part.CodexHelp or Part.ClaudeHelp ? T("Setup help", "設定說明") : target.Name,
            target.Bounds, ink, 12, bold: selected, alignment: StringAlignment.Center);
    }

    private static void DrawGear(Graphics graphics, Rectangle bounds, Color ink)
    {
        float x = bounds.Left + bounds.Width / 2f;
        float y = bounds.Top + bounds.Height / 2f;
        PointF[] outline = new PointF[32];
        for (int index = 0; index < outline.Length; index++)
        {
            double angle = (index + 0.5) * Math.Tau / outline.Length;
            float radius = index % 4 < 2 ? 9 : 7;
            outline[index] = new PointF(x + (float)Math.Cos(angle) * radius, y + (float)Math.Sin(angle) * radius);
        }

        using Pen pen = new(ink, 1.5f) { LineJoin = LineJoin.Round };
        graphics.DrawPolygon(pen, outline);
        graphics.DrawEllipse(pen, x - 2.8f, y - 2.8f, 5.6f, 5.6f);
    }

    private void DrawTab(Graphics graphics, Target target, PanelPalette palette)
    {
        bool selected = target.Part == _tab;
        bool hovered = _hover == target.Part || _pressed == target.Part;
        if (selected || hovered)
        {
            Box(graphics, target.Bounds, 4, palette.Selected);
        }
        if (selected)
        {
            Box(graphics, new Rectangle(target.Bounds.Left + 9, target.Bounds.Bottom - 3,
                target.Bounds.Width - 18, 2), 1, palette.Accent);
        }
        if (_focus == target.Part) FocusOutline(graphics, Rectangle.Inflate(target.Bounds, -3, -3), palette);
        Ink(graphics, target.Name, target.Bounds, palette.Ink, 12, bold: selected, alignment: StringAlignment.Center);
    }

    private void DrawAppearance(Graphics graphics, PanelLayout layout, PanelPalette palette, bool highContrast)
    {
        Rectangle body = layout.Settings;
        Rectangle shadow = body;
        shadow.Offset(0, 4);
        Box(graphics, Rectangle.Inflate(shadow, 3, 3), 13, Color.FromArgb(66, Color.Black));
        Box(graphics, body, 11, palette.Field, palette.Accent);
        Ink(graphics, T("Settings", "設定"), new Rectangle(body.X + 16, body.Y + 12, body.Width - 32, 27),
            palette.Ink, 18, bold: true);
        Rectangle heading = new(body.X + 16, body.Y + 52, body.Width / 2 - 24, 20);
        Ink(graphics, T("Theme", "主題"), heading, palette.Ink, 13, bold: true);
        heading.X = layout.Targets.Single(target => target.Part == Part.English).Bounds.X;
        Ink(graphics, T("Interface language", "介面語言"), heading, palette.Ink, 13, bold: true);
        DrawSlider(graphics, layout.Targets.Single(target => target.Part == Part.Opacity), palette);
        DrawSlider(graphics, layout.Targets.Single(target => target.Part == Part.IdleCompanionLimit), palette);
        Ink(graphics, IdleLimitDescription, new Rectangle(body.X + 16, body.Y + 336, body.Width - 32, 17),
            palette.Muted, 11);
        string? note = _appearanceSaveFailed
            ? T("Could not save panel settings.", "無法儲存面板設定。")
            : highContrast ? T("Windows high contrast uses an opaque panel.", "Windows 高對比模式使用不透明背景。") : null;
        if (note is not null)
        {
            Ink(graphics, note, new Rectangle(body.X + 16, body.Y + 360, body.Width - 32, 17),
                palette.Warning, 11);
        }
    }

    private void DrawSlider(Graphics graphics, Target slider, PanelPalette palette)
    {
        var (min, max, value) = SliderRange(slider.Part);
        if (!slider.Enabled) value = max;
        bool opacity = slider.Part == Part.Opacity;
        string label = opacity ? slider.Name : slider.Name + T($" ({min}–{max})", $"（{min}～{max} 隻）");
        Ink(graphics, label, new Rectangle(slider.Bounds.X, slider.Bounds.Y - 24, slider.Bounds.Width + 45, 20),
            palette.Ink, 13, bold: true);
        Rectangle track = SliderTrack(slider.Bounds);
        Box(graphics, track, 2, palette.Edge);
        int x = track.Left + (int)Math.Round(track.Width * (value - min) / (double)(max - min));
        if (x > track.Left)
            Box(graphics, Rectangle.FromLTRB(track.Left, track.Top, x, track.Bottom), 2,
                slider.Enabled ? palette.Accent : palette.Edge);
        Box(graphics, new Rectangle(x - 6, track.Top - 4, 12, 12), 6,
            slider.Enabled ? palette.Accent : palette.Muted);
        if (_focus == slider.Part && slider.Enabled) FocusOutline(graphics, slider.Bounds, palette);
        Ink(graphics, opacity ? $"{value}%" : T($"{value}", $"{value} 隻"),
            new Rectangle(slider.Bounds.Right + 6, slider.Bounds.Y, 50, 28), palette.Ink, 13, bold: true);
    }

    private void DrawCompanionSwitch(Graphics graphics, Target target, PanelPalette palette)
    {
        Rectangle row = target.Bounds;
        if (_hover == target.Part || _pressed == target.Part) Box(graphics, row, 6, palette.Selected);
        if (_keyboardFocus && _focus == target.Part) FocusOutline(graphics, row, palette);

        Rectangle label = new(row.X + 6, row.Y + 4, row.Width - 60, 20);
        Ink(graphics, target.Name, label, palette.Ink, 13, bold: true);
        label.Offset(0, 19);
        bool sounds = target.Part == Part.CompanionSounds;
        Ink(graphics, sounds ? CompanionSoundsDescription : CompanionDescription, label, palette.Muted, 11);

        bool enabled = sounds ? CompanionSounds : DesktopCompanions;
        Rectangle track = new(row.Right - 44, row.Y + 14, 38, 20);
        Box(graphics, track, 10, enabled ? palette.Accent : palette.Field,
            enabled ? palette.Accent : palette.Muted);
        int thumbLeft = enabled ? track.Right - 17 : track.Left + 3;
        Box(graphics, new Rectangle(thumbLeft, track.Y + 3, 14, 14), 7,
            enabled ? palette.Surface : palette.Muted);
    }

    private static Rectangle SliderTrack(Rectangle slider) => new(slider.X + 8, slider.Y + 12, slider.Width - 16, 4);

    private static void Box(Graphics graphics, Rectangle bounds, int radius, Color fill, Color? edge = null,
        float edgeWidth = 1)
    {
        int diameter = Math.Min(radius * 2, Math.Min(bounds.Width, bounds.Height));
        using SolidBrush brush = new(fill);
        if (diameter <= 1)
        {
            graphics.FillRectangle(brush, bounds);
            return;
        }

        using GraphicsPath path = new();
        path.AddArc(bounds.X, bounds.Y, diameter, diameter, 180, 90);
        path.AddArc(bounds.Right - diameter, bounds.Y, diameter, diameter, 270, 90);
        path.AddArc(bounds.Right - diameter, bounds.Bottom - diameter, diameter, diameter, 0, 90);
        path.AddArc(bounds.X, bounds.Bottom - diameter, diameter, diameter, 90, 90);
        path.CloseFigure();
        graphics.FillPath(brush, path);
        if (edge is Color color)
        {
            using Pen border = new(color, edgeWidth);
            graphics.DrawPath(border, path);
        }
    }

    private static void FocusOutline(Graphics graphics, Rectangle bounds, PanelPalette palette)
    {
        using Pen focus = new(palette.Accent) { DashStyle = DashStyle.Dot };
        graphics.DrawRectangle(focus, bounds);
    }

    private static void Ink(Graphics graphics, string text, Rectangle bounds, Color color, float size,
        bool bold = false, StringAlignment alignment = StringAlignment.Near)
    {
        using Font font = new(SystemFonts.MessageBoxFont!.FontFamily, size,
            bold ? FontStyle.Bold : FontStyle.Regular, GraphicsUnit.Pixel);
        using SolidBrush brush = new(color);
        using StringFormat format = new()
        {
            Alignment = alignment, LineAlignment = StringAlignment.Center,
            Trimming = StringTrimming.EllipsisCharacter, FormatFlags = StringFormatFlags.NoWrap,
        };
        graphics.DrawString(text, font, brush, bounds, format);
    }
}
