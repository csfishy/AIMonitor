namespace CodexUsageTray;

internal sealed partial class UsagePopup
{
    private void DrawTasks(Graphics graphics, PanelLayout layout, PanelPalette palette)
    {
        Rectangle rows = layout.Rows;
        Rectangle heading = new(rows.X + 4, layout.Body.Y + 7, rows.Width - 6, 20);
        int timeWidth = 93;
        int tokensWidth = 80;
        Rectangle titleColumn = new(heading.Left, heading.Top, heading.Width - timeWidth - tokensWidth, heading.Height);
        Rectangle timeColumn = new(titleColumn.Right, heading.Top, timeWidth, heading.Height);
        Rectangle tokenColumn = new(timeColumn.Right, heading.Top, tokensWidth, heading.Height);
        Ink(graphics, "Task", titleColumn, palette.Muted, 11, bold: true);
        Ink(graphics, "Completed", timeColumn, palette.Muted, 11, bold: true);
        Ink(graphics, "Tokens", tokenColumn, palette.Muted, 11, bold: true, alignment: StringAlignment.Far);
        using Pen line = new(palette.Edge);
        graphics.DrawLine(line, rows.Left, rows.Top - 2, rows.Right, rows.Top - 2);
        int hoverRow = _hover == Part.TaskList && Visible
            ? TaskAt(layout, LogicalPoint(PointToClient(Cursor.Position))) : -1;
        for (int row = 0; row < layout.PageSize && ActiveTasks.Offset + row < ActiveTasks.Rows.Count; row++)
        {
            int index = ActiveTasks.Offset + row;
            DesktopTask task = ActiveTasks.Rows[index];
            int top = rows.Top + row * RowHeight;
            Rectangle band = new(rows.X, top, rows.Width - 2, RowHeight - 2);
            if (index == ActiveTasks.Selection || index == hoverRow)
            {
                Box(graphics, band, 4, palette.Selected);
            }

            Rectangle prompt = new(titleColumn.X, top, Math.Max(8, titleColumn.Width - 8), RowHeight - 2);
            Rectangle date = new(timeColumn.X, top, timeColumn.Width, RowHeight - 2);
            Rectangle tokens = new(tokenColumn.X, top, tokenColumn.Width, RowHeight - 2);
            Ink(graphics, task.Prompt, prompt, palette.Ink, 12);
            Ink(graphics, task.CompletedAt.ToLocalTime().ToString("MM/dd HH:mm"), date, palette.Muted, 11);
            Ink(graphics, task.Total?.Total.ToString("N0") ?? "Unavailable", tokens,
                task.Total.HasValue ? palette.Ink : palette.Muted, 12, bold: task.Total.HasValue,
                alignment: StringAlignment.Far);
        }

        if (_focus == Part.TaskList)
        {
            FocusOutline(graphics, Rectangle.Inflate(rows, -1, -1), palette);
        }

        if (layout.Background.FirstOrDefault(target => target.Part == Part.Scroll) is { Part: Part.Scroll } scrollbar)
        {
            Box(graphics, Rectangle.Inflate(scrollbar.Bounds, -3, 0), 3, palette.Edge);
            Box(graphics, ScrollThumb(layout, scrollbar.Bounds), 4,
                _hover == Part.Scroll || _pressed == Part.Scroll ? palette.Accent : palette.Muted);
        }

        Rectangle details = new(rows.Left + 3, rows.Bottom + 5, rows.Width - 4, 17);
        int detailsIndex = hoverRow >= 0 ? hoverRow : ActiveTasks.Selection;
        DesktopTask? selected = detailsIndex >= 0 ? ActiveTasks.Rows[detailsIndex] : null;
        Ink(graphics, selected?.Prompt ?? ActiveTasks.Status, details, palette.Ink, 11, bold: selected is not null);
        if (selected is not null)
        {
            details.Offset(0, 17);
            Ink(graphics, TaskBreakdown(selected), details, palette.Muted, 11);
        }
    }

