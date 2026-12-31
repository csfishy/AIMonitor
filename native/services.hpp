#pragma once
struct Web {
    HINTERNET handle = nullptr;
    ~Web() {
        if (handle)
            WinHttpCloseHandle(handle);
    }
    operator HINTERNET() const { return handle; }
};
struct Reply {
    DWORD status = 0;
    S body;
    int retry = 0;
};
Reply get(W server, W url, W extra = L"", size_t maxBytes = 2000000) {
    Reply result;
    Web session{WinHttpOpen(L"AI-Monitor-Native/0.10.4", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0)};
    if (!session)
        return {};
    WinHttpSetTimeouts(session, 8000, 8000, 12000, 20000);
    Web connection{WinHttpConnect(session, server.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!connection)
        return {};
    Web request{
        WinHttpOpenRequest(connection, L"GET", url.c_str(), nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE)};
    if (!request)
        return {};
    DWORD policy = extra.empty() ? WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP
                                 : WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    if (!WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy)))
        return {};
    if (!WinHttpSendRequest(request, extra.c_str(), (DWORD)extra.size(), nullptr, 0, 0, 0) ||
        !WinHttpReceiveResponse(request, nullptr))
        return {};
    DWORD len = 4;
    WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &result.status,
                        &len, nullptr);
    if (result.status == 429) {
        len = 4;
        WinHttpQueryHeaders(request, WINHTTP_QUERY_RETRY_AFTER | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &result.retry,
                            &len, nullptr);
    }
    if (result.status != 200)
        return result;
    char buf[32768];
    DWORD n;
    while (running) {
        if (!WinHttpReadData(request, buf, sizeof(buf), &n))
            return {};
        if (!n)
            break;
        if (result.body.size() + n > maxBytes)
            return {};
        result.body.append(buf, n);
    }
    return result;
}
W locate(W file) {
    W path = env(L"PATH");
    wchar_t buf[32768]{};
    DWORD n = SearchPathW(path.c_str(), file.c_str(), nullptr, 32768, buf, nullptr);
    return n && n < 32768 ? buf : L"";
}
W packaged(const wchar_t *relative = L"app/resources/codex.exe", const wchar_t* fam=L"OpenAI.Codex_2p2nqsd0c76g0") {
    UINT32 n = 0, len = 0;

    if (GetPackagesByPackageFamily(fam, &n, nullptr, &len, nullptr) != ERROR_INSUFFICIENT_BUFFER)
        return L"";
    vector<PWSTR> names(n);
    vector<wchar_t> buf(len);
    if (GetPackagesByPackageFamily(fam, &n, names.data(), &len, buf.data()))
        return L"";
    for (auto name : names) {
        UINT32 size = 0;
        if (GetPackagePathByFullName(name, &size, nullptr) != ERROR_INSUFFICIENT_BUFFER)
            continue;
        vector<wchar_t> p(size);
        if (!GetPackagePathByFullName(name, &size, p.data())) {
            auto file = fs::path(p.data()) / relative;
            // Win32 process paths use backslashes even when the package lookup used '/'.
            file.make_preferred();
            error_code ec;
            if (fs::exists(file, ec))
                return file.wstring();
        }
    }
    return L"";
}
W claudeCli() {
    auto p = home / L".local/bin/claude.exe";
    error_code ec;
    if (fs::exists(p, ec))
        return p.wstring();
    W c = locate(L"claude.exe");
    return c.empty() ? locate(L"claude.cmd") : c;
}
// Keep explicit sign-in and throttling errors out of the transport retry loop.
// Some app-server builds return only a human-readable JSON-RPC message.
int codexRpcFailure(const J &error) {
    const auto &data = field(error, "data");
    auto status = val(data, "statusCode", val(data, "status", val(error, "code")));
    auto msg = str(error, "message");
    for (auto &c : msg)
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    auto has = [&](const char *part) { return msg.find(part) != S::npos; };
    if (status == 429 || has("429") || has("too many requests") || has("rate limited") || has("rate limit exceeded"))
        return 3;
    if (status == 401 || status == 403 || has("401") || has("403") || has("auth") || has("forbidden") ||
        has("sign in") || has("login") || has("log in") || has("logged in") || has("api key") || has("api_key"))
        return 2;
    if (status == -32601 || status == -32602 || (status >= 400 && status < 500 && status != 408))
        return 1;
    return 4;
}
J launchCli(W path, bool codex, int *failure = nullptr) {
    if (path.empty())
        return {};
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    Handle in, writeEnd, readEnd, out;
    if (!CreatePipe(&in.h, &writeEnd.h, &sa, 0) || !CreatePipe(&readEnd.h, &out.h, &sa, 0))
        return {};
    SetHandleInformation(writeEnd.h, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(readEnd.h, HANDLE_FLAG_INHERIT, 0);
    Handle nil(
        CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr));
    STARTUPINFOW si{sizeof(si)};
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = in.h;
    si.hStdOutput = out.h;
    si.hStdError = nil.h;
    PROCESS_INFORMATION info{};
    W args = L"\"" + path + L"\" " +
             (codex ? L"app-server --stdio"
                    : L"-p /usage --output-format json --no-session-persistence --setting-sources project "
                      L"--strict-mcp-config");
    if (lower(path).ends_with(L".cmd")) {
        if (path.find_first_of(L"%\"\r\n") != W::npos)
            return {};
        path = env(L"SystemRoot") + L"\\System32\\cmd.exe";
        args = L"\"" + path + L"\" /d /s /c \"" + args + L"\"";
    }
    Handle job(CreateJobObjectW(nullptr, nullptr));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job.h, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
    if (!CreateProcessW(path.c_str(), args.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
                        nullptr, storage.c_str(), &si, &info))
        return {};
    if (failure) *failure = 4; // Started but no complete reply, including a timeout.
    Handle proc(info.hProcess), mainthread(info.hThread);
    bool assigned = AssignProcessToJobObject(job.h, proc.h);
    ResumeThread(mainthread.h);
    in.close();
    out.close();
    auto send = [&](S s) {
        s += '\n';
        DWORD n;
        return WriteFile(writeEnd.h, s.data(), DWORD(s.size()), &n, nullptr);
    };
    if (codex)
        send(
            R"({"id":1,"method":"initialize","params":{"clientInfo":{"name":"ai-monitor","version":"1.0.0"},"capabilities":{"experimentalApi":true}}})");
    else
        writeEnd.close();
    S lines;
    J answer;
    LL deadline = ms() + (codex ? 14000 : 45000);
    bool rejected = false;
    while (running && ms() < deadline && answer.is_null() && !rejected) {
        DWORD ready = 0, n = 0;
        char buf[8192];
        if (!PeekNamedPipe(readEnd.h, nullptr, 0, nullptr, &ready, nullptr))
            break;
        if (!ready) {
            if (WaitForSingleObject(proc.h, 20) == WAIT_OBJECT_0)
                break;
            continue;
        }
        if (!ReadFile(readEnd.h, buf, min<DWORD>(sizeof(buf), ready), &n, nullptr))
            break;
        if (!codex)
            continue;
        lines.append(buf, n);
        if (lines.size() > 8000000)
            break;
        size_t pos;
        while ((pos = lines.find('\n')) != S::npos) {
            auto row = parse(lines.substr(0, pos));
            lines.erase(0, pos + 1);
            if ((val(row, "id") == 1 || val(row, "id") == 2) && field(row, "error").is_object()) {
                if (failure) *failure = codexRpcFailure(field(row, "error"));
                rejected = true;
                break;
            }
            if (val(row, "id") == 1) {
                send(R"({"method":"initialized"})");
                send(R"({"id":2,"method":"account/rateLimits/read","params":null})");
            } else if (val(row, "id") == 2) {
                answer = field(row, "result");
                break;
            }
        }
    }
    writeEnd.close();
    if (WaitForSingleObject(proc.h, 250) == WAIT_TIMEOUT && !assigned)
        TerminateProcess(proc.h, 1);
    return answer;
}
Quota codexQuota(const J &j) {
    auto &by = field(field(j, "rateLimitsByLimitId"), "codex");
    auto &b = by.is_object() ? by : field(j, "rateLimits");
    Quota q;
    q.at = epoch();
    q.error = b.is_object() && (b.contains("primary") || b.contains("secondary")) ? 1 : 4;
    for (auto name : {"primary", "secondary"}) {
        auto &u = field(b, name);
        LL d = val(u, "windowDurationMins");
        if ((d != 300 && d != 10080) || !field(u, "usedPercent").is_number())
            continue;
        q.period[d == 10080] = {100 - clamp(int(val(u, "usedPercent")), 0, 100), val(u, "resetsAt"),
                                LimitState::Value, q.at, LimitSource::Api};
        q.error = 0;
    }
    return q;
}
Quota claudeQuota(const J &j) {
    Quota q;
    q.at = epoch();
    q.error = 1;
    // A response without either period is not a usage response. A usage
    // response that lists both periods as absent or null is a success that
    // reports nothing, and must not bring back an older API value.
    if (!j.is_object() || (!j.contains("five_hour") && !j.contains("seven_day")))
        return q;
    q.error = 0;
    for (int i = 0; i < 2; ++i) {
        auto &u = field(j, i ? "seven_day" : "five_hour");
        auto &used = field(u, "utilization");
        auto &v = q.period[i];
        v.source = LimitSource::Api;
        v.at = q.at;
        if (!used.is_number()) {
            v.state = LimitState::NotReported;
            continue;
        }
        double raw = used.get<double>();
        auto &reset = field(u, "resets_at");
        bool emptyReset = reset.is_null() || (reset.is_string() && reset.get_ref<const S &>().empty());
        v.state = raw == 0 && emptyReset ? LimitState::Idle : LimitState::Value;
        v.left = int(floor(100 - clamp(raw, 0., 100.)));
        v.roundedToZero = v.left == 0 && raw < 100.;
        v.reset = isoTime(str(u, "resets_at"));
    }
    return q;
}
Quota claudeUsageResponse(const S &body) {
    auto payload = parse(body);
    auto q = claudeQuota(payload);
    // A syntactically valid response with explicitly absent windows succeeds.
    // A broken 200 body does not supersede the last good observation.
    if (q.error && !payload.contains("error"))
        q.error = 4;
    return q;
}
#include "claude_statusline.hpp"
Quota query(int who) {
    Quota q;
    q.error = 1;
    q.at = epoch();
    if (!who) {
        for (auto path : {packaged(), locate(L"codex.exe"), locate(L"codex.cmd")}) {
            if (path.empty())
                continue;
            auto result = launchCli(path, true, &q.error);
            if (q.error == 2 || q.error == 3)
                return q;
            if (result.is_object())
                return codexQuota(result);
        }
        return q;
    }
    static LL renewed = 0, throttle = 0;
    if (epoch() < throttle) {
        q.error = 3;
        return q;
    }
    for (int pass = 0; pass < 2; pass++) {
        auto cred = loadJson(claudeRoot / L".credentials.json");
        auto &oauth = field(cred, "claudeAiOauth");
        S token = str(oauth, "accessToken");
        if (token.empty() ||
            any_of(token.begin(), token.end(), [](unsigned char c) { return c <= 32 || c >= 127; }))
            return q;
        auto expires = val(oauth, "expiresAt");
        if (!expires || expires > epoch() * 1000) {
            auto r = get(L"api.anthropic.com", L"/api/oauth/usage",
                         L"Authorization: Bearer " + wide(token) +
                             L"\r\nanthropic-beta: oauth-2025-04-20\r\nAccept: application/json\r\n");
            if (r.status == 200)
                return claudeUsageResponse(r.body);
            if (r.status == 429) {
                throttle = epoch() + max(300, r.retry);
                q.error = 3;
                return q;
            }
            if (r.status != 401 && r.status != 403) {
                q.error = 4;
                return q;
            }
        }
        q.error = 2;
        if (pass || epoch() - renewed < 900)
            break;
        auto cli = claudeCli();
        if (cli.empty())
            break;
        renewed = epoch();
        launchCli(cli, false);
    }
    return q;
}
bool busy[2]{};
// Authentication failures and rate limits keep their normal recovery paths.
struct QuotaRetry {
    LL due{};
    int attempt{};
    void result(int error,LL now) {
        constexpr LL delays[]={15000,45000,120000};
        due=0;
        if(error!=4) {attempt=0;return;}
        if(attempt<3) due=now+delays[attempt++];
    }
    bool ready(LL now) const {return due && now>=due;}
};
QuotaRetry quotaRetry[2];
void refresh(int who) {
    if (demo || testing || busy[who])
        return;
    quotaRetry[who].due=0;
    busy[who] = true;
    const bool statusLineOnly = who && pref.claudeStatusLine;
    thread([who, statusLineOnly] {
        Quota q;
        q.error = 4;
        try {
            q = statusLineOnly ? statusLine::read(epoch()) : query(who);
        } catch (...) {
        }
        post([who, statusLineOnly, q] {
            busy[who] = false;
            if (statusLineOnly != (who && pref.claudeStatusLine)) {
                refresh(who); // The source was switched in the meantime.
                return;
            }
            quotaRetry[who].result(q.error,ms());
            onQuota(who, q);
            if(quotaRetry[who].due && host) SetTimer(host,13,1000,nullptr);
        });
    }).detach();
}
// Desktop is read about every 20 seconds while its usage text is visible.
constexpr LL desktopFresh = 300;
constexpr LL railCacheSeconds = 30 * 60;
bool withinRailCache(const Limit &v, LL now) {
    return v.left >= 0 && v.at > 0 && now >= v.at && now - v.at < railCacheSeconds &&
           (!v.reset || v.reset > now);
}
// A period the rail may draw: a current reading from the API or from Desktop.
// Cached, unreported and expired periods are not shown as a live dial.
bool freshPeriod(const Limit &v, LL now) {
    if (v.left < 0 || (v.state != LimitState::Value && v.state != LimitState::Idle))
        return false;
    if (v.source == LimitSource::Desktop)
        return v.at > 0 && now >= v.at && now - v.at <= desktopFresh && (!v.reset || v.reset > now);
    return true;
}
// Merge one observation without touching the live UI or the history files.
// A successful partial response is authoritative, even if the previous value has time left.
bool mergeQuota(int who, const Quota &old, Quota &q, bool fallback, LL now) {
    if (fallback) {
        if (!old.error)
            return false;
        q.error = old.error;
    }
    if (!q.at)
        q.at = now;
    q.missingFiveCount = 0;
    q.missingFiveSince = 0;
    if (who == 1 && !q.error && q.period[0].state == LimitState::NotReported && q.period[1].left >= 0) {
        bool continuing = old.missingFiveCount && q.at >= old.at;
        q.missingFiveCount = continuing ? min(3, old.missingFiveCount + 1) : 1;
        q.missingFiveSince = continuing ? old.missingFiveSince : q.at;
    }
    for (int i = 0; i < 2; ++i) {
        auto &v = q.period[i];
        if (v.left >= 0 && v.state != LimitState::Cached) {
            if (fallback) {
                v.source = LimitSource::Desktop;
                v.state = LimitState::Value;
                v.at = q.at;
            }
            continue;
        }
        if (!q.error)
            continue;
        const auto &previous = old.period[i];
        LL acquired = previous.at ? previous.at : old.at;
        // Desktop reports one period at a time. A recent Desktop reading of the
        // other period stays current instead of turning into an expired cache.
        if (previous.source == LimitSource::Desktop && previous.state == LimitState::Value &&
            previous.left >= 0 && acquired > 0 && now >= acquired && now - acquired <= desktopFresh &&
            (!previous.reset || previous.reset > now)) {
            v = previous;
            continue;
        }
        // An older status line report stands in until something newer is known.
        if (v.left >= 0 && acquired <= v.at)
            continue;
        bool idle = previous.state == LimitState::Idle ||
                    (previous.state == LimitState::Cached && previous.cachedIdle);
        bool recentIdle = idle && !previous.reset && acquired > 0 && now >= acquired && now - acquired <= 5 * 3600;
        // A transport failure can interrupt an otherwise valid API reading
        // whose provider did not supply a reset. Never extend a known reset.
        bool recentUntimed = q.error == 4 && previous.source == LimitSource::Api && !previous.reset &&
                             withinRailCache(previous, now);
        if (previous.left < 0 || (previous.reset <= now && !recentIdle && !recentUntimed))
            continue;
        v = previous;
        v.at = acquired;
        v.cachedIdle = idle;
        v.state = LimitState::Cached;
    }
    return true;
}
void onQuota(int who, Quota q, bool fallback) {
    auto &old = quotas[who];
    LL now = epoch();
    if (!mergeQuota(who, old, q, fallback, now))
        return;
    old = q;
    auto &h = hist[who];
    auto weekly = q.period[1];
    if (weekly.left >= 0 && weekly.state != LimitState::Cached && (!q.error || fallback) &&
        (h.empty() || now - h.back().at >= 300 || (!fallback && h.back().left != weekly.left))) {
        h.push_back({now, weekly.left});
        erase_if(h, [&](Sample s) { return s.at < now - 604800; });
        J data = J::array();
        for (auto &s : h)
            data.push_back({{"RecordedAt", iso(s.at)}, {"RemainingPercent", s.left}});
        saveFile(storage / histories[who], data.dump());
    }
    if (!who && !q.error) {
        auto data = loadJson(storage / L"alerts.json");
        if (!data.is_object())
            data = J::object();
        for (int i = 0; i < 2; i++) {
            auto &v = q.period[i];
            const char *key = i ? "weekly" : "five-hour";
            if (v.left >= 0 && v.left <= 20 && v.reset > now && val(data, key) != v.reset) {
                data[key] = v.reset;
                saveFile(storage / L"alerts.json", data.dump());
                alert(L"Codex " + (i ? tr(L"Weekly", L"每週") : tr(L"5-hour", L"5 小時")) +
                          tr(L" limit low", L"額度即將用完"),
                      to_wstring(v.left) + L"% · " + date(v.reset));
            }
        }
    }
    refreshPanel();
    refreshTray();
}
