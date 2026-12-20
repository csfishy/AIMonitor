#pragma once
// The gallery stays anonymous. Only an explicit creator or reviewer action uses
// the private service. Practice and transport tests use separate state.
namespace manager::portal {
using packs::require;
namespace m = moderation;
struct Ticket {
    S key, hash, status, creator, reason, pack, version;
    LL created{};
    size_t size{};
    S phase, digest, author;
    LL due{};
};
struct Page { vector<Ticket> items; S next; };
struct Desk {
    bool visible=false, practice=false, composing=false, failed=false, fromDesk=false;
    bool github=false, google=false;
    W note;
    int tab=Mine, top=0, visibleRows=4;
    Page page;
    vector<S> cursors;
    map<S,S> fixtures;
    vector<Ticket> samples;
} desk;
atomic_size_t sent{}, total{};
bool active() { return desk.visible; }
bool practicing() { return desk.practice; }
bool signedIn() { return practicing() || cloud::signedIn(); }
bool admin() { return practicing() || cloud::admin(); }
void invalidate() {
    focus=down=hover=0;
    buttons.clear();
    reading.move();
    if (window) InvalidateRect(window,nullptr,FALSE);
}
void notice(W text={},bool failure=false) { desk.note=move(text); desk.failed=failure; }
void returnToDesk() {
    if (desk.fromDesk || practicing()) desk.visible=true;
    desk.fromDesk=false;
    invalidate();
}
void availability() {
    desk.github=desk.google=false;
    if (practicing() || testing || !cloud::configured()) return;
    auto options=background(tr(L"Checking sign-in options…",L"正在確認可用的登入方式…"),[]{return cloud::providers();});
    desk.github=options.first;
    desk.google=options.second;
    if (!desk.github && !desk.google)
        notice(tr(L"Sign-in is not enabled on this preview yet. Try the offline practice below.",
                  L"這個預覽環境尚未啟用登入。可先選擇「用範例離線演練」。"));
}
namespace publishing { void reset(); }
void reset() {
    publishing::reset();
    if (review::active() && review::state->remote) review::stop();
    desk={};
}
void clearPage() {
    publishing::reset();
    desk.page={}; desk.cursors.clear(); desk.top=0; desk.tab=Mine;
}
bool changed() {
    static W last;
    static size_t previous=0;
    W code=cloud::pairCode();
    size_t current=sent;
    bool update=last!=code || current!=previous;
    previous=current; last=move(code);
    return update;
}
W errorText(const S &code) {
    if(code=="publish-tools") return tr(L"Install GitHub CLI in Program Files. PowerShell is not required.",L"請將 GitHub CLI 安裝在 Program Files。桌面發布不需要 PowerShell。");
    if(code=="publish-auth") return tr(L"Sign in to GitHub CLI with gh auth login, then reopen the preview.",L"請用 gh auth login 登入 GitHub CLI，再重新開啟預覽。");
    if(code=="publish-access") return tr(L"GitHub refused access. Check repository permissions and API limits.",L"GitHub 拒絕存取，請檢查圖庫權限與 API 額度。");
    if(code=="publish-data" || code=="publish-owners") return tr(L"Check the catalog and ownership registry before retrying.",L"請核對圖庫目錄和作品歸屬紀錄後再試。");
    if(code=="publish-asset") return tr(L"Release or attachment mismatch. Check the GitHub draft.",L"版本或附件不符，請檢查 GitHub 發布草稿。");
    if(code=="publish-io" || code=="publish-busy") return tr(L"Check access to the local review folder and close other publishers.",L"請檢查本機審核資料夾權限，並關閉其他發布作業。");
    if(code=="publish-time" || code=="publish-github") return tr(L"GitHub request failed. Reopen the preview in five minutes to resume.",L"GitHub 請求未完成。請在 5 分鐘後重新開啟預覽，接續作業。");
    if(code=="publish-cache" || code=="publish-sync") return tr(L"Waiting for gallery verification. Retry verification without republishing.",L"等待圖庫更新。請稍後重試驗證，不會重複發布。");
    if (code=="cloud-login") return tr(L"Sign in again to continue.",L"請重新登入後再繼續。");
    if (code=="cloud-denied") return tr(L"This account cannot perform this action.",L"這個帳號沒有操作權限。");
    if (code=="cloud-unavailable" || code=="cloud-config") return tr(L"Service or sign-in is unavailable. You can still save a local ZIP.",L"雲端服務或登入尚未開放，仍可在本機儲存 ZIP。");
    if (code=="cloud-browser") return tr(L"Cannot open your browser.",L"無法開啟瀏覽器。");
    if (code=="cloud-limit") return tr(L"Limit reached. Keep your ZIP and try later.",L"已達使用上限。請先保留 ZIP，稍後再試。");
    if (code=="cloud-timeout" || code=="cloud-network") return tr(L"Connection interrupted. Refresh before retrying.",L"連線中斷，請先重新整理再試。");
    if (code=="cloud-conflict") return tr(L"Already reviewed or conflicting version or ownership. Refresh and check.",L"可能已審核，或版本及作者不符。請重新整理後確認。");
    if (code=="cloud-missing") return tr(L"This submission has expired or is unavailable.",L"投稿已過期或無法取得。");
    if (code=="cloud-cancelled") return tr(L"Cancelled.",L"已取消。");
    return tr(L"Cannot verify the file or response. No automatic retry.",L"無法驗證檔案或服務回應，未自動重試。");
}
bool hex(const S &s,size_t n) {
    return s.size()==n && s.find_first_not_of("0123456789abcdef")==S::npos;
}
W phase(const S &state) {
    if (state=="pending") return tr(L"Pending",L"待審核");
    if (state=="approved") return tr(L"Awaiting release",L"已核准，待發布");
    if (state=="rejected") return tr(L"Rejected",L"已退件");
    if (state=="uploading" || state=="receiving") return tr(L"Incomplete",L"尚未送達");
    if (state=="failed") return tr(L"Failed",L"上傳失敗");
    if (state=="expired") return tr(L"Expired",L"已過期");
    throw runtime_error("cloud-invalid");
}
const array<S,4> reasons{"rights","metadata","content","other"};
Page parsePage(const J &response,int tab) {
    Page out;
    auto &rows=response.at("items");
    require(rows.is_array() && rows.size()<=20,"cloud-invalid");
    out.next=str(response,"next");
    require(out.next.size()<=48 && out.next.find_first_not_of("0123456789abcdef_")==S::npos,"cloud-invalid");
    for (const auto &row:rows) {
        Ticket t{str(row,"id"),str(row,"sha256"),str(row,"status"),str(row,"creator"),str(row,"reason"),
                 str(row,"packId"),str(row,"version"),val(row,"created"),size_t(val(row,"size"))};
        require(hex(t.key,32) && hex(t.hash,64) && t.created>0 && t.created<100000000000LL &&
                t.size>0 && t.size<=submission::MaxEnvelopeBytes && t.pack.size()<96 && t.version.size()<32 &&
                (tab==Mine || (t.status==(tab==Queue?"pending":"approved") &&
                 !t.creator.empty() && t.creator.size()<=96 &&
                 t.creator.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-:")==S::npos)),
                "cloud-invalid");
        t.phase=str(row,"phase"); t.digest=str(row,"digest"); t.author=str(row,"author"); t.due=val(row,"due");
        require(t.digest.empty() || hex(t.digest,64),"cloud-invalid");
        phase(t.status);
        out.items.push_back(move(t));
    }
    return out;
}
Page load(int tab,const S &cursor) {
    require(tab==Mine || admin(),"cloud-denied");
    if (practicing()) {
        Page p;
        for (auto &t:desk.samples)
            if ((tab==Mine && t.creator=="practice") || (tab==Queue && t.status=="pending") ||
                (tab==Approved && t.status=="approved")) p.items.push_back(t);
        return p;
    }
    S url=tab==Mine?"/v1/submissions?limit=20":"/v1/review?limit=20";
    if (tab==Approved) url+="&status=approved";
    if (!cursor.empty()) url+="&cursor="+cursor;
    return parsePage(cloud::api("GET",url),tab);
}
void reload(int tab,int direction=0) {
    auto cursors=direction?desk.cursors:vector<S>{};
    if (direction>0 && !desk.page.next.empty()) cursors.push_back(desk.page.next);
    if (direction<0 && !cursors.empty()) cursors.pop_back();
    auto page=background(tr(L"Checking submissions…",L"正在取得投稿紀錄…"),[&] {
        return load(tab,cursors.empty()?S{}:cursors.back());
    });
    desk.tab=tab; desk.page=move(page); desk.cursors=move(cursors); desk.top=0;
}
Ticket sample(const S &bytes,S owner) {
    auto c=m::read(bytes);
    auto &listing=c.doc.at("listing");
    return {c.rawHash.substr(0,32),c.rawHash,"pending",move(owner),{},str(listing,"id"),str(listing,"version"),
            LL(time(nullptr)),bytes.size(),{},str(listing,"sha256"),str(listing,"author"),LL(time(nullptr))+604800};
}
void startDemo() {
    require(demo || testing,"Practice requires isolation");
    reset();
    desk.visible=desk.practice=true;
    auto bytes=review::fixture(1);
    auto t=sample(bytes,"guest");
    desk.fixtures.emplace(t.key,move(bytes));
    desk.samples.push_back(t);
}
bool canSend() {
    return submit::active() && submit::draft->step==submit::Review && submit::draft->checked &&
           submit::draft->rights && submit::draft->fileLines.empty() && (!submit::draft->example || practicing()) &&
           (practicing() || (!viewerOnly && !demo));
}
S transfer(const S &zip) {
    auto hash=m::store::hashOf(zip);
    auto ticket=cloud::api("POST","/v1/submissions",J{{"sha256",hash},{"size",zip.size()}});
    S id=str(ticket,"id");
    require(hex(id,32),"cloud-invalid");
    if (str(ticket,"status")=="uploading") {
        total=zip.size();
        ticket=cloud::upload("/v1/submissions/"+id+"/content",zip,[](size_t n){sent=n;});
    }
    require(str(ticket,"id")==id && (str(ticket,"status")=="pending" || str(ticket,"status")=="approved"),"cloud-invalid");
    return id;
}
void send() {
    require(canSend() && signedIn() && desk.composing,"cloud-denied");
    auto &d=*submit::draft;
    if (!practicing()) submit::checkVersion(d.checked->item);
    total=0; sent=0;
    auto receipt=background(tr(L"Checking and sending your ZIP…",L"正在複查並傳送 ZIP…"),[&] {
        auto bytes=submission::envelope(*d.checked,d.rights);
        submission::inspect(bytes);
        if (!practicing()) return pair{transfer(bytes),S{}};
        return pair{m::store::hashOf(bytes).substr(0,32),move(bytes)};
    },false);
    if (practicing() && !desk.fixtures.contains(receipt.first)) {
        desk.samples.insert(desk.samples.begin(),sample(receipt.second,"practice"));
        desk.fixtures.emplace(receipt.first,move(receipt.second));
    }
    submit::leave(false);
    desk.composing=desk.fromDesk=false;
    sent=0; total=0;
    clearPage();
    notice((practicing()?tr(L"Practice receipt  ·  ",L"演練收件編號  ·  "):tr(L"Receipt  ·  ",L"收件編號  ·  "))+wide(receipt.first));
    try { reload(Mine); } catch (...) { desk.note+=tr(L"  ·  Refresh to check status",L"  ·  請重新整理確認狀態"); }
}
S downloadTicket(const Ticket &t) {
    require(admin() && hex(t.key,32),"cloud-denied");
    auto data=practicing()?desk.fixtures.at(t.key):cloud::download("/v1/review/"+t.key+"/content",t.size);
    require(data.size()==t.size && m::store::hashOf(data)==t.hash,"cloud-invalid");
    return data;
}
#include "cloud_publish.hpp"
void inspect(const Ticket &t) {
    require((t.status=="pending" || (t.status=="approved" && t.digest.empty())) && admin(),"cloud-denied");
    auto session=background(tr(L"Verifying private submission…",L"正在驗證私人投稿…"),[&]{
        auto s=make_unique<review::Session>();
        s->remote=true; s->example=practicing(); s->initialized=true;
        s->remoteId=t.key; s->creator=t.creator; s->recheck=t.status=="approved";
        s->db.catalog=m::store::emptyCatalog();
        if (!practicing() && !testing && fs::exists(storage/L"CommunityReview"/L".aimonitor-review"))
            s->db=m::open(storage/L"CommunityReview");
        s->remoteZip=downloadTicket(t);
        m::Row row{wide(t.key+".zip"),t.hash,{},nullptr};
        try { row.listing=m::read(s->remoteZip).doc.at("listing"); }
        catch (const exception &) { row.error="invalid"; }
        s->rows.push_back(move(row));
        return s;
    });
    review::state=move(session);
    desk.visible=false;
    review::select(review::Pending,0);
}
void exportApproved(const Ticket &t) {
    require(admin() && t.status=="approved","cloud-denied");
    if (practicing()) {
        m::read(downloadTicket(t));
        notice(tr(L"ZIP verified. Practice does not save files.",L"已驗證 ZIP。演練不會儲存檔案。"));
        return;
    }
    auto dest=submit::privateFolder(tr(L"Select a private review inbox",L"選擇私人審核收件夾"));
    if (dest.empty()) return;
    background(tr(L"Verifying approved ZIP…",L"正在驗證核准的 ZIP…"),[&] {
        auto zip=downloadTicket(t);
        auto c=m::read(zip);
        auto &item=c.doc.at("listing");
        require(t.pack==str(item,"id") && t.version==str(item,"version"),"cloud-invalid");
        return submission::deliver(dest,zip);
    },false);
    notice(tr(L"Saved. Use the local review desk to prepare publication.",L"已儲存。請用本機審核中心準備發布。"));
}
void decide() {
    auto &s=*review::state;
    bool accept=s.confirm==review::Approve;
    if (s.confirm==review::Reject && s.reason<0) return;
    require(admin() && s.remote && s.example==practicing() && s.count()==1 &&
            (accept?review::canApprove():s.confirm==review::Reject && s.reason>=0 && s.reason<4),"cloud-denied");
    auto reason=accept?S{}:reasons.at(s.reason);
    S status=accept?"approved":"rejected";
    background(tr(L"Recording decision…",L"正在記錄審核結果…"),[&] {
        auto &row=s.rows.front();
        require(hex(s.remoteId,32) && m::store::hashOf(s.remoteZip)==row.hash,"cloud-invalid");
        J payload={{"sha256",row.hash},{"action",accept?"approve":"reject"},{"reason",reason}};
        if (!row.listing.is_null()) {
            auto c=m::read(s.remoteZip);
            require(c.doc.at("listing")==row.listing && (!accept || m::problem(s.db,c).empty()),"cloud-conflict");
            payload["packId"]=str(row.listing,"id");
            payload["author"]=str(row.listing,"author");
            payload["version"]=str(row.listing,"version");
            if (accept) {
                payload["rules"]=1;
                payload["digest"]=str(row.listing,"sha256");
            }
        } else require(!accept,"cloud-invalid");
        if (!practicing()) {
            auto reply=cloud::api("POST","/v1/review/"+s.remoteId+"/decision",payload);
            require(str(reply,"id")==s.remoteId && str(reply,"status")==status,"cloud-invalid");
        }
        return true;
    },false);
    if (practicing()) for (auto &t:desk.samples) if (t.key==s.remoteId) {t.status=status;t.reason=reason;t.phase=accept?"ready":"";}
    review::stop();
    desk.visible=true; clearPage(); desk.tab=Queue;
    notice(accept?tr(L"Approved privately. Publication is separate.",L"已核准，尚未公開發布。"):tr(L"Rejection recorded.",L"已記錄退件原因。"));
    try { reload(Queue); } catch (...) { desk.note+=tr(L"  ·  Please refresh",L"  ·  請重新整理"); }
}
void scroll(int d) {
    desk.top=clamp(desk.top+d,0,max(0,int(desk.page.items.size())-desk.visibleRows));
    invalidate();
}
void wheel(int delta) {
    if (!processing && signedIn() && !desk.composing) scroll(delta);
}
void handle(int code) {
    if (processing) return;
    invalidate();
    notice();
    try {
        if (review::active() && review::state->remote) {
            if (code==Return && !review::state->details && !review::state->confirm) {
                review::stop(); desk.visible=true;
                if (!admin()) clearPage();
            } else if (code==review::Confirm) decide();
            return;
        }
        if (publishing::current && code==Back) {publishing::reset();return;}
        if (publishing::current && code==ReleaseNow) {publishing::publish();return;}
        if (publishing::current && code!=Logout && code!=Lang) return;
        if (code==Send || code==Open) {
            if (code==Send && !canSend()) return;
            if (code==Open && (viewerOnly || demo || submit::active())) return;
            gallery::trial::stop();
            desk.visible=true; desk.composing=code==Send;
            clearPage();
            if (!signedIn()) availability();
            else if (!desk.composing) reload(Mine);
        } else if (code==Back) {
            if (practicing() && !desk.composing) {
                if (window) PostMessageW(window,WM_CLOSE,0,0);
                return;
            }
            desk.visible=desk.composing=false;
            clearPage();
        } else if (code==Lang && practicing()) {
            pref.lang=zh()?1:2;
            ui::theme();
        } else if (code==Practice && !signedIn()) {
            wchar_t file[32768]{};
            DWORD length=GetModuleFileNameW(nullptr,file,32768);
            if (!length || length>=32768 ||
                INT_PTR(ShellExecuteW(window,L"open",file,L"--demo-cloud",nullptr,SW_SHOWNORMAL))<=32)
                throw runtime_error("cloud-unavailable");
        } else if (code==Github || code==Google) {
            if (signedIn() || !(code==Github?desk.github:desk.google)) return;
            clearPage();
            background(tr(L"Sign in using your browser",L"請在瀏覽器完成登入"),[&] {
                cloud::login(code==Github?"github":"google",[]{return cancelRequested.load();});
                return true;
            });
            if (!desk.composing) reload(Mine);
        } else if (!signedIn()) {
            clearPage();
            availability();
        } else if (code==Logout && !practicing()) {
            clearPage();
            background(tr(L"Signing out…",L"正在登出…"),[]{ cloud::logout();return true; },false);
            availability();
        } else if (desk.composing) {
            if (code==ConfirmSend) send();
        } else if (code==Submit || (code==LocalFile && practicing())) {
            desk.fromDesk=true;
            if (practicing() && code==Submit) submit::example();
            else submit::action(SubmitFile);
            desk.visible=!submit::active();
        } else if (code==Refresh || code==Mine || code==Queue || code==Approved)
            reload(code==Refresh?desk.tab:code);
        else if (code==Prev && desk.top>0) scroll(-desk.visibleRows);
        else if (code==Prev && !desk.cursors.empty()) reload(desk.tab,-1);
        else if (code==Next && desk.top+desk.visibleRows<int(desk.page.items.size())) scroll(desk.visibleRows);
        else if (code==Next && !desk.page.next.empty()) reload(desk.tab,1);
        else if (code>=PublishRow && code<PublishRow+desk.visibleRows) {
            auto t=desk.page.items.at(desk.top+code-PublishRow);
            if(desk.tab==Mine && t.phase=="published" && !practicing()) {
                desk.visible=false; clearPage(); gallery::browser.enter(library.root,t.pack,true,true);
            } else if(desk.tab==Approved && admin()) {
                if(t.digest.empty()) inspect(t);
                else publishing::preview(t);
            }
        } else if (code>=Row && code<Row+desk.visibleRows && admin()) {
            auto t=desk.page.items.at(desk.top+code-Row);
            if (desk.tab==Queue) inspect(t);
            else if (desk.tab==Approved) exportApproved(t);
        }
    } catch (const Cancelled &) { notice(errorText("cloud-cancelled")); }
      catch (const submission::Duplicate &) { notice(tr(L"ZIP already exists. Choose another folder.",L"ZIP 已存在，請選擇其他資料夾。"),true); }
      catch (const exception &e) {
        sent=0; total=0;
        auto why=errorText(e.what());
        if (review::active() && review::state->remote) {
            if (admin()) review::state->notice(why,true);
            else {review::stop();desk.visible=true;}
        }
        if (!signedIn() || (desk.tab!=Mine && !admin())) {
            clearPage();
            desk.github=desk.google=false;
        }
        notice(why,true);
    }
    invalidate();
}
void render(float w,float h) {
    auto &p=ui::colors;
    float mid=w/2;
    bool offline=practicing(), logged=signedIn();
    label(offline?tr(L"Offline practice",L"離線演練"):tr(L"Private submissions",L"雲端投稿中心"),29,10,248,44,p.ink,20,true);
    if (offline) button(Lang,w-242,14,56,36,tr(L"ZH",L"EN"),false,!processing);
    else if (logged) {
        label(clean(cloud::name()),w-471,14,186,36,p.accent,14,true,2);
        button(Logout,w-270,14,88,36,tr(L"Sign out",L"登出"),false,!processing);
    }
    if ((!offline || desk.composing) && !publishing::current)
        button(Back,w-166,14,93,36,tr(L"Back",L"返回"),false,!processing);
    button(CloseSettings,w-60,14,38,36,L"✕");
    reading.paint(22,65,w-44,h-82,18);
    if (processing) {
        auto pair=cloud::pairCode();
        label(message,70,h*.31f,w-140,50,p.ink,22,true,1);
        if (!pair.empty()) {
            label(pair,70,h*.41f,w-140,76,p.accent,44,true,1);
            label(tr(L"Enter this code in the browser you just opened. Never share it.  ·  Esc to cancel",
                     L"請在剛開啟的瀏覽器輸入這組配對碼，請勿轉交他人。按 Esc 取消。"),
                  64,h*.57f,w-128,58,p.muted,15,true,1,true);
        } else if (auto size=total.load()) {
            rect(mid-181,h*.5f,362,6,3,p.edge);
            rect(mid-181,h*.5f,362.f*float(sent.load())/float(size),6,3,p.accent);
        }
        return;
    }
    if (logged && publishing::current) publishing::renderPlan(w,h);
    else if (!logged || desk.composing) {
        float y=h*.35f;
        glassui::well(mid-39,y-107,78,78,26,true);
        rect(mid-25,y-72,50,21,10,p.accent);
        rect(mid-16,y-84,27,27,13,p.accent);
        rect(mid+1,y-78,19,18,9,p.accent);
        label(!logged?tr(L"Your creator account",L"登入創作者帳號"):tr(L"Send for private review?",L"確定送交私人審核？"),
              65,y-19,w-130,53,p.ink,26,true,1);
        if (desk.composing && submit::active()) {
            auto &item=submit::draft->checked->item;
            label(wide(item.id+"  ·  v"+item.version)+L"  ·  "+gallerySize(item),60,y+36,w-120,33,p.accent,16,true,1);
        }
        label(!logged?tr(L"Sign in to submit a companion and track its status. Browsing and local features stay available without an account.",
                         L"登入後可投稿並追蹤進度。瀏覽圖庫及本機功能無須登入。"):
              offline?tr(L"Practice uses sample artwork in memory. Nothing leaves this computer.",
                         L"演練只在記憶體處理範例作品，資料不會離開這台電腦。"):
              tr(L"Only the verified ZIP with your pack, preview and public listing is sent to the reviewer. No chat logs or usage data.",
                 L"只傳送已驗證的模組、預覽圖與刊登資訊 ZIP 給審核者，不會附上對話或用量紀錄。"),
              mid-309,y+73,618,68,p.muted,16,false,1,true);
        if (!logged) {
            button(Github,mid-227,y+154,220,48,L"GitHub",false,desk.github,true);
            button(Google,mid+7,y+154,220,48,L"Google",false,desk.google,!desk.github);
            button(Practice,mid-227,y+216,295,39,tr(L"Try offline with samples",L"用範例離線演練"),false,true,!desk.github&&!desk.google);
            button(Refresh,mid+82,y+216,145,39,tr(L"Refresh",L"重新整理"));
        } else button(ConfirmSend,mid-134,y+162,268,48,offline?tr(L"Simulate submission",L"模擬送出"):
                      tr(L"Send privately",L"送交私人審核"),false,true,true);
        if (!offline) label(wide(cloud::origin()),45,h-100,w-90,24,p.muted,12,false,1);
    } else {
        button(Mine,48,88,154,42,tr(L"My submissions",L"我的投稿"),desk.tab==Mine);
        if (admin()) {
            button(Queue,213,88,146,42,tr(L"Review inbox",L"待審清單"),desk.tab==Queue);
            button(Approved,370,88,144,42,tr(L"Approved",L"已核准"),desk.tab==Approved);
        }
        button(Refresh,w-317,88,96,42,tr(L"Refresh",L"重新整理"));
        button(offline?LocalFile:Submit,w-210,88,162,42,offline?tr(L"Test my own pack",L"用自己的模組演練"):tr(L"New submission",L"新增投稿"),false,true,true);
        auto hint=desk.tab==Mine?(offline?tr(L"Start with a sample, then open Review inbox. Nothing leaves this computer.",
                                           L"先用範例投稿，再切換至「待審清單」。演練全程離線。"):
                                   tr(L"Only your submissions appear here. Approval and public release are separate.",
                                      L"這裡只會顯示你的投稿。核准後由管理者另行發布。")):
                  desk.tab==Queue?tr(L"Open a ZIP to verify the assets and credits before deciding.",
                                    L"選取投稿，檢查圖像、音效、授權與作者資料後再決定。"):
                  offline?tr(L"Preview and practice publishing without contacting GitHub.",L"預覽與演練發布，不會連線至 GitHub。"):
                  tr(L"Preview first. Only confirmation changes the public gallery.",L"先預覽，確認發布後才會更新公開圖庫。");
        label(hint,51,143,w-102,34,p.muted,14);
        auto &list=desk.page.items;
        desk.visibleRows=max(1,int((h-310)/76));
        desk.top=clamp(desk.top,0,max(0,int(list.size())-desk.visibleRows));
        if (offline && !list.empty() && desk.tab==Mine)
            button(Submit,47,h-116,182,36,tr(L"Submit a sample",L"範例投稿"));
        if (list.empty()) {
            label(desk.tab==Mine?tr(L"No submissions yet",L"還沒有投稿"):desk.tab==Queue?tr(L"Inbox clear",L"沒有待審投稿"):tr(L"No approved files",L"沒有可取回的作品"),
                  47,h*.43f,w-94,52,p.ink,23,true,1);
            if (desk.tab==Mine && offline)
                button(Submit,mid-131,h*.43f+75,262,49,tr(L"Start with a sample",L"從範例開始演練"),false,true,true);
        }
        for (int i=0;i<desk.visibleRows && desk.top+i<int(list.size());++i) {
            auto &t=list[desk.top+i];
            float y=188+i*76.f;
            glassui::well(47,y,w-94,67,14);
            W subtitle=date(t.created)+L"    ·    "+packs::displaySize(t.size)+L"    ·    "+wide(t.hash.substr(0,12));
            if (desk.tab==Approved && t.due) subtitle=tr(L"ZIP until ",L"原稿保留至 ")+date(t.due)+L"   ·   "+packs::displaySize(t.size);
            else if (!t.creator.empty()) subtitle+=L"    ·    "+wide(t.creator);
            label(t.pack.empty()?wide(t.key):clean(wide(t.pack+"   v"+t.version)),65,y+6,w-(t.reason.empty()?287:540),29,p.ink,15,true);
            label(subtitle,65,y+34,w-400,24,p.muted,12);
            if(desk.tab==Approved) {
                bool live=t.phase=="published" || t.phase=="withdrawing";
                auto title=t.digest.empty()?tr(L"Review again",L"重新檢查"):live?tr(L"Delist…",L"下架…"):
                    t.phase=="publishing"?tr(L"Resume…",L"繼續發布"):tr(L"Preview…",L"發布預覽");
                if(t.due>time(nullptr)) button(Row+i,w-310,y+13,104,41,tr(L"Save ZIP",L"儲存 ZIP"));
                button(PublishRow+i,w-196,y+13,134,41,title,false,t.phase!="withdrawn",!live);
            } else if (desk.tab==Mine && t.phase=="published" && !offline)
                button(PublishRow+i,w-207,y+13,145,41,tr(L"View in gallery",L"已發布 · 前往探索"));
            else if (desk.tab==Queue)
                button(Row+i,w-204,y+13,141,41,desk.tab==Queue?tr(L"Review",L"開始審核"):tr(L"Save ZIP…",L"儲存 ZIP…"));
            else {
                auto found=find(reasons.begin(),reasons.end(),t.reason);
                if (found!=reasons.end()) label(review::reasonText(int(found-reasons.begin())),w-466,y+5,271,27,p.muted,13,false,2);
                label(publishing::friendly(t),w-225,y+11,157,44,t.status=="rejected"?p.warn:p.accent,15,true,2);
            }
        }
        if (!list.empty() || !desk.cursors.empty()) {
            button(Prev,mid-136,h-116,62,36,L"↑",false,desk.top>0 || !desk.cursors.empty());
            label(format(L"{} – {}",20*desk.cursors.size()+desk.top+1,20*desk.cursors.size()+min(size_t(desk.top+desk.visibleRows),list.size())),
                  mid-66,h-116,132,36,p.muted,13,true,1);
            button(Next,mid+74,h-116,62,36,L"↓",false,desk.top+desk.visibleRows<int(list.size()) || !desk.page.next.empty());
        }
    }
    label(desk.note,44,h-74,w-88,45,desk.failed?p.warn:p.accent,14,true,1,true);
}
} // namespace manager::portal
