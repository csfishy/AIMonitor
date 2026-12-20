#pragma once
// Maintainer-only, explicitly launched session. No monitor data, installation,
// GitHub credentials or network access. The inbox is never the decision store.
namespace manager::review {
namespace m = moderation;
enum Tab { Pending, Listed, Log };
enum Command {
    InboxTab = 110000, ListedTab, LogTab, NewCatalog, ImportCatalog, ChooseInbox, RefreshInbox,
    PrevPage, NextPage, PrevPose, NextPose, PlayPose, ListenCue, Details, Back,
    CreditCheck, ContentCheck, Approve, Reject, Withdraw, Reason, SecondReason, ThirdReason, FourthReason, Confirm, Reveal,
    ScrollUp, ScrollDown, Language, ReturnInbox,
    Inspect, Pictures, Frames, Sounds, PrevAsset, NextAsset, Reviewed, EyeToggle,
    ActualPixels, PrevTile, NextTile, Slot
};
#include "moderation_media.hpp"
struct Preview {
    shared_ptr<Art> art;
    vector<S> poses;
    MediaReview media;
    Sprite thumb;
    W license;
    int pose = 0;
    bool playing = false, closed = false;
    LL since = 0, time = 0;
};
struct Session {
    bool remote = false, recheck = false;
    S remoteId, remoteZip, creator;
    bool example = false, initialized = false;
    atomic_size_t scanned{0}, total{0};
    size_t displayed = 0;
    fs::path root, inbox, disposable;
    m::Inbox db;
    vector<m::Row> rows;
    set<S> invalidDigests;
    Tab tab = Pending;
    int index = 0, first = 0, visible = 4;
    unique_ptr<Preview> sample;
    bool credits = false, content = false, details = false, inspecting = false, conflict = false;
    int confirm = 0, reason = -1, textIndex = 0, textPage = 1;
    vector<W> lines;
    W note;
    bool error = false;
    int count() const {
        if (!initialized) return 0;
        return int(tab == Pending ? rows.size() :
                   tab == Listed ? db.catalog.at("companions").size() : db.history.size());
    }
    const J &entry(int i) const {
        if (tab == Log) return db.history.at(db.history.size()-1-i);
        if (tab == Listed) return db.catalog.at("companions").at(i);
        return rows.at(i).listing;
    }
    fs::path revisionDir() const {
        return m::revision(db,db.history.size()-index);
    }
    void notice(W text={},bool failed=false) { note=move(text); error=failed; }
    void clear() {
        sample.reset();
        content=credits=details=inspecting=conflict=false;
        confirm=textIndex=0;
        reason=-1;
        lines.clear();
        focus=hover=down=0;
        buttons.clear();
        reading.move();
        if (window) InvalidateRect(window,nullptr,FALSE);
    }
};
unique_ptr<Session> state;
bool active() { return bool(state); }
HWND feedbackEdit{};
HFONT feedbackFont{};
void closeFeedback(){
    if(feedbackEdit)DestroyWindow(feedbackEdit);
    feedbackEdit=nullptr;
    if(feedbackFont)DeleteObject(feedbackFont);
    feedbackFont=nullptr;
}
W feedback(){
    wchar_t text[301]{};
    if(feedbackEdit)GetWindowTextW(feedbackEdit,text,301);
    return clean(text,300);
}
void feedbackField(float x,float y,float width,float w){
    if(!window)return;
    RECT rc{};GetClientRect(window,&rc);
    float z=rc.right/w;
    if(!feedbackEdit){
        feedbackEdit=CreateWindowExW(WS_EX_LAYERED,L"EDIT",L"",WS_CHILD|ES_AUTOHSCROLL,
            0,0,1,1,window,HMENU(751),inst,nullptr);
        if(!feedbackEdit)return;
        SetLayeredWindowAttributes(feedbackEdit,0,255,LWA_ALPHA);
        SendMessageW(feedbackEdit,EM_SETLIMITTEXT,300,0);
        SendMessageW(feedbackEdit,EM_SETCUEBANNER,TRUE,LPARAM(tr(L"Optional private feedback · 300 characters",L"私人修改建議（選填，最多 300 字）").c_str()));
        feedbackFont=CreateFontW(-lround(15*z),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        SendMessageW(feedbackEdit,WM_SETFONT,WPARAM(feedbackFont),FALSE);
    }
    SetWindowPos(feedbackEdit,HWND_TOP,lround(x*z),lround(y*z),lround(width*z),lround(31*z),SWP_SHOWWINDOW|SWP_NOACTIVATE);
}
void stop() {
    closeFeedback();
    if (!state) return;
    auto temp=state->disposable;
    state.reset();
    if (!temp.empty()) {
        error_code ec;
        fs::remove_all(temp,ec);
    }
}
W decisionTitle(const S &verb) {
    return verb=="approve" ? tr(L"Approved",L"已核准") :
           verb=="reject" ? tr(L"Rejected",L"已退件") : tr(L"Delisted",L"已下架");
}
W issue(const S &key) {
    if (key=="version-conflict") return tr(L"Version must be higher than the last approval.",L"版本必須高於上次核准版本。");
    if (key=="author-mismatch") return tr(L"Creator differs from this ID's original credit.",L"署名與這個代號原本的作者不同。");
    if (key=="already-decided") return tr(L"Already reviewed. Refresh the inbox.",L"此件已審核，請重新整理。");
    if (!key.empty()) return tr(L"Cannot add to the current catalog.",L"目前的目錄無法再加入此項目。");
    return {};
}
W reasonText(int n) {
    if (n==0) return tr(L"Rights or ownership unclear",L"授權或作者身分待確認");
    if (n==1) return tr(L"Inaccurate listing or version",L"刊登資料或版本有誤");
    if (n==2) return tr(L"Artwork or audio needs changes",L"圖像或音效需修改");
    if (n==3) return tr(L"Creator requested removal",L"依作者要求移除");
    return tr(L"Select a reason",L"請選擇原因");
}
W title() {
    if (!state) return {};
    auto &s=*state;
    W t=s.example ? tr(L"AI Monitor · Review practice",L"AI Monitor · 審核演練") :
                    tr(L"AI Monitor · Community review",L"AI Monitor · 社群審核");
    return !s.initialized ? t : t + format(L" · {} / {} / {}", s.rows.size(),
                                            s.db.catalog.at("companions").size(), s.db.history.size());
}
void update() {
    if (window) {
        if (!state || !state->remote) SetWindowTextW(window,title().c_str());
        InvalidateRect(window,nullptr,FALSE);
    }
}
void select(Tab tab,int index) {
    auto &s=*state;
    s.clear();
    s.notice();
    if (s.tab!=tab) s.first=0;
    s.tab=tab;
    s.index=clamp(index,0,max(0,s.count()-1));
    s.first=clamp(s.first,max(0,s.index-s.visible+1),s.index);
    if (tab!=Pending || !s.count() || !s.rows[s.index].error.empty()) return;
    try {
        auto result=background(tr(L"Checking the original ZIP…",L"正在複查投稿原檔…"),[row=s.rows[s.index],&s] {
            auto c=s.remote?m::read(s.remoteZip):m::reload(row);
            require(c.rawHash==row.hash,"Review bytes changed");
            auto files=collect({},&c.archive);
            auto view=make_unique<Preview>();
            view->art=decode(files,-1);
            for (auto &[key,clip]:view->art->actions)
                if (clip.duration) view->poses.push_back(key);
            auto idle=find(view->poses.begin(),view->poses.end(),"idle");
            if (idle!=view->poses.end()) iter_swap(idle,view->poses.begin());
            view->media.index(*view->art,view->poses);
            if (files.contains("LICENSE")) {
                auto &license=files.at("LICENSE");
                submission::pack::checkLicense(license);
                view->license=wide(license);
            }
            view->thumb.loadBytes({(BYTE*)c.preview.data(),DWORD(c.preview.size())});
            return pair{move(view),move(c)};
        });
        auto &sample=*result.first;
        sample.thumb.upload();
        sample.art->uploadPending();
        require(!sample.poses.empty(),"Missing poses");
        sample.since=ms();
        s.sample=move(result.first);
        auto conflict=issue(m::problem(s.db,result.second));
        s.conflict=!conflict.empty();
        s.notice(conflict,s.conflict);
    } catch (const Cancelled &) {
        s.notice(tr(L"Cancelled. Select the submission again.",L"已取消，請重新選取投稿。"),true);
    } catch (...) {
        s.notice(tr(L"File changed or failed validation. Refresh the inbox.",L"檔案已變更或驗證失敗，請重新整理。"),true);
    }
}
void scanFolder(fs::path folder) {
    auto &s=*state;
    if (folder.empty()) return;
    error_code ec;
    auto dest=fs::canonical(folder,ec);
    require(!ec && !creator::inside(s.root,dest) && !creator::inside(dest,s.root),"Use separate folders for submissions and decisions");
    s.scanned=s.total=size_t(0);
    s.displayed=0;
    auto invalid=s.inbox==dest?s.invalidDigests:set<S>{};
    auto scanned=background(tr(L"Checking private submissions…  Esc to cancel",L"正在檢查待審 ZIP…  Esc 取消"),[&s,dest,&invalid] {
        auto db=m::open(s.root);
        auto rows=m::scan(dest,db,[&s](size_t done,size_t total) {
            s.total=total;
            s.scanned=done;
            return !cancelRequested.load();
        },&invalid);
        s.total=0;
        return pair{move(db),move(rows)};
    });
    s.db=move(scanned.first);
    s.invalidDigests=move(invalid);
    s.inbox=dest;
    s.rows=move(scanned.second);
    select(Pending,0);
    update();
}
S fixture(int i) {
    auto &e=gallery::communityDemo::exhibits().at(i);
    auto files=collect({},&e.archive);
    // Include one silent example, so practice covers both review flows.
    if (i==1) {
        auto manifest=J::parse(files.at("manifest.json"));
        manifest.erase("sounds");
        files.erase("sounds/bell.wav");
        files["manifest.json"]=manifest.dump();
    }
    auto fields=submission::defaults(files);
    fields.en=gallery::communityDemo::characters[i].en;
    fields.zh=gallery::communityDemo::characters[i].zh;
    return submission::envelope(submission::prepare(files,fields,e.preview),true);
}
void start(bool example) {
    state=make_unique<Session>();
    auto &s=*state;
    s.example=example;
    if (example) {
        auto dir=fs::temp_directory_path() / format(L"AIMonitor-Review-{}-{}",GetCurrentProcessId(),ms());
        require(fs::create_directory(dir),"Cannot open private practice folder");
        s.disposable=fs::absolute(dir);
        s.root=s.disposable / L"review";
        auto inbox=s.disposable / L"inbox";
        require(fs::create_directory(s.root) && fs::create_directory(inbox) &&
                saveFile(s.root/L"practice-only","1"),"Cannot prepare practice folder");
        m::initialize(s.root,{});
        s.db=m::open(s.root);
        s.initialized=true;
        for (int i=0;i<2;++i) submission::deliver(inbox,fixture(i));
        m::approve(s.db,m::read(fixture(2)));
        scanFolder(inbox);
    } else {
        require(!env(L"LOCALAPPDATA").empty() && storage.is_absolute(),"Local app data unavailable");
        s.root=storage/L"CommunityReview";
        if (fs::exists(s.root/L".aimonitor-review")) {
            s.db=m::open(s.root);
            s.initialized=true;
        }
    }
}

void initialize(bool imported) {
    auto &s=*state;
    if (s.initialized) return;
    S base;
    if (imported) {
        wchar_t file[32768]{};
        OPENFILENAMEW o{sizeof(o)};
        o.hwndOwner=window;
        o.lpstrFile=file;
        o.nMaxFile=32768;
        o.lpstrFilter=L"Community catalog\0catalog-v1.json;*.json\0";
        o.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_FILEMUSTEXIST|OFN_EXPLORER|OFN_DONTADDTORECENT;
        if (!GetOpenFileNameW(&o)) return;
        base=bytes(file,MiB);
        require(!base.empty(),"Empty file");
    } else if (window && !ask(tr(L"Start with an empty catalog? Use this only before the first community release.",
                                 L"要從空白目錄開始嗎？僅適用於尚未發布第一版社群目錄的情況。")))
        return;
    fs::create_directories(s.root);
    m::initialize(s.root,base);
    s.db=m::open(s.root);
    s.initialized=true;
    select(Pending,0);
}
bool canApprove() {
    auto &s=*state;
    return s.sample && s.sample->media.complete() && !s.conflict && s.credits && s.content;
}
void commitDecision() {
    auto &s=*state;
    int op=s.confirm;
    if (s.remote || !op || !s.count() || (op==Approve && !canApprove()) || (op!=Approve && s.reason<0)) return;
    S reason=op==Approve ? S{} : utf(reasonText(s.reason));
    auto row=s.tab==Pending ? s.rows.at(s.index) : m::Row{};
    auto key=str(s.entry(s.index),"id");
    auto before=s.db;
    // The worker owns a copy. The message pump may repaint the previous
    // snapshot until the atomic commit succeeds. Never publish from the UI.
    auto next=background(tr(L"Verifying and recording decision…",L"正在複查並儲存審核決定…"),
        [db=move(before),row=move(row),key,reason,op]() mutable {
            if (op==Approve) m::approve(db,m::reload(row));
            else if (op==Reject) m::reject(db,m::reload(row),reason);
            else if (op==Withdraw) m::withdraw(db,key,reason);
            else throw runtime_error("Invalid decision");
            return move(db);
        },false);
    s.db=move(next);
    if (s.tab==Pending) s.rows.erase(s.rows.begin()+s.index);
    select(Log,0);
    s.notice(s.example ? tr(L"Practice only. No public changes.",L"僅供演練，沒有變更公開目錄。") :
             op==Reject ? tr(L"Private rejection saved.",L"已儲存私人退件紀錄。") :
                           tr(L"Revision ready for publication.",L"已備妥待發布版本。"));
    update();
}
void showText() {
    auto &s=*state;
    auto &item=s.entry(s.index);
    s.lines.clear();
    auto add=[&](W value) {
        // Wrap conservatively for the minimum width, without splitting a surrogate pair.
        W line;
        int cells=0;
        for (wchar_t c:value) {
            if (c==L'\r') continue;
            if (c==L'\n' || (cells>=57 && !(c>=0xdc00 && c<=0xdfff))) {
                s.lines.push_back(move(line)); line.clear(); cells=0;
                if (c==L'\n') continue;
            }
            line+=c==L'\t' ? L' ' : c;
            cells+=c>127 ? 2 : 1;
        }
        s.lines.push_back(move(line));
    };
    for (auto k : {"name","id","version","author","license","minAppVersion"})
        add(wide(k)+L"   "+wide(str(item,k)));
    for (auto k : {"en","zh-TW"})
        add(wide(k)+L"   "+wide(str(item.at("description"),k)));
    add(L"SHA-256   "+wide(str(item,"sha256")));
    if (s.sample) {
        add(L"ZIP SHA-256   "+wide(s.rows.at(s.index).hash));
        add(L"LICENSE");
        add(s.sample->license.empty()?tr(L"No separate license file.",L"未附獨立授權檔。"):s.sample->license);
    }
    s.textIndex=0;
    s.details=true;
}
void wheel(int direction) {
    auto &s=*state;
    if (s.confirm || !s.initialized) return;
    if (s.inspecting)
        s.sample->media.moveBy(direction);
    else if (s.details)
        s.textIndex=clamp(s.textIndex+3*direction,0,max(0,int(s.lines.size())-s.textPage));
    else
        s.first=clamp(s.first+direction,0,max(0,s.count()-s.visible));
}
void handle(int code) {
    auto &s=*state;
    try {
        if (code==ReturnInbox) code=InboxTab;
        if (code==Language && (!s.remote || s.example) && !s.confirm && !s.details) {
            pref.lang=zh()?1:2;
            ui::theme();
            if (s.sample && s.conflict)
                select(s.tab,s.index);
            else s.notice();
        } else if (!s.initialized) {
            if (code==NewCatalog || code==ImportCatalog) initialize(code==ImportCatalog);
        } else if (s.inspecting) {
            auto &v=*s.sample;
            if (code==Back || v.media.handle(code,*v.art))
                s.details=s.inspecting=false;
        } else if (s.details) {
            if (code==Back) s.details=false;
            if (code==ScrollDown || code==ScrollUp)
                s.textIndex=clamp(s.textIndex+(code==ScrollUp?-1:1)*s.textPage,0,max(0,int(s.lines.size())-s.textPage));
        } else if (s.confirm) {
            if (code==Back) {closeFeedback();s.confirm=0;}
            if (code>=Reason && code<Reason+4) { s.reason=code-Reason; if (s.remote) s.notice(); }
            if (code==Confirm) commitDecision();
        } else if (code==ChooseInbox && !s.example) {
            scanFolder(submit::privateFolder(tr(L"Choose the private folder containing submission ZIPs",L"選擇存放待審 ZIP 的私人收件夾"),
                                             tr(L"Check submissions",L"檢查投稿")));
        } else if (code==RefreshInbox && !s.inbox.empty()) {
            scanFolder(s.inbox);
        } else if (code>=InboxTab && code<=LogTab) {
            select(Tab(code-InboxTab),0);
        } else if (code==PrevPage || code==NextPage) {
            s.first=clamp(s.first+(code==PrevPage?-1:1)*s.visible,0,max(0,s.count()-s.visible));
        } else if (code>=Slot && code<Slot+s.visible && s.first+code-Slot<s.count()) {
            select(s.tab,s.first+code-Slot);
        } else if (s.count()) {
            if ((code==Approve && canApprove()) || (code==Reject && !s.recheck && s.tab==Pending && !s.rows[s.index].hash.empty()) ||
                (code==Withdraw && s.tab==Listed)) {
                s.confirm=code;
                s.reason=-1;
                if (s.sample) s.sample->playing=false;
            } else if (code==Details && (s.sample || s.tab==Listed)) {
                showText();
            } else if (code==Reveal && s.tab==Log && !s.example) {
                auto folder=s.revisionDir();
                require(fs::is_directory(folder) && INT_PTR(ShellExecuteW(window,L"open",folder.c_str(),nullptr,nullptr,SW_SHOWNORMAL))>32,
                        "Cannot open review folder");
            } else if (s.sample) {
                auto &p=*s.sample;
                if (code==CreditCheck && !s.conflict) s.credits=!s.credits;
                if (code==ContentCheck && !s.conflict && p.media.complete()) s.content=!s.content;
                if (code==Inspect) {
                    p.playing=false;
                    s.details=s.inspecting=true;
                    p.media.resume();
                }
                if (code==EyeToggle) p.closed=!p.closed;
                if (code==PrevPose || code==NextPose) {
                    p.pose=(p.pose+int(p.poses.size())+(code==PrevPose?-1:1))%int(p.poses.size());
                    p.since=ms(); p.time=0;
                }
                if (code==PlayPose) {
                    p.since=ms()-p.time;
                    p.playing=!p.playing;
                }
            }
        }
    } catch (const Cancelled &) {
        s.total=0;
        s.notice(tr(L"Cancelled.",L"已取消。"));
    } catch (const m::ScanCancelled &) {
        s.total=0;
        s.notice(tr(L"Inbox scan cancelled.",L"已取消掃描收件夾。"));
    } catch (const m::ScanLimit &) {
        s.total=0;
        s.inbox.clear();
        s.rows.clear();
        s.invalidDigests.clear();
        select(Pending,0);
        constexpr m::incoming::Batch limits{};
        constexpr auto mib=limits.bytes/MiB;
        s.notice(vformat(tr(L"Split the inbox into smaller folders. Each can hold up to {} ZIPs, {} MiB and {} entries in total.",
                            L"請將投稿分到較小的資料夾。每個資料夾最多 {} 份 ZIP、合計 {} MiB，所有項目上限為 {} 個。"),
                         make_wformat_args(limits.files,mib,limits.entries)),true);
    } catch (const exception &) {
        s.total=0;
        if (s.confirm || code==RefreshInbox) {
            s.clear();
            s.notice(tr(L"File or revision changed. Refresh and review again.",L"檔案或版本異常，請重新整理並再次審核。"),true);
        } else {
            s.notice(s.initialized ? tr(L"Check access and use a separate private inbox.",L"請確認存取權限，並選擇獨立的私人收件夾。") :
                                     tr(L"Check the community catalog and folder permissions.",L"請確認社群目錄格式和資料夾權限。"),true);
        }
    }
    buttons.clear();
    down=hover=focus=0;
    update();
}

struct Layout {
    float r, x, len, half;
    Layout(float w) {
        r=clamp(w*.338f,312.f,432.f);
        x=r+24;
        len=w-x-46;
        half=(len-12)/2;
    }
};
void stage(float w,float h,bool full) {
    auto &s=*state;
    auto &v=*s.sample;
    Layout g(w);
    auto &p=ui::colors;
    auto b=box(g.x,203,g.len,h-503);
    if (!full)
        reading.paint(g.r,65,w-g.r-22,h-77,18,false);
    glassui::well(g.x,203,g.len,h-503,14);
    line(g.x+g.len*.39f,219,g.x+g.len*.39f,b.bottom-16,p.edge);
    float center=(b.bottom+182)*.5f;
    float x=g.x+g.len*.195f;
    float thumb=min(114.f,h-546);
    auto &t=v.thumb;
    float k=thumb/max(t.w,t.h);
    t.paint(box(x-t.w*k*.5f,center-t.h*k*.5f,t.w*k,t.h*k),box(0,0,float(t.w),float(t.h)));
    label(tr(L"Submitted preview",L"投稿縮圖"),g.x+6,b.bottom-33,g.len*.39f-12,24,p.muted,12,true,1);
    x=g.x+g.len*.695f;
    auto area=box(g.x+g.len*.39f+5,207,g.len*.61f-10,h-544);
    if (full) animatedArea=area;
    {
        Clip clip(area);
        auto &pose=v.poses.at(v.pose);
        float size=min(173.f,h-549);
        v.art->paint(pose,v.time,x,(area.top+area.bottom+size)*.5f,size,false,v.closed);
    }
    label(tr(L"Actual pack",L"實際模組")+L"   ·   "+clean(wide(v.poses.at(v.pose))),
          g.x+g.len*.39f+6,b.bottom-33,g.len*.61f-12,24,p.accent,12,true,1);
}
bool tick() {
    auto &s=*state;
    if (processing && window && !IsIconic(window) && s.total && s.scanned.load()!=s.displayed) {
        s.displayed=s.scanned.load();
        InvalidateRect(window,nullptr,FALSE);
    }
    if (!s.sample || !s.sample->playing || s.details || s.confirm || processing || busy || !window) return false;
    if (IsIconic(window)) {
        s.sample->since=ms()-s.sample->time;
        return false;
    }
    s.sample->time=ms()-s.sample->since;
    return true;
}
void render(float w,float h) {
    auto &s=*state;
    auto &p=ui::colors;
    auto [r,x,len,half]=Layout(w);
    auto mode=s.example?tr(L"Review demo",L"審核演練"):tr(L"Review center",L"社群審核中心");
    glassui::well(22,16,32,32,11);
    rect(28,25,20,5,2.5f,p.accent);
    rect(28,34,14,5,2.5f,pref.light?0xcd601d:0xffac70);
    label(mode,65,11,133,42,p.ink,18,true);
    if (!s.remote || s.example) button(Language,201,14,48,36,tr(L"ZH",L"EN"),false,!s.confirm&&!s.details);
    button(CloseSettings,w-60,14,38,36,L"✕");
    if (!s.initialized) {
        reading.paint(22,65,w-44,h-78,18);
        float cx=w/2;
        gallery::communityDemo::invitation(cx,h*.42f);
        label(tr(L"Set up your private review desk",L"建立私人審核工作區"),cx-340,h*.42f+14,680,44,p.ink,25,true,1);
        label(tr(L"Import the current community catalog. For a gallery with no published catalog yet, start empty.",
                 L"請匯入目前已發布的社群目錄。如果社群目錄還沒有上線，可以從空白目錄開始。"),
              cx-295,h*.42f+67,590,62,p.muted,15,false,1,true);
        button(NewCatalog,cx-229,h*.42f+156,222,44,tr(L"Start empty",L"建立空白目錄"));
        button(ImportCatalog,cx+7,h*.42f+156,222,44,tr(L"Import catalog-v1.json",L"匯入 catalog-v1.json"),false,true,true);
        label(s.error?s.note:tr(L"Local decisions only. Publication requires a separate maintainer action.",
                                 L"決定只會儲存在本機，需由管理者另行發布。"),60,h-85,w-120,44,s.error?p.warn:p.muted,14,true,1);
        return;
    }
    bool browse=!s.confirm && !s.details;
    if (s.remote) {
        label((s.example?tr(L"Practice  ·  ",L"演練  ·  "):tr(L"Private  ·  ",L"私人  ·  "))+
              wide(s.remoteId.substr(0,12))+L"    /    "+wide(s.creator),269,14,w-509,36,p.accent,13,true);
        button(portal::Return,w-225,14,150,36,tr(L"Back to inbox",L"返回待審清單"),false,browse);
    } else {
    for (int i=0;i<3;++i) {
        auto name=i==0?tr(L"Inbox",L"待審"):i==1?tr(L"Catalog",L"目錄"):tr(L"History",L"審核紀錄");
        auto n=i==0?s.rows.size():i==1?s.db.catalog.at("companions").size():s.db.history.size();
        button(InboxTab+i,259+i*123.f,14,116,36,name+L"  "+to_wstring(n),s.tab==i,browse);
    }
    if (!s.example)
        button(ChooseInbox,w-260,14,134,36,tr(L"Select inbox",L"選擇收件夾"),false,browse,s.inbox.empty());
    else
        label(tr(L"Offline demo",L"離線示範"),w-262,14,127,36,p.accent,13,true,2);
    button(RefreshInbox,w-117,14,43,36,L"↻",false,browse&&!s.inbox.empty());
    }
    reading.paint(22,65,r-36,h-77,18);
    reading.paint(r,65,w-r-22,h-77,18);
    W listName=s.tab==Pending?tr(L"Incoming ZIPs",L"待審投稿"):
               s.tab==Listed?tr(L"Local catalog",L"本機目錄"):tr(L"Review history",L"審核紀錄");
    label(listName,42,82,r-156,29,p.ink,16,true);
    if (!s.remote) label(L"v"+to_wstring(val(s.db.catalog,"catalogVersion")),r-117,82,82,29,p.accent,13,true,2);
    s.visible=max(1,int((h-219)/81));
    s.first=clamp(s.first,0,max(0,s.count()-s.visible));
    for (int i=0;i<s.visible && s.first+i<s.count();++i) {
        int j=s.first+i;
        bool on=j==s.index;
        auto &item=s.entry(j);
        float y=125+i*81.f;
        if (browse) buttons.push_back({Slot+i,box(34,y,r-60,73)});
        bool hot=hover==Slot+i || focus==Slot+i;
        if (on||hot)
            rect(34,y,r-60,73,12,p.accent,on?.12f:.06f,p.accent,on?1.4f:1.f);
        else line(45,y+73,r-48,y+73,p.edge);
        bool bad=item.is_null();
        W name=bad?tr(L"Invalid ZIP",L"無法驗證 ZIP") : s.tab==Log?decisionTitle(str(item,"action")):wide(str(item,"name"));
        W sub=bad?s.rows[j].path.filename().wstring():s.tab==Log?wide(str(item,"id")):wide(str(item,"author"));
        auto ver=bad?W{}:L"v"+wide(str(item,"version"));
        label(name,49,y+8,r-161,28,bad?p.warn:on?p.accent:p.ink,15,true);
        label(ver,r-113,y+9,71,25,p.muted,12,false,2);
        label(clean(sub),49,y+36,r-92,24,p.muted,13);
    }
    float bottom=h-71;
    button(PrevPage,39,bottom,42,35,L"↑",false,browse&&s.first>0);
    button(NextPage,r-73,bottom,42,35,L"↓",false,browse&&s.first+s.visible<s.count());
    label(s.count()?format(L"{} – {}   /   {}",s.first+1,min(s.count(),s.first+s.visible),s.count()):L"0",
          86,bottom,r-163,35,p.muted,12,false,1);
    if (processing) {
        label(message,x,h*.44f,len,75,p.accent,16,true,1,true);
        if (auto n=s.total.load()) {
            auto count=s.scanned.load();
            rect(x+40,h*.44f+92,len-80,5,2.5f,p.edge);
            if (count) rect(x+40,h*.44f+92,(len-80)*float(count)/float(n),5,2.5f,p.accent);
            label(format(L"{} / {}",count,n),x,h*.44f+104,len,33,p.muted,13,false,1);
        }
        return;
    }
    if (!s.count()) {
        gallery::communityDemo::invitation(x+len/2,h*.46f);
        auto empty=s.tab==Pending?(s.inbox.empty()?tr(L"Choose a private inbox",L"選擇私人收件夾"):tr(L"Inbox clear",L"沒有待審投稿")):
                   s.tab==Listed?tr(L"No companions listed",L"目前沒有上架作品"):tr(L"No decisions recorded",L"還沒有審核紀錄");
        label(empty,x,h*.46f+20,len,42,p.ink,22,true,1);
        label(s.note.empty()?tr(L"Only approved work can enter the local catalog. Nothing is published automatically.",
              L"只有核准的作品會加入本機目錄。所有變更都需要另外發布。"):s.note,x+30,h*.46f+78,len-60,66,
              s.error?p.warn:p.muted,14,false,1,true);
        return;
    }
    auto &item=s.entry(s.index);
    if (s.inspecting) {
        auto &v=*s.sample;
        v.media.render(*v.art,v.thumb,x,len,h);
        return;
    }
    if (s.details) {
        label(tr(L"Listing & license",L"刊登資料與授權"),x,89,len-135,35,p.ink,20,true);
        button(Back,x+len-116,87,116,36,tr(L"Back",L"返回"));
        s.textPage=max(1,int((h-238)/24));
        s.textIndex=clamp(s.textIndex,0,max(0,int(s.lines.size())-s.textPage));
        for (int i=0;i<s.textPage && s.textIndex+i<int(s.lines.size());++i)
            label(s.lines[s.textIndex+i],x,144+24.f*i,len,24,p.ink,13);
        button(ScrollUp,x,h-80,80,34,L"↑",false,s.textIndex>0);
        button(ScrollDown,x+len-80,h-80,80,34,L"↓",false,s.textIndex+s.textPage<int(s.lines.size()));
        label(format(L"{} / {}",s.textIndex+1,s.lines.size()),x+82,h-80,len-164,34,p.muted,13,false,1);
        return;
    }
    if (item.is_null() && !s.confirm) {
        label(tr(L"Submission blocked",L"無法進入審核"),x,112,len,47,p.warn,22,true);
        label(clean(s.rows[s.index].path.filename().wstring()),x,178,len,40,p.ink,15,true);
        label(tr(L"The ZIP is invalid or unavailable. Ask for a new review ZIP, then refresh. Other submissions remain available.",
                 L"檔案已損壞、無法讀取或格式不符。請向作者索取新的待審 ZIP 後重新整理。其他作品仍可審核。"),
              x,235,len,100,p.muted,15,false,0,true);
        if (s.remote) button(Reject,x,h-83,len,44,tr(L"Reject invalid ZIP",L"退回無效 ZIP"));
        return;
    }
    auto key=item.is_null()?wide(s.remoteId):wide(str(item,"id"));
    auto ver=item.is_null()?W{}:wide(str(item,"version"));
    auto author=item.is_null()?W{}:wide(str(item,"author"));
    auto name=item.is_null()?tr(L"Invalid ZIP",L"無效 ZIP"):wide(str(item,"name"));
    float right=x+half+12;
    auto pairButtons=[&](int a,int b,W aText,W bText,bool leftOn,bool rightOn,bool primaryRight) {
        button(a,x,h-83,half,44,aText,false,leftOn,!primaryRight);
        button(b,right,h-83,half,44,bText,false,rightOn,primaryRight);
    };
    if (s.confirm) {
        bool approve=s.confirm==Approve, reject=s.confirm==Reject;
        auto ask=approve?tr(L"Approve this version?",L"核准這個版本？"):
                 reject?tr(L"Reject this submission?",L"退回這件投稿？"):tr(L"Delist this companion?",L"下架這隻精靈？");
        label(ask,x,101,len,46,approve?p.accent:p.warn,23,true);
        label(item.is_null()?name:name+L"   ·   v"+ver+L"   ·   "+author,x,160,len,31,p.ink,16,true);
        label(key,x,196,len,27,p.muted,14);
        if (approve) {
            label(s.remote?tr(L"Recheck the ZIP and record approval. Open Approved within 7 days to preview and publish.",
                     L"再次核對原始 ZIP 並記錄核准結果。請於 7 天內前往「已核准」預覽並發布。"):
                  tr(L"The original ZIP will be checked again. Approval prepares the pack, preview and catalog for a separate publication step.",
                     L"將再次核對原始 ZIP。核准後會備妥模組、預覽圖與新版社群目錄，等待管理者另行發布。"),
                  x,250,len,103,p.ink,16,false,0,true);
            label(L"ZIP SHA-256   "+wide(s.rows[s.index].hash),x,376,len,61,p.muted,13,false,0,true);
        } else {
            for (int i=0;i<4;++i)
                button(Reason+i,x,234+i*45.f,len,39,reject&&i==3?tr(L"Other reason",L"其他原因"):reasonText(i),s.reason==i);
            if(s.remote && reject)feedbackField(x,422,len,w);
        }
        auto info=approve?tr(L"Nothing is uploaded or published automatically.",L"不會自動上傳或發布。"):
                  reject?tr(L"The reason stays private. No message will be sent.",L"原因只會保留在私人紀錄，不會自動通知投稿者。"):
                  tr(L"Pending approval is canceled. Publish a delisting separately for live listings. Existing downloads remain.",
                     L"未發布的核准將取消。已上架的作品需另行發布下架決定，既有下載檔案仍會保留。");
        if (s.remote) info=s.error?s.note:s.example ? tr(L"Offline practice. Nothing will be uploaded.",L"離線演練，不會上傳。"):
            approve ? tr(L"Approval does not publish the companion.",L"核准後不會自動公開作品。"):
                      tr(L"The creator will see this reason.",L"投稿者會看到退件原因。");
        label(info,x,h-165,len,54,s.remote&&s.error?p.warn:p.muted,14,false,0,true);
        auto yes=approve?tr(L"Confirm approval",L"確認核准"):reject?tr(L"Confirm rejection",L"確認退件"):tr(L"Confirm delisting",L"確認下架");
        auto no=tr(L"Cancel",L"取消");
        if (reject) pairButtons(Back,Confirm,no,yes,true,s.reason>=0,true);
        else pairButtons(Confirm,Back,yes,no,approve||s.reason>=0,true,false);
        return;
    }

    if (s.tab==Log) {
        auto op=str(item,"action");
        label(decisionTitle(op),x,102,len,42,p.accent,23,true);
        label(key+L"    ·    v"+ver,x,164,len,36,p.ink,18,true);
        label(author+L"    ·    "+date(val(item,"at"),L"%Y/%m/%d  %H:%M"),x,209,len,32,p.muted,14);
        glassui::well(x,268,len,139,15);
        auto revision=s.revisionDir().filename().wstring();
        label(tr(L"Decision  ",L"審核編號  ")+revision+L"    ·    "+tr(L"Catalog  ",L"目錄  ")+
              to_wstring(val(item,"catalogVersion")),x+18,283,len-36,29,p.ink,15,true);
        W description=op=="reject"?tr(L"Private reason   ·   ",L"私人退件原因   ·   ")+wide(str(item,"reason")):
                      op=="withdraw"?tr(L"Private reason   ·   ",L"私人下架原因   ·   ")+wide(str(item,"reason")):
                      tr(L"Pack, preview and catalog prepared.",L"已備妥模組、預覽圖及新版社群目錄。");
        label(description,x+18,320,len-36,66,p.muted,14,false,0,true);
        W note=s.example ? tr(L"Practice only. All decisions are discarded when you close this window.",L"這是離線演練。關閉視窗後將清除本次決定。") :
               op=="reject" ? tr(L"Nothing is published or sent to the creator.",L"沒有公開檔案，也不會自動傳送訊息給作者。") :
               tr(L"Local revision only. Use the publishing tool in catalog order. Never share the private folder.",
                  L"這是本機待發布版本。請依目錄版本順序使用發布工具，不要分享私人紀錄資料夾。");
        label(s.error?s.note:note,x,h-211,len,82,s.error?p.warn:p.muted,14,false,0,true);
        if (!s.example) button(Reveal,right,h-83,half,44,tr(L"Open decision folder",L"開啟審核資料夾"));
        button(ReturnInbox,x,h-83,half,44,tr(L"Back to inbox",L"回到待審清單"),false,true,true);
        return;
    }
    label(name+L"   ·   v"+ver,x,82,len-141,37,p.ink,20,true);
    button(Details,x+len-136,85,136,34,tr(L"View details",L"檢視完整資料"),false,s.tab==Listed||bool(s.sample));
    label(key+L"   ·   "+author+L"   ·   "+wide(str(item,"license")),x,121,len,29,p.muted,14);
    auto providers=item.at("providers");
    W info=providers.size()==2?L"Codex + Claude":providers.at(0)=="claude"?L"Claude":L"Codex";
    info+=format(L"    ·    {} {}    ·    {} {}    ·    AIMonitor ≥ {}",val(item,"actions"),
                 tr(val(item,"actions")==1?L"action":L"actions",L"個動作"),val(item,"sounds"),
                 tr(val(item,"sounds")==1?L"sound":L"sounds",L"個音效"),wide(str(item,"minAppVersion")));
    label(info,x,157,len,28,p.accent,13,true);
    if (s.tab==Listed) {
        line(x,203,x+len,203,p.edge);
        label(wide(str(item.at("description"),zh()?"zh-TW":"en")),x,225,len,97,p.ink,15,false,0,true);
        label(tr(L"Release",L"發布標籤")+L"   ·   "+wide(str(item,"release")),x,358,len,37,p.ink,14,true);
        label(L"SHA-256   "+wide(str(item,"sha256")),x,401,len,54,p.muted,13,false,0,true);
        label(s.error?s.note:tr(L"Local catalog. Publication is separate.",L"此處顯示本機目錄，公開發布須另行操作。"),
              x,h-165,len,50,s.error?p.warn:p.muted,14,false,0,true);
        button(Withdraw,right,h-83,half,44,tr(L"Delist…",L"下架…"));
        return;
    }
    if (s.sample) {
        stage(w,h,true);
        auto &v=*s.sample;
        button(PrevPose,x,h-285,44,35,L"‹",false,v.poses.size()>1);
        button(PlayPose,x+53,h-285,half-106,35,v.playing?tr(L"Pause",L"暫停動作"):tr(L"Play",L"播放動作"));
        button(NextPose,x+half-44,h-285,44,35,L"›",false,v.poses.size()>1);
        button(EyeToggle,right,h-285,84,35,tr(L"Eyes shut",L"閉眼預覽"),v.closed);
        button(Inspect,right+92,h-285,half-92,35,tr(L"Check media",L"檢查素材"),false,true,!v.media.complete());
    }
    auto check=[&](int code,float y,bool on,W text) {
        bool enabled=s.sample && !s.conflict && (code!=ContentCheck || s.sample->media.complete());
        if (enabled) buttons.push_back({code,box(x,y,len,41)});
        bool hot=enabled && (focus==code || hover==code);
        rect(x,y,len,41,11,p.accent,on?.13f:.035f,hot||on?p.accent:p.edge,1);
        rect(x+12,y+11,18,18,5,on?p.accent:p.field,1,enabled?p.accent:p.edge,1.2f);
        if (on) {
            line(x+16,y+20,x+20,y+24,p.field,2);
            line(x+20,y+24,x+26,y+16,p.field,2);
        }
        label(text,x+42,y,len-50,41,enabled?p.ink:p.muted,13,true);
    };
    auto hint=s.note.empty()?clean(s.rows[s.index].path.filename().wstring()):s.note;
    if (s.sample && !s.sample->media.complete() && !s.error)
        hint=tr(L"Check media before approval",L"核准前請檢查素材")+L"   ·   "+s.sample->media.progress();
    label(hint,x,h-244,len,42,s.error?p.warn:p.muted,13,false,0,true);
    check(CreditCheck,h-196,s.credits,tr(L"I verified the creator’s identity and distribution rights.",L"我已核對作者身分及散布授權。"));
    check(ContentCheck,h-147,s.content,tr(L"I reviewed the listing, images, animation and audio.",L"我已檢查刊登資料、圖像、動作及音效。"));
    pairButtons(Reject,Approve,tr(L"Reject…",L"退件…"),tr(L"Approve…",L"核准…"),!s.recheck&&!s.rows[s.index].hash.empty(),canApprove(),true);
}
} // namespace manager::review
