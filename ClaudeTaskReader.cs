using System.Text.Json;

namespace CodexUsageTray;

internal sealed class ClaudeTaskReader(string? configDirectory = null)
{
    private sealed record ObservedTask(string Id, DesktopTask Task);
    private sealed record CachedLog(long Length, DateTime Modified, IReadOnlyList<ObservedTask> Tasks);
    private sealed class Turn(string id, string prompt)
    {
        internal readonly string Id = id;
        internal readonly string Prompt = prompt;
        internal readonly Dictionary<string, TaskTokens> Usage = new(StringComparer.Ordinal);
        internal DateTimeOffset? CompletedAt;
    }

    private readonly string _projects = Path.Combine(configDirectory ?? GetConfigDirectory(), "projects");
    private readonly Dictionary<string, CachedLog> _cache = new(StringComparer.OrdinalIgnoreCase);

    internal static string GetConfigDirectory()
    {
        string? configured = Environment.GetEnvironmentVariable("CLAUDE_CONFIG_DIR");
        return string.IsNullOrWhiteSpace(configured)
            ? Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), ".claude")
            : configured;
    }

    internal DesktopTaskScan Scan(CancellationToken token)
    {
        if (!Directory.Exists(_projects))
        {
            _cache.Clear();
            return new DesktopTaskScan([], 0);
        }

        Dictionary<string, ObservedTask> tasks = new(StringComparer.Ordinal);
        HashSet<string> seen = new(StringComparer.OrdinalIgnoreCase);
        int unreadable = 0;
        try
        {
            foreach (DirectoryInfo project in new DirectoryInfo(_projects).EnumerateDirectories())
            {
                token.ThrowIfCancellationRequested();
                try
                {
                    // Child-agent logs are separate. Only attribute usage on the main transcript.
                    foreach (FileInfo file in project.EnumerateFiles("*.jsonl"))
                    {
                        token.ThrowIfCancellationRequested();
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
                                using StreamReader reader = new(stream);
                                log = new CachedLog(length, modified, ReadLog(reader, token));
                                _cache[file.FullName] = log;
                            }
                        }
                        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException)
                        {
                            unreadable++;
                        }

                        if (!_cache.TryGetValue(file.FullName, out CachedLog? cached)) continue;
                        foreach (ObservedTask observed in cached.Tasks)
                        {
                            if (!tasks.TryGetValue(observed.Id, out ObservedTask? previous)
                                || observed.Task.CompletedAt > previous.Task.CompletedAt)
                            {
                                tasks[observed.Id] = observed;
                            }
                        }
                    }
                }
                catch (Exception exception) when (exception is IOException or UnauthorizedAccessException)
                {
                    unreadable++;
                }
            }
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException)
        {
            unreadable++;
        }

        if (unreadable == 0)
        {
            foreach (string removed in _cache.Keys.Where(path => !seen.Contains(path)).ToArray()) _cache.Remove(removed);
        }

        return new DesktopTaskScan(tasks.Values.Select(observed => observed.Task)
            .OrderByDescending(task => task.CompletedAt).ToArray(), unreadable);
    }

    private static IReadOnlyList<ObservedTask> ReadLog(TextReader reader, CancellationToken token)
    {
        Dictionary<string, Turn?> owners = new(StringComparer.Ordinal);
        Dictionary<string, Turn> turns = new(StringComparer.Ordinal);
        Dictionary<string, Turn> messageOwners = new(StringComparer.Ordinal);
        Turn? last = null;
        string? line;
        while ((line = reader.ReadLine()) is not null)
        {
            token.ThrowIfCancellationRequested();
            if (!line.Contains("\"uuid\"", StringComparison.Ordinal)) continue;
            try
            {
                using JsonDocument json = JsonDocument.Parse(line);
                JsonElement row = json.RootElement;
                string? id = GetText(row, "uuid");
                if (id is null || IsTrue(row, "isSidechain")) continue;
                JsonElement message = Get(row, "message");
                string? parentId = GetText(row, "parentUuid");
                Turn? owner = parentId is not null && owners.TryGetValue(parentId, out Turn? branch)
                    ? branch : last;
                string? kind = GetText(row, "type");
                if (kind == "user" && HumanPrompt(row, message) is string prompt)
                {
                    // A duplicated entry from a resumed transcript represents the same prompt.
                    if (!turns.TryGetValue(id, out owner))
                    {
                        owner = new Turn(id, prompt);
                        turns.Add(id, owner);
                    }
                }
                else if (kind == "assistant")
                {
                    string response = GetText(message, "id") ?? GetText(row, "requestId") ?? id;
                    if (messageOwners.TryGetValue(response, out Turn? original))
                    {
                        owner = original;
                    }
                    else if (owner is not null) messageOwners.Add(response, owner);

                    if (owner is not null)
                    {
                        if (ReadTokens(Get(message, "usage")) is TaskTokens usage)
                        {
                            owner.Usage[response] = usage;
                        }

                        if (GetText(message, "stop_reason") is "end_turn" or "stop_sequence"
                            && DateTimeOffset.TryParse(GetText(row, "timestamp"), out DateTimeOffset finished))
                        {
                            owner.CompletedAt = finished;
                        }
                    }
                }

                owners[id] = owner;
                last = owner;
            }
            catch (JsonException)
            {
                // A Claude process can still be writing the last line.
            }
        }

        return turns.Values.Where(turn => turn.CompletedAt.HasValue)
            .Select(turn => new ObservedTask(turn.Id, new DesktopTask(turn.Prompt, turn.CompletedAt!.Value,
                turn.Usage.Count == 0 ? null : turn.Usage.Values.Aggregate((sum, value) => sum + value), null)))
            .ToArray();
    }

    private static string? HumanPrompt(JsonElement row, JsonElement message)
    {
        string? kind = GetText(Get(row, "origin"), "kind");
        if (IsTrue(row, "isMeta") || IsTrue(row, "isCompactSummary") || kind is not (null or "human")
            || GetText(row, "promptSource") == "system" || Get(row, "toolUseResult").ValueKind != JsonValueKind.Undefined)
        {
            return null;
        }

        JsonElement content = Get(message, "content");
        string? text = content.ValueKind == JsonValueKind.String ? content.GetString() : null;
        if (content.ValueKind == JsonValueKind.Array)
        {
            if (content.EnumerateArray().Any(block => GetText(block, "type") == "tool_result")) return null;
            text = string.Join(" ", content.EnumerateArray()
                .Where(block => GetText(block, "type") == "text").Select(block => GetText(block, "text")));
            if (string.IsNullOrWhiteSpace(text) && content.GetArrayLength() > 0) text = "Attachment or other input";
        }

        if (text?.TrimStart().StartsWith("<local-command-", StringComparison.Ordinal) == true
            || text?.TrimStart().StartsWith("<task-notification", StringComparison.Ordinal) == true
            || text?.TrimStart().StartsWith("<system-reminder", StringComparison.Ordinal) == true)
        {
            return null;
        }

        return DesktopTaskReader.PromptPreview(text);
    }

    private static TaskTokens? ReadTokens(JsonElement usage)
    {
        if (Number(usage, "input_tokens") is not long input || Number(usage, "output_tokens") is not long output)
            return null;
        long read = Number(usage, "cache_read_input_tokens") ?? 0;
        long write = Number(usage, "cache_creation_input_tokens") ?? 0;
        if (input < 0 || output < 0 || read < 0 || write < 0) return null;
        return new TaskTokens(input + read + write, read, output, 0, input + read + write + output, write);
    }

    private static bool IsTrue(JsonElement row, string name) => Get(row, name).ValueKind == JsonValueKind.True;

    private static JsonElement Get(JsonElement row, string name) =>
        row.ValueKind == JsonValueKind.Object && row.TryGetProperty(name, out JsonElement value) ? value : default;

    private static string? GetText(JsonElement row, string name) =>
        Get(row, name) is { ValueKind: JsonValueKind.String } value ? value.GetString() : null;

    private static long? Number(JsonElement row, string name) =>
        Get(row, name) is { ValueKind: JsonValueKind.Number } value && value.TryGetInt64(out long count) ? count : null;
}
