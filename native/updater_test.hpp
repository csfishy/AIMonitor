#pragma once
namespace updates {
// Use a simulated next patch and a disposable copy of this test executable.
// No application is replaced, launched or downloaded.
bool testRetirement() {
    auto root = fs::temp_directory_path() / format(L"AiMonitor-update-{}-{}", GetCurrentProcessId(), ms());
    if (!fs::create_directory(root))
        return false;
    struct Cleanup {
        fs::path root;
        ~Cleanup() {
            error_code ec;
            fs::remove_all(root, ec);
        }
    } cleanup{root};
    auto target = packs::appVersion;
    ++target[2];
    auto image = root / L"Preview build.exe";
    auto candidate = previousFile(image, target), other = previousFile(image, packs::appVersion);
    if (updaterParent(GetCurrentProcessId()) || !saveFile(candidate, "unrelated") ||
        retirePrevious(image, target) || readFile(candidate) != "unrelated")
        return false;
    fs::copy_file(exe, other);
    if (retirePrevious(image, packs::appVersion) || !fs::exists(other))
        return false;
    fs::copy_file(exe, candidate, fs::copy_options::overwrite_existing);
    {
        Handle held(CreateFileW(candidate.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr));
        if (held.h == INVALID_HANDLE_VALUE || retirePrevious(image, target) || !fs::exists(candidate))
            return false;
    }
    auto link = root / L"linked.exe";
    if (CreateHardLinkW(link.c_str(), candidate.c_str(), nullptr)) {
        if (retirePrevious(image, target) || !fs::exists(candidate))
            return false;
        fs::remove(link);
    }
    return retirePrevious(image, target) && !fs::exists(candidate) && fs::exists(other);
}
} // namespace updates
