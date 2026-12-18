#pragma once
namespace creator::jobs {
struct Ticket {
    W id;
    int who = 0, plan = 0, bits = 0;
    bool image = false;
    LL created = 0, total = -1, stamp = 0;
    int poses = -1;
    S session, anchor;
    LL cutoff = 0, failedCost = 0;
    int failures = 0, turns = 0;
    bool manual = false, cancelled = false, waiting = false, live = false, incomplete = false, checking = false,
         closed = false;
    unsigned revisions[2]{};
    bool settled() const { return cutoff > 0 && !live && !incomplete && !anchor.empty() && total >= 0; }

    fs::path dir() const { return storage / L"Creations" / id; }
    fs::path output() const { return dir() / L"output" / L"companion.aimon-pet"; }
    W tag() const { return L"[AIMonitor-" + id + L"]"; }
};
vector<Ticket> list;
fs::path indexPath() {
    return storage / (demo ? L"creator-demo.json" : L"creator-jobs.json");
}
void save() {
    if (testing)
        return;
    J record = J::array();
    for (auto &t : list)
        record.push_back({{"id", utf(t.id)},
                          {"who", t.who},
                          {"plan", t.plan},
                          {"bits", t.bits},
                          {"image", t.image},
                          {"created", t.created},
                          {"total", t.total},
                          {"session", t.session},
                          {"anchor", t.anchor},
                          {"cutoff", t.cutoff},
                          {"failures", t.failures},
                          {"failedCost", t.failedCost},
                          {"turns", t.turns},
                          {"manual", t.manual},
                          {"cancelled", t.cancelled},
                          {"waiting", t.waiting},
                          {"live", t.live},
                          {"incomplete", t.incomplete},
                          {"closed", t.closed}});
    require(saveFile(indexPath(), record.dump()), "Cannot persist creation history");
}
void restoreJobs() {
    static bool loaded = false;
    if (loaded || testing)
        return;
    loaded = true;
    auto entries = loadJson(indexPath());
    if (!entries.is_array())
        return;
    for (auto &j : entries) {
        if (!j.is_object())
            continue;
        auto id = wide(str(j, "id"));
        if (id.size() != 16 || id.find_first_not_of(L"0123456789abcdef") != W::npos)
            continue;
        Ticket t{id,
                 int(val(j, "who")),
                 int(val(j, "plan")),
                 int(val(j, "bits")),
                 flag(j, "image"),
                 val(j, "created"),
                 val(j, "total")};
        t.session = str(j, "session");
        t.anchor = str(j, "anchor");
        t.cutoff = val(j, "cutoff");
        t.failures = int(val(j, "failures"));
        t.failedCost = val(j, "failedCost");
        t.turns = int(val(j, "turns"));
        t.manual = flag(j, "manual");
        t.cancelled = flag(j, "cancelled");
        t.waiting = flag(j, "waiting");
        t.live = flag(j, "live");
        t.incomplete = flag(j, "incomplete");
        t.closed = flag(j, "closed");
        if (t.who >= -1 && t.who <= 1 && t.plan >= 0 && t.plan <= 3 && t.bits >= 0 && t.bits < 512)
            list.push_back(t);
        if (list.size() == 60)
            break;
    }
}
W brief(const Ticket &t, bool cn) {
    W path = t.dir().wstring();
    W s = t.tag() + (cn ? L" 請在此資料夾製作 AIMonitor 精靈模組，先閱讀 "
                        : L" Create an AIMonitor companion in this folder. Read ");
    s += L"\"" + path + L"\\request.md\"";
    if (t.image)
        s += (cn ? L" 並使用參考圖 \"" : L" and use reference image \"") + path + L"\\reference.png\"";
    return s +
           (cn ? L"。依照規格製作，將模組存為 "
                 L"output\\companion.aimon-pet。只在該資料夾內寫入，如無法存取請先詢問我。"
               : L". Follow the specification and save output\\companion.aimon-pet. Write only within this "
                 L"folder. Ask me if access is unavailable.") +
           reportPath(cn);
}
Ticket prepare(int who, int plan, int bits, bool cn, const W &prompt, const Sprite *photo) {
    unsigned long long nonce{};
    require(BCryptGenRandom(nullptr, (PUCHAR)&nonce, sizeof nonce, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0,
            "Random ID");
    Ticket t{format(L"{:016x}", nonce), who, plan, bits, photo != nullptr, epoch()};
    auto dir = t.dir();
    fs::create_directories(dir.parent_path());
    require(fs::create_directory(dir) && fs::create_directory(dir / L"output"), "Cannot create workspace");
    auto put = [&](W name, const S &data) {
        auto p = dir / name;
        fs::create_directories(p.parent_path());
        require(saveFile(p, data), "Cannot save workspace");
    };
    if (photo) {
        require(photo->w > 0, "Missing image");
        put(L"reference.png", reference::encode(*photo));
    }
    W note = cn ? L"\r\n\r\n本機交付方式：請在本資料夾內製作，將完成的模組存為 "
                  L"output/companion.aimon-pet，總覽圖與替代動作報告也放入 output/。"
                : L"\r\n\r\nWork in this folder. Deliver output/companion.aimon-pet, a contact sheet and a "
                  L"fallback report under output/.";
    if (photo)
        note += cn ? L" 附圖為同目錄的 reference.png。" : L" The attached image is reference.png in this folder.";
    put(L"request.md", utf(prompt + note));
    put(L"draft.txt", utf(brief(t, cn)));
    for (auto &[name, j] : references())
        put(wide(name), j.dump(2));
    return t;
}
W marker(const W &text) {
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
auto order(const TaskRow &row) {
    return tuple(row.began, row.sequence, row.id);
}
const TaskRow *first(const Ticket &t, const vector<TaskRow> &tasks) {
    const TaskRow *result = nullptr;
    for (auto &r : tasks) {
        if (!r.parent.empty() || r.session.empty() || !r.began || r.began < t.created - 2 ||
            (t.cutoff && r.began > t.cutoff))
            continue;
        if (!t.anchor.empty() && (r.id != t.anchor || t.session != r.session))
            continue;
        if (marker(r.prompt) != t.tag())
            continue;
        if (!result || order(r) < order(*result))
            result = &r;
    }
    return result;
}
// Rebuild on a complete scan, never from the panel's partial history.
bool reconcile(Ticket &t, const vector<TaskRow> &tasks, int provider) {
    if (t.cancelled || (t.who != -1 && t.who != provider))
        return false;
    auto root = first(t, tasks);
    if (!root)
        return false;
    Ticket previous = t;
    t.session = root->session;
    t.anchor = root->id;
    t.who = provider;
    const TaskRow *next = nullptr;
    for (auto &r : tasks) {
        if (r.session != t.session || !r.parent.empty() || order(r) <= order(*root))
            continue;
        auto id = marker(r.prompt);
        if (!id.empty() && id != t.tag() && (!next || order(r) < order(*next)))
            next = &r;
    }
    if (next && (!t.cutoff || next->began < t.cutoff)) {
        t.cutoff = next->began;
        t.closed = true;
    }
    t.total = -1;
    t.failedCost = 0;
    t.failures = t.turns = 0;
    t.incomplete = t.waiting = t.live = false;
    set<S> counted;
    for (auto &r : tasks) {
        if (!r.parent.empty() || r.session != t.session || order(r) < order(*root) ||
            (next && order(r) >= order(*next)) || (t.cutoff && r.began > t.cutoff) || !counted.insert(r.id).second)
            continue;
        bool failed = r.failed;
        if (!r.end) {
            t.live = true;
            t.waiting |= r.waiting;
        }
        if (failed)
            t.failures++;
        t.turns++;
        if (!r.known || r.partialUsage)
            t.incomplete = true;
        if (!r.known && !r.child.total)
            continue;
        LL amount = r.used.total + r.child.total;
        t.total = max(0LL, t.total) + amount;
        if (failed)
            t.failedCost += amount;
    }
    return t.session != previous.session || t.anchor != previous.anchor || t.total != previous.total ||
           t.failedCost != previous.failedCost || t.failures != previous.failures || t.live != previous.live ||
           t.waiting != previous.waiting || t.incomplete != previous.incomplete || t.turns != previous.turns ||
           t.cutoff != previous.cutoff || t.closed != previous.closed;
}
W state(const Ticket &t) {
    if (t.cancelled)
        return tr(L"Cancelled", L"已取消");
    if (t.checking)
        return tr(L"Checking", L"驗證中");
    if (t.poses == -2)
        return tr(L"Invalid pack", L"等待修正");
    if (t.poses >= 0)
        return tr(L"Verified ", L"驗證通過 ") + to_wstring(t.poses) + L"/37";
    if (t.closed)
        return tr(L"Tracking ended", L"已結算");
    if (t.anchor.empty())
        return t.manual ? tr(L"Manual paste", L"等待手動貼上") : tr(L"Draft", L"等待送出");
    if (t.waiting)
        return tr(L"Needs input", L"等待引導");
    if (t.live)
        return tr(L"Working", L"製作中");
    if (t.failures == t.turns)
        return tr(L"Retry needed", L"等待重試");
    return tr(L"Awaiting file", L"等待成品");
}
LL modified(const Ticket &t) {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if (!GetFileAttributesExW(t.output().c_str(), GetFileExInfoStandard, &a))
        return 0;
    auto ft = (uint64_t(a.ftLastWriteTime.dwHighDateTime) << 32) | a.ftLastWriteTime.dwLowDateTime;
    return clamp(LL(ft / 10000000) - 11644473600LL, t.created, max(t.created, epoch()));
}
// One user-reported model configuration per provider. Job logs do not
// reliably identify model/effort, so keep local totals separate.
struct TokenBreakdown {
    LL input, output, total;
};
struct ModelReference {
    const wchar_t *label;
    LL tokens, output;
    LL project(int poses) const {
        // Heuristic: one quarter setup/validation, remaining work per pose.
        return LL(round(tokens * (.25 + .75 * clamp(poses, 1, 37) / 37.) / 1000.)) * 1000;
    }
    TokenBreakdown breakdown(int poses, bool measured) const {
        // For projections keep the observed provider-specific output share.
        // Round to hundreds and take the residual so the displayed values add up.
        LL total = measured ? tokens : project(poses);
        LL generated = measured ? output : llround(double(total) * output / tokens / 100.) * 100;
        return {total - generated, generated, total};
    }
};
// Input includes cached tokens. Codex totals include the linked child turns.
constexpr ModelReference benchmarks[] = {{L"GPT-6.3 Astra medium", 873528, 9530},
                                         {L"Opus 5.5 medium", 2117665, 54626}};
bool measured(int plan, int bits, bool image) {
    return image && plan == 2 && bits == 511;
}
W history(int who, int plan, int bits, bool image) {
    vector<LL> samples;
    for (auto &t : list)
        if (t.who == who && t.plan == plan && t.bits == bits && t.image == image && t.total > 0 && t.poses >= 0 &&
            t.settled() && !t.cancelled && !t.failures)
            samples.push_back(t.total);
    if (samples.empty())
        return {};
    if (samples.size() == 1)
        return num(samples.front()) + L" (1)";
    sort(samples.begin(), samples.end());
    auto compact = [](LL n) {
        return n < 1000      ? to_wstring(n)
               : n < 1000000 ? format(L"{:.1f}k", n / 1000.)
                             : format(L"{:.1f}M", n / 1000000.);
    };
    return compact(samples.front()) + L"–" + compact(samples.back()) + L" (" + to_wstring(samples.size()) + L")";
}
int validate(fs::path file) {
    Project p;
    p.load(file);
    return int(keys.size() - p.report["missing"].size());
}
LL stamp(const Ticket &t) {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    for (auto &p : {t.dir(), t.output().parent_path(), t.output()})
        if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a) ||
            (a.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
            return 0;
    if (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        return 0;
    return ((LL(a.ftLastWriteTime.dwHighDateTime) << 32) | a.ftLastWriteTime.dwLowDateTime) ^ a.nFileSizeLow;
}
void tick() {
    if (testing || manager::processing)
        return;
    restoreJobs();
    if (list.empty())
        return;
    static future<int> check;
    static W pending;
    static LL checking = 0, lastScan = 0, last = 0;
    if (ms() - last < 1800)
        return;
    last = ms();
    bool changed = false, refresh = false;
    if (check.valid() && check.wait_for(0ms) == future_status::ready) {
        int n = check.get();
        for (auto &t : list)
            if (t.id == pending) {
                t.checking = false;
                if (t.cancelled || stamp(t) != checking)
                    continue;
                if (n >= 0 && !t.cutoff) {
                    t.cutoff = modified(t);
                    changed = refresh = true;
                    t.revisions[0] = t.revisions[1] = 0;
                }

                t.poses = n;
                t.stamp = checking;
                if (n >= 0 && refresh && !demo)
                    alert(L"AI Monitor", tr(L"Companion verified. Review it in Create & share.",
                                            L"精靈驗證通過，請到「創作與分享」查看。"));
            }
    }
    for (auto &t : list) {
        if (t.cancelled)
            continue;
        if (!demo) {
            int who = t.who;
            if (who == -1 && logs::revision[0] && logs::revision[1] &&
                (t.revisions[0] != logs::revision[0] || t.revisions[1] != logs::revision[1])) {
                auto a = first(t, logs::ledger[0]), b = first(t, logs::ledger[1]);
                if (a || b)
                    who = !a ? 1 : !b ? 0 : int(b->began < a->began);
                else {
                    t.revisions[0] = logs::revision[0];
                    t.revisions[1] = logs::revision[1];
                }
            }
            if (who >= 0 && (t.who == -1 || t.revisions[who] != logs::revision[who])) {
                t.revisions[who] = logs::revision[who];
                changed |= reconcile(t, logs::ledger[who], who);
            }
        }
        auto version = stamp(t);
        if (t.stamp == version)
            continue;
        t.poses = -1;
        if (!version) {
            t.stamp = 0;
            continue;
        }
        if (check.valid())
            continue;
        t.checking = true;
        checking = version;
        pending = t.id;
        check = async(launch::async, [file = t.output()] {
            if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
                return -2;
            int result = -2;
            try {
                verify(
                    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)));
                deferTextures = true;
                result = validate(file);
            } catch (...) {
            }
            wic.Reset();
            CoUninitialize();
            return result;
        });
    }
    if (changed)
        save();
    if (!demo && !scanning) {
        static unsigned observed = 0;
        unsigned updates = logs::changeId.load();
        bool pendingTask = false, unbound = false;
        for (auto &t : list)
            if (!t.cancelled) {
                if (t.anchor.empty())
                    unbound = true;
                else if (!t.settled())
                    pendingTask = true;
            }
        if (refresh ||
            ((pendingTask || unbound) && (!lastScan || (updates != observed && ms() - lastScan > 10000) ||
                                          ms() - lastScan > (pendingTask ? 60000 : 180000)))) {
            observed = updates;
            lastScan = ms();
            logs::scan();
        }
    }
}
} // namespace creator::jobs
