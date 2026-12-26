#pragma once
#include <tlhelp32.h>
#include <winver.h>
#pragma comment(lib, "version.lib")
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
        array<unsigned, 3>{a, b, c} <= array<unsigned, 3>{unsigned(packs::appVersion[0]),
                                                         unsigned(packs::appVersion[1]),
                                                         unsigned(packs::appVersion[2])})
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
// --restart is also understood by older builds. The parent may have already
// exited at startup, but our own process entry still records its original PID.
bool updaterParent(DWORD pid) {
    Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    PROCESSENTRY32W e{sizeof(e)};
    if (snapshot.h == INVALID_HANDLE_VALUE)
        return false;
    for (BOOL ok = Process32FirstW(snapshot.h, &e); ok; ok = Process32NextW(snapshot.h, &e))
        if (e.th32ProcessID == GetCurrentProcessId())
            return pid && pid == e.th32ParentProcessID;
    return false;
}
using Build = array<int, 3>;
fs::path previousFile(const fs::path &image, Build target) {
    return image.wstring() + format(L".v{}.{}.{}.previous", target[0], target[1], target[2]);
}
bool olderNativeBuild(const fs::path &path, Build target) {
    DWORD unused = 0;
    auto bytes = GetFileVersionInfoSizeW(path.c_str(), &unused);
    if (!bytes || bytes > 1024 * 1024)
        return false;
    vector<BYTE> info(bytes);
    if (!GetFileVersionInfoW(path.c_str(), 0, bytes, info.data()))
        return false;
    void *value = nullptr;
    UINT n = 0;
    if (!VerQueryValueW(info.data(), L"\\", &value, &n) || n < sizeof(VS_FIXEDFILEINFO))
        return false;
    const auto &v = *static_cast<const VS_FIXEDFILEINFO *>(value);
    Build from{HIWORD(v.dwFileVersionMS), LOWORD(v.dwFileVersionMS), HIWORD(v.dwFileVersionLS)};
    auto matches = [&](const wchar_t *key, wstring_view expected) {
        return VerQueryValueW(info.data(), key, &value, &n) && n == expected.size() + 1 &&
               wstring_view(static_cast<const wchar_t *>(value), n - 1) == expected;
    };
    return v.dwSignature == VS_FFI_SIGNATURE && v.dwFileType == VFT_APP && from < target &&
           matches(L"\\StringFileInfo\\040904b0\\ProductName", L"AI Monitor") &&
           matches(L"\\StringFileInfo\\040904b0\\FileDescription", L"AI Monitor Native");
}
// Only retire this transition's exact sibling. Verify the file while locked,
// then delete by handle after confirming its identity survived the reopen.
bool retirePrevious(const fs::path &image, Build target) {
    const auto path = previousFile(image, target);
    auto open = [&](DWORD access) {
        return Handle(CreateFileW(path.c_str(), access, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                  FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    };
    auto identity = [](HANDLE h, BY_HANDLE_FILE_INFORMATION &i) {
        return h != INVALID_HANDLE_VALUE && GetFileInformationByHandle(h, &i) && i.nNumberOfLinks == 1 &&
               (i.nFileIndexHigh || i.nFileIndexLow) &&
               !(i.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY));
    };
    BY_HANDLE_FILE_INFORMATION before{}, after{};
    auto file = open(GENERIC_READ);
    if (!identity(file.h, before) || !olderNativeBuild(path, target))
        return false;
    file.close();
    auto remove = open(FILE_READ_ATTRIBUTES | DELETE);
    if (!identity(remove.h, after) || before.dwVolumeSerialNumber != after.dwVolumeSerialNumber ||
        before.nFileIndexHigh != after.nFileIndexHigh || before.nFileIndexLow != after.nFileIndexLow ||
        CompareFileTime(&before.ftLastWriteTime, &after.ftLastWriteTime) != 0)
        return false;
    FILE_DISPOSITION_INFO disposition{TRUE};
    return SetFileInformationByHandle(remove.h, FileDispositionInfo, &disposition, sizeof(disposition)) != FALSE;
}
void finishRestart() {
    // The new host, tray and library are now ready. Creation or staging
    // failures in the previous process still use its original recovery path.
    try {
        for (int i = 0; i < 4; ++i) {
            SetLastError(ERROR_SUCCESS);
            if (retirePrevious(exe, packs::appVersion) || GetLastError() != ERROR_SHARING_VIOLATION)
                return;
            Sleep(50);
        }
    } catch (...) {
        // A locked or unrecognized sibling cannot prevent the new app opening.
    }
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
                // Closing the app before the installation leaves this file behind.
                DeleteFileW(stage.c_str());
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
