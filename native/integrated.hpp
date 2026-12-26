#pragma once
namespace integrated {
constexpr wchar_t klass[] = L"AiNative.IntegratedChat";
constexpr float defaultW=746,defaultH=614,minW=460,minH=380;
float width=defaultW,height=defaultH;
float bodyWidth(){return width-84;}
// Reserve enough room for both an hour-long duration and eight-digit usage.
bool compactFooter(){return width<710;}
float viewHeight(){return height-(compactFooter()?266:241);}
float imageW(){return width-56;}
float imageH(){return height-124;}
float midY(){return height/2-5;}
float continueW(){return width<600?134.f:182.f;}
float continueX(){return width-30-continueW();}
float copyW(){return width<600?98.f:130.f;}
float copyX(){return continueX()-14-copyW();}
float pinX(){return width-112;}
bool compactHeader(){return width<570;}
float arrowW(){return compactHeader()?25.f:36.f;}
float counterW(){return compactHeader()?64.f:83.f;}
float pageX(){return width-(compactHeader()?280.f:330.f);}
float counterX(){return pageX()+arrowW();}
float nextX(){return counterX()+counterW();}
void pageChevron(float cx,float cy,bool right,Color c) {
    float d=right?1.f:-1.f;
    poly({{cx-1.5f*d,cy-5.5f},{cx+4*d,cy},{cx-1.5f*d,cy+5.5f},
          {cx-3*d,cy+4},{cx+d,cy},{cx-3*d,cy-4}},c);
}
constexpr Color ink = 0xf4fbff, muted = 0xb5c9dc, well = 0x13283c;
HWND window{};
bool hiddenForSettings=false;
Surface surface;
atomic<unsigned> ticket{0};
S key, turn, session;
bool fromCard=false;
POINT origin{}, center{},dragStart{},startCenter{};
LL animation{}, copied{};
bool waiting{},closing{},live{},loading{},external{},dragging{},selecting{},moving{},expanded{};
float dpi=1,offset{},limit{},thumb{},grab{};
int who{},hover{};
W title,subtitle;
ComPtr<IDWriteTextLayout> layout;
UINT32 anchor{},caret{};
Query pendingQuestion;
ContextInfo context;
W textOnly(const J &content) {
    if (content.is_string()) return wide(content.get_ref<const S&>());
    W out;
    if (content.is_array()) for (auto &part : content) {
        auto type = str(part,"type");
        if (type != "text" && type != "output_text" && type != "Text" && type != "input_text") continue;
        auto text = wide(str(part,"text"));
        if (!text.empty()) {
            if (!out.empty()) out += L"\n";
            out += text;
        }
    }
    return out;
}
// Intermediate text is rendered literally. Only the final answer uses Markdown.
bool showTrail{}, unread{}, following=true, easing{};
LL liveStart{}, liveTokens=-1;
float pulseY=-1;
// live belongs to the task. Only page zero renders its clock and progress.
int indexNow{};
logs::Timeline parkedTrail;
bool livePage(){return live && indexNow==0;}
bool streaming(){return livePage() && !waiting;}
void resetTrail() {
    showTrail=unread=easing=false;
    following=true;
    if(window) KillTimer(window,4);
}
struct Reply {
    logs::Timeline trail, building;
    W body, name, prompt, pendingPrompt;
    S resultId;
    // Unowned Claude completions still have a stable address. Keep this
    // separate from resultId: it does not prove ownership by a user turn.
    S standalone;
    const S &pageId() const {return resultId.empty()?standalone:resultId;}
    ContextInfo context;
    S session, active, delegated;
    W candidate;
    bool header{}, headerSeen{}, match{};
    // Claude can log one assistant message (one message.id) as several lines,
    // one per content block. The final answer is all public text of the last
    // message, in order. A replayed line replaces itself; a cumulative line
    // replaces its prefix. Earlier messages of the tool loop never join it.
    S answerId;
    vector<pair<S, W>> parts;
    // doneKey: the message that produced the result. agentCalls/waitingAgents:
    // background agents of the active turn (see logs::launchedAgent); holding:
    // the turn's message ended while one of them was still running.
    S doneKey;
    set<S> agentCalls, waitingAgents;
    bool holding{};
    // cut: the last message stopped at the output limit, and Claude Code goes on
    // by itself. carry: the text of such messages, until another one completes
    // it. lead: the carried text that the result starts with.
    W carry, lead;
    bool cut{};
    // The record the active prompt follows, until a reply is logged. After Esc
    // the next prompt follows the same record and replaces the cancelled one.
    optional<S> askedUnder;
    S quiet; // The note before a command that gets no reply (see logs::quietNote).
    void release() { agentCalls.clear(); waitingAgents.clear(); holding = false; carry.clear(); cut = false; }
    // Commands the current or last finished turn left running. Their notice
    // reopens that turn, unless a new request came first. reopened: the active
    // turn works on after its result. alias: the turn that a wanted assistant
    // record turned out to belong to.
    set<S> shells, commands;
    S lastTurn, alias;
    W lastPrompt;
    bool reopened{};
    void forget() { shells.clear(); commands.clear(); lastTurn.clear(); lastPrompt.clear(); reopened = false; }
    void collect(const J &row, const J &m) {
        auto id = str(m,"id");
        if (id.empty()) id = str(row,"requestId");
        auto uuid = str(row,"uuid");
        if (id.empty() || id != answerId) {
            if (cut) carry += answer();
            parts.clear(); answerId = id;
        }
        auto text = textOnly(field(m,"content"));
        if (text.empty()) return;
        for (auto &p : parts)
            if (!uuid.empty() && p.first == uuid) { p.second = move(text); return; }
        auto joined = answer();
        if (!joined.empty() && text.starts_with(joined)) { parts = {{uuid, move(text)}}; return; }
        if (!parts.empty() && parts.back().second == text) return;
        parts.emplace_back(uuid, move(text));
    }
    W answer() const {
        W out;
        for (auto &p : parts) {
            if (!out.empty()) out += L"\n";
            out += p.second;
        }
        return out;
    }
    void read(const J &row, bool claude, const S &wanted, const function<void(const Reply&)> *emit=nullptr) {
        auto type = str(row,"type");
        if (claude) {
            if (str(row,"sessionId") != session || flag(row,"isSidechain")) return;
            logs::claudeContext::observe(context,row,session);
            if (type == "custom-title") name = wide(str(row,"customTitle"));
            auto &m = field(row,"message");
            auto &content = field(m,"content");
            if (type == "user") {
                if (logs::has(content,"tool_result") || row.contains("toolUseResult")) {
                    if (!active.empty()) {
                        auto agent = logs::launchedAgent(row,content,agentCalls);
                        if (!agent.empty()) waitingAgents.insert(agent);
                        auto command = logs::launchedCommand(row,content,shells);
                        if (!command.empty()) commands.insert(command);
                    }
                    return;
                }
                if (!commands.empty() &&
                    erase_if(commands,[&](const S &id){ return logs::commandNotice(row,content,id); })) {
                    if (active.empty() && !lastTurn.empty()) {
                        active = lastTurn;
                        pendingPrompt = lastPrompt;
                        building = {};
                        reopened = true;
                    }
                    return;
                }
                auto text = logs::excerpt(content);
                if (!active.empty() && !waitingAgents.empty() &&
                    (!logs::typedRecord(row,content) || logs::injected(text))) {
                    // A notice naming a background agent of this turn.
                    if (erase_if(waitingAgents,[&](const S &agent){ return logs::mentionsAgent(content,agent,flag(row,"isMeta")); }))
                        return;
                }
                const auto parent = str(row,"parentUuid");
                const bool replaced = !active.empty() && askedUnder == parent;
                if (logs::quietNote(row,content)) {
                    quiet = str(row,"uuid");
                    if (replaced) { active.clear(); release(); }
                    return;
                }
                if (!logs::typedRecord(row,content) || (logs::command(text) && !quiet.empty() && parent == quiet)) return;
                auto id = "cl:" + session + ":" + str(row,"uuid");
                if (logs::interruption(text)) {
                    if ((holding || reopened) && resultId == active) { match=false; body.clear(); trail={}; resultId.clear(); }
                    active.clear(); building={}; pendingPrompt.clear(); doneKey.clear(); release(); forget();
                }
                else if (!logs::injected(text)) {
                    // The running turn is over: its message had ended or was cut
                    // for good, or its prompt was cancelled before any reply.
                    if (holding || cut || replaced) { active.clear(); release(); }
                    if (id == wanted || (active.empty() && (!text.empty() || logs::has(content,"image")))) {
                        if(active!=id) { building={}; parts.clear(); answerId.clear(); doneKey.clear(); release(); forget(); }
                        active = id;
                        askedUnder = parent;
                        pendingPrompt = logs::commandPrompt(textOnly(content));
                    }
                }
                return;
            }
            if (type != "assistant") return;
            if(flag(row,"isMeta")) return;
            // A pet that joined midway is named after the assistant record it saw
            // first. That record belongs to the open turn if there is one;
            // otherwise the reply that ends this segment is all it can claim.
            if (!wanted.empty() && alias.empty() && active!=wanted && "cl:"+session+":"+str(row,"uuid")==wanted) {
                if (active.empty()) { active=wanted; pendingPrompt.clear(); building={}; parts.clear(); answerId.clear(); doneKey.clear(); forget(); }
                alias = active;
            }
            const S &target = alias.empty() ? wanted : alias;
            auto stop = str(m,"stop_reason");
            askedUnder.reset();
            // Written when an interrupted session is resumed. Not a reply.
            if (logs::claudePlaceholder(row)) {
                active.clear(); building={}; pendingPrompt.clear(); parts.clear(); answerId.clear(); doneKey.clear(); release(); forget(); return;
            }
            // A failed turn has no final answer. Never let its error close
            // with the reply of the next request.
            if (logs::claudeFailure(row,stop)) {
                if ((holding || reopened) && resultId == active) { match=false; body.clear(); trail={}; resultId.clear(); }
                active.clear(); building={}; parts.clear(); answerId.clear(); doneKey.clear(); release(); forget(); return;
            }
            collect(row,m);
            cut = logs::claudeCut(row,stop);
            if (cut && !active.empty()) {
                building.excludeAnswer(answerId);
                return;
            }
            // A later line of the message that produced the result (thinking
            // first, text after, both marked end_turn) completes the same result.
            if (active.empty() && match && !doneKey.empty() && answerId == doneKey) {
                if (auto text = answer(); !text.empty()) body = lead + text;
                return;
            }
            if (!active.empty() && content.is_array())
                for (auto &b : content)
                    if (logs::agentCall(b)) agentCalls.insert(str(b,"id"));
                    else if (logs::shellCall(b)) shells.insert(str(b,"id"));
            if (stop != "end_turn" && stop != "stop_sequence") {
                // The background agent reported back, and the turn goes on.
                if (holding) { holding = false; reopened = true; }
                // Older versions log the first lines of a message before its stop
                // reason is known, so the cut text may still belong to the answer.
                if (!carry.empty() && stop.empty() && !logs::has(content,"tool_use")) return;
                if(!emit && !active.empty() && (target.empty() || active==target)) {
                    const LL at = isoTime(str(row,"timestamp"));
                    // The cut text led to more work: it is progress, not the answer.
                    const bool more = building.add(at,move(carry));
                    building.add(at,more ? answer() : logs::narration(row,true),answerId);
                }
                carry.clear();
                return;
            }
            if (target.empty() || active == target) {
                const bool continued = (holding || reopened) && match && resultId == active && !active.empty();
                if(emit && match && (resultId!=active || active.empty()))(*emit)(*this);
                standalone.clear();
                if(active.empty() && !session.empty() && !str(row,"uuid").empty())
                    standalone="cl:"+session+":"+str(row,"uuid");
                auto interim = body;
                body = answer();
                if (body.empty()) body = textOnly(field(m,"content"));
                if (answerId.empty() || answerId != doneKey) lead = exchange(carry, {});
                body.insert(0, lead);
                prompt = active.empty() ? W{} : pendingPrompt; // never pair a reply with an older prompt
                building.excludeAnswer(answerId);
                if (continued) {
                    // Keep the progress before the agent returned, then the reply that waited for it.
                    if (!interim.empty() && interim != body && doneKey != answerId)
                        trail.add(0, interim, doneKey);
                    for (auto &entry : building.rows) trail.add(entry.at, entry.text, entry.message);
                    trail.clipped |= building.clipped;
                    trail.excludeAnswer(answerId);
                } else
                    trail=move(building);
                building={};
                resultId = active;
                match = true;
                doneKey = answerId;
            }
            if (!active.empty() && !waitingAgents.empty()) {
                // A background agent of this turn is still running. Its reply,
                // after the notice that names it, replaces this interim result.
                holding = true;
                return;
            }
            if (!active.empty()) { lastTurn = active; lastPrompt = pendingPrompt; reopened = false; }
            active.clear();
            release();
            return;
        }
        auto &p = field(row,"payload");
        if (type == "session_meta") {
            if (!headerSeen) header = str(p,"id") == session;
            headerSeen = true;
            active.clear();
            pendingPrompt.clear();
            candidate.clear();
            return;
        }
        if (!header || str(p,"thread_id",session) != session) return;
        auto kind = str(p,"type");
        auto id = str(p,"turn_id");
        auto root = logs::rootTurn(p);
        if (type=="event_msg" && logs::appHandoff(p)) delegated=id;
        if ((!root.empty() && !id.empty() && root != id && id!=delegated) ||
            str(field(p,"turn_attribution"),"turn_trigger") == "guardian_review") return;
        if (id.empty() || active.empty() || active==id || kind=="task_started") {
            if (type=="turn_context" || type=="token_usage_record" || kind=="token_count" ||
                kind=="thread_settings_applied" || kind=="task_started") context.observe(p);
        }
        if (type == "event_msg" && (kind == "task_started" || kind == "turn_started")) {
            if(active!=id) building={};
            active = id;
            pendingPrompt.clear();
            candidate.clear();
        }
        if (!id.empty() && !active.empty() && active != id) return;
        if(!emit && !active.empty() && (wanted.empty() || wanted=="cx:"+active) &&
           (type=="response_item" || kind=="agent_message" || kind=="item_completed"))
            building.add(isoTime(str(row,"timestamp")),logs::narration(row,false));
        if (type == "response_item" && str(p,"role") == "assistant" && str(p,"phase") == "final_answer")
            candidate = textOnly(field(p,"content"));
        if (type != "event_msg") return;
        auto &item = field(p,"item");
        if (pendingPrompt.empty() && !active.empty()) {
            auto it=str(item,"type");
            if (kind=="user_message") pendingPrompt=textOnly(field(p,"message"));
            if (kind=="item_completed" && (it=="UserMessage" || it=="user_message"))
                pendingPrompt=textOnly(field(item,"content"));
        }
        if (kind == "agent_message" && str(p,"phase") == "final_answer")
            candidate = textOnly(field(p,"message"));
        if (kind == "item_completed" && str(item,"type") == "AgentMessage" && str(item,"phase") == "final_answer")
            candidate = textOnly(field(item,"content"));
        if (logs::codexTerminal(kind)) {
            if (logs::codexEnd(kind,str(p,"status")) == Done && (wanted.empty() || wanted == "cx:"+(id.empty()?active:id))) {
                auto last = textOnly(field(p,"last_agent_message"));
                if (!last.empty() || !candidate.empty()) {
                    trail=move(building);
                    building={};
                    if(emit && match)(*emit)(*this);
                    resultId="cx:"+(id.empty()?active:id);
                    prompt=pendingPrompt;
                    body = last.empty() ? candidate : last;
                    match = true;
                }
            }
            active.clear();
            candidate.clear();
        }
    }
} reply;
// A Codex continuation uses <thread UUID>_<segment UUID>. Only the
// first UUID identifies the conversation. The header must agree as well.
bool codexFile(fs::path file, const S &id) {
    if (!nav::uuid(id)) return false;
    if (file.extension()==L".zst") file=file.stem();
    if (file.extension()!=L".jsonl") return false;
    auto stem=lower(file.stem().wstring());
    auto suffix=stem.rfind(L'_');
    if (suffix!=W::npos && nav::uuid(utf(stem.substr(suffix+1)))) stem.resize(suffix);
    auto thread=lower(wide(id));
    return stem==thread || (stem.starts_with(L"rollout-") && stem.ends_with(L"-"+thread));
}

// An incomplete first record may contain a large tool payload. Skip its
// bytes without assembling it and allow cancellation between block reads.
template<class Check,class Visit>
bool suffixLines(istream &input,streamoff bytes,bool skip,Check check,Visit visit) {
    vector<char> buffer(128*1024);
    S line;
    while(bytes>0) {
        check();
        auto want=min<streamoff>(bytes,buffer.size());
        if(!input.read(buffer.data(),want)) return false;
        bytes-=want;
        string_view block(buffer.data(),size_t(want));
        while(!block.empty()) {
            auto end=block.find('\n');
            if(!skip) line.append(block.substr(0,end));
            if(end==string_view::npos) break;
            if(!skip) visit(line);
            skip=false;line.clear();
            block.remove_prefix(end+1);
        }
    }
    if(!line.empty()) visit(line);
    return true;
}
bool reviewRecord(const S &s){
        if (s.find("\"UserMessage\"")==S::npos && s.find("\"user_message\"")==S::npos &&
            s.find("\"session_meta\"")==S::npos && s.find("\"turn_context\"")==S::npos &&
            s.find("\"task_started\"")==S::npos && s.find("\"turn_started\"")==S::npos &&
            s.find("\"token_count\"")==S::npos && s.find("\"token_usage_record\"")==S::npos &&
            s.find("\"commentary\"")==S::npos &&
            s.find("\"thread_settings_applied\"")==S::npos && s.find("\"final_answer\"")==S::npos &&
            s.find("\"task_complete\"")==S::npos && s.find("\"turn_completed\"")==S::npos &&
            s.find("\"turn_aborted\"")==S::npos && s.find("\"task_aborted\"")==S::npos &&
            s.find("\"turn_failed\"")==S::npos && s.find("\"task_failed\"")==S::npos) return false;
    return true;
}
// Read the header and a progressively larger suffix on the same file handle.
// Do not parse the old tool output in a several-hundred-MB thread on each recall.
bool readCodex(const fs::path &path, Reply &result, const S &wanted, unsigned job) {
    auto check=[&] { if (!running || ticket!=job) throw 0; };
    auto accept=[&](const S &s,Reply &data) {
        check();
        if (s.empty()) return;
        if(!reviewRecord(s))return;
        data.read(parse(s),false,wanted);
    };
    if (path.extension()==L".zst")
        return logs::visitLines(path,[&](const S &line) {accept(line,result);});
    ifstream file(path,ios::binary);
    S line;
    if (!getline(file,line)) return false;
    result.read(parse(line),false,wanted);
    if (!result.header) return true;
    auto begin=streamoff(file.tellg());
    if (begin<0) return true;
    file.seekg(0,ios::end);
    auto end=streamoff(file.tellg());
    if (end<begin) return false;
    for (streamoff span=1024*1024;;span*=4) {
        check();
        Reply pass=result;
        auto from=max(begin,end-span);
        file.clear();
        // Include the preceding byte so a suffix starting exactly on a
        // record boundary does not drop its first complete line.
        auto start=from>begin?from-1:from;
        if (!file.seekg(start) || !suffixLines(file,end-start,from>begin,check,
                [&](const S &record){accept(record,pass);})) return false;
        if (from==begin || (pass.match && (!pass.prompt.empty() || span>=16*1024*1024))) {
            result=move(pass);
            return true;
        }
    }
}
// Tool results carry most of a Claude transcript's bytes, and Reply::read
// ignores them. Skip them, and records of other sessions, before parsing.
// An escaped quote inside typed text cannot form the bare key.
bool claudeRelevant(const S &line, const S &session) {
    // Request snapshots repeat whole prompts and images; they hold no reply.
    if (line.starts_with("{\"type\":\"api-request")) return false;
    if (line.empty() || (!session.empty() && line.find(session) == S::npos)) return false;
    if (line.find("\"toolUseResult\"") == S::npos) return true;
    // The launch record of a background command is short; see launchedCommand.
    if (line.size() < 65536 && line.find("\"backgroundTaskId\":\"") != S::npos) return true;
    if ((line.find("\"agentId\"") == S::npos && line.find("\"local_workflow\"") == S::npos) || line.find("\"tool_use_id\"") == S::npos ||
        (line.find("\"async_launched\"") == S::npos && line.find("\"isAsync\"") == S::npos)) return false;
    auto row = parse(line);
    return str(row,"type") == "user" && (session.empty() || str(row,"sessionId") == session) &&
           !flag(row,"isSidechain") && logs::asyncLaunch(field(row,"toolUseResult"));
}
Reply fetch(Event e, set<S> sessions, unsigned job) {
    auto check = [&] { if (!running || ticket != job) throw 0; };
    // Every finished turn reads its own reply. A failed or stopped turn has
    // none, and must never borrow the previous turn's answer.
    auto wanted = !e.id.starts_with("rest:") ? e.id : S{};
    if (!e.conversation.empty() && !e.conversation.starts_with("local_") && !e.id.starts_with("rest:")) sessions = {e.conversation};
    Reply best;
    if (!e.who) {
        if (!nav::uuid(e.conversation) || !sessions.contains(e.conversation)) return {};
        const auto &id=e.conversation;
        vector<fs::path> files;
        auto collect=[&](const fs::path &path) {
            check();
            if (codexFile(path,id)) files.push_back(path);
        };
        // A live pet already knows its exact log. Recalled sleepers only have
        // a thread ID. Sort by rollout start, never by compression/copy time.
        if (!e.transcript.empty() && !e.id.starts_with("rest:") && codexFile(e.transcript,id)) {
            best.session=id;
            if (!readCodex(e.transcript,best,wanted,job)) best={};
        }
        if (!best.match) {
            logs::walk(codexRoot/L"sessions",collect);
            logs::walk(codexRoot/L"archived_sessions",collect);
            sort(files.begin(),files.end(),[](const auto &a,const auto &b) {
                return a.filename()>b.filename();
            });
            for (auto &path:files) {
                if (path==e.transcript && best.header) continue;
                Reply part;
                part.session=id;
                if (!readCodex(path,part,wanted,job)) return {};
                if (!part.header) continue;
                if (best.context.model.empty()) best.context.model=part.context.model;
                if (best.context.used<0) best.context.used=part.context.used;
                if (best.context.capacity<=0) best.context.capacity=part.context.capacity;
                if (part.match) {
                    best.session=id;
                    best.body=move(part.body);
                    best.resultId=move(part.resultId);
                    best.prompt=move(part.prompt);
                    best.match=true;
                    break;
                }
            }
        }
    } else {
        fs::file_time_type newest = fs::file_time_type::min();
        auto inspect = [&](const fs::path &path, const S &id) {
            check();
            error_code ec;
            auto time = fs::last_write_time(path,ec);
            if (ec || time <= newest) return;
            Reply result;
            result.session = id;
            if (!logs::visitLines(path,[&](const S &s) {
                check();
                if (!claudeRelevant(s,id)) return;
                result.read(parse(s),e.who,wanted);
            })) return;
            // A file that merely names a model must not displace a newer one.
            if (result.match || (!best.match && (!result.name.empty() || !result.context.model.empty()) &&
                                 result.context.at >= best.context.at)) {
                best = move(result);
                if (best.match) newest = time;
            }
        };
        if (!e.transcript.empty() && sessions.contains(e.conversation))
            inspect(e.transcript,e.conversation);
        if (!best.match && !sessions.empty()) {
            auto find = [&](fs::path path) {
                check();
                if (path == e.transcript || (path.parent_path().parent_path() != claudeRoot / L"projects")) return;
                W name = path.filename().wstring();
                if (name.ends_with(L".zst")) name.resize(name.size()-4);
                for (auto &id : sessions) if (!id.empty() && (name == wide(id)+L".jsonl")) inspect(path,id);
            };
            logs::walk(claudeRoot/L"projects",find);
        }
        logs::claudeContext::resolve(best.context);
    }
    if (!e.who) {
        // The last matching rename wins. Avoid allocating JSON objects for
        // unrelated threads, but allow escaped UUIDs through to the parser.
        logs::visitLines(codexRoot/L"session_index.jsonl",[&](const S &line) {
            check();
            if(line.find(e.conversation)==S::npos && line.find("\\u")==S::npos) return;
            auto row = parse(line);
            if (str(row,"id")==e.conversation && !str(row,"thread_name").empty())
                best.name = wide(str(row,"thread_name"));
        });
    }
    return best;
}

// Decode only explicit local image references. No shell, web requests or UNC paths.
struct Photo {
    W path;
    Sprite image;
    float y{},w{},h{};
};
vector<Photo> photos;
W localPath(W path) {
    if(path.size()>2 && path.front()==L'<' && path.back()==L'>') path=path.substr(1,path.size()-2);
    if(path.starts_with(L"file:///")) path.erase(0,8);
    if(path.size()>3 && path[0]==L'/' && path[2]==L':') path.erase(0,1);
    replace(path.begin(),path.end(),L'/',L'\\');
    for(size_t i=0;(i=path.find(L"%20",i))!=W::npos;) path.replace(i,3,L" ");
    if(path.size()<4 || path.size()>512 || !((path[0]>=L'A' && path[0]<=L'Z') || (path[0]>=L'a' && path[0]<=L'z')) || path[1]!=L':' || path[2]!=L'\\' ||
       path.find(L':',2)!=W::npos || path.find(L"..")!=W::npos || path.find(L'\0')!=W::npos) return {};
    if(path.size()>=3 && path.find_first_of(L"#",3)!=W::npos) {
        auto hash=path.rfind(L"#L");
        if(hash!=W::npos && hash+2<path.size() && path.find_first_not_of(L"0123456789",hash+2)==W::npos) path.resize(hash);
    }
    if(path.find_first_of(L"<>|\"?*\n\t\r")!=W::npos) return {};
    return path;
}
W imagePath(W path) {
    path=localPath(path);
    auto dot=path.rfind(L'.');
    if(dot==W::npos) return {};
    auto ext=lower(path.substr(dot));
    if(ext!=L".png" && ext!=L".jpg" && ext!=L".jpeg" && ext!=L".webp") return {};
    return path;
}
size_t linkEnd(const W &s,size_t start) {
    int depth=1;
    for(auto i=start;i<s.size() && i-start<2048;++i) {
        if(s[i]==L'(') ++depth;
        if(s[i]==L')' && !--depth) return i;
        if(s[i]==L'\n') break;
    }
    return W::npos;
}
// Local links reveal a file in Explorer. They never execute a reply's target.
bool localFile(const W &path) {
    if(path.empty() || GetDriveTypeW(path.substr(0,3).c_str())!=DRIVE_FIXED) return false;
    for(size_t j=3;;) {
        j=path.find(L'\\',j);
        DWORD a=GetFileAttributesW(path.substr(0,j).c_str());
        if(a==INVALID_FILE_ATTRIBUTES || (a&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_OFFLINE|FILE_ATTRIBUTE_DEVICE))) return false;
        if(j==W::npos) return !(a&FILE_ATTRIBUTE_DIRECTORY);
        ++j;
    }
}
struct Link {
    UINT32 start,length;
    W target;
    bool web;
    bool open()const {
        if(web) return INT_PTR(ShellExecuteW(nullptr,L"open",target.c_str(),nullptr,nullptr,SW_SHOWNORMAL))>32;
        if(!localFile(target)) return false;
        PIDLIST_ABSOLUTE item=nullptr;
        if(FAILED(SHParseDisplayName(target.c_str(),nullptr,&item,0,nullptr))) return false;
        auto hr=SHOpenFolderAndSelectItems(item,0,nullptr,0);
        CoTaskMemFree(item);
        return SUCCEEDED(hr);
    }
};
bool webAddress(const W &url) {
    if(url.size()>2048 || url.find_first_of(L" \r\n\t\\\"")!=W::npos || url.find(L'\0')!=W::npos) return false;
    if(!url.starts_with(L"https://") && !url.starts_with(L"http://")) return false;
    URL_COMPONENTS c{sizeof(c)};
    c.dwHostNameLength=c.dwUserNameLength=c.dwPasswordLength=DWORD(-1);
    return WinHttpCrackUrl(url.c_str(),0,0,&c) && c.dwHostNameLength && !c.dwUserNameLength && !c.dwPasswordLength;
}
struct CodeBlock {
    UINT32 start,end;
    W language,source;
    float y{},height{};
};
struct Cell {
    W value;
    ComPtr<IDWriteTextLayout> layout;
};
struct GridRow {
    UINT32 start,end;
    vector<Cell> cells;
    bool header;
    float y{},height{};
    W plain;
};
vector<W> splitCells(const W &line) {
    vector<W> result;
    auto i=line.find_first_not_of(L" \t");
    if(i==W::npos || line.find(L'|')==W::npos) return {};
    if(line[i]==L'|') ++i;
    W text;
    bool literal=false;
    auto finish=[&] {
        auto pos=text.find_first_not_of(L" \t");
        result.push_back(pos==W::npos?W{}:text.substr(pos,text.find_last_not_of(L" \t")-pos+1));
        text.clear();
    };
    for(;i<line.size();++i) {
        if(line[i]==L'\\' && i+1<line.size() && line[i+1]==L'|') {text+=L'|';++i;continue;}
        if(line[i]==L'`') literal=!literal;
        if(!literal && line[i]==L'|') finish();
        else text+=line[i];
    }
    if(text.find_first_not_of(L" \t")!=W::npos) finish();
    return result;
}
bool ruleRow(const vector<W> &cells) {
    if(cells.empty()) return false;
    for(auto &s:cells) {
        if(s.empty()) return false;
        auto start=s.front()==L':'?1u:0u;
        auto end=s.size()-(s.back()==L':');
        if(end<start+3 || s.substr(start,end-start).find_first_not_of(L'-')!=W::npos) return false;
    }
    return true;
}
void tint(IDWriteTextLayout *target,UINT32 first,UINT32 count,Color color) {
    ComPtr<ID2D1SolidColorBrush> b;
    verify(rt->CreateSolidColorBrush(ColorF(color),&b));
    target->SetDrawingEffect(b.Get(),{first,count});
}
void highlight(const W &text,UINT32 start,UINT32 end) {
    static const set<W> keywords={L"int",L"auto",L"function",L"const",L"let",L"var",L"void",L"return",L"public",L"static",
        L"def",L"if",L"else",L"for",L"while",L"new",L"true",L"false",L"null",L"import",L"from",L"async",L"await",
        L"export",L"class",L"string",L"bool",L"using",L"try",L"catch",L"in",L"print",L"SELECT",L"FROM",L"WHERE"};
    map<Color,ComPtr<ID2D1SolidColorBrush>> palette;
    for(UINT32 i=start;i<end;) {
        UINT32 a=i;
        wchar_t c=text[i++];
        Color color=0;
        if(c==L'#' || (c==L'/' && i<end && text[i]==L'/')) {
            while(i<end && text[i]!=L'\n') ++i;
            color=0xa5bdce;
        }else if(c==L'"' || c==L'\'' || c==L'`') {
            while(i<end && text[i]!=L'\n') {
                wchar_t value=text[i++];
                if(value==c) break;
                if(value==L'\\' && i<end) ++i;
            }
            color=0xffcc98;
        }else if(iswalnum(c)||c==L'_') {
            while(i<end && (iswalnum(text[i]) || text[i]==L'_')) ++i;
            if(iswdigit(c)) color=0xcdb9ff;
            else if(keywords.contains(text.substr(a,i-a))) color=0x78f5df;
        }
        if(color) {
            auto &b=palette[color];
            if(!b) verify(rt->CreateSolidColorBrush(ColorF(color),&b));
            layout->SetDrawingEffect(b.Get(),{a,i-a});
        }
    }
}

