#pragma once
#include "claude_registry.hpp"
#include <optional>
namespace updates {
S hash(const S &bytes);
}
namespace tokenbar {
void refresh();
bool refreshPrompt();
}
namespace ui {
void replaceTasks(int who, vector<TaskRow> next);
}
namespace logs {
W creationMarker(const W &text) {
    auto start = text.find(L"[AIMonitor-");
    if (start == W::npos || start > 0 && (!text.starts_with(L"# Files mentioned") ||
                                          text.substr(0, start).find(L"My request:") == W::npos))
        return {};
    auto tag = text.substr(start, 28);
    if (tag.size() != 28 || tag.back() != L']' ||
        tag.substr(11, 16).find_first_not_of(L"0123456789abcdef") != W::npos)
        return {};
    return tag;
}

// Only use measured counters. A null, negative or malformed field must not
// silently become a measured zero or poison the following turn's baseline.
bool readUsage(const J &u, Tokens &dest, bool claude = false, bool totalOnly = false) {
    auto counter = [&](const char *k) {
        const auto &n = field(u, k);
        return n.is_number_integer() && n.get<uint64_t>() <= 1000000000000000ULL;
    };
    bool breakdown = counter("input_tokens") && counter("output_tokens");
    if (!breakdown && !(totalOnly && !claude && counter("total_tokens")))
        return false;
    for (auto key : {"input_tokens", "output_tokens", "cached_input_tokens", "reasoning_output_tokens",
                     "cache_creation_input_tokens", "cache_read_input_tokens", "total_tokens"})
        if (!field(u, key).is_null() && !counter(key))
            return false;
    LL in = val(u, "input_tokens"), out = val(u, "output_tokens");
    if (claude) {
        LL write = val(u, "cache_creation_input_tokens"), cache = val(u, "cache_read_input_tokens");
        dest = {in + write + cache, cache, out, 0, in + out + write + cache, write};
    } else
        dest = {in, val(u, "cached_input_tokens"), out, val(u, "reasoning_output_tokens"),
                val(u, "total_tokens", in + out)};
    return true;
}
bool measuredDelta(Tokens current, Tokens base, Tokens &cost) {
    cost = current - base;
    if (cost.total < 0) {
        cost = {};
        return false;
    }
    // A cumulative record may supply only a total. Do not infer a split
    // from the current endpoints when one of them lacks the breakdown.
    if (min({cost.in, cost.out, cost.cache, cost.reason}) < 0 ||
        !current.hasBreakdown() || !base.hasBreakdown())
        cost = {0, 0, 0, 0, cost.total};
    return true;
}
Phase codexEnd(const S &type, const S &status) {
    if (type == "turn_aborted" || type == "task_aborted" || status == "interrupted" ||
        status == "aborted" || status == "cancelled" || status == "canceled")
        return Abort;
    if (type == "turn_failed" || type == "task_failed" || status == "failed" || status == "error")
        return Fail;
    return Done;
}
bool codexTerminal(string_view type) {
    return type == "task_complete" || type == "turn_completed" || type == "turn_failed" ||
           type == "task_failed" || type == "turn_aborted" || type == "task_aborted";
}
// The skip path is only for a leading payload.type on the canonical
// event envelope. Unknown order, escaped strings and extra nesting must
// fall through to JSON parsing. Never classify a prompt by its contents.
string_view leadingEventType(string_view line) {
    auto pos = line.find("\"payload\"");
    if (pos == string_view::npos || line.find("\"event_msg\"") >= pos)
        return {};
    line.remove_prefix(pos + 9);
    auto take = [&](string_view literal) {
        auto first = line.find_first_not_of(" \t\r\n");
        if (first == string_view::npos || !line.substr(first).starts_with(literal))
            return false;
        line.remove_prefix(first + literal.size());
        return true;
    };
    if (!take(":") || !take("{") || !take("\"type\"") || !take(":") || !take("\""))
        return {};
    size_t end = line.find_first_of("\\\"");
    return end != string_view::npos && line[end] == '"' ? line.substr(0, end) : string_view{};
}
bool historyEvent(string_view k) {
    return k == "task_started" || k == "turn_started" || k == "user_message" || k == "item_completed" ||
           k == "user_input_response" || k == "token_count" || k == "request_user_input" ||
           k == "exec_approval_request" || k == "apply_patch_approval_request" || codexTerminal(k);
}
bool appHandoff(const J &payload) {
    const auto type=str(payload,"type");
    return (type=="task_started" || type=="turn_started") &&
           str(field(payload,"turn_attribution"),"turn_trigger")=="app_tool_send_message";
}
S rootTurn(const J &payload) {
    S root = str(payload, "root_turn_id");
    return root.empty() ? str(field(payload, "turn_attribution"), "root_turn_id") : root;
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
// One rule for the live reader, the history scan and the result reader: a
// typed request, never a tool result, metadata, compact summary or system prompt.
bool typedRecord(const J &r, const J &content, bool child = false) {
    return !flag(r, "isMeta") && !flag(r, "isCompactSummary") && !r.contains("toolUseResult") &&
           !has(content, "tool_result") && str(r, "promptSource") != "system" &&
           (child || str(field(r, "origin"), "kind", "human") == "human");
}
bool interruption(const W &text) {
    return text.starts_with(L"[Request interrupted by user");
}
// Local command output and injected notices never start or name a turn.
bool injected(const W &text) {
    return text.starts_with(L"<local-command-") || text.starts_with(L"<task-notification") ||
           text.starts_with(L"<system-reminder") || text.starts_with(L"<bash-stdout>") ||
           text.starts_with(L"<bash-stderr>");
}
// A slash command or a shell command (! mode). Claude Code logs a note before
// those that get no reply, such as /compact or a shell command in quiet mode.
bool command(const W &text) {
    return text.starts_with(L"<command-") || text.starts_with(L"<bash-input>");
}
bool quietNote(const J &r, const J &content) {
    if (!flag(r, "isMeta") || !content.is_string())
        return false;
    const auto &text = content.get_ref<const S &>();
    return text.starts_with("<local-command-caveat>") || text.starts_with("Caveat: The messages below were generated by the user while running local commands");
}
// A slash command is logged as <command-name>/x</command-name>
// <command-message>…</command-message><command-args>…</command-args>.
// Show it as "/x args". Other text is returned unchanged.
W commandPrompt(const W &text) {
    if (text.starts_with(L"<bash-input>")) {
        auto line = text.substr(12);
        return L"! " + line.substr(0, line.find(L"</bash-input>"));
    }
    if (!text.starts_with(L"<command-"))
        return text;
    auto tag = [&](wstring_view name) -> W {
        W open = L"<" + W(name) + L">", close = L"</" + W(name) + L">";
        auto a = text.find(open);
        if (a == W::npos)
            return {};
        a += open.size();
        auto b = text.find(close, a);
        if (b == W::npos)
            return {};
        auto v = text.substr(a, b - a);
        auto first = v.find_first_not_of(L" \t\r\n"), last = v.find_last_not_of(L" \t\r\n");
        return first == W::npos ? W{} : v.substr(first, last - first + 1);
    };
    W name = tag(L"command-name");
    if (name.empty())
        name = tag(L"command-message");
    if (name.empty() || name.find(L'<') != W::npos)
        return L"/…";
    if (!name.starts_with(L"/"))
        name = L"/" + name;
    W args = tag(L"command-args");
    return args.empty() || args.find(L'<') != W::npos ? name : name + L" " + args;
}
// Background agents. A turn may end its message while an Agent it started in
// the background is still running; the agent's result is announced later by a
// meta notification, and the reply that follows belongs to the same turn.
// Only explicit links count: the tool result must answer an Agent call of
// this turn and report an asynchronous launch with an agent ID, and the
// notification must name that agent ID. Order or timing alone proves nothing.
bool agentCall(const J &block) {
    auto name = str(block, "name");
    return str(block, "type") == "tool_use" && (name == "Agent" || name == "Task" || name == "Workflow") && !str(block, "id").empty();
}
S launchId(const J &u) {
    return str(u, "taskType") == "local_workflow" ? str(u, "taskId") : str(u, "agentId");
}
bool asyncLaunch(const J &u) {
    if (!u.is_object() || !(flag(u, "isAsync") || str(u, "status") == "async_launched")) return false;
    auto id = launchId(u);
    return id.size() >= 6 && id.size() <= 128 &&
           id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == S::npos;
}
S launchedAgent(const J &r, const J &content, const set<S> &calls) {
    const auto &u = field(r, "toolUseResult");
    if (!asyncLaunch(u)) return {};
    if (content.is_array())
        for (const auto &b : content)
            if (str(b, "type") == "tool_result" && calls.contains(str(b, "tool_use_id")))
                return launchId(u);
    return {};
}
bool mentionsAgent(const J &content, const S &id, bool meta = false) {
    auto notice = [&](string_view text) {
        // Desktop can deliver an internal subagent message before the XML
        // notification. Inspect only the envelope, never publish its contents.
        if (meta) {
            auto prefix = text.substr(0, 512);
            auto pos = prefix.find(id);
            auto atom = [](unsigned char c) { return isalnum(c) || c == '_' || c == '-'; };
            if (pos != string_view::npos && pos > 0 && !atom(text[pos-1]) &&
                (pos+id.size()==text.size() || !atom(text[pos+id.size()]))) {
                S header(prefix);
                for (auto &c:header) c=char(tolower((unsigned char)c));
                auto sub = header.find("subagent"), sent = header.find("sent"), label = header.rfind("agent",pos);
                auto message = header.find("message",sent);
                if (sub != S::npos && sent != S::npos && message != S::npos &&
                    label != S::npos && pos-label <= 32 &&
                    message-sent <= 24) return true;
            }
        }
        auto start = text.find_first_not_of(" \t\r\n");
        if (start == string_view::npos || !text.substr(start).starts_with("<task-notification>")) return false;
        auto end = text.find("</task-notification>",start);
        if (end == string_view::npos) return false;
        text = text.substr(start,end-start);
        auto field = text.find("<task-id>");
        if (field == string_view::npos) return false;
        text.remove_prefix(field + 9);
        return text.starts_with(id) && text.substr(id.size()).starts_with("</task-id>");
    };
    if (content.is_string())
        return notice(content.get_ref<const S &>());
    if (content.is_array())
        for (const auto &b : content)
            if (str(b, "type") == "text" && notice(str(b, "text")))
                return true;
    return false;
}
// A shell command left running in the background reports back the same way,
// but the turn does not wait for it: a dev server may never finish. It only
// proves that the reply after its notice continues the turn that started it.
S launchedCommand(const J &r, const J &content, const set<S> &calls) {
    auto id = str(field(r, "toolUseResult"), "backgroundTaskId");
    if (id.size() < 6 || id.size() > 64 ||
        id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != S::npos) return {};
    if (content.is_array())
        for (const auto &b : content)
            if (str(b, "type") == "tool_result" && calls.contains(str(b, "tool_use_id")))
                return id;
    return {};
}
bool shellCall(const J &block) {
    auto name = str(block, "name");
    return str(block, "type") == "tool_use" && (name == "Bash" || name == "PowerShell") && !str(block, "id").empty();
}
bool commandNotice(const J &r, const J &content, const S &id) {
    return !flag(r, "isMeta") && str(field(r, "origin"), "kind") == "task-notification" && mentionsAgent(content, id);
}
// The summary of one assistant message that Claude logged as several lines.
// A replayed or cumulative line replaces what it repeats.
void appendSummary(W &summary, const W &text) {
    if (text.empty() || summary.ends_with(text))
        return;
    if (summary.empty() || text.starts_with(summary))
        summary = text;
    else
        summary += L" " + text;
    if (summary.size() > 600)
        summary.resize(600);
}
#include "context_claude.hpp"
bool claudeFailure(const J &r, const S &stop) {
    return flag(r, "isApiErrorMessage") || stop == "error";
}
// The message was cut, but Claude Code continues the turn by itself. When it
// gives up it always adds a separate record marked isApiErrorMessage.
bool claudeCut(const J &r, const S &stop) {
    return !flag(r, "isApiErrorMessage") && (stop == "max_tokens" || stop == "refusal");
}
// Written when a session is resumed after its last turn was cut off. It only
// closes that turn; it is never a reply.
bool claudePlaceholder(const J &r) {
    return str(r, "type") == "assistant" && !flag(r, "isApiErrorMessage") &&
           str(field(r, "message"), "model") == "<synthetic>";
}
using Tasks = map<S, TaskRow>;
map<S, S> parents;
// Live only: when a helper of each Claude conversation last wrote to its transcript.
map<S, LL> helperSeen;
// Complete scans only. The panel also publishes a partial preview while loading.
vector<TaskRow> ledger[2];
unsigned revision[2]{};
atomic<unsigned> changeId{0};
S sessionKey(S id) {
    if (nav::uuid(id))
        for (char &c : id)
            if (c >= 'A' && c <= 'F')
                c += 'a' - 'A';
    return id;
}
S claudeMessageId(const J &record, const J &message, const S &uuid) {
    auto id = str(message, "id");
    if (id.empty())
        id = str(record, "requestId");
    return id.empty() ? uuid : id;
}
// Only a filename-matched Claude transcript with explicit launch metadata
// can supply a historical navigation target. A conflict invalidates it.
struct Origin {
    S entry;
    W cwd;
    bool conflict = false;
    void observe(const S &e, const W &dir) {
        if (conflict || e.empty() || dir.empty())
            return;
        if (entry.empty()) {
            entry = e;
            cwd = dir;
        } else if (entry != e || (cwd != dir && lower(cwd) != lower(dir)))
            conflict = true;
    }
};
struct Billing {
    struct Message : Tokens {
        size_t sequence;
        Message(Tokens use = {}, size_t owner = 0) : Tokens(use), sequence(owner) {}
    };
    map<S, S> owners;
    map<S, Message> messages;
    Origin origin;
    S source, tool, agent, parent, session;
    LL first = 0;
};
// This side index and its matching ledger are published together on the UI
// thread. Only costs repeated in multiple Claude files need per-message data.
struct LedgerIndex {
    map<S, vector<size_t>> sessions;
    map<S, Origin> origins;
    map<size_t, vector<pair<size_t, Tokens>>> overlaps;
};
LedgerIndex ledgerIndex[2];
struct LedgerBuilder {
    map<S, const Billing *> winners;
    map<S, LL> ages; // Creation time of each winner's file.
    map<string_view, size_t> repeated;
    set<S> charged;
    LedgerIndex index;
    void observe(const Billing &bill) {
        for (auto &[id, cost] : bill.messages)
            if (!charged.insert(id).second)
                repeated.try_emplace(id, repeated.size());
        if (!bill.origin.entry.empty()) {
            auto &origin = index.origins[bill.session];
            origin.observe(bill.origin.entry, bill.origin.cwd);
            origin.conflict |= bill.origin.conflict;
        }
    }
    // /branch and --fork-session copy whole turns into the new transcript. One
    // file owns the turn and its cost: the most complete record, or the oldest
    // file among equals. The other conversations stay listed in its copies.
    void claim(TaskRow &owner, const TaskRow &row, const Billing &bill, LL created) {
        auto weight = [](const TaskRow &t) { return tuple(t.end != 0, t.known, t.used.total); };
        const bool wins = owner.id.empty() || weight(row) > weight(owner) ||
                          (weight(row) == weight(owner) && created < ages[row.id]);
        auto copies = move(owner.copies);
        copies.push_back(wins ? owner.session : row.session);
        if (wins) {
            owner = row;
            winners[row.id] = &bill;
            ages[row.id] = created;
        }
        owner.copies.clear();
        for (auto &id : copies)
            if (!id.empty() && sessionKey(id) != sessionKey(owner.session) &&
                none_of(owner.copies.begin(), owner.copies.end(), [&](auto &other) { return sessionKey(other) == sessionKey(id); }))
                owner.copies.push_back(move(id));
    }
    void build(const vector<TaskRow> &history) {
        // A file-local ordinal identifies the owning user turn. Only the
        // winning copy of a prompt UUID contributes its final message costs.
        map<const Billing *, map<size_t, size_t>> owners;
        for (size_t i = 0; i < history.size(); ++i) {
            const auto &row = history[i];
            if (!row.session.empty())
                index.sessions[sessionKey(row.session)].push_back(i);
            for (const auto &id : row.copies)
                index.sessions[sessionKey(id)].push_back(i);
            if (!repeated.empty() && winners.contains(row.id))
                owners[winners.at(row.id)][row.sequence] = i;
        }
        for (auto &[bill, turns] : owners)
            for (auto &[id, cost] : bill->messages)
                if (auto key = repeated.find(id); key != repeated.end() && turns.contains(cost.sequence))
                    index.overlaps[turns.at(cost.sequence)].emplace_back(key->second, cost);
    }
};
// Never forward command lines, tool arguments or an approval payload to the UI.
W questions(const J &input) {
    W text;
    for (auto &q : field(input,"questions")) {
        auto prompt = clean(wide(str(q,"question",str(q,"title"))),1200);
        if (prompt.empty()) continue;
        if (!text.empty()) text += L"\n\n";
        text += prompt;
        for (auto &option : field(q,"options")) {
            auto label = clean(option.is_string()?wide(option.get<S>()):wide(str(option,"label")),160);
            if (!label.empty()) text += L"\n   •   " + label;
            if (text.size() >= 4096) return text + L"…";
        }
        if (text.size() >= 4096) return text + L"…";
    }
    return text;
}
// Only public narration. Do not traverse tool arguments, thinking or outputs.
W narration(const J &row,bool claude) {
    auto type=str(row,"type");
    if (flag(row,"isMeta") || flag(row,"isSidechain") || flag(row,"isApiErrorMessage")) return {};
    auto &p=field(row,"payload");
    auto &item=field(p,"item");
    auto kind=str(p,"type");
    const J *message=nullptr;
    if (claude) {
        if(type!="assistant") return {};
        message=&field(row,"message");
        auto stop=str(*message,"stop_reason");
        if(!stop.empty() && stop!="tool_use" && stop!="pause_turn") return {};
    } else {
        if(str(field(p,"turn_attribution"),"turn_trigger")=="guardian_review") return {};
        if(type=="response_item" && kind=="message" && str(p,"role")=="assistant") message=&p;
        if(type=="event_msg" && kind=="agent_message") message=&p;
        if(type=="event_msg" && kind=="item_completed" && str(item,"type")=="AgentMessage") message=&item;
        if(!message || str(*message,"phase")!="commentary" || message->contains("questions")) return {};
    }
    auto &content=field(*message,!claude && kind=="agent_message"?"message":"content");
    if(content.is_string()) return wide(content.get_ref<const S&>());
    W out;
    if(content.is_array()) for(auto &part:content) {
        auto t=str(part,"type");
        if(t!="text" && t!="output_text" && t!="Text") continue;
        auto s=wide(str(part,"text"));
        if(!s.empty()) { if(!out.empty()) out+=L"\n"; out+=s; }
    }
    return out;
}
struct Timeline {
    struct Entry { LL at; W text; S message; };
    vector<Entry> rows;
    size_t chars{};
    bool clipped{};
    void excludeAnswer(const S &id) {
        if(id.empty()) return;
        erase_if(rows,[&](const Entry &row){
            if(row.message!=id) return false;
            chars-=row.text.size();
            return true;
        });
    }
    bool add(LL at,W text,S message={}) {
        auto first=text.find_first_not_of(L" \t\r\n");
        if(first==W::npos) return false;
        text.erase(text.find_last_not_of(L" \t\r\n")+1);
        text.erase(0,first);
        if(text.size()>32768) {
            text.resize(32768);
            if(IS_HIGH_SURROGATE(text.back())) text.pop_back();
            text+=L"…";
        }
        // The same comment can appear as an event, item and response.
        if(!rows.empty() && rows.back().text==text) return false;
        chars+=text.size();
        rows.push_back({at,move(text),move(message)});
        while(rows.size()>512 || chars>262144) {
            chars-=rows.front().text.size();
            rows.erase(rows.begin());
            clipped=true;
        }
        return true;
    }
};
struct Reader {
    Billing *bill = nullptr;
    size_t serial = 0;
    uint64_t lineOffset = 0;
    bool claude = false, child = false, desktop = false, active = false, partial = false, live = false,
         direct = false;
    // Only the first header identifies the file. Forks embed copied session headers.
    bool headerSeen = false, missingBaseline = false;
    Phase terminal = Detach;
    LL liveSince = 0, forkSince = 0;
    bool copying = false;
    set<S> inheritedTurns;
    S threadId, shape, msg, pending, counterTurn;
    // Live Claude only. resultKey: the message the summary belongs to.
    // doneKey: the message that finished the last turn, so its later lines
    // revise that result instead of being dropped. agentCalls/waitingAgents:
    // background agents of the current turn; holding: its message ended while
    // one of them is still running.
    S resultKey, doneKey;
    LL touched = 0;      // Last record of the running turn, for turns cut off without an event.
    bool cut = false;    // Its last message stopped early and has not been continued yet.
    optional<S> askedUnder; // The record its prompt follows, until a reply is logged.
    LL copiedBefore = 0; // Older records in this file were copied from another conversation.
    bool oldReplies = false; // Such records include a reply, which proves the copy.
    vector<J> early;         // Such records before any reply, and when the last one arrived.
    LL earlySince = 0;
    map<S, LL> cuts, lastAt; // History: cut messages, and the last activity of each turn.
    map<S, LL> cutTurns;     // History: turns whose last message was cut, and when.
    set<S> unanswered;       // History: turns that were stopped before any reply.
    map<S, S> asked;         // History: the latest prompt that follows each record.
    set<S> quiet;            // Notes that the command after each of them gets no reply.
    set<S> agentCalls, waitingAgents;
    // History: calls that can leave a command or an agent running, those that
    // each turn did leave running, and the ended turns that their notices have
    // since continued. The live reader takes over what its seed found.
    map<S,set<S>> seedCalls, seedShells, seedCommands, seedAgents;
    set<S> continued;
    set<S> deliveredGuides;
    bool holding = false;
    LL heldSince = 0;
    // A background agent that never reports back must not keep the pet busy
    // forever. After this long without any sign of it the turn ends with what it has.
    // The same goes for a cut message that nothing continues.
    static constexpr LL holdLimit = 30 * 60 * 1000;
    LL lastHelperSign() const {
        auto it = helperSeen.find(threadId);
        return it == helperSeen.end() ? heldSince : max(heldSince, it->second);
    }
    void expire(LL now, LL at) {
        if (cut && active && listed != nav::cl::Presence::Busy && (at - touched) * 1000 >= holdLimit) {
            finish(Fail, max(started, touched));
            return;
        }
        if (!holding || waitingAgents.empty() || now - lastHelperSign() < holdLimit)
            return;
        finish(Done, at);
        doneKey = resultKey;
    }
    // What Claude Code's own session list says about this conversation while a
    // turn is open. It covers what the transcript never records: a closed
    // terminal, a prompt cancelled before any reply and a permission prompt.
    nav::cl::Owner owner;
    nav::cl::Presence listed = nav::cl::Presence::Unknown;
    LL listedSince = 0;
    static constexpr LL askAfter = 1000, overAfter = 5000, quietHelpers = 2 * 60 * 1000;
    // The list and the transcript are written separately, so one answer proves
    // nothing. Act once it has stayed the same with no new record in between.
    void presence(const nav::cl::Report &report, LL now) {
        using nav::cl::Presence;
        if (!claude || !live || child || !active)
            return;
        auto state = report.state;
        if (state == Presence::Idle && report.since / 1000 < touched)
            state = Presence::Unknown; // It went idle before this turn's last record.
        if (state != listed) {
            listed = state;
            listedSince = now;
        }
        const LL steady = now - listedSince;
        if (state == Presence::Busy) {
            if (holding)
                heldSince = now;
            if (waiting && approval) {
                answered();
                send(Work);
            }
        } else if (state == Presence::Waiting) {
            // AskUserQuestion is logged, and already shown with its question.
            if (!waiting && steady >= askAfter)
                ask(J(), {}, true);
        } else if (state == Presence::Idle && holding) {
            if (steady >= quietHelpers && now - lastHelperSign() >= quietHelpers) {
                finish(Done, max(started, touched));
                doneKey = resultKey;
            }
        } else if (state != Presence::Unknown && steady >= overAfter)
            finish(Abort, max(started, touched));
    }
    W pendingPrompt;                      // The readable form of the command in pending.
    LL pendingAt = 0, pendingAfter = 0;   // When it was sent, and the last record before it.
    W result, originalDirectory;
    S entrypoint;
    LL started = 0;
    Tokens last, baseline;
    TaskRow turn;
    map<S, Tokens> costs;
    map<S, S> ancestry;
    set<S> looping; // History only: records after which the current turn continues.
    Tasks *tasks = nullptr;
    // A live Claude reader attached to an existing file replays its recent tail
    // through a history reader, so a turn already in progress keeps its real ID.
    shared_ptr<Tasks> seedTasks;
    shared_ptr<Reader> seed;
    fs::path transcript;
    bool waiting = false, approval = false;
    W promptQuestion;
    S questionId;
    Query query;
    ContextInfo context;
    S contextSession; // The transcript's own session, when its name proves one.
    function<void(Event)> emit;
    void ask(const J &input, S id, bool permission = false) {
        if (!live || !active) return;
        if (!id.empty() || !waiting) questionId = move(id);
        waiting = true;
        approval = permission;
        promptQuestion = permission ? W{} : questions(input);
        query = {};
        const auto &rows = field(input,"questions");
        if (!permission && !claude && rows.is_array() && rows.size()==1 && !questionId.empty()) {
            auto &q=rows.front();
            Query next{questionId,wide(str(q,"question",str(q,"title")))};
            bool valid=!flag(q,"isSecret") && !flag(q,"is_secret") && !flag(q,"multiSelect");
            for(auto &option:field(q,"options")) {
                W label=option.is_string()?wide(option.get<S>()):wide(str(option,"label"));
                if(label.empty() || label.size()>180 || find(next.options.begin(),next.options.end(),label)!=next.options.end())
                    valid=false;
                next.options.push_back(label);
            }
            if(valid && !next.title.empty() && next.options.size()<=12) query=move(next);
        }
        send(Wait, promptQuestion);
    }
    void answered() {
        waiting = approval = false;
        questionId.clear();
        query={};
        promptQuestion.clear();
    }
    void report(const J &row,LL at) {
        if(!live || !active || child || !turn.parent.empty() || !emit) return;
        auto text=narration(row,claude);
        if(text.empty()) return;
        Event e{claude,Work,turn.id,{},threadId};
        e.update=move(text);
        e.updateAt=at;
        emit(move(e));
    }
    void send(Phase p, W text = {}, LL dur = -1, bool revision = false) {
        if (!live || !active || !emit)
            return;
        if (p == Begin || p >= Done) answered();
        if (waiting && (p == Work || p == Guide)) {
            p = Wait;
            text = promptQuestion;
        }
        Event e{claude, p, turn.id, turn.parent, threadId, text, turn.known ? turn.used.total : -1, dur};
        e.revision = revision;
        if (p == Wait) e.query=query;
        if (claude && !child) claudeContext::resolve(context);
        e.context=context;
        if (p == Begin) e.transcript = transcript;
        e.reported = turn.used;
        if (turn.parent.empty())
            e.task = turn.prompt;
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
    // Replay the tail before the attach point through a history reader once.
    void primeClaude(const S &line) {
        if (line.find("\"uuid\"") == S::npos)
            return;
        auto r = parse(line);
        if (r.is_object())
            prime(r, str(r, "type"), isoTime(str(r, "timestamp")));
    }
    void prime(const J &r, const S &type, LL at) {
        if (!seed) {
            seedTasks = make_shared<Tasks>();
            seed = make_shared<Reader>();
            seed->claude = true;
            seed->contextSession = contextSession;
            seed->tasks = seedTasks.get();
        }
        try {
            seed->anthropic(r, type, at);
        } catch (...) {
        }
    }
    // /branch and --fork-session start a new transcript with the earlier
    // records, under their original IDs and times. Those turns were announced
    // when they ran; here they are only the background of the next one.
    bool copied(const J &r, LL at) const {
        return claude && live && !child &&
               (field(r, "forkedFrom").is_object() || (at > 0 && at < copiedBefore));
    }
    // Prompt hooks run before the transcript exists. When they are slow, the
    // first prompt of a new conversation is older than its file as well. Without
    // any reply that old it was not copied, so treat it as the new turn it is.
    void adopt(LL now) {
        if (early.empty() || now - earlySince < 1000)
            return;
        auto records = move(early);
        early.clear();
        if (!turn.id.empty())
            return;
        seed.reset();
        seedTasks.reset();
        for (auto &r : records)
            anthropic(r, str(r, "type"), isoTime(str(r, "timestamp")));
    }
    // A turn that began before the attach point keeps its prompt UUID, so the
    // pet, the result reader and the history ledger all name the same turn.
    // Only a turn whose prompt lies inside the replayed tail qualifies.
    bool resumeSeeded(const S &parent, const S &root, LL at) {
        if (!seed || !pending.empty() || child || !live)
            return false;
        auto found = seed->ancestry.find(parent);
        if (found == seed->ancestry.end() || found->second.empty())
            return false;
        auto it = seedTasks->find(found->second);
        if (it == seedTasks->end() || (it->second.end && !seed->continued.contains(found->second)) || it->second.failed || it->second.prompt.empty() ||
            threadId.empty() || it->second.session != threadId)
            return false;
        auto prior = it->second; // start() releases the seed
        auto spent = seed->costs;
        auto calls = move(seed->seedCalls[prior.id]);
        auto agents = move(seed->seedAgents[prior.id]);
        start("cl:" + threadId + ":" + prior.id, root, prior.began ? prior.began : at, false, prior.prompt);
        agentCalls = move(calls);
        waitingAgents = move(agents);
        turn.used = prior.used;
        turn.known = prior.known;
        costs = move(spent);
        return true;
    }
    void start(S id, S parent, LL at, bool mid = false, W prompt = {}) {
        seed.reset();
        seedTasks.reset();
        if (!id.empty() && turn.id == id)
            return;
        // Only explicit interruption events produce a Stopped card.
        if (active)
            send(Detach);
        turn = {id, parent, move(prompt)};
        terminal = Detach;
        cut = false;
        askedUnder.reset();
        owner = {};
        listed = nav::cl::Presence::Unknown;
        partial = mid;
        started = at;
        shape.clear();
        msg.clear();
        result.clear();
        resultKey.clear();
        doneKey.clear();
        agentCalls.clear();
        waitingAgents.clear();
        deliveredGuides.clear();
        holding = false;
        costs.clear();
        active = true;
        direct = false;
        baseline = last;
        if (live && !claude) {
            missingBaseline = !hasLast;
            hasLast = false;
        }
        if (claude && live && !child)
            parents[threadId] = id;
        send(Begin);
    }
    // Add one assistant line to the summary of its message.
    void summarize(const S &key, const W &text) {
        if (key != resultKey) {
            result.clear();
            resultKey = key;
        }
        appendSummary(result, text);
    }
    // A later line of the message that finished the turn: update the same
    // result and usage. One Done for the turn; repeats only revise it.
    void revise(const J &r, const J &m, const J &c, const S &key) {
        auto before = result;
        auto spent = turn.used;
        Tokens a;
        if (!partial && readUsage(field(m, "usage"), a, true)) {
            turn.used = turn.used - costs[key] + a;
            costs[key] = a;
            turn.known = true;
        }
        summarize(key, excerpt(c));
        if (result == before && turn.used.total == spent.total)
            return;
        active = true;
        send(Done, result, -1, true);
        active = false;
    }
    void finish(Phase phase, LL at, LL duration = -1) {
        if (!active)
            return;
        holding = false;
        if (phase == Done) {
            turn.end = at;
            if (tasks && (!turn.prompt.empty() || child))
                (*tasks)[turn.id] = turn;
        }
        if (duration < 0 && started && at > started)
            duration = (at - started) * 1000;
        terminal = phase;
        send(phase, result, duration);
        active = false;
        if (claude && live && !child && parents[threadId] == turn.id)
            parents.erase(threadId);
    }
    // Esc before any reply leaves no end record. Claude Code puts the prompt
    // back into the input, and the next one follows the same record as the one
    // it replaces. last: when the cancelled turn was last heard of.
    void replaced(const S &parent, LL last) {
        if (active && live && !child && askedUnder == parent)
            finish(Abort, max(started, last));
    }
    // A fork may contain full source turns with fresh envelope timestamps
    // and no thread_id. The original start is the reliable boundary. Ignore
    // those messages, including untagged counts and late per-turn reports.
    bool inherited(const J &payload, LL at) {
        if (!forkSince)
            return false;
        auto kind = str(payload, "type"), id = str(payload, "turn_id");
        if (kind == "task_started" || kind == "turn_started") {
            auto start = val(payload, "started_at", at);
            copying = start > 0 && start < forkSince;
            if (copying && !id.empty())
                inheritedTurns.insert(id);
        }
        return copying || (!id.empty() && inheritedTurns.contains(id)) || (at > 0 && at < forkSince);
    }
    // Reconstruct just the latest measured endpoint when attaching to an
    // existing file. A start without a later endpoint breaks the chain. Do
    // not emit historical events or borrow a count from another thread.
    void primeCodex(const S &line) {
        if (line.find("\"token_count\"") == S::npos && line.find("\"token_usage_record\"") == S::npos &&
            line.find("\"task_started\"") == S::npos && line.find("\"turn_started\"") == S::npos)
            return;
        auto j = parse(line);
        auto &p = field(j, "payload");
        if (!threadId.empty() && str(p, "thread_id", threadId) != threadId)
            return;
        auto type = str(j, "type"), k = str(p, "type"), id = str(p, "turn_id");
        if (forkSince && inherited(p, isoTime(str(j, "timestamp"))))
            return;
        if (type == "event_msg" && (k == "task_started" || k == "turn_started")) {
            if (!id.empty() && id != counterTurn) {
                counterTurn = id;
                hasLast = false;
            }
            return;
        }
        if (type != "token_usage_record" && !(type == "event_msg" && k == "token_count"))
            return;
        if (!matchesEndpoint(id))
            return;
        auto &data = type == "token_usage_record" ? field(p, "thread_token_usage")
                                                   : field(field(p, "info"), "total_token_usage");
        if (readUsage(data, last, false, true))
            hasLast = true;
    }
    bool matchesEndpoint(const S &raw) const {
        return counterTurn.empty() || raw.empty() || counterTurn == raw;
    }
    void codex(const J &r, const S &type, LL at) {
        auto &p = field(r, "payload");
        if (type == "session_meta") {
            if (headerSeen)
                return;
            headerSeen = true;
            bool fork = !field(p, "forked_from_id").is_null();
            hasLast = !fork; // A new, unforked rollout starts at zero.
            if (fork) {
                auto when = at > 0 ? at : isoTime(str(p, "timestamp"));
                forkSince = when > 2 ? when - 2 : 0;
                if (live)
                    liveSince = max(liveSince, forkSince);
            }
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
          root = rootTurn(p);
        bool independent=ownHandoff(p,raw);
        S parent = independent || root.empty() || root == raw ? "" : "cx:" + root;
        if (live && parent.empty() && (type=="token_usage_record" || type=="turn_context" ||
            (type=="event_msg" && (str(p,"type")=="thread_settings_applied" ||
                                  str(p,"type")=="task_started")))) {
            if (id.empty() || id==turn.id || str(p,"type")=="task_started") context.observe(p);
        }
        if (type == "token_usage_record") {
            auto &u = field(p, "turn_token_usage");
            auto &total = field(p, "thread_token_usage");
            if (matchesEndpoint(raw) && readUsage(total, last, false, true))
                hasLast = true;
            Tokens use;
            if (!id.empty() && readUsage(u, use, false, true)) {
                if (turn.id == id) {
                    turn.used = use;
                    turn.known = direct = true;
                    if (active)
                        send(Work);
                    else if (terminal == Done || terminal == Fail || terminal == Abort) {
                        active = true;
                        send(terminal, result);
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
        if (live && active && !child && parent.empty() && (id.empty() || id==turn.id) &&
            (type=="response_item" || (type=="event_msg" && (str(p,"type")=="agent_message" || str(p,"type")=="item_completed"))))
            report(r,at);
        if (type == "response_item" && active && !child && (id.empty() || id == turn.id) && parent.empty()) {
            auto call = str(p, "call_id");
            if (str(p,"type") == "function_call" && (str(p,"name") == "request_user_input" || str(p,"name") == "request_user_input_async"))
                ask(parse(str(p,"arguments")), call);
            else if (waiting && !call.empty() && call == questionId && str(p,"type") == "function_call_output" &&
                     !flag(parse(str(p,"output")),"accepted")) {
                answered();
                send(Work);
            }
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
            if (live && originalStart > 0 && originalStart < liveSince) {
                hasLast = false;
                return;
            }
            if (live && !begun.insert(id).second)
                return;
            counterTurn = raw;
            start(id, parent, originalStart, false,
                  independent ? tr(L"Delegated task",L"跨對話交派任務") : W{});
            return;
        }
        if (live && !active && !child && !id.empty() && k == "item_completed" &&
            (it == "CommandExecution" || it == "FileChange" || it == "Reasoning" || it == "McpToolCall" ||
             it == "SubAgentActivity") && begun.insert(id).second) {
            counterTurn = raw;
            start(id, "", at, true);
        }
        if (k == "token_count") {
            if (!matchesEndpoint(raw))
                return;
            auto old=context;
            context.observe(p);
            bool notifyContext=old.used!=context.used || old.capacity!=context.capacity;
            auto &u = field(field(p, "info"), "total_token_usage");
            if (readUsage(u, last, false, true)) {
                hasLast = true;
                if (active && !direct && !partial && !missingBaseline) {
                    bool changed = !turn.known || turn.used.total != last.total - baseline.total;
                    turn.known = measuredDelta(last, baseline, turn.used);
                    notifyContext |= changed;
                }
            }
            if (active && notifyContext) send(Work);
        }
        if (!active || (!id.empty() && turn.id != id))
            return;
        if (k == "user_message" || (k == "item_completed" && (it == "UserMessage" || it == "user_message"))) {
            if (waiting && !approval && !questionId.empty()) {
                const auto &parts=field(item,"content");
                S body=k=="user_message"?str(p,"message"):
                    (parts.is_array() && !parts.empty()?str(parts.front(),"text"):"");
                constexpr string_view tag="<send_user_message_question_reply>";
                if (body.starts_with(tag)) {
                    auto end=body.find("</send_user_message_question_reply>");
                    auto answers=parse(body.substr(tag.size(),end-tag.size()));
                    if (answers.is_array()) for(auto &answer:answers) {
                        auto ref=parse(str(answer,"questionItemId"));
                        if (ref.is_array() && ref.size()==2 && ref[1]==questionId) {
                            answered();
                            send(Work);
                            return;
                        }
                    }
                }
            }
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
        } else if (k == "request_user_input" || k == "exec_approval_request" || k == "apply_patch_approval_request") {
            ask(p, str(p,"call_id"), k != "request_user_input");
        } else if (waiting && (k == "user_input_response" || (approval && (k == "exec_command_begin" ||
                   k == "exec_command_end" || k == "patch_apply_begin" || k == "patch_apply_end" ||
                   k == "exec_approval_response" || k == "apply_patch_approval_response")))) {
            auto call = str(p, "call_id");
            if (call.empty() || questionId.empty() || call == questionId) {
                answered();
                send(Work);
            }
        } else if (k == "item_completed" && it == "AgentMessage" && str(item,"delivery")=="async" &&
                   field(item,"questions").is_array() && !field(item,"questions").empty()) {
            ask(item,str(item,"id"));
        } else if (k == "item_completed" && it == "AgentMessage" && str(item, "phase") == "final_answer")
            result = excerpt(field(item, "content"));
        else if (k == "item_completed" || k == "exec_command_begin" || k == "exec_command_end")
            send(Work);
        else if (codexTerminal(k)) {
            auto summary = excerpt(field(p, "last_agent_message"));
            if (!summary.empty())
                result = summary;
            finish(codexEnd(k, str(p, "status")), val(p, "completed_at", at), val(p, "duration_ms", -1));
        }
    }
    // History only: the turn never got a final answer.
    void stopped(const S &id, LL when) {
        auto it = tasks->find(id);
        if (it == tasks->end() || it->second.end) return;
        if (!it->second.known) unanswered.insert(id);
        it->second.failed = true;
        it->second.end = max(it->second.began, when);
        it->second.waiting = false;
    }
    // History only: the log ends here.
    void settle() {
        // A prompt cancelled before any reply is not a task. Its unknown usage
        // would turn the totals of the conversation into lower bounds.
        for (auto &id : unanswered)
            if (auto it = tasks->find(id); it != tasks->end() && !it->second.known) tasks->erase(it);
        // Nothing continued the last message. If Claude Code goes on after all,
        // the file changes and is read again.
        for (auto &[id, when] : cutTurns) stopped(id, when);
    }
    void anthropic(const J &r, const S &type, LL at) {
        S uuid = str(r, "uuid");
        // Independent of turn state: a turn joined midway cannot report its
        // total, but its latest request still says how full the window is.
        if (!uuid.empty() && !child && !bill) {
            if (claudeContext::observe(context, r, contextSession) && context.compacted) send(Work);
        }
        if (uuid.empty() || (!child && flag(r, "isSidechain")) ||
            (type == "assistant" && flag(r, "isMeta")))
            return;
        // Replay only intervening records. Feeding the arriving answer into
        // the seed first would close its own turn before we can resume it.
        const bool placeholder = claudePlaceholder(r);
        if (seed && !active && !tasks && (type != "assistant" || placeholder))
            seed->anthropic(r, type, at);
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
        if (tasks && bill && !child && !bill->session.empty() && r.contains("entrypoint") &&
            sessionKey(str(r, "sessionId")) == bill->session) {
            S entry = str(r, "entrypoint"), dir = str(r, "cwd");
            if (entry.size() <= 64 && dir.size() < 8192)
                bill->origin.observe(entry, wide(dir));
        }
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
                Tokens cost;
                if (readUsage(u, cost, true))
                    bill->messages[claudeMessageId(r, m, uuid)] = cost;
            }
            return;
        }
        if (type == "user" && quietNote(r, c))
            quiet.insert(uuid);
        if (tasks && ancestry.count(parent))
            group = ancestry[parent];
        if (tasks)
            ancestry[uuid] = group;
        if (tasks) {
            if (!ancestry.count(parent))
                group = turn.id;
            const bool typed = type == "user" && typedRecord(r, c);
            W text = typed ? excerpt(c) : W{};
            if (typed && text.empty() && c.is_array() && !c.empty())
                text = L"Attachment";
            const bool request = !text.empty() && !interruption(text) && !injected(text) && !(command(text) && quiet.contains(parent));
            // Two prompts after the same record: Esc cancelled the first one before
            // any reply, or the conversation was rewound. A command without a reply
            // replaces it in the same way.
            if (auto it = asked.find(parent); it != asked.end() && it->second != uuid && (request || quiet.contains(uuid)))
                stopped(it->second, lastAt[it->second]);
            // A request right after a cut message: nothing continued it.
            auto unfinished = cuts.find(parent);
            const bool abandoned = unfinished != cuts.end() && request;
            if (abandoned) stopped(group, unfinished->second);
            else if (unfinished != cuts.end() && type != "assistant") cuts[uuid] = unfinished->second;
            // The live reader treats a request typed during a tool loop as
            // guidance for the running turn. History must keep the same boundary.
            const bool inLoop = looping.contains(parent) && !abandoned;
            bool prompt = false;
            if (typed) {
                if (interruption(text)) {
                    if (!group.empty()) {
                        continued.erase(group);
                        auto &t = (*tasks)[group];
                        t.failed = true;
                        t.end = at;
                        t.waiting = false;
                    }
                } else if (request && inLoop && !group.empty() && tasks->contains(group) &&
                           (!tasks->at(group).end || continued.contains(group))) {
                    prompt = true;
                    looping.insert(uuid);
                } else if (request) {
                    prompt = true;
                    group = asked[parent] = uuid;
                    auto &t = (*tasks)[group];
                    t.id = uuid;
                    t.prompt = commandPrompt(text);
                    t.promptOffset = lineOffset;
                    t.session = threadId;
                    t.began = at;
                    if (!t.sequence)
                        t.sequence = ++serial;
                }
            } else if (placeholder) {
                stopped(group, lastAt[group]);
            } else if (type == "assistant") {
                S key = claudeMessageId(r, m, uuid);
                if (ancestry.count("@" + key))
                    group = ancestry["@" + key];
                else if (!group.empty())
                    ancestry["@" + key] = group;
                if (!group.empty()) {
                    auto &t = (*tasks)[group];
                    auto &u = field(m, "usage");
                    if (c.is_array())
                        for (auto &b : c)
                            if (agentCall(b)) seedCalls[group].insert(str(b,"id"));
                            else if (shellCall(b)) seedShells[group].insert(str(b,"id"));
                    Tokens a;
                    if (readUsage(u, a, true)) {
                        t.used = t.used - costs[key] + a;
                        t.known = true;
                        costs[key] = a;
                        if (bill)
                            bill->messages[key] = {a, t.sequence};
                    }
                    auto stop = str(m, "stop_reason");
                    t.waiting = has(c, "tool_use") && any_of(c.begin(), c.end(), [](auto &b) {
                                    return str(b, "name") == "AskUserQuestion";
                                });
                    t.failed = claudeFailure(r, stop);
                    if (t.failed || stop == "end_turn" || stop == "stop_sequence") {
                        t.end = at;
                        continued.erase(group);
                    } else
                        looping.insert(uuid); // a non-terminal assistant record continues the turn
                    if (claudeCut(r, stop)) cuts[uuid] = cutTurns[group] = at;
                    else cutTurns.erase(group);
                }
            } else if (type == "user" && (has(c, "tool_result") || r.contains("toolUseResult"))) {
                looping.insert(uuid);
            }
            if (type == "user" && !prompt && !group.empty()) {
                if (auto id = launchedCommand(r, c, seedShells[group]); !id.empty()) seedCommands[group].insert(id);
                else if (auto agent = launchedAgent(r, c, seedCalls[group]); !agent.empty()) seedAgents[group].insert(agent);
                else if (erase_if(seedAgents[group], [&](const S &id) { return mentionsAgent(c, id, flag(r, "isMeta")); })) {
                    if (tasks->contains(group) && tasks->at(group).end && !tasks->at(group).failed) continued.insert(group);
                }
                else if (tasks->contains(group) && tasks->at(group).end && !tasks->at(group).failed &&
                         erase_if(seedCommands[group], [&](const S &id) { return commandNotice(r, c, id); }))
                    continued.insert(group);
                else if (!bill && tasks->contains(group) && tasks->at(group).end &&
                         str(field(r, "origin"), "kind") == "task-notification")
                    group.clear(); // Seed: some other turn's command, so what follows has no proven owner.
            }
            if (!prompt && inLoop && type != "assistant")
                looping.insert(uuid); // attachments and progress records inside the loop
            if (type == "user" && !group.empty() && has(c, "tool_result"))
                (*tasks)[group].waiting = false;
            if (bill && !group.empty()) {
                bill->owners["u:" + uuid] = group;
                if (type == "assistant" && c.is_array())
                    for (auto &b : c)
                        if (str(b, "type") == "tool_use" && !str(b, "id").empty())
                            bill->owners["t:" + str(b, "id")] = group;
                const auto &launch = field(r, "toolUseResult");
                auto agent = str(launch, "agentId"), run = str(launch, "runId");
                if (!agent.empty())
                    bill->owners["a:" + agent] = group;
                // Workflow helpers name no tool call, but their folder is the run ID.
                if (!run.empty() && str(launch, "taskType") == "local_workflow")
                    bill->owners["t:" + run] = group;
            }
            turn.id = ancestry[uuid] = group;
            if (!group.empty() && at && !placeholder) lastAt[group] = max(lastAt[group], at);
            return;
        }
        if (live && child)
            helperSeen[threadId] = ms();
        if (placeholder) {
            if (active && live && !child)
                finish(Abort, max(started, touched));
            return;
        }
        const LL previous = touched; // When the running turn was last heard of.
        if (at)
            touched = at;
        listed = nav::cl::Presence::Unknown;
        // A local prompt delivered inside a CLI tool loop can be represented
        // solely by a queued_command attachment. Queue operations themselves
        // do not prove delivery. Never forward the attachment payload.
        if (type == "attachment" && live && !child && !flag(r,"isMeta")) {
            auto &a = field(r,"attachment");
            auto delivery = str(a,"delivery_id"), source = str(a,"rowSource"), author = str(field(a,"origin"),"kind");
            // Newer versions leave out rowSource and only name a human origin.
            const bool typed = source.empty() ? author == "human" : source == "local" && (author.empty() || author == "human");
            if (str(a,"type") != "queued_command" || str(a,"commandMode") != "prompt" || !typed || !nav::uuid(delivery) ||
                !nav::uuid(str(a,"source_uuid")) || parent.empty() || holding || waiting) return;
            if (!active && seed && seed->looping.contains(parent)) resumeSeeded(parent, "", at);
            if (active && deliveredGuides.insert(delivery).second) send(Guide);
            return;
        }
        if (type == "user") {
            if (has(c, "tool_result") || r.contains("toolUseResult")) {
                // Mid-turn attach: the first new record can be a tool result.
                if (!active && live && !child && seed && pending.empty())
                    resumeSeeded(parent, "", at);
                if (waiting)
                    for (auto &b : c)
                        if (str(b,"type") == "tool_result" && (questionId.empty() || str(b,"tool_use_id") == questionId))
                            answered();
                if (active && live && !child) {
                    auto agent = launchedAgent(r, c, agentCalls);
                    if (!agent.empty())
                        waitingAgents.insert(agent);
                }
                send(Work);
                return;
            }
            W text = excerpt(c);
            if (text.starts_with(L"<task-notification"))
                pending.clear(); // The next reply answers the notice, not an earlier command.
            // A notice naming one of this turn's background agents. It is never
            // a new request, and the reply that follows continues the turn.
            if (active && live && !child && !waitingAgents.empty() && (!typedRecord(r, c) || injected(text))) {
                bool reported = false;
                for (auto it = waitingAgents.begin(); it != waitingAgents.end();)
                    if (mentionsAgent(c, *it, flag(r,"isMeta"))) {
                        it = waitingAgents.erase(it);
                        reported = true;
                    } else
                        ++it;
                if (reported) {
                    pending.clear();
                    send(Work);
                    return;
                }
            }
            if (quiet.contains(uuid))
                replaced(parent, previous);
            if (!typedRecord(r,c,child))
                return;
            if (interruption(text)) {
                finish(Abort, at);
                return;
            }
            if (text.starts_with(L"<local-command-")) {
                pending.clear();
                return;
            }
            if (text.starts_with(L"<bash-stdout>") || text.starts_with(L"<bash-stderr>"))
                return;
            if (command(text)) {
                if (quiet.contains(parent))
                    return;
                replaced(parent, previous);
                pending = uuid;
                pendingPrompt = commandPrompt(text);
                pendingAt = at;
                pendingAfter = previous;
                return;
            }
            if (text.starts_with(L"<task-notification") || text.starts_with(L"<system-reminder") ||
                (text.empty() && !has(c, "image")))
                return;
            if (!active && seed && seed->looping.contains(parent))
                resumeSeeded(parent, "", at);
            replaced(parent, previous);
            // A new request: nothing continued the cut message.
            if (active && live && cut)
                finish(Fail, max(started, previous));
            if (active && live && holding) {
                // The held turn's message had ended. A new request is a new turn.
                finish(Done, at);
                doneKey = resultKey;
            }
            if (active && live) {
                if (msg != uuid)
                    send(Guide);
                msg = uuid;
                return;
            }
            S root = child ? parents[threadId] : "";
            if (child && root.empty())
                return;
            pending.clear();
            start("cl:" + threadId + ":" + uuid, root, at, false, text.empty() ? L"Attachment" : text);
            askedUnder = parent;
            msg = uuid;
            if (tasks)
                ancestry[uuid] = turn.id;
            return;
        }
        if (type != "assistant")
            return;
        auto stop = str(m, "stop_reason");
        bool end = stop == "end_turn" || stop == "stop_sequence";
        bool error = claudeFailure(r, stop);
        // Some commands get no reply, or run beside the current turn. So only the
        // reply proves that a turn whose message was cut or held is over. In any
        // other running turn the command was just a step.
        if (active && live && !child && !pending.empty()) {
            if (cut)
                finish(Fail, max(started, pendingAfter));
            else if (holding)
                finish(Done, pendingAt);
            else
                pending.clear();
        }
        if (!active && live && !child && !error && terminal == Done && !doneKey.empty() && pending.empty() &&
            claudeMessageId(r, m, uuid) == doneKey) {
            // Claude logs one message as several lines, each of which may carry
            // the stop reason. Without a message or request ID the key is the
            // line's own UUID, which no later line can match.
            revise(r, m, c, doneKey);
            return;
        }
        if (!active) {
            if (!live && pending.empty())
                return;
            S root = child ? parents[threadId] : "";
            if (child && root.empty())
                return;
            if (!resumeSeeded(parent, root, at)) {
                if (pending.empty() && (end || error || costs.contains(claudeMessageId(r, m, uuid))))
                    return;
                start("cl:" + threadId + ":" + (pending.empty() ? uuid : pending), root, at, pending.empty(),
                      pending.empty() ? W{} : pendingPrompt);
                pending.clear();
            }
        }
        if (tasks && !group.empty() && group != turn.id)
            return;
        if (tasks)
            ancestry[uuid] = turn.id;
        auto &u = field(m, "usage");
        Tokens a;
        if (!partial && readUsage(u, a, true)) {
            S key = claudeMessageId(r, m, uuid);
            turn.used = turn.used - costs[key] + a;
            costs[key] = a;
            turn.known = true;
        }
        if (error) {
            finish(Fail, at);
            return;
        }
        cut = claudeCut(r, stop);
        if (!end)
            holding = false; // The agent reported back, and the turn goes on.
        askedUnder.reset();
        if(!end && !threadId.empty() && str(r,"sessionId")==threadId) report(r,at);
        const S key = claudeMessageId(r, m, uuid);
        if (claude && live && !child) {
            summarize(key, excerpt(c));
            if (c.is_array())
                for (auto &b : c)
                    if (agentCall(b))
                        agentCalls.insert(str(b, "id"));
        } else
            result = excerpt(c);
        for (auto &b : c)
            if (str(b, "name") == "SubagentHandback") {
                result = excerpt(field(field(b, "input"), "result"));
                end = true;
            }
        if (end && claude && live && !child && !waitingAgents.empty()) {
            // The message ended, but a background agent of this turn has not
            // reported back. Keep the turn running; its reply finishes it.
            if (!holding) heldSince = ms();
            holding = true;
            send(Work, result);
            return;
        }
        if (end) {
            finish(Done, at);
            if (claude && live && !child)
                doneKey = key;
        }
        else if (has(c, "tool_use")) {
            for (auto &b : c)
                if (str(b,"type") == "tool_use" && str(b, "name") == "AskUserQuestion") {
                    ask(field(b,"input"),str(b,"id"));
                    return;
                }
            send(Work);
        } else
            send(Work);
    }
    bool hasLast = false;
    S selected;
    set<S> nested, begun, delegated;
    // Messages sent to an existing conversation share the sender's root but
    // belong to the receiver. Later usage records omit turn_trigger.
    bool ownHandoff(const J &p,const S &raw) {
        if (child || raw.empty()) return false;
        if (appHandoff(p)) delegated.insert(raw);
        return delegated.contains(raw);
    }
    void rollout(const J &r, const S &kind, LL at) {
        auto &p = field(r, "payload");
        if (kind == "session_meta") {
            codex(r, kind, at);
            return;
        }
        if (!desktop)
            return;
        if (!threadId.empty() && str(p, "thread_id", threadId) != threadId)
            return;
        S id = str(p, "turn_id"), root = rootTurn(p), k = str(p, "type");
        bool independent=ownHandoff(p,id);
        bool helper = !independent && !root.empty() && root != id;
        auto row = [&]() -> TaskRow & {
            auto &t = (*tasks)[id];
            if (t.id.empty()) {
                t.id = id;
                t.session = threadId;
                t.sequence = ++serial;
            }
            if (independent) {
                t.delegated=true;
                t.parent.clear();
                nested.erase(id);
            } else if (helper)
                t.parent = root;
            if (child || helper)
                nested.insert(id);
            return t;
        };
        if (kind == "token_usage_record") {
            Tokens use;
            if (!id.empty() && readUsage(field(p, "turn_token_usage"), use, false, true)) {
                auto &t = row();
                t.used = use;
                t.known = true;
                if (id == selected)
                    direct = true;
            }
            // Late per-turn records can update a closed turn, but cannot
            // replace a different active turn's cumulative baseline.
            if (matchesEndpoint(id) && readUsage(field(p, "thread_token_usage"), last, false, true))
                hasLast = true;
            return;
        }
        if (kind != "event_msg")
            return;
        if (k == "turn_started" || k == "task_started") {
            if (id.empty() || (child && !helper) ||
                str(field(p, "turn_attribution"), "turn_trigger") == "guardian_review" ||
                !begun.insert(id).second)
                return;
            auto &t = row();
            t.began = val(p, "started_at", at);
            baseline = last;
            missingBaseline = !hasLast;
            hasLast = false;
            selected = counterTurn = id;
            direct = t.known;
        } else if (k == "token_count") {
            if (!matchesEndpoint(id))
                return;
            if (readUsage(field(field(p, "info"), "total_token_usage"), last, false, true)) {
                hasLast = true;
                if (!selected.empty() && !missingBaseline && !direct) {
                    auto &t = tasks->at(selected);
                    t.known = measuredDelta(last, baseline, t.used);
                }
            }
        } else if (codexTerminal(k)) {
            if (id.empty())
                id = selected;
            if (id.empty() || !tasks->contains(id))
                return;
            auto &t = tasks->at(id);
            t.end = val(p, "completed_at", at);
            t.failed = codexEnd(k, str(p, "status")) != Done;
            t.waiting = false;
            if (id == selected)
                selected.clear();
        } else if (!selected.empty() && (id.empty() || id == selected)) {
            if (k == "request_user_input" || k == "exec_approval_request" || k == "apply_patch_approval_request")
                (*tasks)[selected].waiting = true;
            if (k == "user_message" || k == "user_input_response")
                (*tasks)[selected].waiting = false;
            auto &item = field(p, "item");
            auto it = str(item, "type");
            if (k == "user_message" || (k == "item_completed" && (it == "UserMessage" || it == "user_message"))) {
                auto &t = (*tasks)[selected];
                if (t.prompt.empty() || t.prompt == L"Attachment or other input") {
                    t.prompt = excerpt(k == "user_message" ? field(p, "message") : field(item, "content"));
                    t.promptOffset = lineOffset;
                }
                if (t.prompt.empty())
                    t.prompt = L"Attachment or other input";
            }
        }
    }
    void line(const S &l, LL minAt = 0) {
        if (!claude && l.find("\"session_meta\"") == S::npos && l.find("\"event_msg\"") == S::npos &&
            l.find("\"token_usage_record\"") == S::npos && !(live && l.find("\"turn_context\"")!=S::npos) &&
            !(live && active && l.find("\"response_item\"") != S::npos &&
              (l.find("\"commentary\"")!=S::npos || l.find("\"request_user_input") != S::npos || (waiting && l.find("\"function_call_output\"") != S::npos))))
            return;
        if (!claude) {
            auto kind = leadingEventType(l);
            if (!kind.empty()) {
                if (tasks && !historyEvent(kind))
                    return;
                if ((kind=="agent_message" && (!live || !active || l.find("\"commentary\"")==S::npos)) || kind == "agent_reasoning" || (kind.starts_with("patch_apply_") && !approval))
                    return;
                if (tasks && kind == "item_completed" && l.find("UserMessage") == S::npos &&
                    l.find("user_message") == S::npos)
                    return;
                // Avoid allocating a large JSON tree just for a progress pulse.
                // Never wake another turn from an unchecked tool record.
                if (live && (kind == "exec_command_end" || kind == "exec_command_begin") && l.size() > 262144)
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
        if (!claude && forkSince && (k == "event_msg" || k == "token_usage_record")) {
            const auto &p = field(r, "payload");
            if (str(p, "thread_id", threadId) != threadId || inherited(p, at))
                return;
        }
        if (minAt && at && at < minAt && k != "session_meta") {
            if (live && !claude)
                hasLast = false;
            return;
        }
        if (copied(r, at)) {
            prime(r, k, at);
            if (seed) context = seed->context;
            oldReplies |= k == "assistant" || field(r, "forkedFrom").is_object();
            if (oldReplies) {
                early.clear();
            } else {
                early.push_back(move(r));
                earlySince = ms();
            }
        } else if (claude)
            anthropic(r, k, at);
        else if (tasks)
            rollout(r, k, at);
        else {
            liveSince = max(liveSince, minAt);
            codex(r, k, at);
        }
    }
};
template <class F> bool walk(fs::path dir, F fn) {
    error_code ec;
    fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
    if (ec == errc::no_such_file_or_directory)
        return true;
    bool readable = true;
    for (; running && !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) {
            if (ec)
                readable = false;
            continue;
        }
        auto p = it->path();
        if (p.extension() == L".jsonl" || p.wstring().ends_with(L".jsonl.zst"))
            fn(p);
    }
    return running && !ec && readable;
}
template<class F> bool visitLines(fs::path path, F visit) {
    Handle file(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    if (file.h == INVALID_HANDLE_VALUE)
        return false;
    // Read in blocks even for plain JSONL. Look for newlines only in new bytes:
    // a multi-block line must not rescan its accumulated prefix on every read.
    S pending;
    auto consume = [&](string_view block) {
        while (running && !block.empty()) {
            auto next = block.find('\n');
            if (next == string_view::npos) {
                pending.append(block);
                break;
            }
            pending.append(block.data(), next);
            visit(pending);
            pending.clear();
            block.remove_prefix(next + 1);
        }
    };
    bool compressed = path.extension() == L".zst";
    unique_ptr<ZSTD_DStream, decltype(&ZSTD_freeDStream)> decoder(compressed ? ZSTD_createDStream() : nullptr,
                                                                  &ZSTD_freeDStream);
    if (compressed && (!decoder || ZSTD_isError(ZSTD_initDStream(decoder.get()))))
        return false;
    vector<char> in(131072), out(compressed ? 131072 : 0);
    size_t remaining = 0;
    while (running) {
        DWORD n = 0;
        if (!ReadFile(file.h, in.data(), DWORD(in.size()), &n, nullptr))
            return false;
        if (!n)
            break;
        if (!compressed) {
            consume({in.data(), n});
            continue;
        }
        ZSTD_inBuffer input{in.data(), n, 0};
        while (running && input.pos < input.size) {
            ZSTD_outBuffer output{out.data(), out.size(), 0};
            remaining = ZSTD_decompressStream(decoder.get(), &output, &input);
            if (ZSTD_isError(remaining))
                return false;
            consume({out.data(), output.pos});
            if (pending.size() > 128 * 1024 * 1024)
                return false;
        }
    }
    if (remaining || !running)
        return false;
    if (running && !pending.empty())
        visit(pending);
    return true;
}
bool scanFile(fs::path path, Reader &r) {
    return visitLines(path, [&](const S &s) {
        r.line(s);
        r.lineOffset += s.size() + 1;
    });
}
#include "history_index.hpp"
#include "history_prompt.hpp"
// Prefer explicit parent UUID / tool-use / agent links. A session-only fallback is
// safe only for a single possible parent. Never charge ambiguous concurrent turns.
void mergeChildren(Tasks &all, const map<S, S> &links, const vector<const Billing *> &children, set<S> seen) {
    map<S, vector<const TaskRow *>> sessions;
    for (auto &[id, t] : all) {
        if (!t.session.empty())
            sessions[sessionKey(t.session)].push_back(&t);
        for (auto &copy : t.copies)
            sessions[sessionKey(copy)].push_back(&t);
    }
    for (auto child : children) {
        set<S> candidates;
        for (auto k : {"u:" + child->source, "u:" + child->parent, "t:" + child->tool, "a:" + child->agent})
            if (links.contains(k))
                candidates.insert(links.at(k));
        if (candidates.empty() && !child->session.empty()) {
            for (auto *row : sessions[sessionKey(child->session)]) {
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
        const auto home = sessionKey(child->session);
        if (!home.empty() && home != sessionKey(t.session) &&
            none_of(t.copies.begin(), t.copies.end(), [&](auto &copy) { return sessionKey(copy) == home; }))
            continue;
        for (auto &[key, cost] : child->messages)
            if (seen.insert(key).second)
                t.child = t.child + cost;
    }
}
// Helper transcripts: <project>/<session>/subagents/agent-*.jsonl, and
// .../subagents/workflows/<run>/agent-*.jsonl. Returns the <session> folder.
fs::path subagentOwner(const fs::path &file) {
    if (!file.filename().wstring().starts_with(L"agent-"))
        return {};
    for (auto dir = file.parent_path(); dir.has_relative_path(); dir = dir.parent_path())
        if (dir.filename() == L"subagents")
            return dir.parent_path();
    return {};
}
// The only file-derived values reused after a restart are per-file contributions.
bool parseHistoryFile(const fs::path &file, int who, bool side, Cached &next) {
    Reader r;
    r.claude = who != 0;
    r.tasks = &next.tasks;
    if (who) {
        r.bill = &next.billing;
        r.child = side;
        if (!side) {
            auto log = file.extension() == L".zst" ? file.stem() : file;
            auto id = utf(log.stem().wstring());
            if (nav::uuid(id))
                next.billing.session = sessionKey(id);
        }
    }
    if (!scanFile(file, r))
        return false;
    if (who)
        r.settle();
    if (side) {
        auto &b = next.billing;
        b.session = utf(subagentOwner(file).filename().wstring());
        auto folder = file.parent_path();
        if (b.tool.empty() && folder.parent_path().filename() == L"workflows")
            b.tool = utf(folder.filename().wstring());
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
    return true;
}

#include "history_index_test.hpp"

void scan(HistoryIndex *isolated = nullptr) {
    if (scanning || demo || (testing && panel))
        return;
    scanning = true;
    thread([isolated] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        static HistoryIndex shared(testing ? fs::path{} : storage);
        auto &cache = isolated ? *isolated : shared;
        cache.begin();
        bool completeWalk = true;
        for (int who = 1; who >= 0; who--) {
            Tasks all;
            map<S, S> links;
            LedgerBuilder builder;
            vector<const Billing *> subfiles;
            int bad = 0;
            auto process = [&](fs::path file) {
                auto folder = file.parent_path();
                auto owner = who ? subagentOwner(file) : fs::path{};
                bool side = !owner.empty() && owner.parent_path().parent_path() == claudeRoot / L"projects";
                if (who && !side && folder.parent_path() != claudeRoot / L"projects")
                    return;
                Cached *entry = nullptr;
                try {
                    entry = cache.get(file, who,
                                      [&](Cached &value) { return parseHistoryFile(file, who, side, value); });
                } catch (...) {
                }
                if (!entry) {
                    ++bad;
                    return;
                }
                auto &ref = *entry;
                if (side) {
                    subfiles.push_back(&ref.billing);
                    return;
                }
                if (who) {
                    links.insert(ref.billing.owners.begin(), ref.billing.owners.end());
                    builder.observe(ref.billing);
                }
                for (auto &[id, t] : ref.tasks) {
                    auto &o = all[id];
                    if (who)
                        builder.claim(o, t, ref.billing, ref.stamp.created);
                    else if (o.id.empty() || (!o.end && t.end) ||
                             (!!o.end == !!t.end && ((!o.known && t.known) || o.used.total < t.used.total)))
                        o = t;
                }
            };
            auto publish = [&](bool complete = true) {
                if (who)
                    mergeChildren(all, links, subfiles, move(builder.charged));
                map<S, Tokens> children;
                set<S> incomplete;
                for (auto &[id, t] : all)
                    if (!t.parent.empty()) {
                        if (t.known)
                            children[t.parent] = children[t.parent] + t.used;
                        if (!t.known || t.partialUsage)
                            incomplete.insert(t.parent);
                    }
                vector<TaskRow> list, history;
                for (auto &[id, t] : all)
                    if (t.parent.empty() && (t.delegated || !t.prompt.empty() || t.deferred)) {
                        if (t.delegated && t.prompt.empty() && !t.deferred)
                            t.prompt=tr(L"Delegated task",L"跨對話交派任務");
                        if (!who)
                            t.child = children[id];
                        t.partialUsage |= bad != 0 || incomplete.contains(id);
                        if (complete)
                            history.push_back(t);
                        if (t.end && !t.failed)
                            list.push_back(t);
                    }
                sort(list.begin(), list.end(), [](const auto &a, const auto &b) {
                    return tie(a.end, a.began, a.sequence, a.id) > tie(b.end, b.began, b.sequence, b.id);
                });
                if (complete)
                    builder.build(history);
                post([who, bad, complete, history = move(history), list = move(list),
                      index = move(builder.index)]() mutable {
                    // Partial previews are useful only on a cold start. Otherwise
                    // an older selected task would disappear halfway through a scan.
                    if (!complete && !rows[who].empty())
                        return;
                    if (complete) {
                        ledger[who] = move(history);
                        ledgerIndex[who] = move(index);
                        ++revision[who];
                    }
                    ui::replaceTasks(who, move(list));
                    unread[who] = bad;
                    refreshPanel();
                });
            };
            bool enumerated = true;
            if (who)
                enumerated = walk(claudeRoot / L"projects", process);
            else {
                // Show recent work while loading older and compressed rollouts in the background.
                vector<fs::path> files;
                enumerated = walk(codexRoot / L"sessions", [&](auto path) { files.push_back(path); });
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
                enumerated &= walk(codexRoot / L"archived_sessions", process);
            }
            if (!enumerated) {
                completeWalk = false;
                ++bad;
            }
            publish();
        }
        cache.finish(completeWalk);
        post([] {
            scanning = false;
            refreshPanel();
        });
    }).detach();
}
struct Tail {
    Reader reader;
    uintmax_t offset = 0;
    bool header = false, seen = false;
    FileStamp source{};
};
// If the startup snapshot ends in the middle of a JSON record, replay
// that one record once its newline arrives. Never rescan the whole file.
uintmax_t completePrefix(ifstream &file, uintmax_t offset) {
    char block[4096];
    uintmax_t limit = offset > 4000000 ? offset - 4000000 : 0;
    for (auto end = offset; end > limit;) {
        auto size = min<uintmax_t>(sizeof(block), end - limit);
        end -= size;
        if (!file.seekg(end).read(block, size))
            break;
        auto i = string_view(block, size).rfind('\n');
        if (i != string_view::npos)
            return end + i + 1;
    }
    return limit ? offset : 0;
}
inline atomic<unsigned> resumeGeneration{};
struct Watch {
    unsigned observedResume=resumeGeneration.load();
    fs::path dir;
    bool cl;
    Handle folder, event;
    OVERLAPPED ov{};
    alignas(DWORD) BYTE buf[32768]{};
    map<fs::path, Tail> files;
    LL since = epoch(), recheck = 0, listDue = 0;
    bool armed = false;
    function<void(Event)> notify = [generation = scanId.load()](Event e) {
        post([generation, e = move(e)]() mutable {
            if (watching && generation == scanId)
                activity(move(e));
        });
    };
    Watch(fs::path path, bool claude) : dir(path), cl(claude) {
        event.h = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        arm();
        walk(dir, [&](fs::path p) {
            error_code ec;
            if (p.extension() == L".jsonl") {
                auto size = fs::file_size(p, ec);
                if (!ec)
                    files[p].offset = size;
            }
        });
    }
    void disarm() {
        if (armed) {
            CancelIoEx(folder.h, &ov);
            DWORD n;
            GetOverlappedResult(folder.h, &ov, &n, TRUE);
            armed=false;
        }
        folder.close();
    }
    ~Watch() {disarm();}
    void arm() {
        // A provider may be installed or start logging after AI Monitor.
        // Resume change notifications once its directory becomes available.
        armed = false;
        if (!event.h)
            return;
        if (!folder.h || folder.h == INVALID_HANDLE_VALUE) {
            folder.h = CreateFileW(dir.c_str(), FILE_LIST_DIRECTORY,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                   FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
            if (folder.h == INVALID_HANDLE_VALUE)
                return;
        }
        ov = {};
        ov.hEvent = event.h;
        ResetEvent(event.h);
        armed = ReadDirectoryChangesW(folder.h, buf, sizeof(buf), TRUE,
                                      FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_SIZE |
                                          FILE_NOTIFY_CHANGE_LAST_WRITE,
                                      nullptr, &ov, nullptr);
        if (!armed)
            folder.close();
    }
    void tail(fs::path p) {
        if (p.extension() != L".jsonl")
            return;
        // <session>.orphaned-<time>-<suffix>.jsonl: a transcript set aside, not a live one.
        if (cl && p.filename().wstring().find(L".orphaned-") != W::npos)
            return;
        error_code ec;
        auto size = fs::file_size(p, ec);
        if (ec) {
            // Sharing violations and transient I/O errors do not mean deletion.
            auto it = files.find(p);
            if (it != files.end() && (ec == errc::no_such_file_or_directory || ec == errc::not_a_directory)) {
                it->second.reader.finish(Detach, 0);
                files.erase(it);
            }
            return;
        }
        auto &t = files[p];
        t.seen = true;
        if (size == t.offset && !t.header)
            return;
        FileStamp stamp;
        bool stamped = fileStamp(p, stamp);
        if (stamped)
            size = stamp.size;
        bool replaced = stamped && t.source.identity &&
                        (stamp.identity != t.source.identity || stamp.created != t.source.created ||
                         stamp.volume != t.source.volume);
        if (size < t.offset || replaced) {
            t.reader.finish(Detach, 0);
            t = Tail{};
            t.seen = true;
        }
        if (size == t.offset)
            return;
        if (stamped)
            t.source = stamp;
        ifstream f(p, ios::binary);
        if (!f)
            return;
        auto &r = t.reader;
        S line;
        if (!t.header) {
            r.claude = cl;
            r.child = cl && p.wstring().find(L"\\subagents\\") != W::npos;
            r.live = true;
            r.transcript = p;
            if (cl)
                if (auto id = utf(p.stem().wstring()); nav::uuid(id)) r.contextSession = id;
            // A transcript that appears while watching starts with its own
            // first prompt, logged as the file is created. Older records were
            // copied, or had to wait for a prompt hook: see adopt().
            if (cl && !r.child && !t.offset && stamped)
                r.copiedBefore = nav::cl::unixMs(stamp.created) / 1000 - 2;
            r.emit = notify;
            if (t.offset) {
                t.offset = completePrefix(f, t.offset);
                f.clear();
                f.seekg(0);
            }
            if (!cl && t.offset) {
                getline(f, line);
                r.line(line, since);
                r.hasLast = false;
                f.clear();
                f.seekg(t.offset > 4000000 ? t.offset - 4000000 : 0);
                while (f.tellg() >= 0 && uintmax_t(f.tellg()) < t.offset && getline(f, line)) {
                    if (f.eof() || uintmax_t(f.tellg()) > t.offset)
                        break;
                    r.primeCodex(line);
                }
                f.clear();
            }
            if (cl && !r.child && t.offset) {
                f.seekg(t.offset > 4000000 ? t.offset - 4000000 : 0);
                if (t.offset > 4000000)
                    getline(f, line); // incomplete first record
                while (f.tellg() >= 0 && uintmax_t(f.tellg()) < t.offset && getline(f, line)) {
                    if (f.eof() || uintmax_t(f.tellg()) > t.offset)
                        break;
                    r.primeClaude(line);
                }
                if (r.seed) r.context = r.seed->context;
                f.clear();
            }
            t.header = true;
        }
        f.seekg(t.offset);
        // Collapse terminal blocks already in this read. No timer: if a later
        // write brings the text, it remains a revision of the first result.
        optional<Event> pendingDone;
        auto flush = [&] {
            if (pendingDone) { notify(move(*pendingDone)); pendingDone.reset(); }
        };
        if (cl && !r.child) r.emit = [&](Event e) {
            if (pendingDone && e.revision && e.id == pendingDone->id) {
                e.duration = pendingDone->duration;
                e.revision = false;
                pendingDone = move(e);
                return;
            }
            flush();
            if (e.phase == Done && !e.revision) pendingDone = move(e);
            else notify(move(e));
        };
        while (running && getline(f, line)) {
            if (f.eof())
                break;
            try {
                r.line(line, since);
            } catch (...) {
            }
            t.offset = f.tellg();
        }
        if (cl && !r.child) r.emit = notify;
        flush();
    }
    void rescan() {
        // A lost change notification (e.g. buffer overflow) can hide a
        // deletion. Confirm missing files before retiring active companions.
        for (auto &[path, t] : files)
            t.seen = false;
        if (!walk(dir, [&](const fs::path &p) { tail(p); }))
            return;
        for (auto it = files.begin(); it != files.end();) {
            error_code ec;
            if (!it->second.seen && !fs::exists(it->first, ec) && !ec) {
                it->second.reader.finish(Detach, 0);
                it = files.erase(it);
            } else
                ++it;
        }
    }
    // Compare the open Claude turns with Claude Code's own session list. Runs
    // only while such a turn exists, and never keeps entries between passes.
    void checkSessions() {
        namespace cc = nav::cl;
        vector<pair<S, fs::path>> open;
        for (auto &[path, t] : files)
            if (auto &r = t.reader; r.active && r.live && !r.child)
                open.emplace_back(r.contextSession.empty() ? r.threadId : r.contextSession, path);
        if (open.empty())
            return;
        vector<cc::Listed> list;
        const bool complete = cc::scan([&](DWORD pid, const J &j) {
            cc::Listed entry{pid, str(j, "sessionId"), str(j, "status"), val(j, "statusUpdatedAt")};
            if (val(j, "pid") != LL(pid) || !nav::uuid(entry.session))
                return;
            if (any_of(open.begin(), open.end(), [&](auto &o) { return cc::sameId(o.first, entry.session); }) &&
                cc::probe(pid, 0, val(j, "startedAt")) == cc::Life::Alive)
                entry.created = nav::processStart(pid);
            list.push_back(move(entry));
        });
        for (auto &[session, path] : open) {
            // The transcript comes first: it may already hold the end of the turn.
            tail(path);
            auto it = files.find(path);
            if (it == files.end())
                continue;
            auto &r = it->second.reader;
            cc::Report report;
            if (complete)
                report = cc::assess(list, session, r.owner, cc::probe(r.owner.pid, r.owner.created, 0));
            r.presence(report, ms());
        }
    }
    void poll() {
        auto resume=resumeGeneration.load();
        if(resume!=observedResume) {
            observedResume=resume;
            // Reopen directory handles while retaining offsets and active turns.
            disarm();
            recheck=0;
        }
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
            } else {
                folder.close();
                recheck = 0;
            }
            arm();
            if (!armed)
                recheck = 0;
            for (auto &p : pending)
                tail(p);
        }
        if (ms() >= recheck) {
            if (!armed)
                arm();
            recheck = ms() + (armed ? 30000 : 2500);
            rescan();
            for (auto &[path, t] : files)
                t.reader.expire(ms(), epoch());
        }
        if (cl && !testing && ms() >= listDue) {
            listDue = ms() + 1500;
            for (auto &[path, t] : files)
                t.reader.adopt(ms());
            checkSessions();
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
        helperSeen.clear();
        Watch a(codexRoot / L"sessions", false), b(claudeRoot / L"projects", true);
        while (running && watching && gen == scanId) {
            a.poll();
            b.poll();
            Sleep(145);
        }
    }
}
} // namespace logs
