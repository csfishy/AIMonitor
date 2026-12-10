using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Windows.Automation;
using Condition = System.Windows.Automation.Condition;

namespace CodexUsageTray;

internal enum DesktopChatState { Unknown, Idle, Responding }

/// <summary>Observes the composer controls for desktop chats on a background worker.</summary>
internal sealed class DesktopChatMonitor(bool isClaude, Action<AgentActivity> notify)
{
    private static readonly string[] SendNames =
        ["Send message", "Send Message", "傳送訊息", "發送訊息", "发送消息", "メッセージを送信"];
    private static readonly string[] StopNames =
        ["Stop response", "Stop generating", "Stop generating response", "Stop streaming", "Stop replying",
         "Stop Claude", "Stop Response", "Stop generation", "停止回覆", "停止回應", "停止生成", "停止回答", "停止回复", "応答を停止"];
    private static readonly Condition Send = Buttons(SendNames);
    private static readonly Condition Stop = Buttons(StopNames);
    private static readonly Condition ShortStop = Buttons(["Stop", "停止"]);
    private static readonly Condition Enabled = new PropertyCondition(AutomationElement.IsEnabledProperty, true);
    private static readonly Condition ActiveStop = new AndCondition(Stop, Enabled);
    private static readonly Condition ActiveShortStop = new AndCondition(ShortStop, Enabled);
    private static readonly Condition Attachment = Buttons(
        ["Add files, connectors, and more", "新增檔案、連接器等", "新增檔案、連接器和其他項目"]);
    private static readonly Condition ChatGptSend = Buttons(
        ["Send", "Send message", "Start voice mode", "Use voice mode", "傳送", "送出", "傳送訊息", "發送",
         "啟動語音模式", "使用語音模式", "发送", "发送消息", "送信"]);
    private static readonly Condition ChatGptStop = new OrCondition(Stop, ShortStop, Buttons(["停止產生", "停止產生回覆", "停止生成回覆"]));
    private static readonly Condition ChatGptEditor = new AndCondition(
        new PropertyCondition(AutomationElement.ControlTypeProperty, ControlType.Edit),
        Names(["Ask ChatGPT", "詢問 ChatGPT", "問問 ChatGPT", "問 ChatGPT", "向 ChatGPT 提問", "询问 ChatGPT", "ChatGPT に質問する"]));
    private static readonly Condition ChatGptWorkingEditor = new AndCondition(
        new PropertyCondition(AutomationElement.ControlTypeProperty, ControlType.Edit),
        Names(["Working…", "Working...", "處理中…", "執行中…", "作業中…", "正在處理…", "正在处理…"]));
    private readonly Dictionary<nint, Composer> _windows = [];

    private static Condition Buttons(string[] labels) => new AndCondition(
        new PropertyCondition(AutomationElement.ControlTypeProperty, ControlType.Button), Names(labels));

    private static Condition Names(string[] labels) =>
        new OrCondition(labels.Select(label => (Condition)new PropertyCondition(AutomationElement.NameProperty,
            label, PropertyConditionFlags.IgnoreCase)).ToArray());

    internal void Run(CancellationToken cancellation)
    {
        long nextScan = 0;
        do
        {
            long now = Environment.TickCount64;
            if (now >= nextScan)
            {
                foreach (var process in Process.GetProcessesByName(isClaude ? "claude" : "ChatGPT"))
                {
                    using (process)
                    {
                        try
                        {
                            nint window = process.MainWindowHandle;
                            if (window != 0 && !_windows.ContainsKey(window))
                                _windows.Add(window, new Composer(window, notify, isClaude));
                        }
                        catch (Exception e) when (e is InvalidOperationException or System.ComponentModel.Win32Exception)
                        {
                            // Window closed during discovery.
                        }
                    }
                }
                nextScan = now + 2500;
            }

            bool visible = false;
            foreach (var (handle, composer) in _windows)
            {
                if (cancellation.IsCancellationRequested) return;
                if (!IsWindow(handle))
                {
                    composer.State.Detach();
                    _windows.Remove(handle);
                    continue;
                }
                if (IsIconic(handle) || !IsWindowVisible(handle)) continue;
                visible = true;
                var state = composer.Sample();
                composer.State.Observe(state, Environment.TickCount64);
            }
            if (cancellation.WaitHandle.WaitOne(visible ? 330 : 1100)) return;
        }
        while (!cancellation.IsCancellationRequested);
    }

    internal sealed class Composer(nint window, Action<AgentActivity> emit, bool isClaude)
    {
        private AutomationElement? _scope;
        private long _nextDiscovery;
        internal DesktopChatTurn State { get; } = new(emit, isClaude);