vector<Photo> pictures(const W &body,unsigned job) {
    vector<Photo> out;
    if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return out;
    ComPtr<IWICImagingFactory> factory;
    size_t budget=12*1024*1024;
    if(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)))) {
        for(size_t i=0;out.size()<8 && ticket==job && (i=body.find(L"](",i))!=W::npos;) {
            i+=2;
            auto end=linkEnd(body,i);
            if(end==W::npos) continue;
            try {
                auto path=imagePath(body.substr(i,end-i));
                i=end+1;
                if(!localFile(path) || fs::file_size(path)>16*1024*1024) continue;
                ComPtr<IWICBitmapDecoder> decoder;
                verify(factory->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&decoder));
                ComPtr<IWICBitmapFrameDecode> frame;
                verify(decoder->GetFrame(0,&frame));
                UINT w,h;
                verify(frame->GetSize(&w,&h));
                if(!w || !h || w>16384 || h>16384 || uint64_t(w)*h>48000000) continue;
                float k=min(1.f,1600.f/max(w,h));
                Photo pic{path};
                Sprite &b=pic.image;
                b.w=max(1,int(w*k));b.h=max(1,int(h*k));
                if(size_t(b.w*b.h)>budget) continue;
                ComPtr<IWICBitmapScaler> scaler;
                verify(factory->CreateBitmapScaler(&scaler));
                verify(scaler->Initialize(frame.Get(),b.w,b.h,WICBitmapInterpolationModeLinear));
                ComPtr<IWICFormatConverter> cv;
                verify(factory->CreateFormatConverter(&cv));
                verify(cv->Initialize(scaler.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom));
                b.pixels.resize(b.w*b.h);
                verify(cv->CopyPixels(nullptr,b.w*4,b.w*b.h*4,(BYTE*)b.pixels.data()));
                budget-=b.pixels.size();
                out.push_back(move(pic));
            } catch(...) {}
        }
    }
    factory.Reset();
    CoUninitialize();
    return out;
}
struct Style {UINT32 first,count; wchar_t kind;};
struct Document {
    W text;
    vector<Style> spans;
    vector<pair<UINT32,size_t>> images;
    void append(wstring_view value,wchar_t kind=0) {
        if(kind && !value.empty()) spans.push_back({UINT32(text.size()),UINT32(value.size()),kind});
        text+=value;
    }
    vector<Link> links;
    vector<CodeBlock> blocks;
    vector<GridRow> grids;
    W selection(UINT32 first,UINT32 last)const {
        W out;
        for(auto &r:grids) {
            if(r.end<=first || r.start>=last) continue;
            if(first<r.start) out.append(text,first,r.start-first);
            out+=r.plain+L"\r\n";
            first=min(last,r.end);
        }
        return out+text.substr(first,last-first);
    }
    void gridRow(const vector<W> &values,bool header) {
        GridRow r{};
        r.start=UINT32(text.size());r.header=header;
        ComPtr<IDWriteTextFormat> format;
        verify(fonts->CreateTextFormat(L"Segoe UI",nullptr,header?DWRITE_FONT_WEIGHT_BOLD:DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,14,L"zh-TW",&format));
        format->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
        for(auto value:values) {
            if(!r.cells.empty()) r.plain+=L"\t";
            r.plain+=value;
            if(value.size()>=4 && value.starts_with(L"**") && value.ends_with(L"**")) value=value.substr(2,value.size()-4);
            if(value.size()>=2 && value.front()==L'`' && value.back()==L'`') value=value.substr(1,value.size()-2);
            Cell cell{value};
            verify(fonts->CreateTextLayout(value.data(),UINT32(value.size()),format.Get(),bodyWidth()/values.size()-18,1000000,&cell.layout));
            DWRITE_TEXT_METRICS metrics{};
            cell.layout->GetMetrics(&metrics);
            r.height=max(r.height,metrics.height+8);
            r.cells.push_back(move(cell));
        }
        r.height=26*ceil(max(26.f,r.height)/26);
        text.append(size_t(r.height/26),L'\n');
        r.end=UINT32(text.size());
        grids.push_back(move(r));
    }
    static W nextLine(const W &body,size_t &start) {
        auto end=body.find(L'\n',start);
        W row=body.substr(start,end-start);
        start=end==W::npos?body.size():end+1;
        if(!row.empty() && row.back()==L'\r') row.pop_back();
        return row;
    }
    void markdown(const W &body) {
        for(size_t start=0;start<body.size();) {
            W row=nextLine(body,start);
            if(row.starts_with(L"```") || row.starts_with(L"~~~")) {
                auto fence=row.substr(0,row.find_first_not_of(row.front()));
                W lang=row.substr(fence.size(),30);
                CodeBlock block{UINT32(text.size()),0,lang.empty()?tr(L"Code",L"程式碼"):lang};
                text+=L'\n';
                auto begin=start,finish=start;
                while(start<body.size()) {
                    auto line=nextLine(body,start);
                    if(line.starts_with(fence) && line.find_first_not_of(L" \t",fence.size())==W::npos) break;
                    append(line,L'c');text+=L'\n';finish=start;
                }
                block.source=body.substr(begin,finish-begin);
                block.end=UINT32(text.size());
                blocks.push_back(move(block));
                text+=L'\n';
                continue;
            }
            if(row.find(L'|')!=W::npos && start<body.size()) {
                auto cols=splitCells(row);
                auto at=start;
                auto rule=splitCells(nextLine(body,at));
                if(cols.size()<=10 && cols.size()==rule.size() && ruleRow(rule)) {
                    gridRow(cols,true);start=at;
                    while(start<body.size()) {
                        at=start;
                        auto cells=splitCells(nextLine(body,at));
                        if(cells.size()!=cols.size()) break;
                        gridRow(cells,false);start=at;
                    }
                    text+=L'\n';
                    continue;
                }
            }
            auto first=UINT32(text.size());
            auto n=row.find_first_not_of(L'#');
            bool heading=n>=1 && n<=6 && row[n]==L' ';
            if(heading) row.erase(0,n+1);
            if(row.starts_with(L"- ") || row.starts_with(L"* ")) row.replace(0,2,L"•  ");
            if(row.starts_with(L"> ")) row.replace(0,2,L"│  ");
            for(size_t i=0;i<row.size();) {
                bool image=row.compare(i,2,L"![")==0;
                if(row[i]==L'[' || image) {
                    auto mid=row.find(L"](",i);
                    auto last=mid==W::npos?W::npos:linkEnd(row,mid+2);
                    if(last!=W::npos) {
                        auto target=row.substr(mid+2,last-mid-2);
                        auto caption=row.substr(i+1+image,mid-i-1-image);
                        auto path=imagePath(target);
                        if((testing||demo) && (target==L"demo-codex" || target==L"demo-claude")) path=target;
                        auto it=find_if(photos.begin(),photos.end(),[&](auto &p){return p.h==0 && p.path==path;});
                        if(it!=photos.end() && !path.empty()) {
                            auto &p=*it;
                            float k=min({bodyWidth()/p.image.w,max(160.f,viewHeight()*.68f)/p.image.h,1.f});
                            p.w=p.image.w*k;p.h=p.image.h*k;
                            if(!text.empty() && text.back()!=L'\n') text+=L'\n';
                            images.emplace_back(UINT32(text.size()),size_t(it-photos.begin()));
                            text.append(size_t(ceil((p.h+12)/26)),L'\n');
                            append(caption,L'i');
                        } else {
                            bool web=webAddress(target);
                            auto file=localPath(target);
                            if(!file.empty() || web) {
                                auto a=UINT32(text.size());
                                append(web?L"↗  ":L"▱  ");
                                append(caption.empty()?target:caption,L'b');
                                if(!caption.empty() && caption!=target) append(L"  "+target);
                                links.push_back({a,UINT32(text.size()-a),web?target:file,web});
                            } else {
                                append(caption,L'b');
                                if(caption!=target) append(L"  "+target,L'i');
                            }
                        }
                        i=last+1;continue;
                    }
                }
                if(row[i]==L'`' || row[i]==L'*') {
                    size_t len=row.compare(i,2,L"**")==0?2:1;
                    auto last=row.find(row.substr(i,len),i+len);
                    if(last!=W::npos && last>i+len) {
                        append(row.substr(i+len,last-i-len),row[i]==L'`'?L'c':len==2?L'b':L'i');
                        i=last+len;continue;
                    }
                }
                text+=row[i++];
            }
            if(heading) spans.push_back({first,UINT32(text.size()-first),L'h'});
            text+=L'\n';
        }
    }
} document;
constexpr float contentY=149;
constexpr int copyBase=100,linkBase=1000000,photoBase=2000000;
struct Viewer {
    int index=-1;
    float zoom=1,x{},y{},dx{},dy{};
    bool pan{};
    bool active() const {return index>=0 && index<int(document.images.size());}
    Sprite &bitmap() {return photos[document.images[index].second].image;}
    void show(int i) {
        if(i<0 || i>=int(document.images.size())) return;
        *this={};index=i;
    }
    float fit(){return min(imageW()/bitmap().w,imageH()/bitmap().h);}
    void bound() {
        float a=max(0.f,(bitmap().w*fit()*zoom-imageW())/2),b=max(0.f,(bitmap().h*fit()*zoom-imageH())/2);
        x=clamp(x,-a,a);y=clamp(y,-b,b);
    }
    void magnify(float ratio,float px=width/2,float py=midY()) {
        auto old=zoom;
        zoom=clamp(zoom*ratio,1.f,8.f);
        x=(x+width/2-px)*zoom/old+px-width/2;
        y=(y+midY()-py)*zoom/old+py-midY();
        bound();
    }
    int hit(float px,float py)const {
        if(py>=10 && py<=48 && px>=width-73 && px<=width-23) return 11;
        if(py>=height-57 && py<=height-13) {
            px-=width/2-373;
            if(px>=201 && px<=243 && index>0) return 12;
            if(px>=503 && px<=545 && index+1<int(document.images.size())) return 13;
            if(px>=265 && px<=307) return 14;
            if(px>=439 && px<=481) return 15;
            if(px>=313 && px<=433) return 16;
        }
        if(px>=28 && px<=width-28 && py>=57 && py<=height-67) return 17;
        return 0;
    }
    void draw(Color color) {
        label(tr(L"Image preview",L"圖片預覽")+L"    "+to_wstring(index+1)+L" / "+to_wstring(document.images.size()),30,10,width-154,38,ink,15,true);
        auto keycap=[&](int id,float px,float py,float w,W s,bool enabled=true){
            rect(px,py,w,36,12,hover==id?color:ink,hover==id?.21f:.07f);
            Color c=enabled?ink:Color(0x748499);
            if(id==12 || id==13) pageChevron(px+w/2,py+18,id==13,c);
            else label(s,px,py,w,36,c,id==16?14.f:21.f,true,1);
        };
        keycap(11,width-73,11,50,L"×");
        rect(22,51,width-44,height-112,12,0x030d1b,.64f);
        auto &b=bitmap();
        float w=b.w*fit()*zoom,h=b.h*fit()*zoom;
        {
            Clip clip(box(28,57,imageW(),imageH()));
            if(b.bitmap) b.paint(box(width/2+x-w/2,midY()+y-h/2,w,h),box(0,0,float(b.w),float(b.h)));
        }
        keycap(12,width/2-172,height-53,42,L"",index>0);
        keycap(14,width/2-108,height-53,42,L"−",zoom>1);
        keycap(16,width/2-60,height-53,120,to_wstring(int(round(zoom*100)))+L"%");
        keycap(15,width/2+66,height-53,42,L"+",zoom<8);
        keycap(13,width/2+130,height-53,42,L"",index+1<int(document.images.size()));
    }
} viewer;
int pressed{};
float textY(UINT32 pos) {
    float x=0,y=0;DWRITE_HIT_TEST_METRICS r{};
    layout->HitTestTextPosition(pos,FALSE,&x,&y,&r);
    return y;
}
#include "result_search.hpp"
void drawBlocks(Color color) {
    for(auto &r:document.grids) {
        float y=contentY-offset+r.y;
        if(y+r.height<contentY || y>=contentY+viewHeight()) continue;
        rect(32,y,bodyWidth(),r.height,0,r.header?color:0x071729,r.header?.16f:.42f);
        float cw=bodyWidth()/r.cells.size(),x=32;
        for(auto &c:r.cells) {
            DWRITE_TEXT_METRICS m{};c.layout->GetMetrics(&m);
            if(x>32) line(x,y,x,y+r.height,muted,1,.24f);
            rt->DrawTextLayout(Point2F(x+9,y+(r.height-m.height)/2),c.layout.Get(),brush(r.header?color:ink));
            x+=cw;
        }
        line(32,y+r.height,width-52,y+r.height,muted,1,.22f);
    }
    int i=copyBase;
    for(auto &b:document.blocks) {
        int id=i++;
        float y=contentY-offset+b.y;
        if(y+b.height<contentY || y>contentY+viewHeight()) continue;
        rect(29,y,width-75,b.height+5,9,0x031022,.65f);
        label(b.language,42,y,width-222,26,muted,12,true);
        rect(width-172,y+1,118,24,8,color,hover==id?.25f:.1f);
        label(copied==id?tr(L"Copied",L"已複製"):tr(L"Copy code",L"複製程式碼"),width-172,y,118,26,color,12,true,1);
    }
}
int contentHit(float x,float y) {
    float py=y-contentY+offset;
    for(int i=0;i<int(document.images.size());++i) {
        auto &p=photos[document.images[i].second];
        if(x>=32 && x<32+p.w && py>=p.y && py<p.y+p.h) return photoBase+i;
    }
    if(x>=width-172 && x<=width-54)
        for(int i=0;i<int(document.blocks.size());++i) {
            auto &block=document.blocks[i];
            if(py>=block.y && py<block.y+26) return copyBase+i;
        }
    if(!document.links.empty()) {
        BOOL trailing{},inside{};DWRITE_HIT_TEST_METRICS m{};
        layout->HitTestPoint(x-32,py,&trailing,&inside,&m);
        if(inside) for(int i=0;i<int(document.links.size());++i) {
            auto &link=document.links[i];
            if(m.textPosition>=link.start && m.textPosition<link.start+link.length) return linkBase+i;
        }
    }
    return 6;
}
void prepare() {
    search::updates.clear();
    search::state.matches.clear();
    viewer={};pressed=hover=0;copied=0;
    offset=limit=0;
    anchor=caret=0;
    selecting=dragging=false;
    layout.Reset();
    document={};
    for(auto &p:photos) p.h=0;
    if(expanded && !reply.prompt.empty()) {
        document.append(reply.prompt);
        document.append(L"\n\n");
        document.append(streaming()?tr(L"Progress",L"作業過程"):tr(L"Reply",L"回覆內容"),L'b');
        document.append(L"\n");
    }
    pulseY=-1;
    UINT32 pulsePos=UINT32_MAX;
    if((streaming() || showTrail || search::state.open) && !reply.trail.rows.empty()) {
        if(reply.trail.clipped) document.append(tr(L"Earlier updates omitted\n",L"已省略較早的進度訊息\n"),L'd');
        for(const auto &entry:reply.trail.rows) {
            bool latest=streaming() && &entry==&reply.trail.rows.back();
            if(latest) pulsePos=UINT32(document.text.size());
            document.append((latest?W(L"      "):W(L"✓   "))+date(entry.at,L"%H:%M:%S")+L"\n",latest?L'n':L't');
            if(search::state.open) search::updates.push_back({UINT32(document.text.size()),UINT32(entry.text.size())});
            document.append(entry.text,latest?0:L'd');
            document.append(latest?L"\n":L"\n\n");
        }
        if(!streaming()) document.append(livePage() && waiting?tr(L"Request\n",L"詢問內容\n"):tr(L"Task result\n",L"任務成果\n"),L'b');
    }
    search::bodyStart=UINT32(document.text.size());
    document.markdown(reply.body);
    if(document.text.empty()) return;
    ComPtr<IDWriteTextFormat> format;
    verify(fonts->CreateTextFormat(L"Segoe UI",nullptr,DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,
                                    DWRITE_FONT_STRETCH_NORMAL,16,L"zh-TW",&format));
    format->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM,26,20);
    verify(fonts->CreateTextLayout(document.text.data(),UINT32(document.text.size()),format.Get(),bodyWidth(),10000000,&layout));
    for(auto [a,b,c]:document.spans) {
        DWRITE_TEXT_RANGE range{a,b};
        if(c==L'd') tint(layout.Get(),a,b,muted);
        if(c==L'n'||c==L't') {
            layout->SetFontSize(13,range);
            layout->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD,range);
            tint(layout.Get(),a,b,c==L'n'?tokenbar::accent(who):Color(0x99b4c9));
        }
        if(c==L'c') layout->SetFontFamilyName(L"Consolas",range);
        if(c==L'i') layout->SetFontStyle(DWRITE_FONT_STYLE_ITALIC,range);
        if(c==L'b'||c==L'h') layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD,range);
        if(c==L'h') layout->SetFontSize(19,range);
    }
    if(pulsePos!=UINT32_MAX) pulseY=textY(pulsePos)+14;
    for(auto &r:document.grids) r.y=textY(r.start);
    for(auto &b:document.blocks) {
        b.y=textY(b.start);
        b.height=textY(b.end)-b.y;
        highlight(document.text,b.start+1,b.end);
    }
    for(auto &l:document.links) {
        layout->SetUnderline(TRUE,{l.start,l.length});
        tint(layout.Get(),l.start,l.length,0x9fe9ff);
    }
    for(auto [pos,index]:document.images) {
        float x,y;DWRITE_HIT_TEST_METRICS r{};
        if(SUCCEEDED(layout->HitTestTextPosition(pos,FALSE,&x,&y,&r))) photos[index].y=y+4;
    }
    DWRITE_TEXT_METRICS metrics{};
    layout->GetMetrics(&metrics);
    limit=max(0.f,metrics.height-viewHeight());
    thumb=max(35.f,viewHeight()*viewHeight()/(viewHeight()+limit));
    if(search::state.open) search::indexText();
}
float top(){return contentY+(limit?offset/limit*(viewHeight()-thumb):0);}

