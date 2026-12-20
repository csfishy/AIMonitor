#pragma once

// The gallery is public. This separate client uses one fixed private origin
// per process, explicit sign-in and an optional protected session. All blocking
// operations belong on a worker thread. UI accessors never wait on WinHTTP.
namespace cloud {
namespace client {
constexpr size_t zipLimit = 35u * 1024 * 1024, jsonLimit = 128u * 1024;
// Neither a module nor an adjacent config file can choose where to send
// a private upload, the browser sign-in, or an authenticated request.
constexpr string_view production = "https://aimonitor-review-preview.csfishy.workers.dev";
constexpr string_view loopback = "http://127.0.0.1:8787";

inline bool hex64(string_view s) {
    return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == string_view::npos;
}
inline bool validPath(string_view path) {
    // API IDs and cursors are URL-safe ASCII. Do not pass raw server URLs
    // or arbitrary response fields into the WinHTTP request target.
    return path.starts_with("/v1/") && path.size() <= 1024 && path.find("//")==string_view::npos &&
           path.find_first_not_of("/abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-?=&")
               == string_view::npos;
}
inline J object(const S &data) {
    if (data.empty() || data.size() > jsonLimit || data.find('\0') != S::npos)
        throw runtime_error("cloud-invalid");
    vector<set<S>> keys;
    auto doc = J::parse(data, [&](int depth, J::parse_event_t event, J &v) {
        if (depth > 12) throw runtime_error("cloud-invalid");
        if (event == J::parse_event_t::object_start) keys.emplace_back();
        if (event == J::parse_event_t::key && !keys.back().insert(v.get<S>()).second)
            throw runtime_error("cloud-invalid");
        if (event == J::parse_event_t::object_end) keys.pop_back();
        return true;
    }, false);
    if (!doc.is_object()) throw runtime_error("cloud-invalid");
    return doc;
}
inline bool localTest() {
    return testing && !demo && env(L"AIMONITOR_LOCAL_CLOUD") == L"1";
}
inline const S &endpoint() {
    static const S value = localTest() ? S(loopback) : (testing || demo ? S{} : S(production));
    return value;
}
inline bool allowed(string_view value) {
    return value == loopback ? localTest() : !demo && !testing && value == production;
}

struct Account {
    S token;
    W display;
    bool admin = false;
    LL expires = 0;
    S key;
};
inline mutex stateLock, authLock;
inline Account account;
inline W pairing;
inline void clearLocked() {
    if (!account.token.empty()) SecureZeroMemory(account.token.data(), account.token.size());
    account = {};
}
inline bool activeLocked() {
    if (!account.token.empty() && account.expires <= ms()) clearLocked();
    return !account.token.empty();
}
// Encrypted per Windows profile, bound to the fixed service and file purpose.
inline bool protectFile(const fs::path &path,const J &data) {
    S raw=data.dump(),purpose=S(production)+"/"+utf(path.filename().wstring());
    DATA_BLOB in{DWORD(raw.size()),(BYTE*)raw.data()},salt{DWORD(purpose.size()),(BYTE*)purpose.data()},out{};
    bool ok=CryptProtectData(&in,nullptr,&salt,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out)!=FALSE;
    SecureZeroMemory(raw.data(),raw.size());
    if(!ok)return false;
    S cipher((char*)out.pbData,out.cbData);
    LocalFree(out.pbData);
    return saveFile(path,cipher);
}
inline J protectedData(const fs::path &path) {
    error_code ec;
    if(fs::file_size(path,ec)>512*1024 || ec)return {};
    S raw=readFile(path),purpose=S(production)+"/"+utf(path.filename().wstring());
    DATA_BLOB in{DWORD(raw.size()),(BYTE*)raw.data()},salt{DWORD(purpose.size()),(BYTE*)purpose.data()},out{};
    if(!CryptUnprotectData(&in,nullptr,&salt,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out))return {};
    auto data=J::parse(out.pbData,out.pbData+out.cbData,nullptr,false);
    SecureZeroMemory(out.pbData,out.cbData); LocalFree(out.pbData);
    return data.is_object()?data:J{};
}
inline fs::path sessionFile(){return storage/L"cloud-login.dat";}
inline void forget() {
    if(!testing&&!demo && !DeleteFileW(sessionFile().c_str()) && GetLastError()!=ERROR_FILE_NOT_FOUND)
        saveFile(sessionFile(),"");
}
inline S identity(){lock_guard lock(stateLock);return account.key;}
inline bool restore(){
    if(testing||demo)return false;
    lock_guard guard(authLock);
    lock_guard lock(stateLock);
    if(activeLocked())return true;
    auto j=protectedData(sessionFile());
    auto remaining=val(j,"until")-epoch();
    if(remaining<=0||remaining>2592000||!hex64(str(j,"session"))||!hex64(str(j,"key"))){forget();return false;}
    account={str(j,"session"),L"",false,ms()+remaining*1000,str(j,"key")};
    return true; // No cached reviewer privileges. /auth/me verifies every restart.
}
inline S currentToken() {
    lock_guard lock(stateLock);
    if (!activeLocked()) throw runtime_error("cloud-login");
    return account.token;
}
inline W displayName(const J &data) {
    auto raw = str(data,"name");
    if (raw.empty() || raw.size() > 512 || !field(data,"admin").is_boolean())
        throw runtime_error("cloud-invalid");
    auto s = wide(raw);
    erase_if(s, [](wchar_t c) {
        return c == 0x061c || (c >= 0x200b && c <= 0x200f) || (c >= 0x2028 && c <= 0x202e) ||
               (c >= 0x2060 && c <= 0x206f) || c == 0xfeff;
    });
    auto result = clean(s,64);
    if (result.empty()) throw runtime_error("cloud-invalid");
    return result;
}
inline LL secondsField(const J &obj, const char *key, LL lower, LL upper) {
    auto &value = field(obj,key);
    if (!value.is_number_integer() || value < lower || value > upper)
        throw runtime_error("cloud-invalid");
    return value.get<LL>();
}
inline Account makeAccount(const J &data, const S &token, bool local = false,bool remember=false) {
    if (!hex64(token)) throw runtime_error("cloud-invalid");
    LL seconds = local ? 14400 : secondsField(data,"expiresIn",1,remember?2592000:14400);
    return {token,displayName(data),flag(data,"admin"),ms()+seconds*1000};
}
inline void fail(DWORD status) {
    switch (status) {
    case 401: throw runtime_error("cloud-login");
    case 403: throw runtime_error("cloud-denied");
    case 404: throw runtime_error("cloud-missing");
    case 408: case 410: case 504: throw runtime_error("cloud-timeout");
    case 409: throw runtime_error("cloud-conflict");
    case 413: case 429: throw runtime_error("cloud-limit");
    case 400: case 422: throw runtime_error("cloud-invalid");
    default: throw runtime_error("cloud-unavailable");
    }
}

inline Reply send(const S &method, const S &path, const S &token, const S &body, bool zip,
                  size_t maxResponse, const function<void(size_t)> &progress = {},
                  const function<bool()> &cancelled = {}) {
    auto &base = endpoint();
    if (!allowed(base)) throw runtime_error("cloud-config");
    if ((method!="GET" && method!="POST" && method!="PUT") || !validPath(path) ||
        (!token.empty() && !hex64(token)) || (zip && body.empty()) ||
        body.size() > (zip ? zipLimit : jsonLimit) || maxResponse > zipLimit || !maxResponse)
        throw runtime_error("cloud-invalid");
    bool local = base == loopback;
    auto server = local ? W(L"127.0.0.1") : wide(base.substr(8));
    LL deadline = ms() + (zip || maxResponse > jsonLimit ? 240000 : 45000);
    auto check = [&] {
        if (!running || (cancelled && cancelled())) throw runtime_error("cloud-cancelled");
        if (ms() > deadline) throw runtime_error("cloud-timeout");
    };
    check();
    Web session{WinHttpOpen(L"AIMonitor-Cloud/1",local ? WINHTTP_ACCESS_TYPE_NO_PROXY :
                            WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0)};
    if (!session || !WinHttpSetTimeouts(session,5000,6000,15000,15000))
        throw runtime_error("cloud-network");
    Web connection{WinHttpConnect(session,server.c_str(),local ? 8787 : INTERNET_DEFAULT_HTTPS_PORT,0)};
    if (!connection) throw runtime_error("cloud-network");
    Web request{WinHttpOpenRequest(connection,wide(method).c_str(),wide(path).c_str(),nullptr,nullptr,nullptr,
                                  WINHTTP_FLAG_REFRESH | (local ? 0 : WINHTTP_FLAG_SECURE))};
    DWORD disabled = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION | WINHTTP_DISABLE_REDIRECTS;
    if (!request || !WinHttpSetOption(request,WINHTTP_OPTION_DISABLE_FEATURE,&disabled,sizeof(disabled)))
        throw runtime_error("cloud-network");
    W headers = L"Cache-Control: no-store\r\n";
    if (!token.empty()) headers += L"Authorization: Bearer " + wide(token) + L"\r\n";
    if (method!="GET") headers += zip ? L"Content-Type: application/zip\r\n" : L"Content-Type: application/json\r\n";
    if (!WinHttpSendRequest(request,headers.c_str(),DWORD(headers.size()),nullptr,0,DWORD(body.size()),0))
        throw runtime_error("cloud-network");
    for (size_t i=0; i<body.size();) {
        check();
        DWORD count{}, chunk=DWORD(min<size_t>(65536,body.size()-i));
        if (!WinHttpWriteData(request,body.data()+i,chunk,&count) || !count || count>chunk)
            throw runtime_error("cloud-network");
        i += count;
        if (progress) progress(i);
    }
    check();
    Reply response;
    DWORD len = sizeof(response.status);
    if (!WinHttpReceiveResponse(request,nullptr) ||
        !WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,nullptr,
                             &response.status,&len,nullptr))
        throw runtime_error("cloud-network");
    if (response.status==401 && !token.empty()) {
        lock_guard lock(stateLock);
        if (account.token==token) {clearLocked();forget();}
    }
    // Never reflect untrusted server messages, headers or URLs in the UI.
    if (response.status!=200 && response.status!=201 && response.status!=202 && response.status!=204)
    {
        if(response.status==413)throw runtime_error("too_large");
        if(response.status==429 || response.status==503 || response.status==409){
            S bodyText; char buf[512]; DWORD n=0;
            while(bodyText.size()<1024 && WinHttpReadData(request,buf,sizeof(buf),&n)&&n)bodyText.append(buf,n);
            auto j=J::parse(bodyText,nullptr,false);
            if(j.is_object())for(auto reason:{"daily_limit","pending_limit","capacity","rate_limited","owner_conflict","upload_in_progress"})
                if(str(j,"error")==reason)throw runtime_error(reason);
        }
        fail(response.status);
    }
    ULONGLONG length{};
    len = sizeof(length);
    bool known = WinHttpQueryHeaders(request,WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER64,
                                     nullptr,&length,&len,nullptr) != FALSE;
    if ((!known && GetLastError()!=ERROR_WINHTTP_HEADER_NOT_FOUND) || (known && length>maxResponse))
        throw runtime_error("cloud-invalid");
    if (known) response.body.reserve(size_t(length));
    char chunk[32768];
    for (;;) {
        check();
        DWORD count{};
        if (!WinHttpReadData(request,chunk,sizeof(chunk),&count)) throw runtime_error("cloud-network");
        if (!count) break;
        if (count>maxResponse-response.body.size()) throw runtime_error("cloud-invalid");
        response.body.append(chunk,count);
    }
    if (known && length!=response.body.size()) throw runtime_error("cloud-network");
    return response;
}
inline J asJson(const Reply &reply) {
    if (reply.status!=200 && reply.status!=201) throw runtime_error("cloud-invalid");
    return object(reply.body);
}

inline S createSecret() {
    unsigned char bytes[32]{};
    if (BCryptGenRandom(nullptr,bytes,sizeof(bytes),BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0)
        throw runtime_error("cloud-unavailable");
    S result;
    result.reserve(64);
    for (auto b : bytes) result += format("{:02x}",b);
    SecureZeroMemory(bytes,sizeof(bytes));
    return result;
}
inline bool validPair(const S &base,const S &id,const S &url,const S &code) {
    return base==production && hex64(id) && url==base+"/oauth/pair?id="+id &&
           code.size()==6 && code.find_first_not_of("0123456789")==S::npos;
}
} // namespace client

inline S origin() { return client::endpoint(); }
inline bool configured() { return client::allowed(client::endpoint()); }
inline bool signedIn() {
    lock_guard lock(client::stateLock);
    return client::activeLocked();
}
inline bool admin() {
    lock_guard lock(client::stateLock);
    return client::activeLocked() && client::account.admin;
}
inline W name() {
    lock_guard lock(client::stateLock);
    return client::activeLocked() ? client::account.display : W{};
}
inline W pairCode() {
    lock_guard lock(client::stateLock);
    return client::pairing;
}

inline pair<bool,bool> providers() {
    auto doc=client::asJson(client::send("GET","/v1/auth/providers",{},{},false,client::jsonLimit));
    return {flag(doc,"github"),flag(doc,"google")};
}
inline void login(const S &provider,const function<bool()> &cancelled,bool remember=false) {
    using namespace client;
    if (!configured() || testing || demo) throw runtime_error("cloud-config");
    if (provider!="github" && provider!="google") throw runtime_error("cloud-invalid");
    lock_guard guard(authLock);
    if (signedIn()) throw runtime_error("cloud-conflict");
    struct Pair {
        S secret=createSecret();
        ~Pair() {
            SecureZeroMemory(secret.data(),secret.size());
            lock_guard lock(stateLock);
            pairing.clear();
        }
    } pair;
    auto hash=updates::hash(pair.secret);
    if (hash.size()!=71) throw runtime_error("cloud-unavailable");
    J start={{"provider",provider},{"challenge",hash.substr(7)}};
    auto info=asJson(send("POST","/v1/auth/start",{},start.dump(),false,jsonLimit,{},cancelled));
    auto id=str(info,"id"), url=str(info,"url"), code=str(info,"pairCode");
    if (!validPair(origin(),id,url,code)) throw runtime_error("cloud-invalid");
    LL deadline=ms()+secondsField(info,"expiresIn",1,600)*1000;
    LL interval=secondsField(info,"interval",5,30)*1000;
    auto check=[&] {
        if (!running || (cancelled && cancelled())) throw runtime_error("cloud-cancelled");
        if (ms()>=deadline) throw runtime_error("cloud-timeout");
    };
    check();
    {
        lock_guard lock(stateLock);
        pairing=wide(code);
    }
    if ((INT_PTR)ShellExecuteW(nullptr,L"open",wide(url).c_str(),nullptr,nullptr,SW_SHOWNORMAL)<=32)
        throw runtime_error("cloud-browser");
    for (;;) {
        for (LL waitUntil=ms()+interval;ms()<waitUntil;Sleep(100)) check();
        check();
        auto payload=J{{"id",id},{"secret",pair.secret},{"remember",remember}}.dump();
        Reply reply;
        try {
            reply=send("POST","/v1/auth/poll",{},payload,false,jsonLimit,{},cancelled);
        } catch (const runtime_error &e) {
            if (string_view(e.what())!="cloud-limit" && string_view(e.what())!="rate_limited") throw;
            interval=min(30000LL,interval+5000);
            continue;
        }
        check();
        if (reply.status==202) continue;
        auto profile=asJson(reply);
        auto next=makeAccount(profile,str(profile,"token"),false,remember);
        next.key=str(profile,"accountKey");
        if(!hex64(next.key))next.key=updates::hash(next.token).substr(7);
        forget();
        if(remember && !protectFile(sessionFile(),J{{"session",next.token},{"key",next.key},{"until",epoch()+(next.expires-ms())/1000}})){
            try{send("POST","/v1/auth/logout",next.token,"{}",false,jsonLimit);}catch(...){}
            throw runtime_error("cloud-save");
        }
        saveFile(storage/L"cloud-provider.txt",provider);
        lock_guard lock(stateLock);
        account=move(next);
        return;
    }
}
inline void logout() {
    using namespace client;
    lock_guard guard(authLock);
    S token;
    {
        lock_guard lock(stateLock);
        forget();
        token=account.token;
        clearLocked();
    }
    if (!token.empty()) send("POST","/v1/auth/logout",token,"{}",false,jsonLimit);
}
inline J api(const S &method,const S &path,const J &body=J{}) {
    using namespace client;
    return asJson(send(method,path,currentToken(),body.is_null()?S{}:body.dump(),false,jsonLimit));
}
inline void refresh() {
    using namespace client;
    lock_guard guard(authLock);
    auto data=api("GET","/v1/auth/me");
    auto display=displayName(data);
    lock_guard lock(stateLock);
    if (!activeLocked()) throw runtime_error("cloud-login");
    account.admin=flag(data,"admin");
    account.display=move(display);
}
inline J upload(const S &path,const S &zip,const function<void(size_t)> &progress={}) {
    using namespace client;
    return asJson(send("PUT",path,currentToken(),zip,true,jsonLimit,progress));
}
inline S download(const S &path,size_t maxBytes) {
    using namespace client;
    auto reply=send("GET",path,currentToken(),{},false,maxBytes);
    if (reply.status!=200 || reply.body.empty()) throw runtime_error("cloud-invalid");
    return move(reply.body);
}
// Test credentials never grant local roles. The loopback server must validate
// its own disposable session, just as production does.
inline void localTestSession(const S &token) {
    using namespace client;
    if (!localTest() || endpoint()!=loopback || !hex64(token)) throw runtime_error("cloud-config");
    lock_guard guard(authLock);
    auto data=asJson(send("GET","/v1/auth/me",token,{},false,jsonLimit));
    auto next=makeAccount(data,token,true);
    lock_guard lock(stateLock);
    clearLocked();
    account=move(next);
}
} // namespace cloud
