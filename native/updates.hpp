#pragma once
namespace updates {
struct Release {
    S tag, digest;
    LL size = 0;
};
Release next;
bool busy = false;
S hash(const S &bytes) {
    BCRYPT_ALG_HANDLE alg{};
    BYTE out[32]{};
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0))
        return {};
    auto err = BCryptHash(alg, nullptr, 0, (PUCHAR)bytes.data(), (ULONG)bytes.size(), out, 32);
    BCryptCloseAlgorithmProvider(alg, 0);
    if (err)
        return {};
    S s = "sha256:";
    for (auto v : out)
        s += format("{:02x}", v);
    return s;
}
Release decode(const J &j) {
    auto tag = str(j, "tag_name");
    if (flag(j, "prerelease") || flag(j, "draft") || tag.empty())
        return {};
    unsigned a, b, c;
    char tail;
    if (sscanf_s(tag.c_str(), "v%u.%u.%u%c", &a, &b, &c, &tail, 1) != 3 || format("v{}.{}.{}", a, b, c) != tag ||
        tuple(a, b, c) <= tuple(0u, 5u, 1u))
        return {};
    for (auto &v : field(j, "assets")) {
        auto d = str(v, "digest");
        auto size = val(v, "size");
        if (str(v, "name") == "AIMonitor-win-x64.exe" && d.starts_with("sha256:") && d.size() == 71 && size > 0 &&
            size < 128 * 1024 * 1024)
            return {tag, d, size};
    }
    return {};
}
void install();
void offer(const Release &r) {
    W title = L"AI Monitor " + wide(r.tag);
    W msg = tr(L"A new native release is available.", L"已有新版 AI Monitor 原生程式可供下載。");
    W now = tr(L"Update and restart", L"更新並重新啟動"), later = tr(L"Later", L"稍後再說");
    TASKDIALOG_BUTTON buttons[] = {{101, now.c_str()}, {102, later.c_str()}};
    TASKDIALOGCONFIG cfg{sizeof(cfg)};
    cfg.hwndParent = host;
    cfg.pszWindowTitle = L"AI Monitor";
    cfg.pszMainInstruction = title.c_str();
    cfg.pszContent = msg.c_str();
    cfg.cButtons = 2;
    cfg.pButtons = buttons;
    cfg.nDefaultButton = 102;
    cfg.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION;
    int clicked = 0;
    if (FAILED(TaskDialogIndirect(&cfg, &clicked, nullptr, nullptr)))
        alert(title, msg);
    else if (clicked == 101)
        install();
}
void check(bool manual) {
    if (busy || demo || testing)
        return;
    busy = true;
    thread([manual] {
        Release r;
        bool ok = false;
        try {
            auto resp = get(L"api.github.com", L"/repos/csfishy/AIMonitor/releases/latest");
            auto j = parse(resp.body);
            ok = resp.status == 200 && j.is_object();
            if (ok)
                r = decode(j);
        } catch (...) {
        }
        post([manual, r, ok] {
            busy = false;
            if (ok)
                next = r;
            if (!r.tag.empty() && (manual || pref.notified != r.tag)) {
                pref.notified = r.tag;
                savePrefs();
                offer(r);
            } else if (manual)
                alert(L"AI Monitor", ok ? tr(L"No newer native build available.", L"目前沒有較新的原生版本。")
                                        : tr(L"Cannot check for updates.", L"無法檢查更新。"));
        });
    }).detach();
}
void install() {
    if (busy || demo || testing || next.tag.empty())
        return;
    busy = true;
    thread([r = next] {
        fs::path stage = exe;
        stage += L".download";
        bool ready = false;
        try {
            auto resp = get(L"github.com",
                            L"/csfishy/AIMonitor/releases/download/" + wide(r.tag) + L"/AIMonitor-win-x64.exe", L"",
                            r.size);
            if (resp.status == 200 && resp.body.size() == r.size && hash(resp.body) == r.digest &&
                resp.body.starts_with("MZ")) {
                Handle h(CreateFileW(stage.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL,
                                     nullptr));
                DWORD n{};
                if (h.h != INVALID_HANDLE_VALUE) {
                    ready = WriteFile(h.h, resp.body.data(), DWORD(r.size), &n, nullptr) && n == r.size;
                    h.close();
                    if (!ready)
                        DeleteFileW(stage.c_str());
                }
            }
        } catch (...) {
        }
        post([ready, stage, r] {
            busy = false;
            fs::path old = exe;
            old += L"." + wide(r.tag) + L".previous";
            if (ready && hash(readFile(stage)) == r.digest && MoveFileW(exe.c_str(), old.c_str())) {
                if (MoveFileW(stage.c_str(), exe.c_str())) {
                    W cmd = L"\"" + exe.wstring() + L"\" --restart " + to_wstring(GetCurrentProcessId());
                    STARTUPINFOW si{sizeof(si)};
                    PROCESS_INFORMATION pi{};
                    if (CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si,
                                       &pi)) {
                        CloseHandle(pi.hProcess);
                        CloseHandle(pi.hThread);
                        PostMessageW(host, WM_CLOSE, 0, 0);
                        return;
                    }
                    MoveFileW(exe.c_str(), stage.c_str());
                }
                MoveFileW(old.c_str(), exe.c_str());
            }
            if (ready)
                DeleteFileW(stage.c_str());
            alert(L"AI Monitor", tr(L"Could not install. Check the release and folder permissions.",
                                    L"未能安裝更新，請檢查版本與資料夾權限。"));
        });
    }).detach();
}
} // namespace updates
