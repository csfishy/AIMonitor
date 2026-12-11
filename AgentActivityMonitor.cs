using System.Collections.Concurrent;

namespace CodexUsageTray;

internal enum AgentPhase { Started, Working, Steered, Waiting, Completed, Interrupted, Failed, ReplyEnded, Detached }

internal sealed record AgentActivity(string Id, bool IsClaude, AgentPhase Phase,
    string? ParentId = null, string? Summary = null, long? Tokens = null, TimeSpan? Duration = null,
    string? ConversationId = null);

/// <summary>Follows live transcripts and desktop chats independently of the history scan.</summary>
internal sealed class AgentActivityMonitor(Action<AgentActivity> onActivity) : IDisposable
{
    private readonly CancellationTokenSource _stop = new();
    private Task? _worker;
    private bool _disposed;

    internal void Start()
    {
        if (_worker != null || _disposed) return;
        DateTimeOffset enabledAt = DateTimeOffset.UtcNow;
        CancellationToken token = _stop.Token;
        Task WatchDesktopChat(bool isClaude)
        {
            return Task.Factory.StartNew(() => new DesktopChatMonitor(isClaude, activity =>
            {
                if (!token.IsCancellationRequested) onActivity(activity);
            }).Run(token), token, TaskCreationOptions.LongRunning, TaskScheduler.Default);
        }
        _worker = Task.WhenAll(Task.Run(() => WatchAsync(enabledAt, token)), WatchDesktopChat(true), WatchDesktopChat(false));
    }

    private async Task WatchAsync(DateTimeOffset enabledAt, CancellationToken token)
    {
        string? home = Environment.GetEnvironmentVariable("CODEX_HOME");
        if (string.IsNullOrWhiteSpace(home))
            home = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), ".codex");

        void Notify(AgentActivity activity)
        {
            if (!token.IsCancellationRequested) onActivity(activity);
        }

        using ActivityDirectory codex = new(Path.Combine(home, "sessions"), false, enabledAt, Notify);
        using ActivityDirectory claude = new(Path.Combine(ClaudeTaskReader.GetConfigDirectory(), "projects"),
            true, enabledAt, Notify);
        try
        {
            while (!token.IsCancellationRequested)
            {
                codex.Poll(token);
                claude.Poll(token);
                await Task.Delay(150, token).ConfigureAwait(false);
            }
        }
        catch (OperationCanceledException) when (token.IsCancellationRequested) { }
    }

    public void Dispose()
    {
        if (_disposed) return;
        _disposed = true;
        _stop.Cancel();
        _ = (_worker ?? Task.CompletedTask).ContinueWith(_ => _stop.Dispose(), TaskScheduler.Default);
    }
}

/// <summary>Coalesces filesystem notifications and serializes all parsing on the monitor's worker.</summary>
internal sealed class ActivityDirectory(string root, bool claude, DateTimeOffset enabledAt,
    Action<AgentActivity> notify) : IDisposable
{
    private readonly Dictionary<string, ActivityLog> _logs = new(StringComparer.OrdinalIgnoreCase);
    private readonly Dictionary<string, string> _claudeParents = new(StringComparer.OrdinalIgnoreCase);
    private readonly ConcurrentDictionary<string, byte> _changed = new(StringComparer.OrdinalIgnoreCase);
    private FileSystemWatcher? _watcher;
    private volatile bool _rescan = true;
    private long _nextScan;

    internal void Poll(CancellationToken token)
    {
        if (_rescan || Environment.TickCount64 >= _nextScan)
        {
            Reconcile(token);
            _nextScan = Environment.TickCount64 + (_watcher == null ? 3000 : 30000);
        }

        if (_changed.IsEmpty) return;
        // Claude stores the subagent files beneath the matching session's directory.
        foreach (string path in _changed.Keys.OrderBy(path => path.Length))
        {
            token.ThrowIfCancellationRequested();
            if (!_changed.TryRemove(path, out _)) continue;
            try
            {
                using FileStream file = new(path, FileMode.Open, FileAccess.Read,
                    FileShare.ReadWrite | FileShare.Delete, 64 * 1024, FileOptions.SequentialScan);
                if (!_logs.TryGetValue(path, out ActivityLog? log))
                    _logs[path] = log = CreateLog(path, 0);
                log.Read(file, token);
            }
            catch (Exception error) when (error is FileNotFoundException or DirectoryNotFoundException)
            {
                if (_logs.Remove(path, out ActivityLog? gone)) gone.Interrupt();
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException)
            {
                // Short-lived write locks are retried on the next notification or reconciliation.
            }
        }
    }

    private ActivityLog CreateLog(string path, long offset)
    {
        bool child = claude && (Path.GetFileNameWithoutExtension(path).StartsWith("agent-", StringComparison.Ordinal)
            || Path.GetFileName(Path.GetDirectoryName(path)) == "subagents");
        return new ActivityLog(claude, child, enabledAt, offset, notify, _claudeParents);
    }

    private void Reconcile(CancellationToken token)
    {
        if (_watcher != null && (_rescan || !Directory.Exists(root)))
        {
            _watcher.Dispose();
            _watcher = null;
        }
        _rescan = false;
        if (!Directory.Exists(root)) return;

        try
        {
            if (_watcher == null)
            {
                _watcher = new FileSystemWatcher(root, "*.jsonl")
                {
                    IncludeSubdirectories = true,
                    NotifyFilter = NotifyFilters.FileName | NotifyFilters.LastWrite | NotifyFilters.Size
                };
                _watcher.Changed += Queue;
                _watcher.Created += Queue;
                _watcher.Deleted += Queue;
                _watcher.Renamed += (_, e) =>
                {
                    _changed[e.OldFullPath] = 0;
                    _changed[e.FullPath] = 0;
                };
                _watcher.Error += (_, _) => _rescan = true;
                _watcher.EnableRaisingEvents = true;
            }
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException
            or ArgumentException or System.ComponentModel.Win32Exception)
        {
            _watcher?.Dispose();
            _watcher = null;
        }

        try
        {
            // Only catalogue sizes, never replay the user's history when enabling interaction.
            EnumerationOptions options = new() { RecurseSubdirectories = true, IgnoreInaccessible = true };
            HashSet<string> present = new(StringComparer.OrdinalIgnoreCase);
            foreach (FileInfo file in new DirectoryInfo(root).EnumerateFiles("*.jsonl", options))
            {
                token.ThrowIfCancellationRequested();
                string path = file.FullName;
                present.Add(path);
                if (!_logs.TryGetValue(path, out ActivityLog? log))
                {
                    long offset = file.LastWriteTimeUtc < enabledAt.UtcDateTime ? file.Length : 0;
                    _logs[path] = log = CreateLog(path, offset);
                }
                if (log.Offset != file.Length) _changed[path] = 0;
            }
            foreach (string path in _logs.Keys)
                if (!present.Contains(path)) _changed[path] = 0;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
    }

    private void Queue(object sender, FileSystemEventArgs args) => _changed[args.FullPath] = 0;

    public void Dispose() => _watcher?.Dispose();
}
