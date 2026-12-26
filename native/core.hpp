#pragma once
#define UNICODE
#define _UNICODE
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <commdlg.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <dpapi.h>
#include <wincrypt.h>
#pragma comment(lib,"crypt32.lib")
#include <mmsystem.h>
#include <shellscalingapi.h>
#include <appmodel.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <uiautomation.h>
#include <wrl/client.h>
#include <filesystem>
#include <algorithm>
#include <charconv>
#include <chrono>
#include <thread>
#include <atomic>
#include <mutex>
#include <fstream>
#include <map>
#include <set>
#include <deque>
#include <format>
#include <functional>
#include <random>
#include <cmath>
#include <memory>
#include <sstream>
#include "vendor/json.hpp"
#include "vendor/zstd.h"
using namespace std;
namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;
using J = nlohmann::json;
using W = wstring;
using S = string;
using LL = long long;
using namespace std::chrono_literals;
constexpr double pi = 3.141592653589793;
LL ms() {
    return GetTickCount64();
}
LL epoch() {
    return time(nullptr);
}
HINSTANCE inst = GetModuleHandleW(nullptr);
HWND host{}, panel{};
fs::path home, exe, storage, codexRoot, claudeRoot;
bool demo = false, testing = false;
atomic<bool> running = true, watching = true;
atomic<int> scanId = 0;
constexpr UINT DISPATCH = WM_APP + 3, TRAY = WM_APP + 4;
// Only the UI thread owns tray, panel and companion state. Keep callbacks out of window messages.
mutex queueLock;
deque<function<void()>> posted;
void post(function<void()> fn) {
    lock_guard guard(queueLock);
    if (!running)
        return;
    posted.push_back(move(fn));
    if (posted.size() == 1 && !PostMessageW(host, DISPATCH, 0, 0))
        posted.pop_back();
}
void dispatch() {
    deque<function<void()>> tasks;
    {
        lock_guard guard(queueLock);
        tasks.swap(posted);
    }
    for (auto &task : tasks)
        if (running)
            task();
}
W wide(string_view s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    W r(n, 0);
    if (n)
        MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), r.data(), n);
    return r;
}
S utf(wstring_view s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    S r(n, 0);
    if (n)
        WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), r.data(), n, nullptr, nullptr);
    return r;
}
W env(const wchar_t *key) {
    wchar_t buf[32768] = {};
    DWORD n = GetEnvironmentVariableW(key, buf, 32768);
    return n && n < 32768 ? buf : L"";
}
W lower(W s) {
    for (auto &c : s)
        c = towlower(c);
    return s;
}
W clean(W s, size_t cap = 170) {
    W r;
    bool space = true;
    for (auto c : s) {
        if (iswspace(c) || c < 32) {
            if (!space)
                r += L" ";
            space = true;
        } else {
            r += c;
            space = false;
        }
        if (r.size() >= cap)
            break;
    }
    if (!r.empty() && (r.back() == ' ' || IS_HIGH_SURROGATE(r.back())))
        r.pop_back();
    return r;
}
W num(LL n) {
    if (n < 0)
        return L"—";
    auto s = to_wstring(n);
    for (int i = int(s.size()) - 3; i > 0; i -= 3)
        s.insert(i, L",");
    return s;
}
J parse(const S &s) {
    return J::parse(s, nullptr, false);
}
const J &field(const J &j, const char *key) {
    static const J nil;
    auto it = j.find(key);
    return it == j.end() ? nil : *it;
}
S str(const J &j, const char *k, S fallback = "") {
    auto &v = field(j, k);
    return v.is_string() ? v.get<S>() : fallback;
}
LL val(const J &j, const char *k, LL d = 0) {
    auto &v = field(j, k);
    return v.is_number() ? v.get<LL>() : d;
}
bool flag(const J &j, const char *k, bool d = false) {
    auto &v = field(j, k);
    return v.is_boolean() ? v.get<bool>() : d;
}
S readFile(const fs::path &p) {
    ifstream f(p, ios::binary);
    return S(istreambuf_iterator<char>(f), {});
}
bool saveFile(const fs::path &p, const S &s) {
    // A failed rename (for example a locked settings file) must not leave
    // a partial write behind or remove another writer's staging file.
    static atomic<unsigned> serial{};
    auto t = p;
    t += format(L".tmp.{}.{}.{}", GetCurrentProcessId(), ms(), ++serial);
    HANDLE h = CreateFileW(t.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    DWORD written = 0;
    bool ok = s.size() <= MAXDWORD && WriteFile(h, s.data(), DWORD(s.size()), &written, nullptr) &&
              written == s.size();
    if (CloseHandle(h) && ok && MoveFileExW(t.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    DeleteFileW(t.c_str());
    return false;
}
J loadJson(const fs::path &p) {
    auto j = parse(readFile(p));
    return j.is_discarded() ? J() : j;
}
LL isoTime(S s) {
    tm t{};
    int h = 0, m = 0;
    char sign = 0;
    if (sscanf_s(s.c_str(), "%d-%d-%dT%d:%d:%d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min,
                 &t.tm_sec) != 6)
        return 0;
    t.tm_year -= 1900;
    t.tm_mon--;
    auto pos = s.find_first_of("+-", 19);
    if (pos != S::npos) {
        sign = s[pos];
        sscanf_s(s.c_str() + pos + 1, "%d:%d", &h, &m);
    }
    return _mkgmtime64(&t) - (sign == '-' ? -1 : 1) * (h * 3600 + m * 60);
}
W date(LL sec, const wchar_t *fmt = L"%m/%d %H:%M", bool utc = false) {
    if (sec <= 0)
        return L"—";
    tm t{};
    if (utc)
        gmtime_s(&t, &sec);
    else
        localtime_s(&t, &sec);
    wchar_t buf[96] = {};
    wcsftime(buf, 96, fmt, &t);
    return buf;
}
S iso(LL t) {
    return utf(date(t, L"%Y-%m-%dT%H:%M:%SZ", true));
}
struct Prefs {
    bool integratedChat = true, resultPinned = true;
    int resultWidth = 746, resultHeight = 614;
    bool light = true, pets = true, sound = true, navigate = true, autoCheck = true;
    bool tokenBar = false, barAutoHide = false, barQuota = false;
    bool syncCodexPins = true, syncClaudeCodePins = false;
    bool claudeStatusLine = false; // Claude limits come from Claude Code's status line.
    int alpha = 75, lang = 0, limit = 10;
    int trayView = 0; // 0 both, 1 Codex, 2 Claude. Presentation only.
    S notified;
};
Prefs pref;
bool zh() {
    return pref.lang == 2 ||
           (!pref.lang && (GetUserDefaultUILanguage() == 0x404 || GetUserDefaultUILanguage() == 0xc04));
}
W tr(const wchar_t *a, const wchar_t *b) {
    return zh() ? b : a;
}
bool savePrefs() {
    return saveFile(storage / L"panel-appearance.json", J{{"Light", pref.light},
                                                          {"Opacity", pref.alpha},
                                                          {"Language", pref.lang},
                                                          {"DesktopCompanions", pref.pets},
                                                          {"CompanionSounds", pref.sound},
                                                          {"IntegratedChat", pref.integratedChat},
                                                          {"TaskResultPinned", pref.resultPinned},
                                                          {"TaskResultWidth", pref.resultWidth},
                                                          {"TaskResultHeight", pref.resultHeight},
                                                          {"OpenConversation", pref.navigate},
                                                          {"TokenBar", pref.tokenBar},
                                                          {"TrayView", pref.trayView},
                                                          {"BarAutoHide", pref.barAutoHide},
                                                          {"BarQuota", pref.barQuota},
                                                          {"SyncCodexPins", pref.syncCodexPins},
                                                          {"SyncClaudeCodePins", pref.syncClaudeCodePins},
                                                          {"ClaudeStatusLine", pref.claudeStatusLine},
                                                          {"IdleCompanionLimit", pref.limit}}
                                                            .dump()) &&
           saveFile(storage / L"updates.json",
                    J{{"Automatic", pref.autoCheck}, {"Notified", pref.notified}}.dump());
}
struct Sample {
    LL at;
    int left;
};
enum class LimitState { Unknown, Value, Idle, NotReported, Cached };
enum class LimitSource { Unknown, Api, Desktop, StatusLine };
struct Limit {
    int left = -1;
    LL reset = 0;
    LimitState state = left < 0 ? LimitState::Unknown : LimitState::Value;
    LL at = 0; // When this period was observed, independent of subsequent failed queries.
    LimitSource source = LimitSource::Unknown;
    bool cachedIdle = false; // A second failure must not renew or discard a cached idle window.
    bool roundedToZero = false; // A provider may still report a positive fraction below 1%.
};
struct Quota {
    Limit period[2];
    LL at = 0;
    int error = 0;
    int missingFiveCount = 0;
    LL missingFiveSince = 0;
    bool persistentMissingFive() const {
        return missingFiveCount >= 3 && at - missingFiveSince >= 15 * 60;
    }
    bool weeklyExhausted() const {
        return period[1].left == 0 && !period[1].roundedToZero;
    }
};
Quota quotas[2];
vector<Sample> hist[2];
const wchar_t *histories[] = {L"usage-history.json", L"claude-usage-history.json"};
void initData(bool galleryDemo) {
    wchar_t path[32768];
    GetModuleFileNameW(nullptr, path, 32768);
    exe = path;
    home = env(L"USERPROFILE");
    codexRoot = env(L"CODEX_HOME");
    if (codexRoot.empty())
        codexRoot = home / L".codex";
    claudeRoot = env(L"CLAUDE_CONFIG_DIR");
    if (claudeRoot.empty())
        claudeRoot = home / L".claude";
    fs::path base = env(L"LOCALAPPDATA");
    storage = base / L"AiMonitorNative";
    if (demo || testing) {
        // The packaged gallery demos follow Windows without accessing saved preferences.
        pref.lang = galleryDemo ? 0 : 2;
        pref.light = false;
        return;
    }
    error_code ec;
    fs::create_directories(storage, ec);
    for (auto n : {L"panel-appearance.json", histories[0], histories[1], L"updates.json", L"alerts.json"}) {
        if (!fs::exists(storage / n, ec))
            fs::copy_file(base / L"AiMonitor" / n, storage / n, fs::copy_options::skip_existing, ec);
    }
    DWORD theme = 1, size = 4;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &theme, &size);
    J j = loadJson(storage / L"panel-appearance.json");
    pref.light = flag(j, "Light", theme != 0);
    pref.alpha = clamp(int(val(j, "Opacity", 75)), 20, 100);
    pref.lang = clamp(int(val(j, "Language")), 0, 2);
    pref.pets = flag(j, "DesktopCompanions", true);
    pref.integratedChat = flag(j, "IntegratedChat", true);
    pref.resultPinned = flag(j,"TaskResultPinned",true);
    pref.resultWidth = clamp(int(val(j,"TaskResultWidth",746)),460,16384);
    pref.resultHeight = clamp(int(val(j,"TaskResultHeight",614)),380,16384);
    pref.navigate = flag(j, "OpenConversation", true);
    pref.tokenBar = flag(j, "TokenBar");
    auto trayView = val(j, "TrayView");
    pref.trayView = trayView == 1 || trayView == 2 ? int(trayView) : 0;
    pref.barAutoHide = flag(j, "BarAutoHide");
    pref.barQuota = flag(j, "BarQuota");
    pref.syncCodexPins = flag(j, "SyncCodexPins", true);
    pref.syncClaudeCodePins = flag(j, "SyncClaudeCodePins");
    pref.claudeStatusLine = flag(j, "ClaudeStatusLine");
    pref.sound = flag(j, "CompanionSounds", true);
    pref.limit = clamp(int(val(j, "IdleCompanionLimit", 10)), 1, 30);
    auto u = loadJson(storage / L"updates.json");
    pref.autoCheck = flag(u, "Automatic", true);
    pref.notified = str(u, "Notified");
    for (int i = 0; i < 2; i++)
        for (auto &p : loadJson(storage / histories[i])) {
            auto when = isoTime(str(p, "RecordedAt"));
            if (when >= epoch() - 604800)
                hist[i].push_back({when, clamp(int(val(p, "RemainingPercent")), 0, 100)});
        }
    watching = pref.pets || pref.tokenBar;
}
struct Tokens {
    LL in = 0, cache = 0, out = 0, reason = 0, total = 0, write = 0;
    bool hasBreakdown() const { return in + out == total; }
    Tokens operator+(Tokens b) const {
        return {in + b.in, cache + b.cache, out + b.out, reason + b.reason, total + b.total, write + b.write};
    }
    Tokens operator-(Tokens b) const {
        return {in - b.in, cache - b.cache, out - b.out, reason - b.reason, total - b.total, write - b.write};
    }
};
// The history index references the original user message; the text stays in memory.
struct PromptSource {
    fs::path path;
    uintmax_t size;
    fs::file_time_type modified;
    bool claude;
};
struct PromptRef {
    shared_ptr<const PromptSource> source;
    uint64_t offset;
    S digest;
    W text;
    bool requested = false;
};
// Elapsed times from live events and the monotonic clock are milliseconds.
// Persisted task timestamps are Unix seconds. Convert at the history boundary.
W taskElapsed(LL durationMs) {
    if (durationMs < 0) return L"—";
    if (durationMs < 1000) return L"<1s";
    const LL s = durationMs / 1000;
    if (s >= 3600) return format(L"{}h {}m {}s", s / 3600, s / 60 % 60, s % 60);
    if (s >= 60) return format(L"{}m {}s", s / 60, s % 60);
    return to_wstring(s) + L"s";
}
struct TaskRow {
    S id, parent;
    W prompt;
    LL end = 0;
    Tokens used, child;
    bool known = false;
    S session;
    LL began = 0;
    bool failed = false, waiting = false, partialUsage = false;
    size_t sequence = 0;
    uint64_t promptOffset = 0;
    shared_ptr<PromptRef> deferred;
    S creationId;
    bool delegated = false;
    // Claude only: other conversations that contain a copy of this turn. A
    // branch starts with the earlier records of the original.
    vector<S> copies;
    LL durationMs() const {
        if (began <= 0 || end < began || end - began > LLONG_MAX / 1000) return -1;
        return (end - began) * 1000;
    }
    // A measured helper cost is a lower bound even when the main turn has no usage.
    LL measured() const { return known ? used.total + child.total : child.total > 0 ? child.total : -1; }
    bool lowerBound() const { return known ? partialUsage : child.total > 0; }
};
vector<TaskRow> rows[2];
bool scanning = false;
int unread[2]{};
enum Phase {
    Begin,
    Work,
    Guide,
    Wait,
    Done,
    Fail,
    Abort,
    ChatEnd,
    Detach
};
#include "navigation_target.hpp"
struct ContextInfo {
    W model;
    LL used=-1, capacity=0;
    // Claude only; see context_claude.hpp. capacity is the denominator that
    // basis names, limit the model's own maximum. compacted: the previous
    // reading is void and the next request has not been logged yet.
    enum class Basis { None, Setting, History, Default, Model, Full };
    struct Compact {
        LL at=0, tokens=0;
        W model;
        bool operator==(const Compact &) const = default;
    };
    Basis basis=Basis::None;
    bool claude=false, compacted=false;
    LL limit=0, at=0;
    int samples=0;
    S session, version, request;
    vector<Compact> compacts;
    bool operator==(const ContextInfo &) const = default;
    void remember(const Compact &v) {
        if (find(compacts.begin(),compacts.end(),v)!=compacts.end()) return;
        auto it=upper_bound(compacts.begin(),compacts.end(),v,[](auto &a,auto &b){return a.at<b.at;});
        compacts.insert(it,v);
        if (compacts.size()>20) compacts.erase(compacts.begin());
    }
    void observe(const J &p) {
        const auto &info=field(p,"info");
        auto id=str(p,"model",str(field(p,"thread_settings"),"model"));
        if (!id.empty()) model=wide(id);
        LL size=val(info,"model_context_window",val(p,"model_context_window"));
        if (size>0) capacity=size;
        LL n=val(field(info,"last_token_usage"),"total_tokens",-1);
        if (n>=0) used=n;
    }
    W display() const {
        if (used<0 || capacity<=0) return L"Context window   —";
        return L"Context window   "+num(used)+L" / "+num(capacity)+L"  ·  "+to_wstring(lround(clamp(100.*used/capacity,0.,100.)))+L"%";
    }
};
struct Query {
    S id;
    W title;
    vector<W> options;
    bool operator==(const Query &) const = default;
};
struct Event {
    int who;
    Phase phase;
    S id, parent, conversation;
    W summary;
    LL tokens = -1, duration = -1;
    nav::Target target;
    Tokens reported;
    W task;
    fs::path transcript;
    Query query;
    ContextInfo context;
    W update;
    LL updateAt{};
    bool revision = false; // Same Claude result, never a second completion.
};
void activity(Event e);
void refreshPanel();
void refreshTray();
void onQuota(int who, Quota q, bool fallback = false);
void alert(W title, W body);
void openLink(W url) {
    ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
RECT workArea(POINT p) {
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &mi);
    return mi.rcWork;
}
float dpiAt(POINT p) {
    UINT x = 96, y = 96;
    GetDpiForMonitor(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), MDT_EFFECTIVE_DPI, &x, &y);
    return x / 96.f;
}
POINT cursor() {
    POINT p{};
    GetCursorPos(&p);
    return p;
}
bool intersects(RECT a, RECT b) {
    RECT o{};
    return IntersectRect(&o, &a, &b);
}
int rnd(int n) {
    static mt19937 gen((unsigned)ms());
    return gen() % n;
}
struct Handle {
    HANDLE h = nullptr;
    Handle() = default;
    Handle(HANDLE a) : h(a) {}
    Handle(const Handle &) = delete;
    void close() {
        if (h && h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
        h = nullptr;
    }
    ~Handle() { close(); }
};
// For a small file that another program rewrites or deletes at any time. Reading
// it must not get in the way, and a half-written file is the same as none.
J loadShared(const fs::path &p, size_t limit) {
    Handle file(CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    LARGE_INTEGER size{};
    if (file.h == INVALID_HANDLE_VALUE || !GetFileSizeEx(file.h, &size) || size.QuadPart > LL(limit))
        return {};
    S bytes(size_t(size.QuadPart), '\0');
    DWORD n = 0;
    if (!ReadFile(file.h, bytes.data(), DWORD(bytes.size()), &n, nullptr))
        return {};
    bytes.resize(n);
    auto j = parse(bytes);
    return j.is_discarded() ? J() : j;
}
struct Resource {
    BYTE *data;
    DWORD size;
};
Resource res(int id) {
    auto r = FindResourceW(inst, MAKEINTRESOURCE(id), RT_RCDATA);
    if (!r)
        throw runtime_error("resource");
    return {(BYTE *)LockResource(LoadResource(inst, r)), SizeofResource(inst, r)};
}
bool copyText(const W &text) {
    if (text.empty()) return false;
    size_t n = (text.size() + 1) * sizeof(wchar_t);
    auto mem = GlobalAlloc(GMEM_MOVEABLE, n);
    if (!mem) return false;
    void *p = GlobalLock(mem);
    if (!p) { GlobalFree(mem);return false; }
    memcpy(p, text.c_str(), n);
    GlobalUnlock(mem);
    if (!OpenClipboard(panel)) { GlobalFree(mem);return false; }
    bool ok=EmptyClipboard() && SetClipboardData(CF_UNICODETEXT,mem);
    if(!ok) GlobalFree(mem);
    CloseClipboard();
    return ok;
}