    private string TaskBreakdown(DesktopTask task)
    {
        if (task.Total is not TaskTokens total) return "No token counters were recorded for this task.";
        if (_provider == UsageProvider.Claude)
        {
            return $"Input {total.Input:N0} (cache read {total.Cached:N0}, write {total.CacheWrite:N0}) · Output {total.Output:N0}";
        }

        return $"Input {total.Input:N0} (cached {total.Cached:N0}) · Output {total.Output:N0} (reasoning {total.Reasoning:N0})"
            + (task.Child is TaskTokens child ? $" · Linked agents {child.Total:N0}" : "");
    }

    private int TaskAt(PanelLayout layout, Point point)
    {
        if (!layout.Rows.Contains(point)) return -1;
        int index = ActiveTasks.Offset + (point.Y - layout.Rows.Top) / RowHeight;
        return index < ActiveTasks.Rows.Count ? index : -1;
    }

    private Rectangle ScrollThumb(PanelLayout layout, Rectangle bounds)
    {
        int height = Math.Min(bounds.Height, Math.Max(18, bounds.Height * layout.PageSize / ActiveTasks.Rows.Count));
        int maxOffset = Math.Max(1, ActiveTasks.Rows.Count - layout.PageSize);
        int y = bounds.Y + (bounds.Height - height) * Math.Min(ActiveTasks.Offset, maxOffset) / maxOffset;
        return new Rectangle(bounds.X + 2, y, bounds.Width - 4, height);
    }

    private void ScrollTo(int offset, PanelLayout layout)
    {
        ActiveTasks.Offset = Math.Clamp(offset, 0, Math.Max(0, ActiveTasks.Rows.Count - layout.PageSize));
        Present();
    }

    private void SelectTask(int index, PanelLayout layout)
    {
        if (index < 0 || index >= ActiveTasks.Rows.Count) return;
        ActiveTasks.Selection = index;
        if (index < ActiveTasks.Offset) ScrollTo(index, layout);
        else if (index >= ActiveTasks.Offset + layout.PageSize) ScrollTo(index - layout.PageSize + 1, layout);
        AccessibilityNotifyClients(AccessibleEvents.Selection, -1);
        Present();
    }

    protected override void OnMouseDown(MouseEventArgs e)
    {
        base.OnMouseDown(e);
        if (e.Button != MouseButtons.Left) return;
        _keyboardFocus = false;
        PanelLayout layout = LayoutPanel();
        Point point = LogicalPoint(e.Location);
        Target? hit = Hit(layout, point);
        if (hit is not Target target || !target.Enabled) return;
        _pressed = target.Part;
        if (target.Part != Part.Scroll) SetFocusPart(target.Part);
        switch (target.Part)
        {
            case Part.Opacity:
                _opacityBeforeDrag = _appearance.Opacity;
                Capture = true;
                UpdateOpacity(point.X, target.Bounds);
                break;
            case Part.Scroll:
                Rectangle thumb = ScrollThumb(layout, target.Bounds);
                _scrollGrab = thumb.Contains(point) ? point.Y - thumb.Top : thumb.Height / 2;
                Capture = true;
                UpdateScrollbar(point, layout, target.Bounds);
                break;
            case Part.TaskList:
                SelectTask(TaskAt(layout, point), layout);
                break;
        }

        Present();
    }

    protected override void OnMouseMove(MouseEventArgs e)
    {
        base.OnMouseMove(e);
        PanelLayout layout = LayoutPanel();
        Point point = LogicalPoint(e.Location);
        if (Capture && !layout.Surface.Contains(point))
        {
            ResetPointer(cancel: false);
            Present();
            return;
        }

        Target? hit = Hit(layout, point);
        Part? previous = _hover;
        _hover = hit is { Enabled: true } ? hit.Value.Part : null;
        if (Capture && _pressed == Part.Opacity)
        {
            UpdateOpacity(point.X, layout.Targets.Single(target => target.Part == Part.Opacity).Bounds);
        }
        else if (Capture && _pressed == Part.Scroll
            && layout.Targets.FirstOrDefault(target => target.Part == Part.Scroll) is { Part: Part.Scroll } bar)
        {
            UpdateScrollbar(point, layout, bar.Bounds);
        }
        else if (_hover != previous || _hover == Part.TaskList)
        {
            Present();
        }
    }

