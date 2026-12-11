using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;

namespace CodexUsageTray;

internal sealed partial class UsagePopup
{
    private sealed record SetupInstructions(string Title, string Command, string Url, string[] Steps);

    private static readonly SetupInstructions CodexSetup = new("Set up Codex", "codex login",
        "https://learn.chatgpt.com/docs/windows/windows-app",
        [
            "1. Install or open the ChatGPT desktop app for Windows, or use the Codex CLI on PATH.",
            "2. Sign in with your ChatGPT account. If you use the CLI, run the command below.",
            "3. Return to AI Monitor and select Retry to read your subscription quota.",
        ]);

    private static readonly SetupInstructions ClaudeSetup = new("Set up Claude Code", "claude",
        "https://code.claude.com/docs/en/overview",
        [
            "1. Install the Claude Code CLI for Windows using the official guide.",
            "2. Run the command below in PowerShell and sign in with your Claude subscription account.",
            "3. Return to AI Monitor and select Retry to read your subscription quota.",
        ]);

    private static readonly SetupInstructions CodexSetupChinese = CodexSetup with
    {
        Title = "設定 Codex",
        Steps =
        [
            "1. 安裝或開啟 Windows 版 ChatGPT 桌面應用程式，或確認終端機能執行 Codex CLI。",
            "2. 使用 ChatGPT 帳號登入。若使用 Codex CLI，請在終端機執行下方指令。",
            "3. 回到 AI Monitor，選擇「重試」以讀取訂閱額度。",
        ],
    };

    private static readonly SetupInstructions ClaudeSetupChinese = ClaudeSetup with
    {
        Title = "設定 Claude Code",
        Steps =
        [
            "1. 依官方指南安裝 Windows 版 Claude Code CLI。",
            "2. 在 PowerShell 執行下方指令，並使用已訂閱的 Claude 帳號登入。",
            "3. 回到 AI Monitor，選擇「重試」以讀取訂閱額度。",
        ],
    };

    private UsageProvider? _setupGuide;
    private string _claudeCommand = ClaudeSetup.Command;
    private bool _keepGuideOnHide;
    private string? _guideFeedback;
    private bool OverlayOpen => _settingsOpen || _setupGuide.HasValue;
    internal event Action<UsageProvider>? QuotaRefreshRequested;

    private UsageSnapshot SnapshotFor(UsageProvider provider) =>
        provider == UsageProvider.Codex ? _snapshot : _claudeSnapshot;

    private bool IsChecking(UsageProvider provider) =>
        provider == UsageProvider.Codex ? _refreshing : _refreshingClaude;

    private static bool HasQuota(UsageSnapshot snapshot) =>
        snapshot.FiveHour is { State: LimitState.Available, RemainingPercent: not null }
        || snapshot.Weekly is { State: LimitState.Available, RemainingPercent: not null };

    private SetupInstructions InstructionsFor(UsageProvider provider)
    {
        if (provider == UsageProvider.Codex) return Words.Chinese ? CodexSetupChinese : CodexSetup;
        SetupInstructions guide = Words.Chinese ? ClaudeSetupChinese : ClaudeSetup;
        if (_claudeSnapshot.ErrorMessage is not (ClaudeUsageReader.ExpiredMessage or ClaudeDesktopUsageReader.FallbackMessage))
            return guide with { Command = _claudeCommand + " auth login" };

        return guide with
        {
            Title = T("Renew Claude Code access", "更新 Claude Code 授權"),
            Command = _claudeCommand,
            Steps =
            [
                T("1. Run the command below in PowerShell to open Claude Code.",
                    "1. 在 PowerShell 執行下方指令，開啟 Claude Code。"),
                T("2. Let Claude Code renew access. Sign in if prompted.",
                    "2. 等候 Claude Code 自動更新授權。若畫面要求登入，請依提示操作。"),
                T("3. Return to AI Monitor and select Retry.",
                    "3. 回到 AI Monitor，選擇「重試」。"),
            ],
        };
    }

    private void AddSetupEntry(List<Target> targets, Rectangle card, UsageProvider provider)
    {
        if (!HasQuota(SnapshotFor(provider)) && !IsChecking(provider))
        {
            targets.Add(new Target(provider == UsageProvider.Codex ? Part.CodexHelp : Part.ClaudeHelp,
                new Rectangle(card.X + 11, card.Y + 100, 96, 26), T($"{provider} setup help", $"{provider} 設定說明")));
        }
    }

    private void DrawUnavailableQuota(Graphics graphics, Rectangle card, PanelPalette palette, UsageProvider provider)
    {
        bool checking = IsChecking(provider);
        Ink(graphics, checking ? T("Checking quota…", "正在查詢額度…") : T("Quota unavailable", "無法取得額度"),
            new Rectangle(card.X + 11, card.Y + 35, card.Width - 22, 20),
            checking ? palette.Muted : palette.Warning, 13, bold: true);

        if (!checking)
        {
            Paragraph(graphics, SnapshotFor(provider).ErrorMessage is string error ? Words.QuotaError(error)
                : T("Open setup help for installation and sign-in.", "選擇「設定說明」查看安裝與登入方式。"),
                new Rectangle(card.X + 11, card.Y + 58, card.Width - 22, 37), palette.Muted, 11);
        }
    }

