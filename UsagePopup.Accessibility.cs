namespace CodexUsageTray;

internal sealed partial class UsagePopup
{
    protected override AccessibleObject CreateAccessibilityInstance() => new PanelAccess(this);

    private Rectangle ScreenBounds(Rectangle logical)
    {
        float scale = SurfaceScale(ClientSize, DeviceDpi);
        Point origin = PointToScreen(new Point((int)(logical.X * scale), (int)(logical.Y * scale)));
        return new Rectangle(origin, new Size((int)Math.Ceiling(logical.Width * scale),
            (int)Math.Ceiling(logical.Height * scale)));
    }

    private sealed class PanelAccess(UsagePopup owner) : ControlAccessibleObject(owner)
    {
        public override string? Description => owner._setupGuide is UsageProvider guide ? owner.GuideDescription(guide)
            : owner._settingsOpen ? owner.T("Appearance settings", "外觀與語言設定")
            : $"{Describe("Codex", owner._snapshot)} {Describe("Claude", owner._claudeSnapshot)}";

        private string Describe(string provider, UsageSnapshot snapshot) => owner.T(
            $"{provider} 5-hour {WindowValue(snapshot.FiveHour)}. Weekly {WindowValue(snapshot.Weekly)}.",
            $"{provider} 5 小時額度：{WindowValue(snapshot.FiveHour)}。每週額度：{WindowValue(snapshot.Weekly)}。");

        private string WindowValue(LimitReading reading) => reading.RemainingPercent is int remaining
            ? owner.T($"{remaining}% left, {owner.FormatReset(reading.ResetsAt)}",
                $"剩餘 {remaining}%，{owner.FormatReset(reading.ResetsAt)}")
            : owner.T("unavailable", "無資料");

        public override int GetChildCount() => owner.LayoutPanel().Targets.Length;

        public override AccessibleObject? GetChild(int index)
        {
            Target[] targets = owner.LayoutPanel().Targets;
            return index >= 0 && index < targets.Length ? new TargetAccess(owner, this, targets[index].Part) : null;
        }

        public override AccessibleObject? GetFocused() => owner._focus is Part part
            ? new TargetAccess(owner, this, part) : base.GetFocused();

        public override AccessibleObject? HitTest(int x, int y)
        {
            Target? hit = Hit(owner.LayoutPanel(), owner.LogicalPoint(owner.PointToClient(new Point(x, y))));
            return hit is Target target ? new TargetAccess(owner, this, target.Part) : base.HitTest(x, y);
        }
    }

    private sealed class TargetAccess(UsagePopup owner, AccessibleObject parent, Part part) : AccessibleObject
    {
        private Target Current => owner.LayoutPanel().Targets.FirstOrDefault(target => target.Part == part);
        public override AccessibleObject? Parent => parent;
        public override string? Name { get => Current.Name; set { } }
        public override string? Description => part switch
        {
            Part.DesktopCompanions => owner.CompanionDescription,
            Part.CompanionSounds => owner.CompanionSoundsDescription,
            Part.IdleCompanionLimit => owner.IdleLimitDescription,
            _ => null,
        };
        public override Rectangle Bounds => owner.ScreenBounds(Current.Bounds);
        public override AccessibleRole Role => part switch
        {
            Part.Tasks or Part.History => AccessibleRole.PageTab,
            Part.Codex or Part.Claude => AccessibleRole.RadioButton,
            Part.Light or Part.Dark or Part.English or Part.Chinese => AccessibleRole.RadioButton,
            Part.AllHistory or Part.DesktopCompanions or Part.CompanionSounds => AccessibleRole.CheckButton,
            Part.Opacity or Part.IdleCompanionLimit => AccessibleRole.Slider,
            Part.Scroll => AccessibleRole.ScrollBar,
            Part.TaskList => AccessibleRole.List,
            _ => AccessibleRole.PushButton,
        };

