#pragma once
namespace logs {
Tokens usage(const J &u, bool claude = false) {
    LL in = val(u, "input_tokens"), out = val(u, "output_tokens"), write = val(u, "cache_creation_input_tokens"),
       cache = val(u, "cache_read_input_tokens");
    if (claude)
        return {in + write + cache, cache, out, 0, in + out + write + cache, write};
    return {in, val(u, "cached_input_tokens"), out, val(u, "reasoning_output_tokens"),
            val(u, "total_tokens", in + out)};
}
// Codex can put a long file list in front of the request. Extract the
// request before applying the panel's 170-character display limit.
W promptExcerpt(const S &text) {
    if (text.starts_with("# Files mentioned")) {
        auto pos = text.find("## My request:");
        if (pos != S::npos) {
            auto start = text.find_first_not_of(" \t\r\n", pos + 14);
            if (start != S::npos && text.compare(start, 11, "[AIMonitor-") == 0)
                return clean(wide(text.substr(start)));
        }
    }
    return clean(wide(text));
}
W excerpt(const J &content) {
    if (content.is_string())
        return promptExcerpt(content.get_ref<const S &>());
    W t;
    for (auto &part : content)
        if (str(part, "type") == "text") {
            t += wide(str(part, "text")) + L" ";
            if (t.size() > 300)
                break;
        }
    return clean(t);
}
bool has(const J &arr, const S &type) {
    for (auto &v : arr)
        if (str(v, "type") == type)
            return true;
    return false;
}
using Tasks = map<S, TaskRow>;
map<S, S> parents;
// Complete scans only. The panel also publishes a partial preview while loading.
vector<TaskRow> ledger[2];
unsigned revision[2]{};
atomic<unsigned> changeId{0};
struct Billing {
    map<S, S> owners;
    map<S, Tokens> messages;
    S source, tool, agent, parent, session;
    LL first = 0;
};
struct Reader {
    Billing *bill = nullptr;
    size_t serial = 0;
    bool claude = false, child = false, desktop = false, active = false, partial = false, live = false,
         direct = false;
    // Only the first header identifies the file. Forks embed copied session headers.
    bool liveHeader = false;
    LL liveSince = 0;
    S threadId, shape, msg, pending;
    W result, originalDirectory;
    S entrypoint;
    LL started = 0;
    Tokens last, baseline;
    TaskRow turn;
    map<S, Tokens> costs;
    map<S, S> ancestry;
    Tasks *tasks = nullptr;
    function<void(Event)> emit;
    void send(Phase p, W text = {}, LL dur = -1) {
        if (!live || !active || !emit)
            return;
        Event e{claude, p, turn.id, turn.parent, threadId, text, turn.known ? turn.used.total : -1, dur};
        if (p == Begin && !child && turn.parent.empty()) {
            e.target.kind = claude ? nav::Kind::ClaudeCode : nav::Kind::Codex;
            e.target.session = threadId;
            e.target.cwd = originalDirectory;
            e.target.entry = entrypoint;
        }
        if (p == Begin || p == Done || p == Fail || p == Abort || p == Wait || p == Guide)
            ++changeId;
        emit(move(e));
    }
    void start(S id, S parent, LL at, bool mid = false) {
        if (active && turn.id == id)
            return;
        // Only explicit interruption events produce a Stopped card.
        if (active)
            send(Detach);
        turn = {id, parent};
        partial = mid;
        started = at;
        shape.clear();
        msg.clear();
        result.clear();
        costs.clear();
        active = true;
        direct = false;
        baseline = last;
        if (claude && live && !child)
            parents[threadId] = id;
        send(Begin);
    }
    void finish(Phase phase, LL at, LL duration = -1) {
        if (!active)
            return;
        if (phase == Done) {
            turn.end = at;
            if (tasks && (!turn.prompt.empty() || child))
                (*tasks)[turn.id] = turn;
        }
        if (duration < 0 && started && at > started)
            duration = (at - started) * 1000;
        send(phase, result, duration);
        active = false;
        if (claude && live && !child && parents[threadId] == turn.id)
            parents.erase(threadId);
    }
    void codex(const J &r, const S &type, LL at) {
        auto &p = field(r, "payload");
        if (type == "session_meta") {
            if (live && liveHeader)
                return;
            liveHeader = live;
            if (live && p.contains("forked_from_id") && !field(p, "forked_from_id").is_null())
                liveSince = max(liveSince, at > 2 ? at - 2 : 0LL);
            threadId = str(p, "id");
            desktop = lower(wide(str(p, "originator"))) == L"codex desktop";
            auto &sub = field(field(p, "source"), "subagent");
            child = !sub.is_null();
            if (child && live && !field(sub, "thread_spawn").is_object())
                desktop = false;
            return;
        }
        if (!desktop)
            return;
        // Reject foreign work before it can change turn state or token baselines.
        if (live && !threadId.empty() && str(p, "thread_id", threadId) != threadId)
            return;
        S raw = str(p, "turn_id"), id = raw.empty() ? "" : "cx:" + raw,
          root = str(p, "root_turn_id", str(field(p, "turn_attribution"), "root_turn_id"));
        S parent = root.empty() || root == raw ? "" : "cx:" + root;
        if (type == "token_usage_record") {
            auto &u = field(p, "turn_token_usage");
            auto &total = field(p, "thread_token_usage");
            if (total.is_object())
                last = usage(total);
            if (!id.empty() && u.is_object() && u.contains("output_tokens") && u.contains("input_tokens")) {
                auto use = usage(u);
                if (turn.id == id) {
                    turn.used = use;
                    turn.known = direct = true;
                    if (active)
                        send(Work);
                    else if (turn.end) {
                        active = true;
                        send(Done, result);
                        active = false;
                    }
                }
                if (tasks) {
                    auto &t = (*tasks)[id];
                    t.id = id;
                    t.used = use;
                    t.known = true;
                    if (!parent.empty())
                        t.parent = parent;
                }
            }
            return;
        }
        if (type != "event_msg")
            return;
        auto k = str(p, "type");
        auto &item = field(p, "item");
        auto it = str(item, "type");
        if (k == "task_started" || k == "turn_started") {
            if (id.empty() || (child && parent.empty()) ||
                str(field(p, "turn_attribution"), "turn_trigger") == "guardian_review")
                return;
            // Copied starts can have fresh envelope timestamps but retain the old started_at.
            LL originalStart = val(p, "started_at", at);
            if (live && originalStart > 0 && originalStart < liveSince)
                return;
            start(id, parent, originalStart);
            return;
        }
        if (live && !active && !child && !id.empty() && k == "item_completed" &&
            (it == "CommandExecution" || it == "FileChange" || it == "Reasoning" || it == "McpToolCall" ||
             it == "SubAgentActivity"))
            start(id, "", at, true);
        if (k == "token_count") {
            auto &u = field(field(p, "info"), "total_token_usage");
            if (u.contains("total_tokens")) {
                last = usage(u);
                if (active && !direct && !partial && last.total >= baseline.total) {
                    turn.used = last - baseline;
                    turn.known = true;
                }
            }
        }
        if (!active || (!id.empty() && turn.id != id))
            return;
        if (k == "user_message" || (k == "item_completed" && (it == "UserMessage" || it == "user_message"))) {
            auto mid = str(item, "id", str(p, "id"));
            if ((!shape.empty() && shape != k) || (!mid.empty() && mid == msg))
                return;
            if (!shape.empty() || partial)
                send(Guide);
            shape = k;
            msg = mid;
            if (turn.prompt.empty()) {
                turn.prompt = excerpt(k == "user_message" ? field(p, "message") : field(item, "content"));
                if (turn.prompt.empty())
                    turn.prompt = L"Attachment";
            }
        } else if (k == "item_completed" && it == "AgentMessage" && str(item, "phase") == "final_answer")
            result = excerpt(field(item, "content"));
        else if (k == "item_completed" || k == "exec_command_begin" || k == "exec_command_end")
            send(Work);
        else if (k == "request_user_input" || k == "exec_approval_request" || k == "apply_patch_approval_request")
            send(Wait);
        else if (k == "turn_aborted" || k == "task_aborted")
            finish(Abort, at);
        else if (k == "task_failed" || k == "turn_failed")
            finish(Fail, at);
        else if (k == "task_complete" || k == "turn_completed") {
            auto summary = excerpt(field(p, "last_agent_message"));
            if (!summary.empty())
                result = summary;
            S status = str(p, "status");
            finish(status == "failed"                               ? Fail
                   : status == "interrupted" || status == "aborted" ? Abort
                                                                    : Done,
                   val(p, "completed_at", at), val(p, "duration_ms", -1));
        }
    }
    void anthropic(const J &r, const S &type, LL at) {
        S uuid = str(r, "uuid");
        if (uuid.empty() || (!child && flag(r, "isSidechain")))
            return;
        threadId = str(r, "sessionId", threadId);
        if (live && !child) {
            if (originalDirectory.empty())
                originalDirectory = wide(str(r, "cwd"));
            if (entrypoint.empty())
                entrypoint = str(r, "entrypoint");
        }
        auto &m = field(r, "message");
        auto &c = field(m, "content");
        S parent = str(r, "parentUuid"), group;
        if (tasks && bill && child) {
            // Sidechains can repeat the parent's messages. Only bill unique assistant IDs.
            if (bill->session.empty())
                bill->session = threadId;
            if (bill->agent.empty())
                bill->agent = str(r, "agentId");
            if (bill->tool.empty())
                bill->tool = str(r, "parentToolUseID", str(r, "parentToolUseId", str(r, "parent_tool_use_id")));
            if (bill->source.empty())
                bill->source = str(r, "sourceToolAssistantUUID");
            if (bill->parent.empty() && !parent.empty())
                bill->parent = parent;
            if (!bill->first && at)
                bill->first = at;
            if (type == "assistant") {
                auto &u = field(m, "usage");
                if (u.contains("input_tokens") && u.contains("output_tokens"))
                    bill->messages[str(m, "id", str(r, "requestId", uuid))] = usage(u, true);
            }
            return;
        }
        if (tasks && ancestry.count(parent))
            group = ancestry[parent];
        if (tasks)
            ancestry[uuid] = group;
        if (tasks) {
            if (!ancestry.count(parent))
                group = turn.id;
            if (type == "user" && !flag(r, "isMeta") && !flag(r, "isCompactSummary") &&
                !r.contains("toolUseResult") && !has(c, "tool_result") && str(r, "promptSource") != "system" &&
                str(field(r, "origin"), "kind", "human") == "human") {
                W text = excerpt(c);
                if (text.empty() && c.is_array() && !c.empty())
                    text = L"Attachment";
                if (text.starts_with(L"[Request interrupted by user")) {
                    if (!group.empty()) {
                        auto &t = (*tasks)[group];
                        t.failed = true;
                        t.end = at;
                        t.waiting = false;
                    }
                } else if (!text.empty() && !text.starts_with(L"<local-command-") &&
                           !text.starts_with(L"<task-notification") && !text.starts_with(L"<system-reminder")) {
                    group = uuid;
                    auto &t = (*tasks)[group];
                    t.id = uuid;
                    t.prompt = text;
                    t.session = threadId;
                    t.began = at;
                    t.sequence = ++serial;
                }
            } else if (type == "assistant") {
                S key = str(m, "id", str(r, "requestId", uuid));
                if (ancestry.count("@" + key))
                    group = ancestry["@" + key];
                else if (!group.empty())
                    ancestry["@" + key] = group;
                if (!group.empty()) {
                    auto &t = (*tasks)[group];
                    auto &u = field(m, "usage");
                    if (u.contains("input_tokens") && u.contains("output_tokens")) {
                        auto a = usage(u, true);
                        t.used = t.used - costs[key] + a;
                        t.known = true;
                        costs[key] = a;
                        if (bill)
                            bill->messages[key] = a;
                    }
                    auto stop = str(m, "stop_reason");
                    t.waiting = has(c, "tool_use") && any_of(c.begin(), c.end(), [](auto &b) {
                                    return str(b, "name") == "AskUserQuestion";
                                });
                    t.failed = flag(r, "isApiErrorMessage") || stop == "refusal" || stop == "max_tokens" ||
                               stop == "error";
                    if (t.failed || stop == "end_turn" || stop == "stop_sequence")
                        t.end = at;
                }
            }
            if (type == "user" && !group.empty() && has(c, "tool_result"))
                (*tasks)[group].waiting = false;
            if (bill && !group.empty()) {
                bill->owners["u:" + uuid] = group;
                if (type == "assistant" && c.is_array())
                    for (auto &b : c)
                        if (str(b, "type") == "tool_use" && !str(b, "id").empty())
                            bill->owners["t:" + str(b, "id")] = group;
                auto agent = str(field(r, "toolUseResult"), "agentId");
                if (!agent.empty())
                    bill->owners["a:" + agent] = group;
            }
            turn.id = ancestry[uuid] = group;
            return;
        }
        if (type == "user") {
            if (has(c, "tool_result") || r.contains("toolUseResult")) {
                send(Work);
                return;
            }
            if (flag(r, "isMeta") || flag(r, "isCompactSummary") || str(r, "promptSource") == "system" ||
                (!child && str(field(r, "origin"), "kind", "human") != "human"))
                return;
            W text = excerpt(c);
            if (text.starts_with(L"[Request interrupted by user")) {
                finish(Abort, at);
                return;
            }
            if (text.starts_with(L"<local-command-")) {
                pending.clear();
                return;
            }
            if (text.starts_with(L"<command-")) {
                pending = uuid;
                return;
            }
            if (text.starts_with(L"<task-notification") || text.starts_with(L"<system-reminder") ||
                (text.empty() && !has(c, "image")))
                return;
            if (active && live) {
                if (msg != uuid)
                    send(Guide);
                msg = uuid;
                return;
            }
            S root = child ? parents[threadId] : "";
            if (child && root.empty())
                return;
            start("cl:" + threadId + ":" + uuid, root, at);
            turn.prompt = text.empty() ? L"Attachment" : text;
            msg = uuid;
            if (tasks)
                ancestry[uuid] = turn.id;
            return;
        }
        if (type != "assistant")
            return;
        auto stop = str(m, "stop_reason");
        bool end = stop == "end_turn" || stop == "stop_sequence";
        if (!active) {
            if (end && pending.empty() && !child)
                return;
            if (!live && pending.empty())
                return;
            S root = child ? parents[threadId] : "";
            if (child && root.empty())
                return;
            start("cl:" + threadId + ":" + (pending.empty() ? uuid : pending), root, at, pending.empty());
            pending.clear();
        }
        if (tasks && !group.empty() && group != turn.id)
            return;
        if (tasks)
            ancestry[uuid] = turn.id;
        auto &u = field(m, "usage");
        if (!partial && u.contains("input_tokens") && u.contains("output_tokens")) {
            S key = str(m, "id", str(r, "requestId", uuid));
            Tokens a = usage(u, true);
            turn.used = turn.used - costs[key] + a;
            costs[key] = a;
            turn.known = true;
        }
        if (flag(r, "isApiErrorMessage") || stop == "refusal" || stop == "max_tokens") {
            finish(Fail, at);
            return;
        }
        result = excerpt(c);
        for (auto &b : c)
            if (str(b, "name") == "SubagentHandback") {
                result = excerpt(field(field(b, "input"), "result"));
                end = true;
            }
        if (end)
            finish(Done, at);
        else if (has(c, "tool_use")) {
            bool ask = false;
            for (auto &b : c)
                if (str(b, "name") == "AskUserQuestion")
                    ask = true;
            send(ask ? Wait : Work);
        } else
            send(Work);
    }
    bool hasLast = false;
    S selected;
    set<S> nested, directIds;
    map<S, Tokens> bases;
    void rollout(const J &r, const S &kind, LL at) {
        auto &p = field(r, "payload");
        if (kind == "session_meta") {
            codex(r, kind, at);
            return;
        }
        if (!desktop)
            return;
        S id = str(p, "turn_id"), root = str(p, "root_turn_id", id), k = str(p, "type");
        auto create = [&]() -> TaskRow & {
            TaskRow &t = (*tasks)[id];
            t = {id, root != id ? root : ""};
            t.session = threadId;
            t.began = at;
            t.sequence = ++serial;
            if (child || root != id)
                nested.insert(id);
            return t;
        };
        auto valid = [](Tokens u) { return min({u.in, u.out, u.cache, u.reason, u.total}) >= 0; };
        auto read = [&](const J &u, Tokens &dest) {
            if (!field(u, "input_tokens").is_number_integer() || !field(u, "output_tokens").is_number_integer() ||
                !valid(usage(u)))
                return false;
            dest = usage(u);
            return true;
        };
        if (kind == "token_usage_record") {
            Tokens use;
            if (!id.empty() && read(field(p, "turn_token_usage"), use)) {
                if (!tasks->count(id))
                    create();
                auto &t = (*tasks)[id];
                t.known = true;
                t.used = use;
                directIds.insert(id);
            }
            if (read(field(p, "thread_token_usage"), last))
                hasLast = true;
            return;
        }
        if (kind != "event_msg")
            return;
        if ((k == "turn_started" || k == "task_started") && !id.empty()) {
            if (hasLast || tasks->empty())
                bases[id] = last;
            else
                bases.erase(id);
            create();
            selected = id;
            directIds.erase(id);
        } else if (k == "token_count") {
            if (read(field(field(p, "info"), "total_token_usage"), last)) {
                hasLast = true;
                if (!selected.empty() && bases.count(selected) && !directIds.count(selected)) {
                    auto &t = (*tasks)[selected];
                    t.used = last - bases[selected];
                    t.known = valid(t.used);
                    if (!t.known)
                        t.used = {};
                }
            }
        } else if ((k == "task_complete" || k == "turn_completed") && tasks->count(id)) {
            auto &t = (*tasks)[id];
            t.end = at ? at : val(p, "completed_at");
            auto status = str(p, "status");
            t.failed =
                status == "failed" || status == "interrupted" || status == "aborted" || status == "cancelled";
            t.waiting = false;
            if (id == selected)
                selected.clear();
        } else if (k == "task_aborted" || k == "turn_aborted") {
            if (tasks->count(id)) {
                auto &t = (*tasks)[id];
                t.failed = true;
                t.end = at;
                t.waiting = false;
            }
            if (id == selected)
                selected.clear();
        } else if (!selected.empty()) {
            if (k == "request_user_input" || k == "exec_approval_request" || k == "apply_patch_approval_request")
                (*tasks)[selected].waiting = true;
            if (k == "user_message" || k == "user_input_response")
                (*tasks)[selected].waiting = false;
            auto &item = field(p, "item");
            auto it = str(item, "type");
            if (k == "user_message" || (k == "item_completed" && (it == "UserMessage" || it == "user_message"))) {
                auto &t = (*tasks)[selected];
                if (t.prompt.empty() || t.prompt == L"Attachment or other input")
                    t.prompt = excerpt(k == "user_message" ? field(p, "message") : field(item, "content"));
                if (t.prompt.empty())
                    t.prompt = L"Attachment or other input";
            }
        }
    }
    void line(const S &l, LL minAt = 0) {
        if (!claude && l.find("\"session_meta\"") == S::npos && l.find("\"event_msg\"") == S::npos &&
            l.find("\"token_usage_record\"") == S::npos)
            return;
        if (!claude && tasks && l.find("\"event_msg\"") != S::npos) {
            size_t ix = l.find("\"payload\"");
            if (ix != S::npos) {
                auto s = string_view(l).substr(ix, 100);
                if (s.find("approval_request") == S::npos && s.find("request_user_input") == S::npos &&
                    s.find("user_input_response") == S::npos && s.find("task_started") == S::npos &&
                    s.find("turn_started") == S::npos && s.find("user_message") == S::npos &&
                    s.find("token_count") == S::npos && s.find("task_complete") == S::npos &&
                    s.find("turn_completed") == S::npos && s.find("turn_aborted") == S::npos &&
                    s.find("task_aborted") == S::npos && s.find("item_completed") == S::npos &&
                    s.find("type") < 40)
                    return;
            }
        }
        if (!claude && l.find("\"event_msg\"") != S::npos && l.find("\"task_complete\"") == S::npos &&
            l.find("\"turn_completed\"") == S::npos) {
            // Skip oversized tool output before allocating a JSON DOM for it.
            auto start = l.find("\"payload\"");
            if (start != S::npos) {
                auto head = string_view(l).substr(start, 180);
                if (head.find("exec_command_end") != S::npos || head.find("exec_command_begin") != S::npos) {
                    if (live)
                        send(Work);
                    return;
                }
                if (head.find("\"agent_message\"") != S::npos || head.find("agent_reasoning") != S::npos ||
                    head.find("patch_apply_") != S::npos)
                    return;
                if (head.find("item_completed") != S::npos && l.find("UserMessage") == S::npos &&
                    l.find("user_message") == S::npos && !live)
                    return;
            }
        }
        if (claude && l.find("\"uuid\"") == S::npos)
            return;
        auto r = parse(l);
        if (!r.is_object())
            return;
        S k = str(r, "type");
        LL at = isoTime(str(r, "timestamp"));
        if (minAt && at && at < minAt && k != "session_meta")
            return;
        if (claude)
            anthropic(r, k, at);
        else if (tasks)
            rollout(r, k, at);
        else {
            liveSince = max(liveSince, minAt);
            codex(r, k, at);
        }
    }
};
template <class F> void walk(fs::path dir, F fn) {
    error_code ec;
    fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
    for (; running && !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec))
            continue;
        auto p = it->path();
        if (p.extension() == L".jsonl" || p.wstring().ends_with(L".jsonl.zst"))
            fn(p);
    }
}
bool scanFile(fs::path path, Reader &r) {
    ifstream f(path, ios::binary);
    if (!f)
        return false;
    S l;
    if (path.extension() != L".zst") {
        while (running && getline(f, l))
            r.line(l);
        return true;
    }
    unique_ptr<ZSTD_DStream, decltype(&ZSTD_freeDStream)> decoder(ZSTD_createDStream(), ZSTD_freeDStream);
    if (!decoder || ZSTD_isError(ZSTD_initDStream(decoder.get())))
        return false;
    vector<char> in(131072), out(131072);
    while (running && f.read(in.data(), in.size()).gcount()) {
        ZSTD_inBuffer input{in.data(), (size_t)f.gcount(), 0};
        while (input.pos < input.size) {
            ZSTD_outBuffer output{out.data(), out.size(), 0};
            if (ZSTD_isError(ZSTD_decompressStream(decoder.get(), &output, &input)))
                return false;
            l.append(out.data(), output.pos);
            size_t pos = 0, next;
            while ((next = l.find('\n', pos)) != S::npos) {
                r.line(l.substr(pos, next - pos));
                pos = next + 1;
            }
            l.erase(0, pos);
            if (l.size() > 128 * 1024 * 1024)
                return false;
        }
    }
    if (!l.empty())
        r.line(l);
    return true;
}
struct Cached {
    uintmax_t size = 0;
    fs::file_time_type modified;
    Tasks tasks;
    Billing billing;
};
// Prefer explicit parent UUID / tool-use / agent links. A session-only fallback is
// safe only for a single possible parent. Never charge ambiguous concurrent turns.
void mergeChildren(Tasks &all, const map<S, S> &links, const vector<const Billing *> &children, set<S> seen) {
    map<S, vector<const TaskRow *>> sessions;
    for (auto &[id, t] : all)
        if (!t.session.empty())
            sessions[t.session].push_back(&t);
    for (auto child : children) {
        set<S> candidates;
        for (auto k : {"u:" + child->source, "u:" + child->parent, "t:" + child->tool, "a:" + child->agent})
            if (links.contains(k))
                candidates.insert(links.at(k));
        if (candidates.empty() && !child->session.empty()) {
            for (auto *row : sessions[child->session]) {
                const auto &t = *row;
                if (t.parent.empty() && (!child->first || !t.began || t.began <= child->first) &&
                    (!child->first || !t.end || t.end >= child->first))
                    candidates.insert(t.id);
            }
        }
        if (candidates.size() != 1 || !all.contains(*candidates.begin())) {
            for (auto &id : candidates)
                if (all.contains(id))
                    all.at(id).partialUsage = true;
            continue;
        }
        auto &t = all.at(*candidates.begin());
        if (!child->session.empty() && child->session != t.session)
            continue;
        for (auto &[key, cost] : child->messages)
            if (seen.insert(key).second)
                t.child = t.child + cost;
    }
}
void scan() {
    if (scanning || demo || (testing && panel))
        return;
    scanning = true;
    thread([] {
        static map<fs::path, Cached> cache;
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        set<fs::path> seen;
        for (int who = 1; who >= 0; who--) {
            Tasks all;
            map<S, S> links;
            set<S> charged;
            vector<const Billing *> subfiles;
            int bad = 0;
            auto process = [&](fs::path file) {
                auto folder = file.parent_path();
                bool side = who && folder.filename() == L"subagents" &&
                            folder.parent_path().parent_path().parent_path() == claudeRoot / L"projects";
                if (who && !side && folder.parent_path() != claudeRoot / L"projects")
                    return;
                seen.insert(file);
                error_code ec;
                auto n = fs::file_size(file, ec);
                auto modified = fs::last_write_time(file, ec);
                auto &ref = cache[file];
                if (ref.size != n || ref.modified != modified) {
                    Cached next{n, modified};
                    Reader r;
                    r.claude = who;
                    r.tasks = &next.tasks;
                    if (who) {
                        r.bill = &next.billing;
                        r.child = side;
                    }

                    try {
                        if (!scanFile(file, r)) {
                            bad++;
                            return;
                        }
                        if (side) {
                            auto &b = next.billing;
                            b.session = utf(folder.parent_path().filename().wstring());
                            if (b.agent.empty()) {
                                auto name = utf(file.filename().wstring());
                                if (name.starts_with("agent-"))
                                    b.agent = name.substr(6, name.find(".jsonl") - 6);
                            }
                        }
                        if (!who)
                            erase_if(next.tasks, [&](auto &pair) {
                                auto &t = pair.second;
                                return r.nested.count(pair.first) && t.parent.empty();
                            });
                        ref = move(next);
                    } catch (...) {
                        bad++;
                        return;
                    }
                }
                if (side) {
                    subfiles.push_back(&ref.billing);
                    return;
                }
                if (who) {
                    links.insert(ref.billing.owners.begin(), ref.billing.owners.end());
                    for (auto &[id, cost] : ref.billing.messages)
                        charged.insert(id);
                }
                for (auto &[id, t] : ref.tasks) {
                    auto &o = all[id];
                    if (o.id.empty() || (!o.end && t.end) ||
                        (!!o.end == !!t.end && ((!o.known && t.known) || o.used.total < t.used.total)))
                        o = t;
                }
            };
            auto publish = [&](bool complete = true) {
                if (who)
                    mergeChildren(all, links, subfiles, move(charged));
                map<S, Tokens> children;
                for (auto &[id, t] : all)
                    if (!t.parent.empty())
                        children[t.parent] = children[t.parent] + t.used;
                vector<TaskRow> list, history;
                for (auto &[id, t] : all)
                    if (t.parent.empty() && !t.prompt.empty()) {
                        if (!who)
                            t.child = children[id];
                        if (complete)
                            history.push_back(t);
                        if (t.end && !t.failed)
                            list.push_back(t);
                    }
                sort(list.begin(), list.end(), [](auto &a, auto &b) { return a.end > b.end; });
                post([who, bad, complete, history = move(history), list = move(list)]() mutable {
                    if (complete) {
                        if (bad)
                            for (auto &t : history)
                                t.partialUsage = true;
                        ledger[who] = move(history);
                        ++revision[who];
                    }
                    rows[who] = move(list);
                    unread[who] = bad;
                    refreshPanel();
                });
            };
            if (who)
                walk(claudeRoot / L"projects", process);
            else {
                // Show recent work while loading older and compressed rollouts in the background.
                vector<fs::path> files;
                walk(codexRoot / L"sessions", [&](auto path) { files.push_back(path); });
                sort(files.rbegin(), files.rend());
                LL preview = ms() + 1300;
                bool shown = testing;
                for (auto &file : files) {
                    process(file);
                    if (!shown && ms() >= preview && all.size() >= 12) {
                        publish(false);
                        shown = true;
                    }
                }
                walk(codexRoot / L"archived_sessions", process);
            }
            publish();
        }
        erase_if(cache, [&](auto &pair) { return !seen.count(pair.first); });
        post([] {
            scanning = false;
            refreshPanel();
        });
    }).detach();
}
struct Tail {
    Reader reader;
    uintmax_t offset = 0;
    bool header = false;
};
struct Watch {
    fs::path dir;
    bool cl;
    Handle folder, event;
    OVERLAPPED ov{};
    alignas(DWORD) BYTE buf[32768]{};
    map<fs::path, Tail> files;
    LL since = epoch(), recheck = 0;
    bool armed = false;
    Watch(fs::path path, bool claude) : dir(path), cl(claude) {
        folder.h =
            CreateFileW(dir.c_str(), FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                        nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
        ov.hEvent = event.h = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        arm();
        walk(dir, [&](fs::path p) {
            error_code ec;
            if (p.extension() == L".jsonl")
                files[p].offset = fs::file_size(p, ec);
        });
    }
    ~Watch() {
        if (armed) {
            CancelIoEx(folder.h, &ov);
            DWORD n;
            GetOverlappedResult(folder.h, &ov, &n, TRUE);
        }
    }
    void arm() {
        ResetEvent(event.h);
        armed = ReadDirectoryChangesW(folder.h, buf, sizeof(buf), TRUE,
                                      FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_SIZE |
                                          FILE_NOTIFY_CHANGE_LAST_WRITE,
                                      nullptr, &ov, nullptr);
    }
    void tail(fs::path p) {
        if (p.extension() != L".jsonl")
            return;
        error_code ec;
        auto size = fs::file_size(p, ec);
        if (ec) {
            if (files.count(p)) {
                files[p].reader.send(Detach);
                files.erase(p);
            }
            return;
        }
        auto &t = files[p];
        if (size == t.offset)
            return;
        if (size < t.offset) {
            t.reader.send(Detach);
            t = Tail{};
        }
        ifstream f(p, ios::binary);
        if (!f)
            return;
        auto &r = t.reader;
        S line;
        if (!t.header) {
            r.claude = cl;
            r.child = cl && p.wstring().find(L"\\subagents\\") != W::npos;
            r.live = true;
            r.emit = [](Event e) {
                post([e] {
                    if (watching)
                        activity(e);
                });
            };
            if (!cl && t.offset) {
                getline(f, line);
                r.line(line, since);
                f.clear();
                // For older logs a cumulative token count needs a baseline from the previous turn.
                if (t.offset > 0) {
                    f.seekg(t.offset > 4000000 ? t.offset - 4000000 : 0);
                    while (f.tellg() >= 0 && uintmax_t(f.tellg()) < t.offset && getline(f, line)) {
                        if (line.find("\"token_count\"") == S::npos &&
                            line.find("\"token_usage_record\"") == S::npos)
                            continue;
                        auto j = parse(line);
                        auto &payload = field(j, "payload");
                        auto &usageData = str(j, "type") == "token_usage_record"
                                              ? field(payload, "thread_token_usage")
                                              : field(field(payload, "info"), "total_token_usage");
                        if (usageData.contains("input_tokens"))
                            r.last = usage(usageData);
                    }
                    f.clear();
                }
            }
            t.header = true;
        }
        f.seekg(t.offset);
        while (running && getline(f, line)) {
            if (f.eof())
                break;
            try {
                r.line(line, since);
            } catch (...) {
            }
            t.offset = f.tellg();
        }
    }
    void poll() {
        if (armed && WaitForSingleObject(event.h, 0) == WAIT_OBJECT_0) {
            DWORD bytes = 0;
            set<fs::path> pending;
            if (GetOverlappedResult(folder.h, &ov, &bytes, FALSE) && bytes) {
                for (DWORD i = 0; i < bytes;) {
                    auto e = (FILE_NOTIFY_INFORMATION *)(buf + i);
                    pending.insert(dir / W(e->FileName, e->FileNameLength / 2));
                    if (!e->NextEntryOffset)
                        break;
                    i += e->NextEntryOffset;
                }
            } else
                recheck = 0;
            arm();
            for (auto &p : pending)
                tail(p);
        }
        if (ms() >= recheck) {
            recheck = ms() + (armed ? 30000 : 2500);
            walk(dir, [&](fs::path p) { tail(p); });
        }
    }
};
void monitor() {
    while (running) {
        if (!watching) {
            Sleep(300);
            continue;
        }
        int gen = scanId;
        parents.clear();
        Watch a(codexRoot / L"sessions", false), b(claudeRoot / L"projects", true);
        while (running && watching && gen == scanId) {
            a.poll();
            b.poll();
            Sleep(145);
        }
    }
}
} // namespace logs
