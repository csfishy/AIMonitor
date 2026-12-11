using System.Text;

namespace CodexUsageTray;

internal static class AgentActivityTests
{
    internal static void Run()
    {
        List<AgentActivity> events = [];
        foreach (bool isClaude in new[] { true, false })
        {
            DesktopChatTurn chat = new(events.Add, isClaude);
            chat.Observe(DesktopChatState.Idle, 100);
            chat.Observe(DesktopChatState.Responding, 200);
            chat.Observe(DesktopChatState.Responding, 500);
            chat.Observe(DesktopChatState.Unknown, 600);
            chat.Observe(DesktopChatState.Idle, 800);
            chat.Observe(DesktopChatState.Responding, 900);
            chat.Observe(DesktopChatState.Idle, 1300);
            chat.Observe(DesktopChatState.Idle, 1700);
            chat.Observe(DesktopChatState.Responding, 2000);
            chat.Detach();
            Check(events.Count == 4 && events.All(e => e.IsClaude == isClaude)
                && events[0].Phase == AgentPhase.Started && events[0].Id == events[1].Id
                && events[1].Phase == AgentPhase.ReplyEnded && events[1].Duration == TimeSpan.FromMilliseconds(1100)
                && events[1].Tokens == null && events[2].Id != events[0].Id && events[3].Phase == AgentPhase.Detached,
                "Desktop chat events attributed the reply incorrectly or included the completion debounce in its duration.");
            events.Clear();
        }
        Check(CompanionFamily.FacesLeft(new Rectangle(-500, 0, 244, 252), new Rectangle(-1920, 0, 1920, 1080))
            && !CompanionFamily.FacesLeft(new Rectangle(-1700, 0, 244, 252), new Rectangle(-1920, 0, 1920, 1080)),
            "Companion orientation did not follow its screen.");
        DateTimeOffset enabled = DateTimeOffset.Parse("2026-12-01T00:00:00Z");
        const string header = """{"type":"session_meta","payload":{"originator":"Codex Desktop","id":"thread"}}""";
        const string start = """{"type":"event_msg","payload":{"type":"task_started","turn_id":"a","root_turn_id":"a"}}""";
        const string complete = """{"type":"event_msg","payload":{"type":"task_complete","turn_id":"a","last_agent_message":"完成","duration_ms":32900}}""";
        string previous = header + "\n" + start + "\n" + complete + "\n";
        ActivityLog codex = new(false, false, enabled, Encoding.UTF8.GetByteCount(previous), events.Add, []);
        string contents = previous + start + "\n" + """
            {"type":"event_msg","payload":{"type":"item_completed","turn_id":"a","item":{"type":"UserMessage","id":"u"}}}
            {"type":"event_msg","payload":{"type":"user_message"}}
            {"type":"event_msg","payload":{"type":"item_completed","turn_id":"a","item":{"type":"UserMessage","id":"u2"}}}
            {"type":"event_msg","payload":{"type":"item_completed","turn_id":"a","item":{"type":"UserMessage","id":"u2"}}}
            {"type":"event_msg","payload":{"type":"turn_aborted","turn_id":"other"}}
            {"type":"token_usage_record","payload":{"turn_id":"a","turn_token_usage":{"total_tokens":512}}}
            """ + "\n" + complete + "\n";
        byte[] bytes = Encoding.UTF8.GetBytes(contents);
        codex.Read(new MemoryStream(bytes, 0, bytes.Length - 5), default);
        Check(events.Count == 2 && events[0].Phase == AgentPhase.Started && events[1].Phase == AgentPhase.Steered,
            "Codex turn history, duplicate message or unfinished UTF-8 record replayed.");
        codex.Read(new MemoryStream(bytes), default);
        codex.Read(new MemoryStream(bytes), default);
        Check(events.Count == 3 && events[2] is { Phase: AgentPhase.Completed, Summary: "完成", Tokens: 512 }
            && events[2].Duration == TimeSpan.FromMilliseconds(32900),
            "Codex result or token count missing.");

        events.Clear();
        ActivityLog child = new(false, false, enabled, 0, events.Add, []);
        Feed(child, """
            {"type":"session_meta","payload":{"originator":"Codex Desktop","source":{"subagent":{"thread_spawn":{}}},"subagent_history_start_ordinal":3}}
            {"type":"session_meta","payload":{"originator":"Codex Desktop","id":"parent"}}
            {"type":"event_msg","payload":{"type":"task_started","turn_id":"a","root_turn_id":"a"}}
            {"type":"event_msg","payload":{"type":"turn_aborted","turn_id":"a"}}
            {"type":"event_msg","payload":{"type":"task_started","turn_id":"b","root_turn_id":"a"}}
            {"type":"event_msg","payload":{"type":"turn_aborted","turn_id":"b"}}
            """);
        Check(events.Count == 2 && events[0].ParentId == "codex:a" && events[1].Phase == AgentPhase.Interrupted,
            "Codex subagent replayed inherited history or lost its parent.");

        events.Clear();
        Dictionary<string, string> parents = [];
        ActivityLog claude = new(true, false, enabled, 0, events.Add, parents);
        string input = """
            {"timestamp":"2026-11-30T00:00:00Z","type":"user","uuid":"old","sessionId":"s","message":{"content":"old"}}
            {"type":"user","uuid":"a","sessionId":"s","message":{"content":"hello"}}
            {"type":"assistant","uuid":"b","sessionId":"s","message":{"id":"m","usage":{"input_tokens":32,"output_tokens":6},"content":[{"type":"tool_use","name":"AskUserQuestion"}]}}
            {"type":"user","uuid":"c","sessionId":"s","toolUseResult":{},"message":{"content":[{"type":"tool_result"}]}}
            {"type":"user","uuid":"d","sessionId":"s","message":{"content":"correction"}}
            """;
        Feed(claude, input);
        ActivityLog mini = new(true, true, enabled, 0, events.Add, parents);
        Feed(mini, """
            {"type":"user","uuid":"mini","isSidechain":true,"sessionId":"s","message":{"content":"check"}}
            {"type":"assistant","uuid":"assist","isSidechain":true,"sessionId":"s","message":{"stop_reason":"end_turn","content":[{"type":"text","text":"ok"}]}}
            """);
        Feed(claude, input + "\n" + """
            {"type":"assistant","uuid":"t","sessionId":"s","message":{"id":"m","stop_reason":"end_turn","content":[{"type":"thinking"}]}}
            {"type":"assistant","uuid":"e","sessionId":"s","message":{"id":"m","usage":{"input_tokens":32,"output_tokens":9},"stop_reason":"end_turn","content":[{"type":"text","text":"done"}]}}
            """);
        Check(events.Count == 7 && events[1].Phase == AgentPhase.Waiting && events[3].Phase == AgentPhase.Steered
            && events[4].ParentId == events[0].Id && events[5].Summary == "ok" &&
            events[6] is { IsClaude: true, Phase: AgentPhase.Completed, Summary: "done", Tokens: 41 },
            "Claude subagent, tool result, steering or completion was misattributed.");

        // Current Claude Code subagents finish through SubagentHandback, never with end_turn.
        events.Clear();
        Dictionary<string, string> handbackParents = [];
        ActivityLog main = new(true, false, enabled, 0, events.Add, handbackParents);
        Feed(main, """
            {"type":"user","uuid":"p","sessionId":"h","message":{"content":"count files"}}
            {"type":"assistant","uuid":"q","sessionId":"h","message":{"stop_reason":"tool_use","content":[{"type":"tool_use","name":"Agent"}]}}
            """);
        ActivityLog handback = new(true, true, enabled, 0, events.Add, handbackParents);
        Feed(handback, """
            {"type":"user","uuid":"h0","isSidechain":true,"sessionId":"h","agentId":"x","message":{"content":"Count the files."}}
            {"type":"assistant","uuid":"h1","isSidechain":true,"sessionId":"h","message":{"stop_reason":"tool_use","content":[{"type":"tool_use","name":"Glob"}]}}
            {"type":"user","uuid":"h2","isSidechain":true,"sessionId":"h","toolUseResult":{},"message":{"content":[{"type":"tool_result"}]}}
            {"type":"assistant","uuid":"h3","isSidechain":true,"sessionId":"h","message":{"stop_reason":"tool_use","content":[{"type":"tool_use","name":"SubagentHandback","input":{"message":"39 C# files"}}]}}
            {"type":"user","uuid":"h4","isSidechain":true,"sessionId":"h","toolUseResult":{},"message":{"content":[{"type":"tool_result"}]}}
            """);
        AgentActivity[] helper = events.Where(e => e.ParentId != null).ToArray();
        Check(helper.Length == 4 && helper[0].Phase == AgentPhase.Started && helper[0].ParentId == events[0].Id
            && helper[^1] is { Phase: AgentPhase.Completed, Summary: "39 C# files" },
            "A Claude subagent that handed back its report was not completed.");

        // A slash command such as /usage gets no assistant reply and must not leave a companion.
        events.Clear();
        ActivityLog command = new(true, false, enabled, 0, events.Add, []);
        Feed(command, """
            {"type":"user","uuid":"caveat","isMeta":true,"sessionId":"u","message":{"content":"<local-command-caveat>The command below was run directly</local-command-caveat>"}}
            {"type":"user","uuid":"cmd","sessionId":"u","message":{"content":"<command-name>/usage</command-name>\n<command-message>usage</command-message>"}}
            """);
        Check(events.Count == 0, "A slash command without a reply started a Claude companion.");

        // A local command that printed its output never starts a turn, even if a later row arrives.
        Feed(command, """
            {"type":"user","uuid":"cmd2","sessionId":"u","message":{"content":"<command-name>/model</command-name>"}}
            {"type":"user","uuid":"out2","sessionId":"u","message":{"content":"<local-command-stdout>Set model</local-command-stdout>"}}
            {"type":"assistant","uuid":"late","sessionId":"u","message":{"stop_reason":"end_turn","content":[{"type":"text","text":"stale"}]}}
            """);
        Check(events.Count == 0, "A local slash command's output was followed by a phantom turn.");

        // A command that expands into a prompt starts its turn when Claude answers, even in one row.
        ActivityLog skill = new(true, false, enabled, 0, events.Add, []);
        Feed(skill, """
            {"type":"user","uuid":"sk","timestamp":"2026-12-11T01:00:00Z","sessionId":"k","message":{"content":"<command-name>/review</command-name>"}}
            {"type":"assistant","uuid":"sr","timestamp":"2026-12-11T01:00:07Z","sessionId":"k","message":{"stop_reason":"end_turn","usage":{"input_tokens":5,"output_tokens":3},"content":[{"type":"text","text":"Looks good"}]}}
            """);
        Check(events.Count == 2 && events[0] is { Phase: AgentPhase.Started, Id: "claude:k:sk" }
            && events[1] is { Phase: AgentPhase.Completed, Summary: "Looks good", Tokens: 8 }
            && events[1].Duration == TimeSpan.FromSeconds(7),
            "A slash command answered in a single reply was not shown with its duration.");
    }

    private static void Feed(ActivityLog log, string content) =>
        log.Read(new MemoryStream(Encoding.UTF8.GetBytes(content + "\n")), default);

    private static void Check(bool success, string error)
    {
        if (!success) throw new InvalidOperationException(error);
    }
}