struct Page { S id,session; W prompt,stats; shared_ptr<PromptRef> deferred; LL time{}; LL tokens=-1; W signature; bool standalone{}; };
vector<Page> pages;
Event source{};
W stats(LL duration,LL tokens,bool partial=false) {
    W text=taskElapsed(duration);
    if(tokens>=0) text+=W(L"   ·   ")+(partial?L"≥ ":L"")+num(tokens)+L" tokens";
    return text;
}
void buildPages(const Event &e,const set<S> &ids) {
    pages.clear(); indexNow=0;
    set<S> seen;
    for(auto &t:rows[e.who]) {
        if(t.failed||!t.end||!t.parent.empty()||t.id.empty()) continue;
        // A turn copied into a branch is shown as part of the conversation being
        // viewed, and is read from that conversation's own transcript.
        const S *session=ids.contains(t.session)?&t.session:nullptr;
        for(auto &copy:t.copies) if(!session && ids.contains(copy)) session=&copy;
        if(!session) continue;
        S id=e.who?"cl:"+*session+":"+t.id:(t.id.starts_with("cx:")?t.id:"cx:"+t.id);
        if(!seen.insert(id).second) continue;
        LL duration=t.durationMs();
        // Missing timestamps and whole-second ties must not erase a measured turn.
        const bool same=id==e.id && *session==e.conversation;
        if(same && duration<=0 && e.duration>=0) duration=e.duration;
        auto tokens=t.measured();
        if(same && tokens<0) tokens=e.tokens;
        pages.push_back({id,*session,t.prompt,stats(duration,tokens,t.lowerBound()),t.deferred,t.began?t.began:t.end,t.lowerBound()?-1:tokens,t.prompt});
    }
}
constexpr int pinButton=18, trailButton=19;
#include "result_actions.hpp"
namespace search { void fitEditor(); void show(); }
namespace flow { bool scanning(); }
#include "work_navigator.hpp"
#include "work_ai_api.hpp"
#include "work_ai.hpp"
#include "review_preferences.hpp"
#include "review_flow.hpp"
#include "work_ai_dialog.hpp"
#include "review_view.hpp"
void resumeSource();
#include "health_actions.hpp"
bool trailVisible(){return !reply.trail.rows.empty();}
float trailX(){return width-198;}
void windowTools(Color color) {
    bool active=pref.resultPinned;
    float x=pinX();
    rect(x,12,38,34,12,hover==pinButton || active?color:ink,hover==pinButton?.28f:active?.16f:.075f);
    Color c=active?color:ink;
    {
        Transform transform(Mat::Rotation(active?0.f:35.f,Point2F(x+19,29)));
        auto segment=[&](float a,float b,float d,float e){line(x+19+a,29+b,x+19+d,29+e,c,1.65f);};
        segment(-5,-8,5,-8);segment(-3,-8,-3,-2);segment(3,-8,3,-2);
        segment(-3,-2,-6,2);segment(3,-2,6,2);segment(-6,2,6,2);segment(0,2,0,9);
        // Fill the neck and both flared shoulders as one path inside the outline.
        if(active)poly({{x+16,21},{x+22,21},{x+22,27},{x+25,31},{x+13,31},{x+16,27}},c);
    }
    if(hover==pinButton) {
        rect(x-47,49,122,27,9,0x071629,.98f);
        label(active?tr(L"Unpin window",L"取消視窗置頂"):tr(L"Keep on top",L"將視窗置頂"),x-47,49,122,27,ink,12,true,1);
    }
    for(float d:{14.f,20.f}) line(width-d,height-9,width-9,height-d,ink,1.4f,.58f);
}
void draw(float scale) {
    auto color=tokenbar::accent(who);
    surface.begin(int(ceil(width*scale)),int(ceil(height*scale)),scale);
    tokenbar::glass(width,height,27,false,true);
    if(viewer.active()) {viewer.draw(color);windowTools(color);surface.finish();return;}
    flow::heading(color);
    auto closeButton=[&]{
        constexpr float w=38,h=34,y=12,arm=4.5f;
        float x=width-64,cx=x+w/2,cy=y+h/2;
        Color c=hover==1?color:ink;
        rect(x,y,w,h,12,c,hover==1?.21f:.075f);
        line(cx-arm,cy-arm,cx+arm,cy+arm,c,2.f);
        line(cx-arm,cy+arm,cx+arm,cy-arm,c,2.f);
    };
    auto chip=[&](int id,float x,float y,float w,W s,bool enabled=true) {
        rect(x,y,w,34,12,hover==id?color:ink,hover==id?.21f:enabled?.075f:.025f);
        Color c=!enabled?Color(0x8697a6):hover==id?color:ink;
        if(id==8 || id==9) pageChevron(x+w/2,y+17,id==9,c);
        else label(copied==id?tr(L"Copied",L"已複製"):s,x,y,w,34,c,13.f,true,1);
    };
    if(flow::sheet.tab){
        closeButton();
        flow::drawSheet(color);windowTools(color);surface.finish();return;
    }
    if(healthUI::open()){
        closeButton();
        line(28,96,width-28,96,ink,1,.15f);
        healthUI::draw(color);windowTools(color);surface.finish();return;
    }
    if(!pages.empty()){
        if(hover==navigator::toggle || navigator::state.open) rect(counterX(),12,counterW(),34,10,color,.16f);
        chip(8,pageX(),12,arrowW(),L"",!navigator::state.open && indexNow+1<int(pages.size()));
        auto countText=to_wstring(pages.size()-indexNow)+(compactHeader()?L"/":L" / ")+to_wstring(pages.size())+L" ▾";
        label(countText,counterX(),12,counterW(),34,color,compactHeader()?(pages.size()>999?10.f:12.f):pages.size()>999?11.f:13.f,true,1);
        chip(9,nextX(),12,arrowW(),L"",!navigator::state.open && indexNow>0);
    }
    closeButton();
    line(28,96,width-28,96,ink,1,.15f);
    navigator::header(color);
    if(navigator::state.open){flow::draw(color);windowTools(color);surface.finish();return;}
    if(search::state.open) search::bar(color);
    else if(!reply.prompt.empty()){
        if(hover==4) rect(24,100,width-50-(trailVisible()?180:0),36,10,color,.08f);
        label(expanded?L"⌄":L"›",31,100,19,36,color,19,true);
        label(tr(L"Prompt",L"提示詞"),56,100,90,36,color,13,true);
        if(!trailVisible() || width>=510) label(expanded?tr(L"Collapse",L"收合"):tr(L"Show original",L"展開原文"),150,100,width-193-(trailVisible()?180:0),36,muted,13);
    }else label(loading?tr(L"Reading task…",L"正在讀取任務…"):livePage() && waiting?tr(L"Request",L"詢問內容"):tr(L"Reply",L"回覆內容"),32,100,width-65,36,muted,13,true);
    if(!search::state.open && trailVisible()){
        bool jump=streaming() && !following;
        rect(trailX(),102,170,32,12,color,hover==trailButton?.24f:jump?.18f:.09f);
        W caption=jump?(unread?tr(L"↓  New messages",L"↓  新訊息"):tr(L"↓  Latest",L"↓  回到最新")):
            (streaming()?W(L""):showTrail?W(L"⌄  "):W(L"›  "))+tr(L"Progress",L"作業過程")+L"   "+to_wstring(reply.trail.rows.size());
        label(caption,trailX(),102,170,32,color,13,true,1);
    }
    if(layout) {
        rt->PushAxisAlignedClip(box(28,contentY,width-70,viewHeight()),D2D1_ANTIALIAS_MODE_ALIASED);
        drawBlocks(color);
        search::highlights();
        if(anchor!=caret) {
            UINT32 count=0;
            auto first=min(anchor,caret),len=max(anchor,caret)-first;
            layout->HitTestTextRange(first,len,32,contentY-offset,nullptr,0,&count);
            vector<DWRITE_HIT_TEST_METRICS> spans(count);
            if(count && SUCCEEDED(layout->HitTestTextRange(first,len,32,contentY-offset,spans.data(),count,&count)))
                for(auto &r:spans) rect(r.left,r.top,r.width,r.height,2,color,.28f);
        }
        if(pulseY>=0) {
            float py=contentY+pulseY-offset;
            rect(32,py-8,16,16,8,color,.16f+.11f*sinf(ms()%2000*.00314159f));
            rect(36,py-4,8,8,4,color,1.f);
        }
        rt->DrawTextLayout(Point2F(32,contentY-offset),layout.Get(),brush(ink));
        for(auto &p:photos) if(p.h && p.image.bitmap && p.y+p.h>=offset && p.y<offset+viewHeight())
            p.image.paint(box(32,contentY+p.y-offset,p.w,p.h),box(0,0,float(p.image.w),float(p.image.h)));
        rt->PopAxisAlignedClip();
        if(limit) {
            rect(width-33,contentY,4,viewHeight(),2,ink,.09f);
            rect(width-34,top(),6,thumb,3,color,.72f);
        }
    }else label(loading?L"…":livePage()?tr(L"Working…",L"正在處理…"):tr(L"Reply unavailable. Check the original conversation.",L"找不到回覆，請查看原始對話。"),32,contentY+(viewHeight()-100)/2,width-71,100,muted,16,false,1);
    bool narrow=compactFooter();
    float divider=height-(narrow?101:76);
    line(28,divider,width-28,divider,ink,1,.15f);
    auto hint=hover==navigator::toggle?tr(L"Work navigator   Ctrl+J",L"工作導覽   Ctrl+J"):actions::hint();
    float space=narrow?width-60:actions::exportX()-38;
    label(hint.empty()?subtitle:hint,30,divider+(narrow?6:10),narrow && hint.empty()?space-160:space,23,
          hint.empty()?ink:copied<0 && copied!=actions::saved?Color(0xffbc92):color,13,true);
    const auto &model=live && !livePage()?reply.context.model:context.model;
    if(!narrow) label(model,30,height-43,space,21,muted,12);
    else if(hint.empty()) label(model,width-185,divider+6,155,23,muted,12,false,2);
    actions::buttons(color);
    if(!reply.body.empty() || actions::selected()) chip(3,copyX(),height-60,copyW(),
        actions::selected()?tr(L"Copy selection",L"複製選取範圍"):tr(L"Copy reply",L"複製回覆"));
    if(external){
        rect(continueX(),height-63,continueW(),40,16,color,hover==2?1.f:.88f);
        label(waiting?tr(L"Reply in app",L"前往回覆"):tr(L"Continue chat",L"繼續對話"),continueX(),height-63,continueW(),40,well,14,true,1);
    }
    search::icon(color);
    windowTools(color);
    surface.finish();
}

