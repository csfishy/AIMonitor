using System.Text.Json;
using ZstdSharp;

namespace CodexUsageTray;

internal readonly record struct TaskTokens(long Input, long Cached, long Output, long Reasoning, long Total,
    long CacheWrite = 0)
{
    public static TaskTokens operator +(TaskTokens left, TaskTokens right) =>
        new(left.Input + right.Input, left.Cached + right.Cached, left.Output + right.Output,
            left.Reasoning + right.Reasoning, left.Total + right.Total, left.CacheWrite + right.CacheWrite);

    public static TaskTokens operator -(TaskTokens left, TaskTokens right) =>
        new(left.Input - right.Input, left.Cached - right.Cached, left.Output - right.Output,
            left.Reasoning - right.Reasoning, left.Total - right.Total, left.CacheWrite - right.CacheWrite);

    internal bool IsValid => Input >= 0 && Cached >= 0 && Output >= 0 && Reasoning >= 0 && Total >= 0 && CacheWrite >= 0;
}

internal sealed record DesktopTurn(string Id, string RootId, string? Prompt, DateTimeOffset? CompletedAt,
    TaskTokens? Tokens, bool IsChild);

internal sealed record DesktopTask(string Prompt, DateTimeOffset CompletedAt, TaskTokens? Main, TaskTokens? Child)
{
    internal TaskTokens? Total => Main is TaskTokens main ? main + (Child ?? default) : null;
}

internal sealed record DesktopTaskScan(IReadOnlyList<DesktopTask> Tasks, int UnreadableFiles);

internal sealed class DesktopTaskReader
{
    private sealed record CachedLog(long Length, DateTime Modified, IReadOnlyList<DesktopTurn> Turns);

    private readonly string _home;
    private readonly Dictionary<string, CachedLog> _cache = new(StringComparer.OrdinalIgnoreCase);