    protected override void OnMouseLeave(EventArgs e)
    {
        base.OnMouseLeave(e);
        ResetPointer(cancel: false);
        Present();
    }

    protected override void OnMouseUp(MouseEventArgs e)
    {
        base.OnMouseUp(e);
        if (e.Button != MouseButtons.Left) return;
        Part? pressed = _pressed;
        Target? hit = Hit(LayoutPanel(), LogicalPoint(e.Location));
        ResetPointer(cancel: false);
        if (hit is { Enabled: true } && hit.Value.Part == pressed)
        {
            Execute(hit.Value.Part);
        }

        Present();
    }

    protected override void OnMouseCaptureChanged(EventArgs e)
    {
        base.OnMouseCaptureChanged(e);
        if (!Capture)
        {
            ResetPointer(cancel: false);
            Present();
        }
    }

    protected override void OnMouseWheel(MouseEventArgs e)
    {
        if (_tab == Part.Tasks && !_settingsOpen)
        {
            PanelLayout layout = LayoutPanel();
            ScrollTo(ActiveTasks.Offset - Math.Sign(e.Delta) * Math.Max(1, Math.Abs(e.Delta) / 120) * 3, layout);
        }
    }

    private static Target? Hit(PanelLayout layout, Point point)
    {
        foreach (Target target in layout.Targets)
        {
            if (target.Bounds.Contains(point)) return target;
        }
        return null;
    }

    private void ResetPointer(bool cancel)
    {
        int? original = _opacityBeforeDrag;
        _opacityBeforeDrag = null;
        _pressed = null;
        _hover = null;
        if (Capture) Capture = false;
        if (original is not int before || _appearance.Opacity == before) return;
        if (cancel) _appearance = _appearance with { Opacity = before };
        else SaveAppearance();
    }

    private void UpdateOpacity(int x, Rectangle slider)
    {
        Rectangle track = SliderTrack(slider);
        double fraction = Math.Clamp((x - track.Left) / (double)track.Width, 0, 1);
        int opacity = PanelAppearance.Minimum
            + (int)Math.Round(fraction * (PanelAppearance.Maximum - PanelAppearance.Minimum));
        SetOpacity(opacity, commit: false);
    }

    private void SetOpacity(int opacity, bool commit)
    {
        if (SystemInformation.HighContrast) return;
        opacity = Math.Clamp(opacity, PanelAppearance.Minimum, PanelAppearance.Maximum);
        if (opacity == _appearance.Opacity) return;
        _appearance = _appearance with { Opacity = opacity };
        if (commit) SaveAppearance();
        Present();
    }

    private void SaveAppearance()
    {
        try
        {
            _appearanceStore.Save(_appearance);
            _appearanceError = null;
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException)
        {
            _appearanceError = "Could not save panel appearance.";
        }
    }

    private void UpdateScrollbar(Point point, PanelLayout layout, Rectangle bounds)
    {
        Rectangle thumb = ScrollThumb(layout, bounds);
        int remaining = Math.Max(1, bounds.Height - thumb.Height);
        int offset = (int)Math.Round((point.Y - bounds.Top - _scrollGrab) / (double)remaining
            * (ActiveTasks.Rows.Count - layout.PageSize));
        ScrollTo(offset, layout);
    }

    private void SetFocusPart(Part part)
    {
        _focus = part;
        int child = Array.FindIndex(LayoutPanel().Targets, target => target.Part == part);
        if (child >= 0) AccessibilityNotifyClients(AccessibleEvents.Focus, child);
    }