void paint() {
    // Surface::present shows hidden windows, including on background refresh.
    if (!window || (hiddenForSettings && !closing)) return;
    float t = animation ? clamp((ms()-animation)/(closing?190.f:285.f),0.f,1.f) : 1;
    if (t >= 1 && closing) { DestroyWindow(window); return; }
    float k = closing ? 1-t*t : 1-powf(1-t,3);
    float scale = dpi*(.16f+.84f*k);
    draw(scale);
    surface.present(window, int(origin.x+(center.x-origin.x)*k)-surface.w/2,
                            int(origin.y+(center.y-origin.y)*k)-surface.h/2);
    if (t>=1 && animation) {
        animation=0;
        KillTimer(window,1);
    }
}
void returnFromSettings(){
    if(!hiddenForSettings)return;
    hiddenForSettings=false;
    if(!window || closing)return;
    hover=0;paint();
    SetForegroundWindow(window);SetFocus(window);
}
namespace search {
void fitEditor() {
    if(navigator::state.open || healthUI::open() || flow::sheet.tab) return;
    auto &s=state;
    if(!s.edit) return;
    int size=int(lround(15*dpi));
    if(size!=s.fontSize) {
        HFONT font=CreateFontW(-size,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        if(font) {
            SendMessageW(s.edit,WM_SETFONT,WPARAM(font),FALSE);
            if(s.font) DeleteObject(s.font);
            s.font=font;s.fontSize=size;
        }
    }
    SetWindowPos(s.edit,HWND_TOP,lround(41*dpi),lround(108*dpi),lround((countX()-45)*dpi),
                 lround(21*dpi),SWP_NOACTIVATE|SWP_SHOWWINDOW);
    InvalidateRect(s.edit,nullptr,TRUE);
}
void clear() {
    auto edit=state.edit;
    auto font=state.font;
    state={};
    updates.clear();
    if(edit && IsWindow(edit)) DestroyWindow(edit);
    if(font) DeleteObject(font);
}
void hide() {
    if(!state.open) return;
    // Keep the visible position, collapsing an automatically revealed trail
    // only when the reader is already below it.
    bool collapse=false;
    float bodyOffset=0;
    if(!showTrail && !streaming() && !reply.trail.rows.empty() && layout) {
        bodyOffset=offset-textY(bodyStart);
        collapse=bodyOffset>=0;
        showTrail=!collapse;
    }
    if(streaming() && state.wasFollowing && state.query.empty() && offset>=limit-1)
        following=true;
    clear();
    if(collapse) {prepare();offset=clamp(bodyOffset+(layout?textY(bodyStart):0),0.f,limit);}
    if(window) SetFocus(window);
    paint();
}
void step(int delta) {
    jump(delta);
    if(state.edit) SetFocus(state.edit);
    paint();
}
void changed() {
    wchar_t text[maxLength+1]{};
    GetWindowTextW(state.edit,text,maxLength+1);
    if(state.query==text) return;
    state.query=text;
    state.current=0;
    indexText();
    jump();
    paint();
}
LRESULT CALLBACK editProc(HWND w,UINT m,WPARAM a,LPARAM b,UINT_PTR,DWORD_PTR) {
    if(m==WM_IME_STARTCOMPOSITION) state.composing=true;
    if(m==WM_IME_ENDCOMPOSITION) state.composing=false;
    if(m==WM_KEYDOWN && !state.composing) {
        if(a==VK_ESCAPE) {PostMessageW(GetParent(w),WM_APP+99,WPARAM(w),0);return 0;}
        if(a==VK_RETURN || a==VK_F3) {step(GetKeyState(VK_SHIFT)<0?-1:1);return 0;}
        if(GetKeyState(VK_CONTROL)<0) {
            if(a=='S') {if(!(b&(1LL<<30))) PostMessageW(GetParent(w),WM_APP+100,WPARAM(w),0);return 0;}
            if(a=='F' || a=='A') {SendMessageW(w,EM_SETSEL,0,-1);return 0;}
            if(a=='P' || a=='J' || a==VK_F6) return SendMessageW(GetParent(w),m,a,b);
        }
    }
    if(m==WM_CHAR && !state.composing && (a==VK_RETURN || a==VK_ESCAPE || a==6 || a==1 || a==16 || a==19)) return 0;
    return DefSubclassProc(w,m,a,b);
}
void show() {
    if(!window || closing || viewer.active()) return;
    if(!state.open) {
        auto edit=CreateWindowExW(WS_EX_LAYERED,L"EDIT",L"",WS_CHILD|ES_AUTOHSCROLL,0,0,1,1,
                                  window,HMENU(751),inst,nullptr);
        if(!edit) return;
        if(!SetWindowSubclass(edit,editProc,1,0) || !SetLayeredWindowAttributes(edit,0,255,LWA_ALPHA)) {
            DestroyWindow(edit);return;
        }
        state.edit=edit;state.open=true;
        SendMessageW(edit,EM_SETLIMITTEXT,maxLength,0);
        SendMessageW(edit,EM_SETCUEBANNER,TRUE,LPARAM(tr(L"Find text",L"搜尋回覆與作業過程").c_str()));
        state.wasFollowing=following;
        following=easing=false;
        float before=offset;
        bool reveal=!showTrail && !streaming() && !reply.trail.rows.empty();
        float originalBody=layout?textY(bodyStart):0;
        prepare();
        offset=min(limit,before+(reveal && layout?textY(bodyStart)-originalBody:0));
        paint();fitEditor();
    }
    SetFocus(state.edit);
    SendMessageW(state.edit,EM_SETSEL,0,-1);
}
}
void close() {
    if (window) DestroyWindow(window);
}
void fold() {
    if (closing || !window) return;
    if(fromCard) {
        POINT current{};
        if(tokenbar::cardCenter(pins::store.canonical(key),current)) origin=current;
    }
    if(flow::book.run) flow::book.run->stop=true;
    flow::closeSheet();
    if(search::state.edit) ShowWindow(search::state.edit,SW_HIDE);
    ++ticket;
    closing=true;
    animation=ms();
    if (!SetTimer(window,1,15,nullptr)) close();
}
void selectPage(int next);
int hit(float x,float y) {
    if(x>=pinX() && x<=pinX()+38 && y>=12 && y<=46) return pinButton;
    if(viewer.active()) return viewer.hit(x,y);
    if(flow::sheet.tab)return y>=12 && y<=46 && x>=width-64 && x<=width-26?1:flow::sheetHit(x,y);
    if(flow::hit(x,y)==flow::health && !flow::book.run)return flow::health;
    if(healthUI::open())return y>=12 && y<=46 && x>=width-64 && x<=width-26?1:healthUI::hit(x,y);
    if(int action=flow::hit(x,y);action && action!=flow::health)return action;
    if(int action=navigator::hit(x,y)) return action;
    if(navigator::state.open) return y>=12 && y<=46 && x>=width-64 && x<=width-26?1:0;
    if(y>=12 && y<=46) {
        if(x>=width-64 && x<=width-26) return 1;
        if(x>=pageX() && x<counterX() && indexNow+1<int(pages.size())) return 8;
        if(x>=nextX() && x<=nextX()+arrowW() && indexNow>0) return 9;
    }
    if(y>=12 && y<=46 && x>=search::buttonX() && x<=search::buttonX()+38) return search::toggle;
    if(search::state.open && y>=100 && y<=136) return search::hitBar(x);
    if(trailVisible() && y>=102 && y<=134 && x>=trailX() && x<=trailX()+170) return trailButton;
    if(y>=100 && y<=136 && !reply.prompt.empty() && x>=24 && x<=width-26) return 4;
    if(y>=height-63 && y<=height-23 && external && x>=continueX() && x<=width-30) return 2;
    if(int action=actions::hit(x,y)) return action;
    if(y>=height-60 && y<=height-26 && (!reply.body.empty() || actions::selected()) && x>=copyX() && x<=copyX()+copyW()) return 3;
    if(layout && y>=contentY && y<=contentY+viewHeight() && x>=28 && x<=width-22) return x>=width-41 && limit?5:contentHit(x,y);
    return 0;
}
UINT32 position(float x,float y) {
    BOOL trailing{},inside{};
    DWRITE_HIT_TEST_METRICS r{};
    layout->HitTestPoint(x-32,y-contentY+offset,&trailing,&inside,&r);
    return r.textPosition+(trailing?r.length:0);
}
POINT selectionStart{};
void extendSelection(float x,float y) {
    const float bottom=contentY+viewHeight();
    if(y<contentY || y>bottom) {
        offset=clamp(offset+(y<contentY?-14:14),0.f,limit);
        if(window) SetTimer(window,6,40,nullptr);
    } else if(window) KillTimer(window,6);
    caret=position(x,clamp(y,contentY,bottom-1));
    paint();
}
void scroll(float value) {
    offset=clamp(value,0.f,limit);
    if(streaming()) {
        easing=false;
        following=!search::state.open && offset>=limit-1;
        if(following) unread=false;
    }
    paint();
}
void followLatest() {
    unread=false;
    following=true;
    easing=limit>offset+1;
    if(!easing || !window || !SetTimer(window,4,16,nullptr)) {
        offset=limit;
        easing=false;
    }
}
void appendUpdate(const Event &e) {
    if(!streaming() || !reply.trail.add(e.updateAt,e.update)) return;
    auto oldOffset=offset;
    auto oldAnchor=anchor,oldCaret=caret;
    bool keepSelection=selecting,keepDrag=dragging;
    if(search::state.open || keepSelection || keepDrag || oldAnchor!=oldCaret) following=false;
    prepare();
    selecting=keepSelection;dragging=keepDrag;
    anchor=min(oldAnchor,UINT32(document.text.size()));
    caret=min(oldCaret,UINT32(document.text.size()));
    offset=min(oldOffset,limit);
    if(following) followLatest();
    else {easing=false;unread=true;}
    paint();
}
// Window sizes are in DIPs. Resizing operates on physical edges so the
// opposite edge stays stationary, including on negative-coordinate monitors.
enum Edge { LeftEdge=1, RightEdge=2, TopEdge=4, BottomEdge=8 };
struct Sizing {
    int edges{};
    RECT initial{},area{};
    POINT start{},latest{};
    bool dirty{};
} sizing;
int edgesAt(float x,float y) {
    if(animation || closing || x<0 || y<0 || x>=width || y>=height) return 0;
    float dx=min(x,width-x),dy=min(y,height-y);
    if(dx<24 && dy<24)
        return (x<24?LeftEdge:RightEdge)|(y<24?TopEdge:BottomEdge);
    if(dx<8) return x<8?LeftEdge:RightEdge;
    if(dy<8) return y<8?TopEdge:BottomEdge;
    return 0;
}
LPCWSTR sizeCursor(int edges) {
    switch(edges) {
    case LeftEdge:case RightEdge:return IDC_SIZEWE;
    case TopEdge:case BottomEdge:return IDC_SIZENS;
    case LeftEdge|TopEdge:case RightEdge|BottomEdge:return IDC_SIZENWSE;
    default:return IDC_SIZENESW;
    }
}
RECT resizeRect(Sizing s,float scale) {
    auto r=s.initial;
    LONG dx=s.latest.x-s.start.x,dy=s.latest.y-s.start.y;
    LONG mw=LONG(ceil(minW*scale)),mh=LONG(ceil(minH*scale));
    if(s.edges&LeftEdge) r.left=clamp(r.left+dx,min(s.area.left,r.right-mw),r.right-mw);
    if(s.edges&RightEdge) r.right=clamp(r.right+dx,r.left+mw,max(s.area.right,r.left+mw));
    if(s.edges&TopEdge) r.top=clamp(r.top+dy,min(s.area.top,r.bottom-mh),r.bottom-mh);
    if(s.edges&BottomEdge) r.bottom=clamp(r.bottom+dy,r.top+mh,max(s.area.bottom,r.top+mh));
    return r;
}
void fitWorkArea(POINT monitor,float desiredW,float desiredH,bool recenter) {
    auto a=workArea(monitor);
    float availableW=max(1.f,float(a.right-a.left-8)),availableH=max(1.f,float(a.bottom-a.top-8));
    dpi=min({dpiAt(monitor),availableW/minW,availableH/minH});
    width=clamp(desiredW,minW,max(minW,floor(availableW/dpi)));
    height=clamp(desiredH,minH,max(minH,floor(availableH/dpi)));
    if(recenter) center={(a.left+a.right)/2,(a.top+a.bottom)/2};
    LONG dx=LONG(ceil(width*dpi/2)),dy=LONG(ceil(height*dpi/2));
    center.x=clamp(center.x,a.left+dx,max(a.left+dx,a.right-dx));
    center.y=clamp(center.y,a.top+dy,max(a.top+dy,a.bottom-dy));
}
void reflow() {
    if(flow::sheet.tab)flow::fitSheet();
    auto mark=reading::capture();
    Viewer old=viewer;
    prepare();
    if(streaming() && following) offset=limit;
    else reading::position(mark);
    if(search::state.open) {
        search::jump();
        if(!old.active()) search::fitEditor();
    }
    if(old.active()) {
        viewer=old;
        viewer.pan=false;
        viewer.bound();
    }
    paint();
}
void applyResize() {
    if(!sizing.edges || !sizing.dirty) return;
    sizing.dirty=false;
    auto r=resizeRect(sizing,dpi);
    if(surface.w==r.right-r.left && surface.h==r.bottom-r.top) return;
    center={r.left+(r.right-r.left)/2,r.top+(r.bottom-r.top)/2};
    width=(r.right-r.left)/dpi;
    height=(r.bottom-r.top)/dpi;
    reflow();
}
void saveSize() {
    pref.resultWidth=int(round(width));
    pref.resultHeight=int(round(height));
    ui::save();
}
void togglePin() {
    if(!window || closing) return;
    if(SetWindowPos(window,pref.resultPinned?HWND_NOTOPMOST:HWND_TOPMOST,0,0,0,0,
                    SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER)) {
        pref.resultPinned=!pref.resultPinned;
        ui::save();
        paint();
    }
}
void resumeSource(){
    if(fromCard) {
        auto pin=pins::store.canonical(key);
        int row=tokenbar::indexOf(pin);
        if(row>=0 && tokenbar::view.opening.empty() &&
           pins::target(pins::store.items[row]).kind!=nav::Kind::None) {
            tokenbar::openChat(pins::store.items[row],turn);
            fold();
        } else actions::feedback(actions::linkFailed);
    } else if(auto p=pets::findId(turn);p && p->pinKey()==pins::store.canonical(key)) {
        pets::restAfterResult(*p);
        pets::activate(*p);
        fold();
    }
}
LRESULT CALLBACK proc(HWND w,UINT m,WPARAM a,LPARAM b) {
    float x=GET_X_LPARAM(b)/dpi,y=GET_Y_LPARAM(b)/dpi;
    int id=hit(x,y);
    switch (m) {
    case WM_APP+100:
        if(search::state.edit==HWND(a) && !closing) {actions::saveMarkdown();paint();}
        return 0;
    case WM_APP+99:
        if(search::state.edit==HWND(a)) search::hide();
        return 0;
    case WM_COMMAND:
        if(flow::sheet.tab && HWND(b)==flow::sheet.edit && HIWORD(a)==EN_CHANGE){flow::edited();return 0;}
        if(search::state.edit && HWND(b)==search::state.edit && HIWORD(a)==EN_CHANGE) search::changed();
        return 0;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
        if(HWND(b)==search::state.edit || HWND(b)==flow::sheet.edit || HWND(b)==flow::sheet.secret) {
            SetTextColor(HDC(a),RGB(244,251,255));
            SetBkColor(HDC(a),RGB(19,40,60));
            SetDCBrushColor(HDC(a),RGB(19,40,60));
            return LRESULT(GetStockObject(DC_BRUSH));
        }
        break;
    case WM_CLOSE: fold();return 0;
    case WM_DESTROY:
        hiddenForSettings=false;
        flow::reset();
        navigator::state={};
        reading::leave();
        search::clear();
        sizing={};moving=dragging=selecting=false;
        ++ticket;
        window=nullptr;key.clear();turn.clear();source={};fromCard=false;
        parkedTrail={};live=waiting=false;indexNow=0;
        viewer={};pressed=0;layout.Reset();reply={};pages.clear();photos.clear();document={};
        title.clear();subtitle.clear();closing=false;animation=0;
        return 0;
    case WM_DISPLAYCHANGE:
    case WM_DPICHANGED:
        if(window && !moving && !sizing.edges && !animation && !closing)
            PostMessageW(w,WM_APP+98,0,0);
        return 0;
    case WM_APP+98:
        if(window==w && !moving && !sizing.edges && !closing) {
            fitWorkArea(center,width,height,false);reflow();
        }
        return 0;
    case WM_TIMER:
        if(a==8){flow::tick();return 0;}
        if(a==7){KillTimer(w,7);if(navigator::state.open && !closing) paint();return 0;}
        if(a==6) {
            if(!selecting || closing || GetCapture()!=w) {KillTimer(w,6);return 0;}
            POINT pt=cursor();ScreenToClient(w,&pt);
            extendSelection(pt.x/dpi,pt.y/dpi);
            return 0;
        }
        if(a==4) {
            if(!streaming() || closing || !following || !easing) {KillTimer(w,4);return 0;}
            offset+=(limit-offset)*.32f;
            if(limit-offset<1) {offset=limit;easing=false;KillTimer(w,4);}
            paint();return 0;
        }
        if(a==5) {
            if(!livePage() || closing){KillTimer(w,5);return 0;}
            auto next=stats(max(0LL,ms()-liveStart),liveTokens);
            bool changed=next!=subtitle;
            subtitle=move(next);
            if(changed || (pulseY>=offset && pulseY<offset+viewHeight())) paint();
            return 0;
        }
        if(a==3) {applyResize();return 0;}
        if (a==2) { KillTimer(w,2); copied=0; }
        paint(); return 0;
    case WM_KEYDOWN:
        if(sizing.edges || moving) return 0;
        if(a=='P' && GetKeyState(VK_CONTROL)<0) {
            if(!(b & (1LL<<30))) togglePin();
            return 0;
        }
        if(viewer.active()) {
            if(a==VK_ESCAPE) {viewer={};search::fitEditor();}
            else if(a==VK_LEFT || a==VK_RIGHT) viewer.show(viewer.index+(a==VK_LEFT?-1:1));
            else if(a==VK_ADD || a==VK_OEM_PLUS) viewer.magnify(1.25f);
            else if(a==VK_SUBTRACT || a==VK_OEM_MINUS) viewer.magnify(.8f);
            else if(a=='0' || a==VK_HOME) viewer.show(viewer.index);
            hover=0;paint();return 0;
        }
        if(flow::sheet.tab){flow::sheetKey(a);return 0;}
        if(a==VK_F6){if(!(b&(1LL<<30)))healthUI::toggle();return 0;}
        if(healthUI::open()){healthUI::keyDown(a);return 0;}
        if(a=='J' && !selecting && !dragging && !pressed && GetKeyState(VK_CONTROL)<0){
            if(!(b&(1LL<<30))) navigator::show(!navigator::state.open);
            return 0;
        }
        if(navigator::state.open){if(!flow::keypress(a))navigator::keyDown(a);return 0;}
        if(a=='F' && GetKeyState(VK_CONTROL)<0) {search::show();return 0;}
        if(a=='S' && GetKeyState(VK_CONTROL)<0) {
            if(!(b&(1LL<<30))) {actions::saveMarkdown();paint();}
            return 0;
        }
        if(a==VK_F3) {
            if(!search::state.open) search::show();
            else search::step(GetKeyState(VK_SHIFT)<0?-1:1);
            return 0;
        }
        if(a==VK_ESCAPE && search::state.open) {search::hide();return 0;}
        if(a==VK_LEFT || a==VK_RIGHT) {selectPage(indexNow+(a==VK_LEFT?1:-1));return 0;}
        if (a==VK_ESCAPE) fold();
        else if (a==VK_NEXT || a==VK_DOWN) scroll(offset+(a==VK_NEXT?viewHeight()*.85f:32));
        else if (a==VK_PRIOR || a==VK_UP) scroll(offset-(a==VK_PRIOR?viewHeight()*.85f:32));
        else if (a==VK_HOME) scroll(0);
        else if (a==VK_END) scroll(limit);
        else if (a=='A' && GetKeyState(VK_CONTROL)<0) {anchor=0;caret=UINT32(document.text.size());paint();}
        else if (a=='C' && GetKeyState(VK_CONTROL)<0 && actions::selected()) {
            actions::copy(3,actions::copyValue());paint();
        }
        return 0;
    case WM_MOUSEWHEEL:
        if(flow::sheet.tab){SendMessageW(flow::sheet.edit,WM_MOUSEWHEEL,a,b);return 0;}
        if(healthUI::open())return 0;
        if(navigator::state.open){
            auto &wheel=navigator::state.wheel;
            wheel+=GET_WHEEL_DELTA_WPARAM(a);
            if(flow::book.ai && !flow::book.run) flow::moveTo(flow::book.cursor-3*(wheel/WHEEL_DELTA));
            else navigator::scrollBy(-3*(wheel/WHEEL_DELTA));
            wheel%=WHEEL_DELTA;
            hover=0;paint();return 0;
        }
        if(viewer.active()) {
            POINT pt{GET_X_LPARAM(b),GET_Y_LPARAM(b)};
            ScreenToClient(w,&pt);
            viewer.magnify(powf(1.2f,float(GET_WHEEL_DELTA_WPARAM(a))/WHEEL_DELTA),pt.x/dpi,pt.y/dpi);
            paint();return 0;
        }
        scroll(offset-GET_WHEEL_DELTA_WPARAM(a)*76.f/WHEEL_DELTA); return 0;
    case WM_LBUTTONDBLCLK:
        if(!animation && !closing && !id && y<48 && !edgesAt(x,y)) {
            fitWorkArea(center,defaultW,defaultH,false);saveSize();reflow();return 0;
        }
        [[fallthrough]];
    case WM_LBUTTONDOWN:
        if (closing || animation) return 0;
        if(int edges=edgesAt(x,y)) {
            sizing.edges=edges;
            GetWindowRect(w,&sizing.initial);
            sizing.area=workArea(center);
            sizing.start=sizing.latest=cursor();
            SetCapture(w);
            SetTimer(w,3,25,nullptr);
            return 0;
        }
        if(id==pinButton) {togglePin();return 0;}
        if(!id && y<46 && viewer.active()) {
            moving=true;dragStart=cursor();startCenter=center;SetCapture(w);return 0;
        }
        if(viewer.active()) {
            if(id==11) {viewer={};search::fitEditor();}
            else if(id==12 || id==13) viewer.show(viewer.index+(id==12?-1:1));
            else if(id==14 || id==15) viewer.magnify(id==14?.8f:1.25f);
            else if(id==16) viewer.show(viewer.index);
            else if(id==17) {
                viewer.pan=true;viewer.dx=x-viewer.x;viewer.dy=y-viewer.y;SetCapture(w);
            }
            paint();return 0;
        }
        if(flow::sheet.tab && (id || y>=96)){flow::sheetAction(id);return 0;}
        if(id==flow::changeModel){flow::switchModel();paint();return 0;}
        if(id==flow::health){healthUI::toggle();return 0;}
        if(healthUI::open() && id!=1 && (id || y>=96)){healthUI::activate(id);return 0;}
        if(id==navigator::toggle){navigator::show(!navigator::state.open);return 0;}
        if(id==navigator::resume){navigator::goBack();return 0;}
        if(navigator::state.open && id!=1 && y>=96){
            if(id==navigator::organize){
                if(flow::book.run)flow::cancel();else healthUI::review();
            }else if(id==flow::mode){flow::book.ai=!flow::book.ai;flow::save();hover=0;paint();}
            else if(id==flow::decisions || id==flow::transfer)flow::detail(id==flow::decisions?workAI::decisionTab:workAI::handoffTab);
            else if(flow::book.ai && !flow::book.run){
                if(id==68){flow::moveTo(int((y-navigator::top)/navigator::railHeight()*flow::book.list.size()));paint();}
                else if(id>=navigator::rowBase)flow::activate(flow::book.start+id-navigator::rowBase);
            }
            else if(id==navigator::track) navigator::beginDrag(y);
            else if(id>=navigator::rowBase) navigator::visit(navigator::state.first+id-navigator::rowBase);
            return 0;
        }
        if(id==search::toggle || id==search::dismiss) {
            if(search::state.open) search::hide();else search::show();
            return 0;
        }
        if(id==search::fieldId) {SetFocus(search::state.edit);return 0;}
        if(id==search::previous || id==search::next) {search::step(id==search::next?1:-1);return 0;}
        if(id==actions::exportButton) {actions::saveMarkdown();paint();return 0;}
        if(id==actions::folderButton) {actions::reveal();paint();return 0;}
        if(id>=copyBase) {
            if(id>=linkBase && id<photoBase) selectionStart={GET_X_LPARAM(b),GET_Y_LPARAM(b)};
            pressed=id;SetCapture(w);return 0;
        }
        if (id==1) {fold();return 0;}

        if(!id && y<96){
            moving=true;dragStart=cursor();startCenter=center;SetCapture(w);return 0;
        }
        if(id==8 || id==9) {selectPage(indexNow+(id==8?1:-1));return 0;}
        if(id==2 && pref.navigate){resumeSource();return 0;}
        if(id==3) {actions::copy(3,actions::copyValue());paint();return 0;}
        if(id==trailButton) {
            if(streaming()) {if(expanded){expanded=false;prepare();}followLatest();}
            else {showTrail=!showTrail;prepare();}
            paint();return 0;
        }
        if(id==4) {
            expanded=!expanded;prepare();
            if(streaming()){easing=false;following=!expanded;unread=false;if(following) offset=limit;}
            paint();return 0;
        }
        if (id==5) {
            dragging=true;
            grab=y>=top() && y<=top()+thumb ? y-top() : thumb/2;
            SetCapture(w);
            scroll((y-contentY-grab)*limit/(viewHeight()-thumb));
        }
        if (id==6) {
            copied=0;
            SetFocus(w); SetCapture(w);
            if(streaming()) easing=false;
            selecting=true;
            caret=position(x,y);
            if(GetKeyState(VK_SHIFT)>=0) anchor=caret;
            paint();
        }
        return 0;
    case WM_LBUTTONUP:
        if(pressed) {
            bool accept=id==pressed && GetCapture()==w && !closing;
            pressed=0;
            if(GetCapture()==w) ReleaseCapture();
            if(!accept) return 0;
            if(id>=photoBase) {
                if(search::state.edit) {SetFocus(w);ShowWindow(search::state.edit,SW_HIDE);}
                viewer.show(id-photoBase);
            }
            else if(id>=linkBase) {
                auto link=document.links[id-linkBase];
                if(!link.open()) {copied=-1;SetTimer(w,2,2400,nullptr);}
            }else {
                actions::copy(id,document.blocks[id-copyBase].source);
            }
            hover=0;paint();return 0;
        }
        [[fallthrough]];
    case WM_CANCELMODE:
    case WM_CAPTURECHANGED:
        navigator::state.sliding=false;
        KillTimer(w,6);
        if(sizing.edges) {
            KillTimer(w,3);
            applyResize();
            sizing={};
            saveSize();
        }
        if(moving) {
            auto before=dpi;
            auto previous=center;
            fitWorkArea(center,width,height,false);
            if(before!=dpi || previous.x!=center.x || previous.y!=center.y) reflow();
        }
        pressed=0;viewer.pan=false;
        moving=selecting=dragging=false;
        if(GetCapture()==w) ReleaseCapture();
        return 0;
    case WM_MOUSELEAVE: hover=0; paint(); return 0;
    case WM_MOUSEMOVE: {
        if(navigator::state.sliding){navigator::scrollTrack(y);return 0;}
        TRACKMOUSEEVENT ev{sizeof ev,TME_LEAVE,w};
        TrackMouseEvent(&ev);
        if(sizing.edges) {
            sizing.latest=cursor();sizing.dirty=true;
            SetCursor(LoadCursorW(nullptr,sizeCursor(sizing.edges)));return 0;
        }
        if(!moving && !selecting && !dragging && !viewer.pan && !pressed) {
            if(int edges=edgesAt(x,y)) {
                SetCursor(LoadCursorW(nullptr,sizeCursor(edges)));
                if(hover){hover=0;paint();}
                return 0;
            }
        }
        if(viewer.active() && !moving) {
            SetCursor(LoadCursorW(nullptr,viewer.pan?IDC_SIZEALL:id?IDC_HAND:IDC_ARROW));
            if(viewer.pan) {viewer.x=x-viewer.dx;viewer.y=y-viewer.dy;viewer.bound();paint();}
            else if(hover!=id){hover=id;paint();}
            return 0;
        }
        SetCursor(LoadCursorW(nullptr,moving || (!id && y<101)?IDC_SIZEALL:id==6?IDC_IBEAM:id?IDC_HAND:IDC_ARROW));
        if (moving) {
            auto q=cursor();
            auto area=workArea(q);
            auto half=surface.w/2;
            LONG left=clamp<LONG>(startCenter.x+q.x-dragStart.x-half,area.left-half,area.right-half);
            LONG topY=clamp<LONG>(startCenter.y+q.y-dragStart.y-surface.h/2,area.top,area.bottom-64);
            center={left+half,topY+surface.h/2};
            SetWindowPos(w,nullptr,left,topY,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
            return 0;
        }
        if(pressed>=linkBase && pressed<photoBase && layout &&
           (abs(GET_X_LPARAM(b)-selectionStart.x)>4*dpi || abs(GET_Y_LPARAM(b)-selectionStart.y)>4*dpi)) {
            pressed=0;selecting=true;copied=0;
            SetFocus(w);
            if(streaming()) following=easing=false;
            anchor=position(selectionStart.x/dpi,selectionStart.y/dpi);
        }
        if (dragging && limit) scroll((y-contentY-grab)*limit/(viewHeight()-thumb));
        else if (selecting && layout) {
            extendSelection(x,y);
        } else if (hover!=id) { hover=id; paint(); }
        return 0;
    }
    }
    return DefWindowProcW(w,m,a,b);
}

void example() {
    title=who?tr(L"Release notes",L"版本說明"):tr(L"AI Monitor workspace",L"AI Monitor 工作區");
    reply.prompt=tr(L"Compare both builds and show the reporting code.",L"請比較兩次建置結果，並附上產生報告的程式碼。");
    reply.body=tr(L"## Build report\n| Version | Checks | Result |\n|---|---|---|\n| Preview 3 | 697 | Passed |\n| Preview 3.1 | 727 | Passed |\n",
                  L"## 建置報告\n| 版本 | 自我測試 | 結果 |\n|---|---|---|\n| Preview 3 | 697 | 通過 |\n| Preview 3.1 | 727 | 通過 |\n");
    reply.body+=L"```python\ndef report(count):\n    return f\"{count} checks passed\"\n\nprint(report(727))\n```\n";
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr,exe,MAX_PATH);
    W guide=testing?L"C:/AIMonitor/START-HERE.md":(fs::path(exe).parent_path()/L"START-HERE.md").wstring();
    reply.body+=L"[START-HERE.md]("+guide+L")";
    if(demo || testing) {
        photos.clear();
        for(int n=0;n<2;++n) {
            Surface sample;
            sample.begin(960,400);
            tokenbar::glass(960,400,32,false,true);
            auto accent=tokenbar::accent(n);
            label(n?L"Claude Code":L"Codex",42,24,670,70,accent,34,true);
            label(tr(L"Task usage",L"任務用量"),42,94,670,65,ink,27,true);
            for(int k=0;k<14;++k) {
                float h=38.f+float(((k+5)*(k+3+n*2)*19)%149);
                rect(44+k*63.f,354-h,39,h,10,accent,.38f+.04f*k);
            }
            sample.finish();
            Photo picture;
            picture.path=n?L"demo-claude":L"demo-codex";
            auto &b=picture.image;
            b.w=960;b.h=400;sample.copyPixels(b.pixels);b.upload();
            photos.push_back(move(picture));
            reply.body+=n?L"\n![Claude Code](demo-claude)":L"\n![Codex](demo-codex)";
        }
    }
    pages={{"latest","",reply.prompt,stats(9000,2800)},{"older","",tr(L"Check the build.",L"請檢查建置結果。"),stats(4000,950)}};
    indexNow=0;
}
void locatePage(const Reply &result) {
    if(result.resultId.empty()) return;
    auto it=find_if(pages.begin(),pages.end(),[&](auto &p){return p.id==result.resultId;});
    if(it!=pages.end() && result.resultId!=turn && !source.id.starts_with("rest:") && result.alias==result.resultId) {
        // The segment proved to be part of a listed turn. Drop its placeholder.
        erase_if(pages,[](auto &p){return p.id==turn;});
        it=find_if(pages.begin(),pages.end(),[&](auto &p){return p.id==result.resultId;});
    }
    if(it!=pages.end()) indexNow=int(it-pages.begin());
    else {
        pages.insert(pages.begin(),{result.resultId,result.session,result.prompt,subtitle});
        indexNow=0;
    }
}
void applyPage(Reply result,vector<Photo> pics,bool initial) {
    loading=false;
    if(initial && !(source.who && result.match) && result.trail.rows.empty() && (result.resultId.empty() || result.resultId==turn))
        if(auto p=pets::findId(turn);p && p->e.conversation==session && p->e.who==who)
            result.trail=p->timeline;
    reply=move(result);
    photos=move(pics);
    for(auto &p:photos) {
        try{p.image.upload();}catch(...){p.path.clear();}
        vector<DWORD>().swap(p.image.pixels);
    }
    if(initial && !reply.name.empty()) title=reply.name;
    bool sourcePage=indexNow<int(pages.size()) && pages[indexNow].id==turn && pages[indexNow].session==session;
    if((initial || sourcePage) && !reply.match && !source.id.starts_with("rest:") && reply.body.empty()) {
        // A failed or stopped turn has no final reply of its own. Show what the
        // companion reported, never the answer of a neighbouring turn.
        reply.body=source.summary.empty()?
            tr(L"This task ended without a reply.",L"這項任務沒有留下回覆。"):source.summary;
        if(source.who && source.summary.size()>=169)
            reply.body+=tr(L"…\n\n(Summary only. The full reply was not found; check the original conversation.)",
                           L"…\n\n（僅取得摘要，未找到完整回覆，請查看原始對話。）");
        if(reply.prompt.empty()) reply.prompt=source.task;
    }
    if(initial && !reply.match && source.id.starts_with("rest:")) {
        // Do not label another task's prompt as the latest reply on read failure.
        pages.insert(pages.begin(),{source.id,source.conversation,{},{}});
        indexNow=0;
    }
    if(initial && source.who && reply.match && !reply.standalone.empty()){
        // Opening a pinned conversation by its latest reply can land on an
        // unlinked background completion. Never borrow pages[0]'s prompt/cost.
        auto at=find_if(pages.begin(),pages.end(),[](const Page &p){
            return p.id==reply.standalone && p.session==reply.session;
        });
        if(at==pages.end()){
            Page page{};
            page.id=reply.standalone;page.session=reply.session;
            page.stats=tr(L"Background reply",L"背景回覆");
            page.standalone=true;
            pages.insert(pages.begin(),move(page));
            indexNow=0;
        }else indexNow=int(at-pages.begin());
    }else if(initial) locatePage(reply);
    if(indexNow<int(pages.size()) && !livePage()) {
        auto &p=pages[indexNow];
        if(reply.prompt.empty()) reply.prompt=p.prompt;
        else if(p.prompt.empty()) p.prompt=reply.prompt.substr(0,220);
        if(!p.stats.empty()) subtitle=p.stats;
    }
    // A read that started before the latest Claude event must not undo it.
    if(!live && (reply.context.claude ? !context.claude || reply.context.at>=context.at : !reply.context.model.empty())) context=reply.context;
    if(reply.match && initial && reply.pageId().empty()) {pages.clear();indexNow=0;navigator::state={};}
    if(window) SetWindowTextW(window,title.c_str());
    if(initial){assist::init();flow::choice=assist::prefs.model;flow::load();}
    flow::keep(context);
    prepare();reading::restore();search::jump();navigator::restore();search::fitEditor();paint();
}
// Only the UI submits. Keep one reader and replace unstarted requests while
// the current reader checks its ticket or finishes decoding a local image.
struct PageReads {
    mutex guard;
    function<void()> pending;
    bool active=false;
    bool enqueue(function<void()> read) {
        lock_guard lock(guard);
        pending=move(read);
        if(active) return false;
        return active=true;
    }
    void drain() {
        for(;;) {
            function<void()> read;
            {
                lock_guard lock(guard);
                if(!pending) {active=false;return;}
                read.swap(pending);
            }
            read();
        }
    }
} pageReads;
void requestPage(Event e,set<S> ids,bool initial) {
    if(initial && flow::book.run) flow::cancel();
    auto job=++ticket;
    loading=true;reply={};photos.clear();expanded=false;copied=0;
    prepare();
    if(!pageReads.enqueue([e=move(e),ids=move(ids),job,initial] {
        if(ticket!=job || !running) return;
        Reply result;
        vector<Photo> pics;
        try {
            result=fetch(e,ids,job);
            if(ticket==job && result.body.find(L"](")!=W::npos) pics=pictures(result.body,job);
        }catch(...) {}
        if(ticket!=job) return;
        post([result=move(result),pics=move(pics),job,initial]() mutable {
            if(window && ticket==job) applyPage(move(result),move(pics),initial);
        });
    })) return;
    try {thread([] {pageReads.drain();}).detach();}
    catch(const system_error &) {
        {lock_guard lock(pageReads.guard);pageReads.pending={};pageReads.active=false;}
        applyPage({}, {}, initial);
    }
}
void showLive() {
    ++ticket;  // A pending transcript read must never replace fresh progress.
    loading=false;
    subtitle=stats(max(0LL,ms()-liveStart),liveTokens);
    if(window) SetTimer(window,5,125,nullptr);
    reply={};
    reply.trail=move(parkedTrail);
    reply.prompt=source.task;
    reply.body=source.summary;
    if(waiting && reply.body.empty()) reply.body=tr(L"Review this request in the original conversation.",L"請前往原始對話確認這次的要求。");
    prepare();
    if(search::state.open) {following=false;search::jump();search::fitEditor();}
    else if(streaming()) offset=limit;
}
void selectPage(int next) {
    if(next<0 || next>=int(pages.size()) || next==indexNow || closing) return;
    reading::leave();
    search::clear();
    if(livePage()){
        if(window) KillTimer(window,5);
        parkedTrail=move(reply.trail);
        if(!navigator::state.back) navigator::state.back=navigator::Bookmark{navigator::ref(pages.front())};
    }
    resetTrail();
    reply.trail={};
    indexNow=next;photos.clear();
    auto &page=pages[next];
    if(!live) context={};
    subtitle=page.stats;expanded=false;copied=0;
    if(livePage()){
        navigator::state.back.reset();
        showLive();paint();return;
    }
    if(demo || testing || turn.starts_with("sample-")) {
        if(next==0) {
            example();
            if(auto pet=pets::findId(turn)) reply.trail=pet->timeline;
        }
        else {
            reply.prompt=page.prompt;
            reply.body=tr(L"## Build complete\n\nAll checks passed.",L"## 建置完成\n\n所有檢查皆已通過。");
        }
        prepare();navigator::restore();paint();return;
    }
    Event e=source;
    e.id=page.id;e.phase=Done;e.conversation=page.session;
    if(e.id==turn && e.conversation==session && source.phase>=Done) {
        e.phase=source.phase;
        if(fromCard && e.phase==Done) pins::confirmResult(e);
    }
    if(e.conversation!=source.conversation) e.transcript.clear();
    requestPage(e,{page.session},false);paint();
}
void loadTask(const Event &e,bool active,LL started,const logs::Timeline &timeline) {
    flow::reset();
    navigator::state={};
    reading::leave();
    ++ticket;
    if(e.id!=turn || e.conversation!=session || e.who!=who) search::clear();
    resetTrail();
    if(window) KillTimer(window,5);
    source=e;
    session=e.conversation;
    pendingQuestion=e.query;
    context=e.context;
    turn=e.id;
    who=e.who;
    external=pref.navigate && e.target.kind!=nav::Kind::None && !demo && !testing;
    live=active;
    subtitle=stats(e.duration,e.tokens);
    auto &store=pins::store;
    title=store.titles.contains(key)?store.titles.at(key):e.task;
    if(title.empty()) title=wide(e.conversation.empty()?key:e.conversation);
    flow::keep(context);
    reply={};photos.clear();expanded=false;loading=false;pages.clear();indexNow=0;
    waiting=live && e.phase==Wait;
    parkedTrail={};
    if(!live && (demo || testing || turn.starts_with("sample-"))) {
        example();reply.trail=timeline;prepare();return;
    }
    auto ids=store.sessions(key);
    if(!session.empty() && !session.starts_with("local_")) ids.insert(session);
    buildPages(source,ids);
    if(live) {
        erase_if(pages,[](const Page &p){return p.id==turn && p.session==session;});
        pages.insert(pages.begin(),{turn,session,e.task,{}});
        parkedTrail=timeline;
        liveStart=started?started:ms();
        liveTokens=e.tokens;
        showLive();
        return;
    }
    if(!turn.starts_with("rest:")) {
        auto it=find_if(pages.begin(),pages.end(),[](auto &page){return page.id==turn;});
        if(it==pages.end()) pages.insert(pages.begin(),{turn,session,e.task,subtitle});
        else indexNow=int(it-pages.begin());
    }
    requestPage(source,move(ids),true);
}
bool presentTask(S next,POINT point,bool card,const Event &e,bool active,LL started,const logs::Timeline &timeline) {
    if (closing) close();
    // Explicitly opening a task takes priority over the pending return.
    returnFromSettings();
    origin=point;
    fromCard=card;
    if (window && turn==e.id && key==next && session==e.conversation && live==active &&
        !turn.starts_with("rest:") && (live || pages.empty() ||
        (indexNow<int(pages.size()) && pages[indexNow].id==turn))) {
        SetForegroundWindow(window); SetFocus(window); return true;
    }
    if(!window) fitWorkArea(origin,float(pref.resultWidth),float(pref.resultHeight),true);
    if (!window) window=CreateWindowExW((pref.resultPinned?WS_EX_TOPMOST:0)|WS_EX_LAYERED|WS_EX_TOOLWINDOW,klass,L"AI Monitor",
        WS_POPUP,0,0,1,1,host,nullptr,GetModuleHandleW(nullptr),nullptr);
    if (!window) {fromCard=false;return false;}
    bool switching=IsWindowVisible(window);
    key=next;
    SetWindowTextW(window,L"AI Monitor");
    hover=0;copied=0;moving=false;
    loadTask(e,active,started,timeline);
    SetWindowTextW(window,title.c_str());
    animation=switching?0:ms();
    if(switching) KillTimer(window,1);
    else if (!SetTimer(window,1,15,nullptr)) animation=0;
    paint();
    SetForegroundWindow(window);
    return true;
}
void open(pets::Pet &p) {
    if (p.exitAt) return;
    auto next=p.pinKey();
    if (p.e.id.starts_with("sample-")) next=p.e.id;
    if (!pref.integratedChat || next.empty() || p.e.id.starts_with("chat:") ||
        p.e.id.starts_with("gallery-publication-")) { pets::activate(p); return; }
    if(presentTask(next,{p.at.x,p.at.y-p.px(48)},false,p.e,!p.finished && !p.sleeping(),p.taskStarted,p.timeline))
        pets::restAfterResult(p);
}
bool openCard(const pins::Item &item,POINT point) {
    auto &store=pins::store;
    if(item.key.empty() || !pref.integratedChat ||
       (item.key.starts_with("claude-code:") && store.conflict.contains(item.key.substr(12)))) return false;
    auto pin=item.key;
    auto pending=store.pendingTurn(pin);
    Event e{};
    bool active=store.running(item,e);
    if(pref.pets) for(auto &p:pets::pool) {
        if(p->mini || p->exitAt || p->pinKey()!=pin || (active && p->e.id!=e.id) ||
           (!active && !pending.empty() && p->e.id!=pending)) continue;
        if(!presentTask(pin,point,true,p->e,!p->finished && !p->sleeping(),p->taskStarted,p->timeline)) return false;
        pets::restAfterResult(*p);
        return true;
    }
    const auto *v=store.latest(item);
    if(active && v) return presentTask(pin,point,true,e,true,v->started,v->progress);
    e.who=item.who;e.target=pins::target(item);e.phase=Done;
    e.conversation=e.target.session;
    e.id=pending.empty()?"rest:"+pin:pending;
    if(!pending.empty() && item.who) {
        // A Desktop pin can span several CLI transcripts. Bind Done to its own session.
        auto it=find_if(item.sessions.begin(),item.sessions.end(),[&](const S &id){
            return pending.starts_with("cl:"+id+":");
        });
        if(it==item.sessions.end()) return false;
        e.conversation=*it;
    }
    if(v && v->id==pending && v->ended) {
        e.duration=v->elapsedMs(ms());e.tokens=v->tokens;e.transcript=v->transcript;e.task=v->task;
        e.context=v->context;
    }
    if(!presentTask(pin,point,true,e,false,0,{})) return false;
    if(!pending.empty()) pets::readFromBar(pin,pending);
    return true;
}
// A task can pause, resume or finish while the reader is on an older reply.
// Keep that reply, its async read, selection, and scroll position intact.
void updateTask(const Event &e,bool active,LL started,const logs::Timeline &timeline) {
    if(!live || indexNow<=0 || indexNow>=int(pages.size()) || turn!=e.id || session!=e.conversation) {
        loadTask(e,active,started,timeline);
        return;
    }
    W prompt=move(source.task);
    source=e;
    if(source.task.empty())source.task=move(prompt);
    pendingQuestion=e.query;
    live=active;
    waiting=active && e.phase==Wait;
    if(started)liveStart=started;
    if(e.tokens>=0)liveTokens=e.tokens;
    if(active) {
        parkedTrail=timeline;
        return;
    }
    parkedTrail={};
    // Restore the model belonging to the selected reply after snapshotting
    // the latest pressure in the conversation's review state.
    auto &head=pages.front();
    head.stats=stats(e.duration,e.tokens);
    head.tokens=e.tokens;
    head.signature=head.prompt;
    // A completed turn is now eligible for local review and handoff.
    bool inNavigator=navigator::state.open;
    assist::init();flow::choice=assist::prefs.model;flow::load();
    context=reply.context;
    if(inNavigator)flow::book.ai=false;
}
void change(const Event &e) {
    if (!window || closing || !e.parent.empty()) return;
    if(e.who!=who || (e.id==turn && !e.conversation.empty() && !session.empty() && e.conversation!=session)) return;
    if(!e.update.empty()) {
        if(e.id==turn && e.conversation==session) {
            if(live && indexNow>0) parkedTrail.add(e.updateAt,e.update);
            else appendUpdate(e);
        }
        return;
    }
    if (e.id==turn && e.phase==Detach) {
        external=false;
        paint();
        return;
    }
    if (e.id==turn && e.conversation==session && !who && e.context.used>=0 &&
        (context.used!=e.context.used || context.capacity!=e.context.capacity || context.model!=e.context.model)) {
        context=e.context;
        paint();
    }
    // An event without a reading keeps the last one; only a compaction voids it.
    if (who && e.conversation==session && e.context.claude && (e.context.used>=0 || e.context.compacted) &&
        e.context.at>=context.at && !(e.context==context)) {
        context=e.context;
        flow::keep(context);
        paint();
    }
    if (!waiting && (e.phase==Work || e.phase==Guide)) {
        if(live && turn==e.id) {
            if(e.tokens>=0) liveTokens=e.tokens;
            if(!e.summary.empty())source.summary=e.summary;
            if(!livePage()) return;
            subtitle=stats(max(0LL,ms()-liveStart),liveTokens);
            if(!e.summary.empty() && reply.body!=e.summary) {
                float oldOffset=offset;reply.body=e.summary;prepare();
                if(search::state.open) offset=min(oldOffset,limit);
            }
            paint();
        }
        return;
    }
    if (e.revision) {
        if (live || turn != e.id || session != e.conversation || e.phase != Done) return;
        source.summary = e.summary;
        if (e.tokens >= 0) { source.tokens = e.tokens; source.reported = e.reported; }
        for (auto &page : pages)
            if (page.id == turn && page.session == session) page.stats = stats(source.duration,source.tokens);
        if (!pages.empty() && (indexNow >= int(pages.size()) || pages[indexNow].id != turn)) return;
        subtitle = stats(source.duration,source.tokens);
        // Incrementing ticket also supersedes a first read still in flight.
        if (!demo && !testing) {reading::remember();requestPage(source, {session}, true);}
        return;
    }
    if (auto p=pets::findId(e.id);p && !p->mini && (p->pinKey()==pins::store.canonical(key) || p->e.id==key)) {
        if (turn == e.id && !live && e.phase >= Done) return;
        if (turn == e.id && waiting && e.phase == Wait && e.query==pendingQuestion &&
            (e.summary.empty() || e.summary == reply.body)) return;

        updateTask(p->e,!p->finished && !p->sleeping(),p->taskStarted,p->timeline);
        paint();
    } else if(fromCard && pref.tokenBar && !e.id.empty() &&
              pins::conversationKey(e)==pins::store.canonical(key)) {
        auto &store=pins::store;
        auto it=store.live.find(pins::rawKey(e.who,e.conversation));
        if(it==store.live.end() || it->second.id!=e.id || it->second.phase!=e.phase) return;
        const auto &v=it->second;
        if(e.id!=turn && e.phase!=Begin) return;
        if(e.id==turn && (!live || (waiting && e.phase==Wait && e.query==pendingQuestion &&
           e.summary==reply.body))) return;
        Event next=e;
        if(next.target.kind==nav::Kind::None) next.target=v.target;
        if(next.target.kind==nav::Kind::None) {
            int row=tokenbar::indexOf(store.canonical(key));
            if(row>=0) next.target=pins::target(store.items[row]);
        }
        next.transcript=v.transcript;
        next.task=v.task;
        next.tokens=v.tokens;
        if(v.ended) next.duration=v.elapsedMs(ms());
        updateTask(next,v.active(),v.started,v.progress);
        paint();
        if(e.phase==Done && GetForegroundWindow()==window && (pages.empty() || (indexNow<int(pages.size()) && pages[indexNow].id==turn))) pins::confirmResult(e);
    }
}
void dismiss(S id, unsigned long long generation) {
    if (auto p=pets::findId(id);p && p->generation==generation) {
        if (window && turn==id) fold();
        if (p->finished) pins::confirmResult(p->e);
        p->leave();
    }
}
} // namespace integrated