    private Target[] SetupGuideTargets(Rectangle card, UsageProvider provider)
    {
        int x = card.Left + 14;
        int y = card.Bottom - 43;
        return
        [
            new(Part.GuideDocs, new Rectangle(x, y, 81, 28), T("Official guide", "官方指南")),
            new(Part.GuideCopy, new Rectangle(x + 86, y, 88, 28), T("Copy command", "複製指令")),
            new(Part.GuideRetry, new Rectangle(x + 179, y, 50, 28), T("Retry", "重試"), !IsChecking(provider)),
            new(Part.Done, new Rectangle(card.Right - 65, y, 51, 28), T("Done", "完成")),
        ];
    }

    private string GuideStatus(UsageProvider provider)
    {
        if (IsChecking(provider)) return T("Checking quota…", "正在查詢額度…");
        UsageSnapshot snapshot = SnapshotFor(provider);
        if (HasQuota(snapshot)) return T("Quota detected.", "已取得額度資料。");
        return snapshot.ErrorMessage is string error ? Words.QuotaError(error)
            : T("Subscription quota was not reported.", "未收到訂閱額度資料。");
    }

    private string GuideDescription(UsageProvider provider)
    {
        SetupInstructions instructions = InstructionsFor(provider);
        return $"{instructions.Title}. {GuideStatus(provider)} {string.Join(" ", instructions.Steps)}"
            + T($" Run {instructions.Command}.", $" 執行指令為 {instructions.Command}。");
    }

    private void DrawSetupGuide(Graphics graphics, Rectangle card, PanelPalette palette, UsageProvider provider)
    {
        SetupInstructions guide = InstructionsFor(provider);
        Rectangle shadow = card;
        shadow.Offset(0, 4);
        Box(graphics, Rectangle.Inflate(shadow, 3, 3), 13, Color.FromArgb(66, Color.Black));
        Box(graphics, card, 11, palette.Field, palette.Accent);
        int x = card.Left + 14;
        int width = card.Width - 28;
        Ink(graphics, guide.Title, new Rectangle(x, card.Top + 13, width, 25), palette.Ink, 18, bold: true);
        Paragraph(graphics, GuideStatus(provider), new Rectangle(x, card.Top + 45, width, 34),
            HasQuota(SnapshotFor(provider)) || IsChecking(provider) ? palette.Muted : palette.Warning, 12);
        for (int i = 0; i < guide.Steps.Length; i++)
        {
            Paragraph(graphics, guide.Steps[i], new Rectangle(x, card.Top + 83 + i * 36, width, 34), palette.Ink, 12);
        }

        Rectangle command = new(x, card.Top + 200, width, 25);
        Box(graphics, command, 5, palette.Surface, palette.Edge);
        Ink(graphics, guide.Command, Rectangle.Inflate(command, -8, 0), palette.Accent, 12, bold: true);
        if (_guideFeedback is not null)
        {
            Ink(graphics, _guideFeedback, new Rectangle(x, card.Top + 225, width, 17), palette.Muted, 11);
        }
    }

    private static void Paragraph(Graphics graphics, string text, Rectangle bounds, Color ink, float size)
    {
        using Font font = new(SystemFonts.MessageBoxFont!.FontFamily, size, FontStyle.Regular, GraphicsUnit.Pixel);
        using SolidBrush brush = new(ink);
        using StringFormat format = new() { Trimming = StringTrimming.EllipsisWord, FormatFlags = StringFormatFlags.LineLimit };
        graphics.DrawString(text, font, brush, bounds, format);
    }

    private void OpenSetupGuide(UsageProvider provider)
    {
        ResetPointer(cancel: false);
        _setupGuide = provider;
        if (provider == UsageProvider.Claude)
        {
            string home = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
            _claudeCommand = File.Exists(Path.Combine(home, ".local", "bin", "claude.exe"))
                ? "& \"$HOME\\.local\\bin\\claude.exe\"" : ClaudeSetup.Command;
        }
        _guideFeedback = null;
        SetFocusPart(Part.GuideDocs);
        AccessibilityNotifyClients(AccessibleEvents.Reorder, -1);
    }

    private void DismissSetupGuide()
    {
        UsageProvider provider = _setupGuide!.Value;
        _setupGuide = null;
        _keepGuideOnHide = false;
        _guideFeedback = null;
        SetFocusPart(HasQuota(SnapshotFor(provider)) || IsChecking(provider)
            ? provider == UsageProvider.Codex ? Part.Codex : Part.Claude
            : provider == UsageProvider.Codex ? Part.CodexHelp : Part.ClaudeHelp);
        AccessibilityNotifyClients(AccessibleEvents.Reorder, -1);
    }

    private void CopySignInCommand()
    {
        if (_setupGuide is not UsageProvider provider) return;
        try
        {
            Clipboard.SetText(InstructionsFor(provider).Command);
            _guideFeedback = T("Command copied.", "已複製指令。");
        }
        catch (ExternalException)
        {
            _guideFeedback = T("The clipboard is busy. Try copying again.", "剪貼簿忙碌中，請再試一次。");
        }
    }

    private void OpenOfficialGuide()
    {
        if (_setupGuide is not UsageProvider provider) return;
        try
        {
            _keepGuideOnHide = true;
            using Process? browser = Process.Start(new ProcessStartInfo(InstructionsFor(provider).Url)
            {
                UseShellExecute = true,
            });
        }
        catch (Win32Exception)
        {
            _keepGuideOnHide = false;
            _guideFeedback = T("Could not open the default browser.", "無法開啟預設瀏覽器。");
        }
    }
}