        internal DesktopChatState Sample()
        {
            try
            {
                if (_scope != null)
                {
                    var state = ReadControls(_scope);
                    if (state != DesktopChatState.Unknown) return state;
                    _scope = null;
                }

                long now = Environment.TickCount64;
                if (now < _nextDiscovery) return DesktopChatState.Unknown;
                _nextDiscovery = now + 1200;
                var root = AutomationElement.FromHandle(window);
                if (!isClaude) return FindChatGptComposer(root);
                var button = FindVisible(root, new OrCondition(Send, ActiveStop));
                if (button != null)
                {
                    _scope = TreeWalker.ControlViewWalker.GetParent(button);
                }
                else
                {
                    // In some builds the active stop button is labelled only "Stop".
                    // Such a label is meaningful only beside the chat attachment controls.
                    var attachment = FindVisible(root, Attachment);
                    if (attachment != null)
                    {
                        var toolbar = TreeWalker.ControlViewWalker.GetParent(attachment);
                        if (toolbar != null) _scope = TreeWalker.ControlViewWalker.GetParent(toolbar);
                    }
                }
                return _scope == null ? DesktopChatState.Unknown : ReadControls(_scope);
            }
            catch (Exception error) when (error is ElementNotAvailableException or COMException
                or InvalidOperationException or ArgumentException or UnauthorizedAccessException or TimeoutException)
            {
                // Chromium replaces the input subtree on navigation and during initial hydration.
                _scope = null;
                return DesktopChatState.Unknown;
            }
        }

        private DesktopChatState FindChatGptComposer(AutomationElement root)
        {
            // Chat, Work and Codex share the same executable and generic Send/Stop labels.
            // Anchor those labels to the editor specifically named "Ask ChatGPT".
            var editor = FindVisible(root, ChatGptEditor);
            var scope = editor;
            for (int depth = 0; scope != null && depth < 7; depth++)
            {
                scope = TreeWalker.ControlViewWalker.GetParent(scope);
                if (scope == null || scope.Current.ControlType == ControlType.Document ||
                    scope.Current.ControlType == ControlType.Window) break;
                var state = ReadControls(scope, locating: true);
                if (state == DesktopChatState.Unknown) continue;
                _scope = scope;
                return state;
            }
            return DesktopChatState.Unknown;
        }

        private DesktopChatState ReadControls(AutomationElement scope, bool locating = false)
        {
            var stop = isClaude ? FindClaudeStop(scope) : FindVisible(scope, ChatGptStop);
            bool responding = stop?.Current.IsEnabled == true;
            if (isClaude)
                return responding ? DesktopChatState.Responding
                    : FindVisible(scope, Send) != null ? DesktopChatState.Idle : DesktopChatState.Unknown;

            if (FindVisible(scope, ChatGptEditor) == null &&
                (!responding || FindVisible(scope, ChatGptWorkingEditor) == null))
                return DesktopChatState.Unknown;
            if (responding) return DesktopChatState.Responding;
            // An empty editor can replace Send with a voice button or hide the primary action.
            return !locating || FindVisible(scope, ChatGptSend) != null ? DesktopChatState.Idle : DesktopChatState.Unknown;
        }

        private static AutomationElement? FindClaudeStop(AutomationElement scope)
        {
            var stop = FindVisible(scope, ActiveStop);
            if (stop != null) return stop;
            // The Code tab composer in the same window also has a bare "Stop" button, and its
            // sessions are already followed through transcripts. Trust a bare "Stop" only
            // beside the attachment control that exists in Chat.
            var shortStop = FindVisible(scope, ActiveShortStop);
            return shortStop != null && NearChatAttachment(scope) ? shortStop : null;
        }

        private static bool NearChatAttachment(AutomationElement scope)
        {
            var element = scope;
            for (int depth = 0; element != null && depth < 3; depth++)
            {
                if (FindVisible(element, Attachment) != null) return true;
                element = TreeWalker.ControlViewWalker.GetParent(element);
                if (element == null || element.Current.ControlType == ControlType.Document ||
                    element.Current.ControlType == ControlType.Window) break;
            }
            return false;
        }

        private static AutomationElement? FindVisible(AutomationElement scope, Condition condition) =>
            scope.FindFirst(TreeScope.Descendants, new AndCondition(condition,
                new PropertyCondition(AutomationElement.IsOffscreenProperty, false)));
    }

    [DllImport("user32.dll")] private static extern bool IsWindow(nint handle);
    [DllImport("user32.dll")] private static extern bool IsWindowVisible(nint handle);
    [DllImport("user32.dll")] private static extern bool IsIconic(nint handle);
}

internal sealed class DesktopChatTurn(Action<AgentActivity> emit, bool isClaude)
{
    private string? _id;
    private long? _firstIdle;
    private long _started;
    private long _lastKnown;

    internal void Observe(DesktopChatState state, long now)
    {
        if (state == DesktopChatState.Unknown)
        {
            _firstIdle = null;
            if (_id != null && now - _lastKnown > 15000) Detach();
            return;
        }
        _lastKnown = now;
        if (state == DesktopChatState.Responding)
        {
            _firstIdle = null;
            if (_id != null) return;
            _started = now;
            _id = (isClaude ? "claude-chat:" : "chatgpt-chat:") + Guid.NewGuid().ToString("N");
            emit(new AgentActivity(_id, isClaude, AgentPhase.Started));
        }
        else if (_id != null)
        {
            if (_firstIdle is not long ended)
            {
                _firstIdle = now;
                return;
            }
            emit(new AgentActivity(_id, isClaude, AgentPhase.ReplyEnded, Duration: TimeSpan.FromMilliseconds(ended - _started)));
            _id = null;
        }
    }

    internal void Detach()
    {
        if (_id != null) emit(new AgentActivity(_id, isClaude, AgentPhase.Detached));
        _id = null;
    }
}