    private void Execute(Part part)
    {
        if (!LayoutPanel().Targets.Any(target => target.Part == part && target.Enabled)) return;
        switch (part)
        {
            case Part.Settings:
                ResetPointer(cancel: false);
                _settingsOpen = true;
                SetFocusPart(SystemInformation.HighContrast ? Part.Done : _appearance.Light ? Part.Light : Part.Dark);
                AccessibilityNotifyClients(AccessibleEvents.Reorder, -1);
                break;
            case Part.Done:
                DismissAppearance();
                break;
            case Part.Codex or Part.Claude:
                _provider = part == Part.Codex ? UsageProvider.Codex : UsageProvider.Claude;
                ScrollTo(ActiveTasks.Offset, LayoutPanel());
                SetFocusPart(part);
                AccessibilityNotifyClients(AccessibleEvents.Reorder, -1);
                break;
            case Part.Tasks or Part.History:
                ResetPointer(cancel: false);
                _tab = part;
                SetFocusPart(part);
                AccessibilityNotifyClients(AccessibleEvents.Reorder, -1);
                break;
            case Part.Light or Part.Dark when !SystemInformation.HighContrast:
                _appearance = _appearance with { Light = part == Part.Light };
                SaveAppearance();
                break;
            case Part.AllHistory: _allHistory = !_allHistory; break;
            case Part.Copy: CopyPlotToClipboard(); break;
            case Part.Csv: DownloadHistoryCsv(); break;
            case Part.TaskList when ActiveTasks.Selection < 0: SelectTask(ActiveTasks.Offset, LayoutPanel()); break;
        }
        Present();
    }

    private void DismissAppearance()
    {
        ResetPointer(cancel: false);
        _settingsOpen = false;
        SetFocusPart(Part.Settings);
        AccessibilityNotifyClients(AccessibleEvents.Reorder, -1);
        Present();
    }

    protected override bool ProcessCmdKey(ref Message message, Keys keyData)
    {
        PanelLayout layout = LayoutPanel();
        if (keyData is Keys.Escape)
        {
            if (_opacityBeforeDrag.HasValue) ResetPointer(cancel: true);
            else if (_settingsOpen) DismissAppearance();
            else Hide();
            Present();
            return true;
        }

        if (keyData is Keys.Tab or (Keys.Tab | Keys.Shift))
        {
            _keyboardFocus = true;
            Part[] order = layout.Targets.Where(target => target.Enabled && target.Part != Part.Scroll)
                .Select(target => target.Part).ToArray();
            int index = Array.FindIndex(order, part => part == _focus);
            int step = keyData == Keys.Tab ? 1 : -1;
            SetFocusPart(order[(index < 0 ? (step > 0 ? 0 : order.Length - 1) : index + step + order.Length) % order.Length]);
            Present();
            return true;
        }

        if (_focus == Part.Opacity && !SystemInformation.HighContrast
            && keyData is Keys.Left or Keys.Right or Keys.Up or Keys.Down or Keys.Home or Keys.End)
        {
            int value = keyData switch
            {
                Keys.Home => PanelAppearance.Minimum,
                Keys.End => PanelAppearance.Maximum,
                Keys.Left or Keys.Down => _appearance.Opacity - 1,
                _ => _appearance.Opacity + 1,
            };
            SetOpacity(value, commit: true);
            return true;
        }

        if (!_settingsOpen && keyData is Keys.Left or Keys.Right)
        {
            if (_focus is Part.Tasks or Part.History)
            {
                Execute(keyData == Keys.Left ? Part.Tasks : Part.History);
                return true;
            }

            if (_focus is Part.Codex or Part.Claude)
            {
                Execute(keyData == Keys.Left ? Part.Codex : Part.Claude);
                return true;
            }
        }

        if (!_settingsOpen && _focus == Part.TaskList && ActiveTasks.Rows.Count > 0
            && keyData is Keys.Up or Keys.Down or Keys.PageUp or Keys.PageDown or Keys.Home or Keys.End)
        {
            int selected = ActiveTasks.Selection < 0 ? ActiveTasks.Offset : ActiveTasks.Selection;
            int next = keyData switch
            {
                Keys.Home => 0,
                Keys.End => ActiveTasks.Rows.Count - 1,
                Keys.Up => selected - 1,
                Keys.Down => selected + 1,
                Keys.PageUp => selected - layout.PageSize,
                _ => selected + layout.PageSize,
            };
            SelectTask(Math.Clamp(next, 0, ActiveTasks.Rows.Count - 1), layout);
            return true;
        }

        if (keyData is Keys.Enter or Keys.Space && _focus is Part part
            && layout.Targets.Any(target => target.Part == part && target.Enabled))
        {
            if (part == Part.Opacity && _opacityBeforeDrag.HasValue) ResetPointer(cancel: false);
            else Execute(part);
            return true;
        }

        return base.ProcessCmdKey(ref message, keyData);
    }
}
