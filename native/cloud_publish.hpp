#pragma once
// Included inside manager::portal. Never derive process names or command arguments from a pack.
namespace publishing {
struct Plan {
    Ticket t;
    S head, previous;
    gallery::Item item;
    Sprite thumb;
    bool removing=false, verifyOnly=false;
};
unique_ptr<Plan> current;
void reset() {current.reset();}
fs::path root() {return storage/L"CommunityReview";}
W friendly(const Ticket &t) {
    if (t.phase=="withdrawn") return tr(L"Delisted",L"已下架");
    if (t.phase=="superseded") return tr(L"Replaced",L"已有新版");
    if (t.phase=="published") return tr(L"Published",L"已發布");
    if (t.phase=="withdrawing") return tr(L"Delisting",L"下架中");
    if (t.phase=="publishing") return tr(L"Verifying",L"待驗證");
    if (t.status=="approved" && t.due && t.due<=time(nullptr)) return tr(L"ZIP expired",L"原稿已過期");
    return phase(t.status);
}
J request(const Plan &p,const S &action) {
    auto &t=p.t;
    require(!testing && !demo && !practicing() && cloud::admin() && hex(t.key,32) &&
            hex(t.digest,64) && t.status=="approved","cloud-denied");
    auto reply=cloud::api("POST","/v1/review/"+t.key+"/publication",
        J{{"action",action},{"operation",p.removing?"withdraw":"publish"},{"head",p.head},
          {"creator",t.creator},{"sha256",t.hash},{"packId",t.pack},{"version",t.version},{"digest",t.digest}});
    require(str(reply,"id")==t.key,"cloud-invalid");
    return reply;
}
S catalogBytes() {
    return gallery::fetch(W(gallery::origin)+L"community/catalog-v1.json",MiB,{},cancelRequested);
}
void match(const Ticket &t,const gallery::Item &item) {
    require(item.community && item.id==t.pack && item.version==t.version && item.sha256==t.digest &&
            item.author==t.author,"cloud-conflict");
}
bool verifyPublic(const Plan &p,S &raw) {
    try {
        raw=catalogBytes();
        auto items=gallery::parseCatalog(raw,true);
        for (auto &item:items) if (item.id==p.t.pack) {
            if (p.removing) return false;
            match(p.t,item);
            auto data=gallery::fetch(W(gallery::releases)+wide(item.release+"/"+item.file),item.size,{},cancelRequested);
            require(data.size()==item.size && m::store::hashOf(data)==item.sha256,"cloud-invalid");
            auto files=collect({},&data);
            gallery::verifyPack(item,*decode(files,-1));
            gallery::verifyPreview(item,gallery::fetch(W(gallery::origin)+wide(item.preview),2*MiB,{},cancelRequested));
            return true;
        }
        return p.removing;
    } catch (...) {return false;}
}
using Tool=galleryPublish::Tool;
gallery::Item checked(const Ticket &t,const m::Candidate &c) {
    auto row=c.doc.at("listing");
    row["approved"]=true;
    auto item=gallery::detail::parseItem(row,true);
    require(t.hash==c.rawHash,"cloud-invalid");
    match(t,item);
    return item;
}
fs::path stage(m::Inbox &db,const Plan &p,const m::Candidate *c) {
    auto row=m::store::findRow(db.catalog,p.t.pack);
    for(size_t n=db.history.size();n;--n) {
        auto &d=db.history[n-1];
        if(str(d,"id")!=p.t.pack || str(d,"action")=="reject") continue;
        if(str(d,"version")==p.t.version && (p.removing?str(d,"action")=="withdraw":
            str(d,"action")=="approve" && str(d,"sha256")==p.t.hash))
            return m::revision(db,n);
        break;
    }
    if(p.removing) {
        require(row && str(*row,"sha256")==p.t.digest && str(*row,"version")==p.t.version,"cloud-conflict");
        m::withdraw(db,p.t.pack,"Maintainer delisted the approved edition");
    } else {
        require(c && m::problem(db,*c).empty(),"cloud-conflict");
        m::approve(db,*c);
    }
    return m::revision(db);
}
void preview(const Ticket &t) {
    require(admin() && t.status=="approved" && hex(t.digest,64),"cloud-denied");
    auto result=background(tr(L"Checking the approved release…",L"正在核對核准版本與公開圖庫…"),[&]{
        auto p=make_unique<Plan>();
        p->t=t;
        p->removing=t.phase=="published" || t.phase=="withdrawing";
        auto snapshot=practicing()?J{{"head",S(40,'a')},{"phase",t.phase}}:request(*p,"preview");
        p->head=str(snapshot,"head"); p->previous=str(snapshot,"previous");
        require(hex(p->head,40) && str(snapshot,"phase")==t.phase,"cloud-conflict");
        p->verifyOnly=(t.phase=="withdrawing" && p->previous.empty()) ||
            (t.phase=="publishing" && p->previous==t.version && flag(snapshot,"released"));
        if (!practicing() && !p->verifyOnly) {Tool check;}
        S png;
        if (!practicing() && (p->removing || p->verifyOnly || t.due<=time(nullptr))) {
            auto db=m::open(root());
            auto row=m::store::findRow(db.catalog,t.pack);
            if(!row && p->removing && !db.history.empty()) {
                auto base=J::parse(m::store::load(m::revision(db)/L"private"/L"base.json"));
                auto original=m::store::findRow(base,t.pack);
                require(original,"cloud-conflict");
                p->item=gallery::detail::parseItem(*original,true);
            } else {
                require(row,"cloud-conflict");
                p->item=gallery::detail::parseItem(*row,true);
            }
            match(t,p->item);
            for(size_t n=db.history.size();n;--n) if(str(db.history[n-1],"sha256")==t.hash) {
                png=m::store::load(m::revision(db,n)/L"public"/wide(p->item.preview),2*MiB);
                break;
            }
            if(png.empty() && !p->verifyOnly)
                png=gallery::fetch(W(gallery::origin)+wide(p->item.preview),2*MiB,{},cancelRequested);
        } else {
            auto c=m::read(downloadTicket(t));
            p->item=checked(t,c);
            png=move(c.preview);
        }
        if(!png.empty()){
            gallery::verifyPreview(p->item,png);
            p->thumb.loadBytes({(BYTE*)png.data(),DWORD(png.size())});
        }
        return p;
    });
    if(result->thumb.w) result->thumb.upload();
    current=move(result);
}
void publish() {
    require(current && admin(),"cloud-denied");
    auto &p=*current;
    auto done=p.removing?"withdrawn":"published";
    if(practicing()) {
        auto c=m::read(downloadTicket(p.t));
        checked(p.t,c);
        for(auto &t:desk.samples) if(t.key==p.t.key) t.phase=done;
        if(!p.removing){
            auto files=collect({},&c.archive);
            celebrate(p.t,{},decode(files,-1));
        }
    } else {
        if (!p.verifyOnly) background(tr(L"Checking and updating GitHub…",L"正在驗證並更新 GitHub 圖庫…"),[&] {
            Tool tool;
            cloud::refresh();
            require(cloud::admin(),"cloud-denied");
            optional<m::Candidate> c;
            if(!p.removing){
                c.emplace(m::read(downloadTicket(p.t)));
                checked(p.t,*c);
            }
            auto path=root();
            if(!fs::exists(path/m::store::index)) m::initialize(path,catalogBytes());
            auto db=m::open(path);
            require(str(request(p,"begin"),"phase")== (p.removing?"withdrawing":"publishing"),"cloud-conflict");
            auto revision=stage(db,p,c?&*c:nullptr);
            m::validateRevision(revision);
            tool.run(revision,p.head,db.head);
            return true;
        },false);
        p.verifyOnly=true;
        auto verified=background(tr(L"Verifying the public gallery…",L"正在從公開圖庫驗證發布結果…"),[&]{
            S raw;
            require(verifyPublic(p,raw),"publish-cache");
            require(str(request(p,"finish"),"phase")==done,"publish-sync");
            return raw;
        },false);
        gallery::browser.acceptPublished(library.root,verified);
    }
    reset();
    notice(practicing()?tr(L"Practice complete. No public changes.",L"演練完成，未變更公開圖庫。"):
           tr(L"Gallery verified. Status updated.",L"已驗證公開圖庫並更新投稿狀態。"));
    reload(Approved);
}
void renderPlan(float w,float h) {
    auto &plan=*current;
    auto &item=plan.item;
    auto &p=ui::colors;
    float x=w*.36f, y=108, len=w-x-54;
    auto &t=plan.thumb;
    label(plan.removing?tr(L"Delist companion",L"下架預覽"):tr(L"Release preview",L"發布預覽"),52,88,w-100,36,p.accent,20,true);
    if(t.w && t.h){
        float k=min(x-86,h-300.f)/max(t.w,t.h);
        t.paint(box(x/2-t.w*k/2,(h-40-t.h*k)/2,t.w*k,t.h*k),box(0,0,float(t.w),float(t.h)));
    }
    label(wide(item.name),x,y,len,40,p.ink,22,true);
    label(wide(item.id),x,y+42,len,25,p.muted,13);
    auto change=plan.removing?tr(L"Delist",L"下架"):plan.previous.empty()?tr(L"New",L"新增"):tr(L"Update",L"更新");
    label(change+L"   ·   "+(plan.previous.empty()||plan.removing?W{}:wide(plan.previous)+L" → ")+wide(item.version)+
          L"   ·   "+gallerySize(item),x,y+77,len,30,p.accent,16,true);
    label(wide(item.author+"   ·   "+item.license),x,y+109,len,28,p.ink,14);
    label(practicing()?tr(L"Offline practice only",L"離線演練，不會公開"):L"GitHub   /   csfishy/AIMonitor-Gallery",x,y+144,len,28,p.ink,14,true);
    label(plan.removing?tr(L"Existing downloads and installations will remain.",L"僅移除圖庫項目，已下載及已安裝的版本會保留。"):
        wide(zh()?item.descriptionZh:item.descriptionEn),x,y+179,len,max(36.f,h-440),p.muted,14,false,0,true);
    auto confirm=plan.verifyOnly?tr(L"Retry verification",L"重試驗證"):plan.removing?tr(L"Confirm delisting",L"確認下架"):tr(L"Confirm publication",L"確認發布");
    button(Back,52,h-130,(w-118)/2,42,tr(L"Cancel",L"取消"));
    button(ReleaseNow,w/2+7,h-130,(w-118)/2,42,confirm,false,true,true);
}
} // namespace publishing