    internal DesktopTaskReader(string? home = null)
    {
        string? configured = Environment.GetEnvironmentVariable("CODEX_HOME");
        _home = home ?? (string.IsNullOrWhiteSpace(configured)
            ? Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), ".codex")
            : configured);
    }

    internal DesktopTaskScan Scan(CancellationToken cancellationToken, Action<DesktopTaskScan>? progress = null)
    {
        List<FileInfo> files = [];
        int unreadable = 0;
        foreach (string folder in new[] { "sessions", "archived_sessions" })
        {
            string directory = Path.Combine(_home, folder);
            if (!Directory.Exists(directory))
            {
                continue;
            }

            try
            {
                files.AddRange(new DirectoryInfo(directory).EnumerateFiles("*.jsonl*", SearchOption.AllDirectories)
                    .Where(file => file.Name.EndsWith(".jsonl", StringComparison.OrdinalIgnoreCase)
                        || file.Name.EndsWith(".jsonl.zst", StringComparison.OrdinalIgnoreCase)));
            }
            catch (Exception exception) when (exception is IOException or UnauthorizedAccessException)
            {
                unreadable++;
            }
        }

        List<DesktopTurn> turns = [];
        HashSet<string> seen = new(StringComparer.OrdinalIgnoreCase);
        int scanned = 0;
        foreach (FileInfo file in files.OrderByDescending(file => file.LastWriteTimeUtc))
        {
            cancellationToken.ThrowIfCancellationRequested();
            seen.Add(file.FullName);
            try
            {
                long length = file.Length;
                DateTime modified = file.LastWriteTimeUtc;
                if (!_cache.TryGetValue(file.FullName, out CachedLog? log)
                    || log.Length != length || log.Modified != modified)
                {
                    using FileStream stream = new(file.FullName, FileMode.Open, FileAccess.Read,
                        FileShare.ReadWrite | FileShare.Delete, 64 * 1024, FileOptions.SequentialScan);
                    using Stream content = file.Extension.Equals(".zst", StringComparison.OrdinalIgnoreCase)
                        ? new DecompressionStream(stream)
                        : stream;
                    using StreamReader reader = new(content, bufferSize: 64 * 1024, leaveOpen: true);
                    log = new CachedLog(length, modified, ReadRollout(reader, cancellationToken));
                    _cache[file.FullName] = log;
                }

                turns.AddRange(log.Turns);
            }
            catch (Exception exception) when (exception is IOException or UnauthorizedAccessException
                or ZstdException)
            {
                unreadable++;
                if (_cache.TryGetValue(file.FullName, out CachedLog? previous))
                {
                    turns.AddRange(previous.Turns);
                }
            }

            scanned++;
            if (scanned == 8 || scanned % 128 == 0)
            {
                progress?.Invoke(new DesktopTaskScan(CollectTasks(turns), unreadable));
            }
        }

        foreach (string removed in _cache.Keys.Where(path => !seen.Contains(path)).ToArray())
        {
            _cache.Remove(removed);
        }

        return new DesktopTaskScan(CollectTasks(turns), unreadable);
    }

    internal static IReadOnlyList<DesktopTask> CollectTasks(IEnumerable<DesktopTurn> turns)
    {
        DesktopTurn[] unique = turns.GroupBy(turn => turn.Id).Select(group => group
            .OrderByDescending(turn => turn.CompletedAt.HasValue)
            .ThenByDescending(turn => turn.Tokens?.Total ?? -1).First()).ToArray();
        Dictionary<string, TaskTokens> childUsage = [];
        foreach (DesktopTurn child in unique.Where(turn => turn.IsChild && turn.Tokens.HasValue))
        {
            childUsage[child.RootId] = childUsage.GetValueOrDefault(child.RootId) + child.Tokens!.Value;
        }

        return unique
            .Where(turn => !turn.IsChild && turn.CompletedAt.HasValue && turn.Prompt is not null)
            .OrderByDescending(turn => turn.CompletedAt)
            .Select(turn => new DesktopTask(turn.Prompt!, turn.CompletedAt!.Value, turn.Tokens,
                childUsage.TryGetValue(turn.Id, out TaskTokens child) ? child : null))
            .ToArray();
    }

    internal static IReadOnlyList<DesktopTurn> ReadRollout(TextReader reader, CancellationToken cancellationToken)
    {
        Dictionary<string, TurnState> turns = [];
        bool desktop = false;
        bool childSession = false;
        TaskTokens? lastThreadTotal = null;
        TurnState? active = null;
        string? line;
        while ((line = reader.ReadLine()) is not null)
        {
            cancellationToken.ThrowIfCancellationRequested();
            if (!line.Contains("\"session_meta\"", StringComparison.Ordinal)
                && (!desktop || (!line.Contains("\"token_usage_record\"", StringComparison.Ordinal)
                    && !line.Contains("\"event_msg\"", StringComparison.Ordinal))))
            {
                continue;
            }

            try
            {
                using JsonDocument document = JsonDocument.Parse(line);
                JsonElement row = document.RootElement;
                JsonElement payload = Property(row, "payload");
                string? kind = Text(row, "type");
                if (kind == "session_meta")
                {
                    desktop = string.Equals(Text(payload, "originator"), "Codex Desktop",
                        StringComparison.OrdinalIgnoreCase);
                    childSession = Property(Property(payload, "source"), "subagent").ValueKind
                        is not JsonValueKind.Undefined and not JsonValueKind.Null;
                    continue;
                }

                if (!desktop)
                {
                    continue;
                }

                if (kind == "token_usage_record")
                {
                    string? turnId = Text(payload, "turn_id");
                    if (turnId is not null && ReadTokens(Property(payload, "turn_token_usage")) is TaskTokens direct)
                    {
                        string rootId = Text(payload, "root_turn_id") ?? turnId;
                        if (!turns.TryGetValue(turnId, out TurnState? turn))
                        {
                            turn = new TurnState(turnId, rootId, childSession || rootId != turnId, lastThreadTotal);
                            turns.Add(turnId, turn);
                        }

                        turn.Direct = direct;
                    }

                    lastThreadTotal = ReadTokens(Property(payload, "thread_token_usage")) ?? lastThreadTotal;
                    continue;
                }

                if (kind != "event_msg")
                {
                    continue;
                }

                string? eventType = Text(payload, "type");
                string? id = Text(payload, "turn_id");
                switch (eventType)
                {
                    case "task_started" or "turn_started" when id is not null:
                        string rootId = Text(payload, "root_turn_id") ?? id;
                        active = new TurnState(id, rootId, childSession || rootId != id,
                            lastThreadTotal ?? (turns.Count == 0 ? default(TaskTokens) : null));
                        turns[id] = active;
                        break;
                    case "user_message" when active is not null:
                        active.HasUserMessage = true;
                        active.Prompt ??= PromptPreview(Text(payload, "message"));
                        break;
                    case "item_completed" when active is not null:
                        JsonElement item = Property(payload, "item");
                        if (Text(item, "type") is "UserMessage" or "user_message")
                        {
                            active.HasUserMessage = true;
                            JsonElement content = Property(item, "content");
                            if (content.ValueKind == JsonValueKind.Array)
                            {
                                active.Prompt ??= PromptPreview(string.Join(" ", content.EnumerateArray()
                                    .Select(part => Text(part, "text")).Where(part => part is not null)));
                            }
                        }

                        break;
                    case "token_count":
                        JsonElement totals = Property(Property(payload, "info"), "total_token_usage");
                        if (ReadTokens(totals) is TaskTokens cumulative)
                        {
                            lastThreadTotal = cumulative;
                            if (active is not null && active.Baseline is TaskTokens baseline)
                            {
                                TaskTokens difference = cumulative - baseline;
                                active.Fallback = difference.IsValid ? difference : null;
                            }
                        }

                        break;
                    case "task_complete" or "turn_completed" when id is not null
                        && turns.TryGetValue(id, out TurnState? completed):
                        completed.CompletedAt = CompletionTime(row, payload);
                        completed.Prompt ??= completed.HasUserMessage ? "Attachment or other input" : null;
                        if (ReferenceEquals(active, completed))
                        {
                            active = null;
                        }

                        break;
                    case "turn_aborted" or "task_aborted" when active?.Id == id:
                        active = null;
                        break;
                }

            }
            catch (JsonException)
            {
                // The Desktop process may still be writing the final line.
            }
        }

        return turns.Values.Where(turn => turn.CompletedAt.HasValue || turn.IsChild)
            .Select(turn => new DesktopTurn(turn.Id, turn.RootId, turn.Prompt, turn.CompletedAt,
                turn.Direct ?? turn.Fallback, turn.IsChild)).ToArray();
    }

    private sealed class TurnState(string id, string rootId, bool isChild, TaskTokens? baseline)
    {
        internal string Id { get; } = id;
        internal string RootId { get; } = rootId;
        internal bool IsChild { get; } = isChild;
        internal TaskTokens? Baseline { get; } = baseline;
        internal string? Prompt { get; set; }
        internal bool HasUserMessage { get; set; }
        internal DateTimeOffset? CompletedAt { get; set; }
        internal TaskTokens? Direct { get; set; }
        internal TaskTokens? Fallback { get; set; }
    }

    internal static string? PromptPreview(string? prompt)
    {
        if (string.IsNullOrWhiteSpace(prompt))
        {
            return null;
        }

        const int limit = 300;
        var preview = new System.Text.StringBuilder(limit);
        bool space = false;
        foreach (char character in prompt)
        {
            if (char.IsWhiteSpace(character) || char.IsControl(character))
            {
                space = preview.Length > 0;
                continue;
            }

            if (preview.Length >= limit - 1)
            {
                if (char.IsHighSurrogate(preview[^1]))
                {
                    preview.Length--;
                }

                return preview.Append('…').ToString();
            }

            if (space)
            {
                preview.Append(' ');
                space = false;
            }

            preview.Append(character);
        }

        return preview.ToString();
    }

    private static DateTimeOffset? CompletionTime(JsonElement row, JsonElement payload)
    {
        if (DateTimeOffset.TryParse(Text(row, "timestamp"), out DateTimeOffset timestamp))
        {
            return timestamp;
        }

        long? seconds = Number(payload, "completed_at");
        return seconds is >= 0 and <= 253402300799 ? DateTimeOffset.FromUnixTimeSeconds(seconds.Value) : null;
    }

    private static TaskTokens? ReadTokens(JsonElement usage)
    {
        if (Number(usage, "input_tokens") is not long input || Number(usage, "output_tokens") is not long output)
        {
            return null;
        }

        TaskTokens result = new(input, Number(usage, "cached_input_tokens") ?? 0, output,
            Number(usage, "reasoning_output_tokens") ?? 0, Number(usage, "total_tokens") ?? input + output);
        return result.IsValid ? result : null;
    }

    private static JsonElement Property(JsonElement element, string name) =>
        element.ValueKind == JsonValueKind.Object && element.TryGetProperty(name, out JsonElement property)
            ? property : default;

    private static string? Text(JsonElement element, string name) =>
        Property(element, name) is { ValueKind: JsonValueKind.String } property ? property.GetString() : null;

    private static long? Number(JsonElement element, string name) =>
        Property(element, name) is { ValueKind: JsonValueKind.Number } property && property.TryGetInt64(out long value)
            ? value : null;
}