        public override AccessibleStates State
        {
            get
            {
                Target target = Current;
                if (target.Bounds.IsEmpty || !owner.Visible) return AccessibleStates.Invisible;
                if (!target.Enabled) return AccessibleStates.Unavailable;
                AccessibleStates state = AccessibleStates.Focusable;
                if (owner._focus == part) state |= AccessibleStates.Focused;
                if (owner._tab == part) state |= AccessibleStates.Selected;
                if (part == Part.Codex && owner._provider == UsageProvider.Codex
                    || part == Part.Claude && owner._provider == UsageProvider.Claude) state |= AccessibleStates.Checked;
                if (part == Part.Light && owner._appearance.Light || part == Part.Dark && !owner._appearance.Light
                    || part == Part.English && !owner.Words.Chinese || part == Part.Chinese && owner.Words.Chinese
                    || part == Part.DesktopCompanions && owner.DesktopCompanions
                    || part == Part.CompanionSounds && owner.CompanionSounds
                    || part == Part.AllHistory && owner._allHistory) state |= AccessibleStates.Checked;
                return state;
            }
        }

        public override string? Value
        {
            get => part switch
            {
                Part.Opacity => $"{(SystemInformation.HighContrast ? PanelAppearance.Maximum : owner._appearance.Opacity)}%",
                Part.IdleCompanionLimit => owner._appearance.IdleCompanionLimit.ToString(),
                _ => null,
            };
            set
            {
                if (part is Part.Opacity or Part.IdleCompanionLimit && int.TryParse(value?.TrimEnd('%'), out int number))
                {
                    OnUi(() => { if (Current.Enabled) owner.SetSlider(part, number, commit: true); });
                }
            }
        }

        public override void DoDefaultAction()
        {
            if (!Current.Enabled) return;
            OnUi(() => { owner.SetFocusPart(part); owner.Execute(part); });
        }

        private void OnUi(Action action)
        {
            if (owner.InvokeRequired) owner.BeginInvoke(action);
            else action();
        }

        public override int GetChildCount() => part == Part.TaskList && !owner.OverlayOpen
            ? Math.Clamp(owner.ActiveTasks.Rows.Count - owner.ActiveTasks.Offset, 0, owner.LayoutPanel().PageSize) : 0;

        public override AccessibleObject? GetChild(int index) => index >= 0 && index < GetChildCount()
            ? new TaskAccess(owner, this, owner.ActiveTasks.Offset + index) : null;

        public override AccessibleObject? GetSelected() => part == Part.TaskList && !owner.OverlayOpen && owner.ActiveTasks.Selection >= 0
            ? new TaskAccess(owner, this, owner.ActiveTasks.Selection) : null;
    }

    private sealed class TaskAccess(UsagePopup owner, AccessibleObject parent, int index) : AccessibleObject
    {
        private DesktopTask? Task => !owner.OverlayOpen && index >= 0 && index < owner.ActiveTasks.Rows.Count
            ? owner.ActiveTasks.Rows[index] : null;
        public override AccessibleObject? Parent => parent;
        public override AccessibleRole Role => AccessibleRole.ListItem;
        public override string? Name { get => Task?.Prompt; set { } }
        public override string? Description => Task is DesktopTask task
            ? owner.T($"Completed {task.CompletedAt.ToLocalTime():MM/dd HH:mm}. "
                    + $"{task.Total?.Total.ToString("N0") ?? "Unavailable"} tokens. ",
                $"{task.CompletedAt.ToLocalTime():MM/dd HH:mm} 完成。Token 數 {task.Total?.Total.ToString("N0") ?? "無資料"}。")
                + owner.TaskBreakdown(task) : null;
        public override AccessibleStates State => AccessibleStates.Selectable
            | (owner.ActiveTasks.Selection == index ? AccessibleStates.Selected : AccessibleStates.None);
        public override Rectangle Bounds
        {
            get
            {
                if (index < owner.ActiveTasks.Offset || index >= owner.ActiveTasks.Offset + owner.LayoutPanel().PageSize)
                    return Rectangle.Empty;
                Rectangle rows = owner.LayoutPanel().Rows;
                return owner.ScreenBounds(new Rectangle(rows.X, rows.Y + (index - owner.ActiveTasks.Offset) * RowHeight,
                    rows.Width, RowHeight));
            }
        }

        public override void DoDefaultAction()
        {
            void SelectRow()
            {
                if (owner.OverlayOpen) return;
                owner.SetFocusPart(Part.TaskList);
                owner.SelectTask(index, owner.LayoutPanel());
            }

            if (owner.InvokeRequired) owner.BeginInvoke(SelectRow);
            else SelectRow();
        }
    }
}
