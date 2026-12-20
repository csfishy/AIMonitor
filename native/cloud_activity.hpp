#pragma once
// Included inside manager::portal. Only the UI thread consumes responses or paints companions.
LL nextCheck{};
unsigned revision{};
bool polling=false;
J usage;
fs::path privateFile(const S &key) {return storage/wide("cloud-receipts-"+key+".dat");}
J history(const S &key) {
    if(testing||demo||!hex(key,64))return J::object();
    auto data=cloud::client::protectedData(privateFile(key));
    return data.is_object()?data:J::object();
}
void rememberDraft(const S &id,const submit::Draft &d){
    auto key=cloud::client::identity();
    if(!hex(key,64)||testing||demo)return;
    auto data=history(key);
    const auto &f=d.fields;
    data[id]=J{{"status","pending"},{"source",d.sourceId},{"created",epoch()},
        {"slug",f.slug},{"author",f.author},{"license",f.license},{"minimum",f.minimum},{"en",f.en},{"zh",f.zh}};
    cloud::client::protectFile(privateFile(key),data);
    nextCheck=ms()+1800000;
}
// A short rising bell chord. Generate once on first use, with no file or background playback loop.
shared_ptr<S> publicationChime(){
    static auto wave=[]{
        constexpr int rate=24000,n=rate*11/10;
        auto bytes=make_shared<S>(44+n*2,'\0');
        auto put=[&](int pos,int value,int count=4){
            for(int i=0;i<count;++i)(*bytes)[pos+i]=char((value>>(i*8))&255);
        };
        bytes->replace(0,4,"RIFF");put(4,36+n*2);bytes->replace(8,8,"WAVEfmt ");
        put(16,16);put(20,1,2);put(22,1,2);put(24,rate);put(28,rate*2);put(32,2,2);put(34,16,2);
        bytes->replace(36,4,"data");put(40,n*2);
        constexpr double notes[]={659.255,830.61,987.77,1318.51};
        for(int i=0;i<n;++i){
            double v=0;
            for(int j=0;j<4;++j){
                double t=double(i)/rate-j*.112;
                if(t<0)continue;
                double a=6.28318530718*notes[j]*t;
                v+=min(1.,t*180)*exp(-6*t)*(sin(a)+.14*sin(2.005*a));
            }
            put(44+2*i,int(v*6500*min(1.,(n-i)/1200.)),2);
        }
        return bytes;
    }();
    return wave;
}
void celebrate(const Ticket &t,const S &source,shared_ptr<packs::Art> art={}){
    if(!pref.pets || (testing&&!art))return;
    try{
        for(const S &id:{t.pack,source})if(!art && !id.empty() && library.entries.contains(id)){
            try{art=library.current(id);break;}catch(...){}
        }
        int who=art&&!art->supports(0)?1:0;
        if(pets::findId("gallery-publication-"+t.key))return;
        auto pet=pets::spawn(who,nullptr);
        if(!pet)return;
        if(art){pet->art=art;pet->job=0;}
        Event e{who,Begin,"gallery-publication-"+t.key};
        e.phase=Done;
        e.summary=(practicing()?tr(L"Practice release complete! ",L"模擬上架成功！ "):tr(L"Your companion is live! ",L"你的精靈已經上架了！ "))+clean(wide(t.pack));
        pets::attach(*pet,move(e));
        pet->finished=ms();
        pet->party=rnd(4);
        pet->celebration=pet->art->variant(pet->art->celebrations,"party."+to_string(pet->party));
        pet->dirty=true;
        pets::trim();
        if(pref.sound)audio.play(Completed,publicationChime());
    }catch(...){}
}
bool waiting(const Ticket &t){
    return t.status=="pending" || (t.status=="approved" && (t.phase=="publishing" ||
           ((t.phase.empty()||t.phase=="ready") && t.due>epoch())));
}
bool changedStatus(const S &previous,const S &status){
    return !previous.empty() && previous!=status && (status=="published"||status=="ready"||
            status=="approved"||status=="rejected"||status=="expired"||status=="withdrawn");
}
void receive(const S &key,const Page &page,bool viewed){
    if(testing||demo||!hex(key,64)||key!=cloud::client::identity())return;
    auto data=history(key);
    bool pending=false; // Older pages can also contain a still-open review.
    for(const auto &t:page.items){
        auto &row=data[t.key];
        S status=t.phase.empty()?t.status:t.phase;
        S previous=str(row,"status");
        if(changedStatus(previous,status)){
            unread=true;
            alert(L"AI Monitor",publishing::friendly(t)+L" · "+clean(wide(t.pack.empty()?t.key.substr(0,8):t.pack)));
            if(status=="published")celebrate(t,str(row,"source"));
        }
        row["status"]=status;
        row["created"]=t.created;
        row["waiting"]=waiting(t);
        pending|=waiting(t);
    }
    if(!page.next.empty())for(auto &v:data)
        if(v.is_object() && flag(v,"waiting") && val(v,"created")>=epoch()-37*86400)pending=true;
    if(viewed)unread=false;
    data["unread"]=unread;
    for(auto it=data.begin();it!=data.end();)
        if(it.value().is_object() && val(it.value(),"created")<epoch()-120*86400)it=data.erase(it);
        else ++it;
    cloud::client::protectFile(privateFile(key),data);
    nextCheck=(pending||cloud::admin())?ms()+1800000:LLONG_MAX;
    if(window)InvalidateRect(window,nullptr,FALSE);
}
J stats(){
    try{return cloud::api("GET","/v1/usage");}catch(...){return {};}
}
void checkUpdates(bool opening=false){
    if(testing||demo||polling||processing||!cloud::signedIn())return;
    static LL last{};
    if(ms()<nextCheck && (!opening || ms()-last<60000))return;
    last=ms();nextCheck=last+1800000;
    const auto key=cloud::client::identity();
    const auto serial=revision;
    polling=true;
    thread([key,serial]{
        try{
            if(cloud::name().empty())cloud::refresh();
            auto page=parsePage(cloud::api("GET","/v1/submissions?limit=20"),Mine);
            auto records=history(key);
            Page tracked=page;
            // Only follow cursors for outstanding receipts missing from the first page.
            set<S> missing;
            for(auto it=records.begin();it!=records.end();++it)
                if(it.value().is_object()&&flag(it.value(),"waiting")&&val(it.value(),"created")>=epoch()-37*86400)
                    missing.insert(it.key());
            for(auto &t:page.items)missing.erase(t.key);
            for(int i=0;i<5&&!missing.empty()&&!tracked.next.empty()&&key==cloud::client::identity();++i){
                auto more=parsePage(cloud::api("GET","/v1/submissions?limit=20&cursor="+tracked.next),Mine);
                tracked.next=more.next;
                for(auto &t:more.items)if(missing.erase(t.key))tracked.items.push_back(t);
            }
            auto summary=cloud::admin()?stats():J{};
            post([key,serial,page=move(page),tracked=move(tracked),summary=move(summary)]{
                polling=false;
                if(serial!=revision || key!=cloud::client::identity() || !cloud::signedIn())return;
                if(summary.is_object()){
                    usage=summary;
                    LL end=val(summary,"deadline");
                    if(end>epoch() && end<=epoch()+86400 && val(history(key),"warned")!=end){
                        alert(L"AI Monitor",tr(L"An approved ZIP expires within 24 hours.",L"有已核准的原稿將於 24 小時內到期。"));
                        auto data=history(key);data["warned"]=end;
                        cloud::client::protectFile(privateFile(key),data);
                        unread=true;
                    }
                }
                const bool visible=desk.visible&&desk.tab==Mine&&!desk.composing&&desk.cursors.empty()&&!desk.detail;
                receive(key,tracked,visible && tracked.items.size()==page.items.size());
                if(visible&&!processing&&!down)desk.page=page;
            });
        }catch(...){post([]{polling=false;});}
    }).detach();
}
void startup(){
    if(cloud::client::restore()){
        unread=flag(history(cloud::client::identity()),"unread");
        checkUpdates();
    }
}
