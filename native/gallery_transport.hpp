#pragma once

namespace gallery {
struct NotPublished : runtime_error {
    NotPublished() : runtime_error("Gallery file not published") {}
};
namespace transport {
struct Target {
    W server, path;
};

// Supply WinHTTP with the validated host and request target separately. In particular, never pass
// a Location header to the automatic redirect handler or include signed release URLs in errors.
inline Target target(wstring_view url, bool redirected) {
    constexpr wstring_view scheme = L"https://";
    if (url.size() > 8192 || !url.starts_with(scheme) ||
        any_of(url.begin(), url.end(), [](wchar_t c) { return c <= 32 || c >= 127 || c == L'\\' || c == L'#'; }))
        throw runtime_error("Invalid gallery URL");
    url.remove_prefix(scheme.size());
    auto slash = url.find(L'/');
    if (slash == wstring_view::npos)
        throw runtime_error("Missing gallery path");
    auto server = url.substr(0, slash), path = url.substr(slash);
    bool raw = server == L"raw.githubusercontent.com" && path.starts_with(L"/csfishy/AIMonitor-Gallery/");
    bool release = server == L"github.com" && path.starts_with(L"/csfishy/AIMonitor-Gallery/releases/download/");
    bool asset = redirected && (server == L"release-assets.githubusercontent.com" ||
                                server == L"objects.githubusercontent.com");
    if ((!raw && !release && !asset) || path.starts_with(L"//") ||
        (!asset && (path.find(L'%') != W::npos || path.find(L"/..") != W::npos)))
        throw runtime_error("Untrusted gallery destination");
    return {W(server), W(path)};
}

inline W location(HINTERNET request) {
    W value(8193, L'\0');
    DWORD bytes = DWORD(value.size() * sizeof(wchar_t));
    if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_LOCATION, nullptr, value.data(), &bytes, nullptr))
        throw runtime_error("Invalid gallery redirect");
    value.resize(bytes / sizeof(wchar_t));
    return value;
}
} // namespace transport

// Worker thread only. This request owns its entire handle chain and sends no account information.
inline S fetch(const W &url, size_t maxBytes, const std::function<void(size_t)> &progress,
               const std::atomic_bool &cancel) {
    const auto start = GetTickCount64();
    auto check = [&] {
        if (cancel.load())
            throw runtime_error("Gallery download cancelled");
        if (GetTickCount64() - start > 240000)
            throw runtime_error("Gallery download timed out");
    };
    check();
    auto dest = transport::target(url, false);
    Web session{WinHttpOpen(L"AI-Monitor-Gallery/1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0)};
    if (!session || !WinHttpSetTimeouts(session, 5000, 6000, 8000, 15000))
        throw runtime_error("Cannot start gallery download");
    for (int redirects = 0;; ++redirects) {
        check();
        Web connection{WinHttpConnect(session, dest.server.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0)};
        if (!connection)
            throw runtime_error("Cannot connect to gallery");
        Web request{WinHttpOpenRequest(connection, L"GET", dest.path.c_str(), nullptr, nullptr, nullptr,
                                        WINHTTP_FLAG_SECURE | WINHTTP_FLAG_REFRESH | WINHTTP_FLAG_ESCAPE_DISABLE_QUERY)};
        DWORD disabled = WINHTTP_DISABLE_AUTHENTICATION | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_REDIRECTS;
        if (!request || !WinHttpSetOption(request, WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled)) ||
            !WinHttpSendRequest(request, nullptr, 0, nullptr, 0, 0, 0))
            throw runtime_error("Gallery request failed");
        check();
        DWORD status = 0, length = sizeof(status);
        if (!WinHttpReceiveResponse(request, nullptr) ||
            !WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status,
                                 &length, nullptr))
            throw runtime_error("Gallery response failed");
        check();
        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            if (redirects >= 3)
                throw runtime_error("Too many gallery redirects");
            dest = transport::target(transport::location(request), true);
            continue;
        }
        if (status == 404)
            throw NotPublished{};
        if (status != 200)
            throw runtime_error("Gallery HTTP " + to_string(status));

        ULONGLONG expected = 0;
        length = sizeof(expected);
        bool known = WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER64,
                                         nullptr, &expected, &length, nullptr) != FALSE;
        if (!known && GetLastError() != ERROR_WINHTTP_HEADER_NOT_FOUND)
            throw runtime_error("Invalid gallery content length");
        if (known && expected > maxBytes)
            throw runtime_error("Gallery file too large");
        S body;
        if (known)
            body.reserve(size_t(expected));
        char buffer[32768];
        for (;;) {
            check();
            DWORD n = 0;
            if (!WinHttpReadData(request, buffer, sizeof(buffer), &n))
                throw runtime_error("Gallery read failed");
            check();
            if (!n)
                break;
            if (n > maxBytes - body.size())
                throw runtime_error("Gallery file too large");
            body.append(buffer, n);
            if (progress)
                progress(body.size());
        }
        if (body.empty() || (known && body.size() != expected))
            throw runtime_error("Incomplete gallery file");
        return body;
    }
}
} // namespace gallery
