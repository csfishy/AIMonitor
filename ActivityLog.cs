using System.Buffers;
using System.Text.Json;

namespace CodexUsageTray;

/// <summary>One append-only live log. Retains identifiers and a short result, never the transcript.</summary>
internal sealed class ActivityLog(bool claude, bool claudeChild, DateTimeOffset enabledAt,
    long offset, Action<AgentActivity> notify, Dictionary<string, string> claudeParents)
{
    private bool _desktop;
    private bool _codexChild;
    private bool _hasHeader;
    private long _inheritedRows;
    private string? _thread;
    private string? _id;
    private string? _parent;
    private string? _latestResult;
    private string? _messageShape;
    private string? _messageId;
    // A slash command waiting to see whether Claude replies to it.
    private string? _commandId;
    private DateTimeOffset? _commandAt;
    private long? _tokens;
    private Dictionary<string, long>? _claudeUsage;
    private bool _partial;
    private DateTimeOffset? _claudeStarted;
    internal long Offset { get; private set; } = offset;

    internal void Read(Stream file, CancellationToken token)
    {
        if (file.Length < Offset)
        {
            Interrupt();
            _hasHeader = _desktop = _codexChild = false;
            _inheritedRows = 0;
            Offset = 0;
        }
        if (file.Length == Offset) return;
        if (!claude && !_hasHeader && Offset > 0)
        {
            // A session may already have megabytes of history when monitoring is enabled.
            file.Position = 0;
            using StreamReader header = new(file, leaveOpen: true);
            if (header.ReadLine() is string first)
            {
                try
                {
                    using JsonDocument meta = JsonDocument.Parse(first);
                    if (Text(meta.RootElement, "type") == "session_meta") ReadHeader(Get(meta.RootElement, "payload"));
                }
                catch (JsonException) { }
            }
        }

        file.Position = Offset;
        byte[] buffer = ArrayPool<byte>.Shared.Rent(64 * 1024);
        try
        {
            using MemoryStream partial = new();
            int count;
            while ((count = file.Read(buffer)) > 0)
            {
                token.ThrowIfCancellationRequested();
                int start = 0;
                while (start < count)
                {
                    int end = Array.IndexOf(buffer, (byte)'\n', start, count - start);
                    int length = (end < 0 ? count : end) - start;
                    // Large tool outputs and inline images need not be retained in memory.
                    const int maxRow = 8 * 1024 * 1024;
                    if ((end < 0 || partial.Length > 0) && partial.Length <= maxRow)
                        partial.Write(buffer, start, length);
                    if (end < 0) break;
                    if (_inheritedRows > 0) _inheritedRows--;
                    else if (partial.Length <= maxRow)
                        Accept(partial.Length == 0 ? buffer.AsMemory(start, length)
                            : partial.GetBuffer().AsMemory(0, (int)partial.Length));
                    partial.SetLength(0);
                    start = end + 1;
                    // Leave an incomplete line for the next notification, including split UTF-8 sequences.
                    Offset = file.Position - count + start;
                }
            }
        }
        finally
        {
            ArrayPool<byte>.Shared.Return(buffer);
        }
    }

    private void Accept(ReadOnlyMemory<byte> line)
    {
        if (line.IsEmpty) return;
        try
        {
            using JsonDocument document = JsonDocument.Parse(line);
            JsonElement row = document.RootElement;
            string? type = Text(row, "type");
            if (!claude && type == "session_meta")
            {
                // A fork contains its own header followed by an entire copy of its parent's
                // metadata and earlier turns. Only the first header describes this log.
                if (!_hasHeader)
                {
                    JsonElement meta = Get(row, "payload");
                    ReadHeader(meta);
                    if (_codexChild) _inheritedRows = Count(meta, "subagent_history_start_ordinal") ?? 0;
                }
                return;
            }
            if (Get(row, "timestamp") is { ValueKind: JsonValueKind.String } stamp &&
                stamp.TryGetDateTimeOffset(out DateTimeOffset timestamp) && timestamp < enabledAt) return;
            if (claude) ReadClaude(row, type);
            else if (_desktop) ReadCodex(Get(row, "payload"), type);
        }
        catch (JsonException) { }
    }

    private void ReadHeader(JsonElement meta)
    {
        _hasHeader = true;
        _thread = Text(meta, "id");
        JsonElement subagent = Get(Get(meta, "source"), "subagent");
        _codexChild = Get(subagent, "thread_spawn").ValueKind == JsonValueKind.Object;
        _desktop = string.Equals(Text(meta, "originator"), "Codex Desktop", StringComparison.OrdinalIgnoreCase)
            && (_codexChild || subagent.ValueKind is JsonValueKind.Undefined or JsonValueKind.Null);
    }

    private void ReadCodex(JsonElement payload, string? type)
    {
        string? turn = Text(payload, "turn_id");
        string? id = turn == null ? null : "codex:" + turn;
        if (type == "token_usage_record" && _id != null && id == _id)
            _tokens = Count(Get(payload, "turn_token_usage"), "total_tokens") ?? _tokens;
        if (type != "event_msg") return;
        string? kind = Text(payload, "type");
        if (kind is "task_started" or "turn_started" && id != null)
        {
            JsonElement attribution = Get(payload, "turn_attribution");
            string? root = Text(payload, "root_turn_id") ?? Text(attribution, "root_turn_id");
            // Forked transcripts begin with a copy of the parent's earlier turns, freshly timestamped.
            if (_codexChild && (root == null || root == turn)) return;
            if (Text(attribution, "turn_trigger") == "guardian_review") return;
            if (Count(payload, "started_at") is long started && started < enabledAt.ToUnixTimeSeconds()) return;
            string? parent = root != null && root != turn ? "codex:" + root : null;
            Start(id, parent);
            return;
        }

        JsonElement item = Get(payload, "item");
        string? itemType = Text(item, "type");
        if (_thread != null && Text(payload, "thread_id") is string thread && thread != _thread) return;
        // When enabled mid-turn, wait for fresh, positive evidence of live work before showing anything.
        if (_id == null && !_codexChild && id != null && kind == "item_completed" &&
            itemType is "CommandExecution" or "FileChange" or "Reasoning" or "McpToolCall" or "SubAgentActivity")
            Start(id, null, partial: true);
        if (_id == null || (id != null && _id != id)) return;

        switch (kind)
        {
            case "user_message":
            case "item_completed" when itemType is "UserMessage" or "user_message":
                // Some versions record both forms for each prompt. Follow the first form only.
                string? message = Text(item, "id") ?? Text(payload, "id");
                if (_messageShape != null && kind != _messageShape) return;
                if (message != null && message == _messageId) return;
                if (_messageShape != null || _partial) Emit(AgentPhase.Steered);
                _messageShape = kind;
                _messageId = message;
                break;
            case "item_completed" when itemType == "AgentMessage" && Text(item, "phase") == "final_answer":
                _latestResult = Excerpt(Get(item, "content"));
                break;
            case "item_completed":
            case "exec_command_begin":
            case "exec_command_end":
                Emit(AgentPhase.Working);
                break;
            case "request_user_input":
            case "exec_approval_request":
            case "apply_patch_approval_request":
                Emit(AgentPhase.Waiting);
                break;
            case "turn_aborted":
            case "task_aborted":
                Interrupt();
                break;
            case "task_failed":
            case "turn_failed":
                End(AgentPhase.Failed);
                break;
            case "task_complete":
            case "turn_completed":
                AgentPhase phase = Text(payload, "status") switch
                {
                    "failed" => AgentPhase.Failed,
                    "interrupted" or "aborted" => AgentPhase.Interrupted,
                    _ => AgentPhase.Completed
                };
                TimeSpan? duration = Count(payload, "duration_ms") is long ms && ms <= TimeSpan.MaxValue.TotalMilliseconds - 1
                    ? TimeSpan.FromMilliseconds(ms) : null;
                End(phase, DesktopTaskReader.PromptPreview(Text(payload, "last_agent_message")) ?? _latestResult, duration);
                break;
        }
    }

    private void ReadClaude(JsonElement row, string? type)
    {
        if (type is not ("user" or "assistant") || Text(row, "uuid") is not string uuid) return;
        if (!claudeChild && Flag(row, "isSidechain")) return;
        if (Text(row, "sessionId") is not string session) return;
        _thread = session;
        JsonElement message = Get(row, "message");
        JsonElement content = Get(message, "content");
        if (type == "user")
        {
            if (HasBlock(content, "tool_result") ||
                Get(row, "toolUseResult").ValueKind != JsonValueKind.Undefined)
            {
                if (_id != null) Emit(AgentPhase.Working);
                return;
            }
            if (Flag(row, "isMeta") || Flag(row, "isCompactSummary") || Text(row, "promptSource") == "system" ||
                (!claudeChild && Text(Get(row, "origin"), "kind") is not (null or "human"))) return;
            string? text = Excerpt(content)?.TrimStart();
            if (text?.StartsWith("[Request interrupted by user", StringComparison.Ordinal) == true)
            {
                Interrupt();
                return;
            }
            // A slash command is recorded as a user row. Local ones such as /usage or /model get
            // no reply, so only remember it: the turn starts if Claude answers it.
            if (text?.StartsWith("<command-name>", StringComparison.Ordinal) == true ||
                text?.StartsWith("<command-message>", StringComparison.Ordinal) == true)
            {
                if (_id == null)
                {
                    _commandId = uuid;
                    _commandAt = DateTimeOffset.TryParse(Text(row, "timestamp"), out var at) ? at : null;
                }
                return;
            }
            if (text?.StartsWith("<local-command-", StringComparison.Ordinal) == true)
            {
                // The command ran locally and produced its output; no reply will follow.
                _commandId = null;
                return;
            }
            if (text?.StartsWith("<task-notification", StringComparison.Ordinal) == true ||
                text?.StartsWith("<system-reminder", StringComparison.Ordinal) == true ||
                (text == null && !HasBlock(content, "image"))) return;
            if (_id != null)
            {
                if (uuid != _messageId)
                {
                    _messageId = uuid;
                    Emit(AgentPhase.Steered);
                }
                return;
            }
        }

        if (_id == null)
        {
            // An assistant row answering a remembered slash command begins that command's turn,
            // even when the whole reply is a single finished row.
            bool answersCommand = !claudeChild && type == "assistant" && _commandId != null;
            if (!claudeChild && type == "assistant" && !answersCommand
                && Text(message, "stop_reason") is "end_turn" or "stop_sequence") return;
            string? parent = claudeChild ? claudeParents.GetValueOrDefault(session) : null;
            if (claudeChild && parent == null) return;
            string turn = answersCommand ? _commandId! : uuid;
            DateTimeOffset? commandAt = _commandAt;
            _commandId = null;
            _commandAt = null;
            Start("claude:" + session + ":" + turn, parent, partial: type == "assistant" && !answersCommand);
            if (answersCommand) _claudeStarted = commandAt;
            else if (!_partial && DateTimeOffset.TryParse(Text(row, "timestamp"), out var started)) _claudeStarted = started;
            _messageId = uuid;
            if (parent == null) claudeParents[session] = _id!;
        }
        if (type != "assistant") return;

        JsonElement usage = Get(message, "usage");
        if (!_partial && Count(usage, "input_tokens") is long input && Count(usage, "output_tokens") is long output)
        {
            long total = input + output + (Count(usage, "cache_read_input_tokens") ?? 0)
                + (Count(usage, "cache_creation_input_tokens") ?? 0);
            string key = Text(message, "id") ?? Text(row, "requestId") ?? uuid;
            _claudeUsage ??= [];
            _tokens = (_tokens ?? 0) - _claudeUsage.GetValueOrDefault(key) + total;
            _claudeUsage[key] = total;
        }
        if (Flag(row, "isApiErrorMessage") || Text(message, "stop_reason") is "refusal" or "max_tokens")
            End(AgentPhase.Failed);
        else if (claudeChild && Handback(content) is JsonElement handback)
        {
            // Current Claude Code subagents never stop with end_turn: they finish by calling
            // SubagentHandback, whose message is the report delivered to the main session.
            TimeSpan? duration = _claudeStarted is DateTimeOffset start
                && DateTimeOffset.TryParse(Text(row, "timestamp"), out var finish) && finish >= start
                ? finish - start : null;
            End(AgentPhase.Completed, DesktopTaskReader.PromptPreview(Text(Get(handback, "input"), "message")), duration);
        }
        else if (Text(message, "stop_reason") is "end_turn" or "stop_sequence")
        {
            // Claude may repeat the same terminal stop reason on a thinking block and its
            // following text block. Wait for the actual reply before publishing the result.
            if (!HasBlock(content, "text") &&
                (HasBlock(content, "thinking") || HasBlock(content, "redacted_thinking"))) return;
            TimeSpan? duration = _claudeStarted is DateTimeOffset start
                && DateTimeOffset.TryParse(Text(row, "timestamp"), out var finish) && finish >= start
                ? finish - start : null;
            End(AgentPhase.Completed, Excerpt(content), duration);
        }
        else
            Emit(HasBlock(content, "tool_use", "AskUserQuestion") ? AgentPhase.Waiting : AgentPhase.Working);
    }

    private void Start(string id, string? parent, bool partial = false)
    {
        if (_id == id) return;
        Interrupt();
        _id = id;
        _parent = parent;
        _partial = partial;
        Emit(AgentPhase.Started);
    }

    private void Emit(AgentPhase phase, string? summary = null, TimeSpan? duration = null) =>
        notify(new AgentActivity(_id!, claude, phase, _parent, summary, _tokens, duration,
            _parent == null ? _thread : null));

    internal void Interrupt() => End(AgentPhase.Interrupted);

    private void End(AgentPhase phase, string? summary = null, TimeSpan? duration = null)
    {
        if (_id == null) return;
        Emit(phase, summary, duration);
        if (claude && _thread != null && claudeParents.GetValueOrDefault(_thread) == _id)
            claudeParents.Remove(_thread);
        _id = _parent = _messageShape = _messageId = _latestResult = null;
        _tokens = null;
        _claudeStarted = null;
        _claudeUsage = null;
    }

    private static string? Excerpt(JsonElement content)
    {
        if (content.ValueKind == JsonValueKind.String) return DesktopTaskReader.PromptPreview(content.GetString());
        if (content.ValueKind == JsonValueKind.Array)
            foreach (JsonElement block in content.EnumerateArray())
                if (Text(block, "type") == "text" && DesktopTaskReader.PromptPreview(Text(block, "text")) is string text)
                    return text;
        return null;
    }

    private static JsonElement? Handback(JsonElement content)
    {
        if (content.ValueKind != JsonValueKind.Array) return null;
        foreach (JsonElement block in content.EnumerateArray())
            if (Text(block, "type") == "tool_use" && Text(block, "name") == "SubagentHandback") return block;
        return null;
    }

    private static bool HasBlock(JsonElement content, string type, string? name = null) =>
        content.ValueKind == JsonValueKind.Array && content.EnumerateArray().Any(block =>
            Text(block, "type") == type && (name == null || Text(block, "name") == name));

    private static JsonElement Get(JsonElement row, string name) => row.ValueKind == JsonValueKind.Object &&
        row.TryGetProperty(name, out JsonElement value) ? value : default;
    private static string? Text(JsonElement row, string name) =>
        Get(row, name) is { ValueKind: JsonValueKind.String } value ? value.GetString() : null;
    private static bool Flag(JsonElement row, string name) => Get(row, name).ValueKind == JsonValueKind.True;
    private static long? Count(JsonElement row, string name) =>
        Get(row, name) is { ValueKind: JsonValueKind.Number } value && value.TryGetInt64(out long count) && count >= 0
            ? count : null;
}
