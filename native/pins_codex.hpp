#pragma once
#include <optional>
// Prefer the account sidebar projection. Older desktops use the bundled App Server.
// Never change a section or resume a thread. The caller owns the last good snapshot.
namespace codexPins {
struct Item {
    S id;
    W title;
};
struct Snapshot {
    bool valid = false;
    vector<Item> ordered;
    S sidebarScope;
    // Local thread metadata may lag behind a valid desktop sidebar projection.
    set<S> missing;
};

namespace detail {
// A partial result is never authoritative, including an empty first page with a broken cursor.
template <typename Request, typename Visit>
bool pages(Request &request, const char *method, J params, Visit visit) {
    constexpr size_t limit = 50;
    params["limit"] = limit;
    set<S> cursors;
    for (int page = 0; page < 40; ++page) {
        const J result = request(method, params);
        const J &data = field(result, "data"), &next = field(result, "nextCursor");
        if (!data.is_array() || data.size() > limit || !result.contains("nextCursor"))
            return false;
        for (const auto &row : data)
            if (!row.is_object() || !visit(row))
                return false;
        if (next.is_null())
            return true;
        S cursor = str(result, "nextCursor");
        if (cursor.empty() || cursor.size() > 1024 || !cursors.insert(cursor).second)
            return false;
        params["cursor"] = move(cursor);
    }
    return false;
}

template <typename Request> Snapshot collect(Request &request) {
    S section;
    auto findPinned = [&](const J &row) {
        if (!field(row, "name").is_string())
            return false;
        if (str(row, "name") != "Pinned")
            return true;
        // A user-defined section with the same name makes selection ambiguous.
        S id = str(row, "id");
        if (!nav::uuid(id) || (!section.empty() && section != id))
            return false;
        section = id;
        return true;
    };
    if (!pages(request, "threadSection/list", J::object(), findPinned) || section.empty())
        return {};

    Snapshot out;
    set<S> seen;
    auto addThread = [&](const J &row) {
        S id = str(row, "id");
        if (!nav::uuid(id) || str(field(row, "section"), "id") != section)
            return false;
        if (seen.insert(id).second) {
            // Never persist a preview of the user's prompt in place of a title.
            W title = clean(wide(str(row, "name")));
            if (title.empty())
                title = L"Codex · " + wide(id.substr(0, 8));
            out.ordered.push_back({move(id), move(title)});
        }
        return true;
    };
    J params{{"sectionId", section},
             {"sortKey", "section_position"},
             {"sortDirection", "asc"},
             {"useStateDbOnly", true},
             {"modelProviders", J::array()}};
    if (!pages(request, "thread/list", move(params), addThread))
        return {};
    out.valid = true;
    return out;
}

// One short-lived stdio server per refresh. Use a handle allowlist so an overlapping quota
// refresh cannot leave unrelated inherited pipes open in this process.
struct Server {
    Handle job, process, input, output;
    LL deadline = ms() + 8000;
    int serial = 0;
    size_t bytes = 0;
    S pending;

    ~Server() {
        input.close();
        if (process.h && running)
            WaitForSingleObject(process.h, 150);
        // The kill-on-close job owns only our server and its descendants, even on timeout.
    }
    bool start(const W &path) {
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        Handle childIn, childOut;
        Handle nil(CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0,
                               nullptr));
        if (nil.h == INVALID_HANDLE_VALUE || !CreatePipe(&childIn.h, &input.h, &sa, 16384) ||
            !CreatePipe(&output.h, &childOut.h, &sa, 65536) ||
            !SetHandleInformation(input.h, HANDLE_FLAG_INHERIT, 0) ||
            !SetHandleInformation(output.h, HANDLE_FLAG_INHERIT, 0))
            return false;
        job.h = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!job.h || !SetInformationJobObject(job.h, JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
            return false;
        STARTUPINFOEXW si{};
        si.StartupInfo.cb = sizeof(si);
        si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        si.StartupInfo.hStdInput = childIn.h;
        si.StartupInfo.hStdOutput = childOut.h;
        si.StartupInfo.hStdError = nil.h;
        HANDLE inherited[]{childIn.h, childOut.h, nil.h};
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        vector<BYTE> attributes(size);
        si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributes.data());
        W cmd = L"\"" + path + L"\" app-server";
        if (!size || !InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &size))
            return false;
        PROCESS_INFORMATION pi{};
        bool started = UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                                 inherited, sizeof(inherited), nullptr, nullptr) &&
                       CreateProcessW(path.c_str(), cmd.data(), nullptr, nullptr, TRUE,
                                      CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT, nullptr,
                                      storage.c_str(), &si.StartupInfo, &pi);
        DeleteProcThreadAttributeList(si.lpAttributeList);
        if (!started)
            return false;
        Handle primary(pi.hThread);
        process.h = pi.hProcess;
        if (!AssignProcessToJobObject(job.h, process.h)) {
            TerminateProcess(process.h, 1);
            return false;
        }
        return ResumeThread(primary.h) != DWORD(-1);
    }
    bool sendLine(const J &packet) {
        S line = packet.dump() + '\n';
        DWORD n = 0;
        return running && ms() < deadline && line.size() <= 8192 &&
               WriteFile(input.h, line.data(), DWORD(line.size()), &n, nullptr) && n == line.size();
    }
    J operator()(const char *method, const J &params) {
        ++serial;
        if (!sendLine({{"id", serial}, {"method", method}, {"params", params}}))
            return {};
        size_t offset = 0;
        while (running && ms() < deadline) {
            auto end = pending.find('\n', offset);
            if (end != S::npos) {
                J packet = parse(pending.substr(0, end));
                pending.erase(0, end + 1);
                offset = 0;
                if (!packet.is_object())
                    return {};
                if (packet.contains("method") || field(packet, "id") != serial)
                    continue;
                return packet.contains("error") ? J{} : field(packet, "result");
            }
            offset = pending.size();
            DWORD ready = 0, n = 0;
            if (!PeekNamedPipe(output.h, nullptr, 0, nullptr, &ready, nullptr))
                break;
            if (!ready) {
                if (WaitForSingleObject(process.h, 15) != WAIT_TIMEOUT)
                    break;
                continue;
            }
            char buf[16384];
            if (!ReadFile(output.h, buf, min<DWORD>(sizeof(buf), ready), &n, nullptr) || !n ||
                (bytes += n) > 8 * 1024 * 1024)
                break;
            pending.append(buf, n);
        }
        return {};
    }
};
} // namespace detail

#include "pins_sidebar.hpp"
Snapshot read(S previousScope = {}) {
    static mutex gate;
    unique_lock guard(gate, try_to_lock);
    if (!guard || !running || demo || testing)
        return {};
    try {
        auto sidebar = detail::sidebar(codexRoot, previousScope);
        if (sidebar) return move(*sidebar);
        W path = packaged();
        detail::Server server;
        if (path.empty() || !server.start(path))
            return {};
        J init{{"clientInfo", {{"name", "ai-monitor"}, {"title", "AIMonitor"}, {"version", "1.0.0"}}},
               {"capabilities", {{"experimentalApi", true}}}};
        if (!server("initialize", init).is_object() || !server.sendLine({{"method", "initialized"}}))
            return {};
        return detail::collect(server);
    } catch (...) {
        return {};
    }
}
} // namespace codexPins
