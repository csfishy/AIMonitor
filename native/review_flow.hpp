// Local, per-conversation review. A checkpoint is committed only after the
// whole batch passes source validation. The reader owns all mutable UI state.
namespace flow {
using namespace navigator;
constexpr int mode=70,decisions=71,transfer=72,health=73;
enum class Stage {Locate,Read,Pack,Confirm,Connect,Analyze,Verify};
int choice=0;
void closeSheet();
void preview();
struct Run {
    int modelIndex=choice;
    bool automatic=false;
    double billed=0;
    atomic<Stage> stage{Stage::Locate};
    atomic<bool> sent{};
    atomic<int> packed{};
    // A review belongs to the conversation. Turning pages only cancels page reads.
    atomic<bool> stop{},done{};
    // A line that looked like a credential was removed while packing.
    atomic<bool> secrets{};
    atomic<int> progress{};
    vector<workAI::Batch> batches;
    shared_ptr<workAI::Secret> token;
    W error;
    bool online{},handoff{};
    int total{};
};
struct Item {int first,last;W caption,detail;};
struct Book {
    fs::path file;
    J keys=J::array(),parts=J::array();
    vector<Item> list;
    int covered{},expandedAt{},cursor{},start{};
    bool ai{},changed{},tip{};
    int focusAction{};
    W feedback;
    LL usage=-1,capacity{};
    ContextInfo ctx; // Claude: latest state of the conversation, not of the page.
    shared_ptr<Run> run;
    W notice,readerNotice;
    bool retry=false;
} book;
bool scanning(){return bool(book.run);}
bool currentRun(const shared_ptr<Run> &job){
    return job && job==book.run && !job->stop && !closing && running;
}
bool sameSources(const workAI::Batch &batch){
    if(batch.refs.empty() || batch.first<1 || batch.last()>navigator::count())return false;
    int ordinal=batch.first-1;
    for(auto &r:batch.refs){
        auto &p=pages[pageAt(ordinal++)];
        if(r.provider!=who || r.session!=p.session || r.id!=p.id)return false;
    }
    return true;
}
int total(){return navigator::count();}
int missing(){return max(0,total()-book.covered);}
J signature(const Page &p){
    return J::array({p.session,p.id,p.time,p.tokens,p.deferred?p.deferred->digest:utf(p.signature)});
}
J join(){
    J out={{"chapters",J::array()},{"decisions",J::array()},{"handoff",J::array()}};
    for(auto &part:book.parts){
        for(auto &c:part.at("chapters")){
            auto &a=out["chapters"];
            if(!a.empty() && str(a.back(),"title")==str(c,"title")){
                a.back()["last"]=c.at("last");
                a.back()["summary"]=c.at("summary");
            }else a.push_back(c);
        }
        for(auto &d:part.at("decisions"))out["decisions"].push_back(d);
        if(&part==&book.parts.back())
            for(auto &v:part.at("handoff"))out["handoff"].push_back(v);
        else for(auto &v:part.at("handoff"))
            if(str(v,"kind")=="done" || str(v,"kind")=="verified")out["handoff"].push_back(v);
    }
    return out;
}
void save(){
    if(testing || demo || book.file.empty())return;
    J data={{"mode",book.ai},{"keys",book.keys},{"parts",book.parts}};
    if(data.dump().size()>500000 || !cloud::client::protectFile(book.file,data))
        book.notice=tr(L"Local save failed",L"本機儲存失敗");
}
void refresh(){
    book.list.clear();
    auto data=join();
    auto &h=data["handoff"];
    for(auto &v:h)if(str(v,"kind")=="next" || str(v,"kind")=="open")
        book.list.push_back({0,int(val(v,"source")),workAI::kindName(str(v,"kind"))+L" · #"+to_wstring(val(v,"source")),wide(str(v,"text"))});
    if(book.list.empty() && !h.empty())book.list.push_back({0,int(val(h.back(),"source")),tr(L"Summary",L"摘要"),wide(str(h.back(),"text"))});
    for(auto &c:data["chapters"]){
        int a=int(val(c,"first")),b=int(val(c,"last"));
        book.list.push_back({a,b,wide(str(c,"title")),wide(str(c,"summary"))});
        if(book.expandedAt==a)for(int n=a;n<=b;n++)book.list.push_back({-n,n,{},{}});
    }
    if(missing()) book.list.push_back({0,0,tr(L"Not reviewed",L"以下尚未分析"),to_wstring(missing())+tr(L" new or changed turns",L" 輪新增或異動")});
    for(int i=book.covered+1;i<=total();i++)book.list.push_back({-i,i,{},{}});
}
void recover(const J &cache){
    auto &ids=field(cache,"keys");
    if(!ids.is_array() || !field(cache,"parts").is_array())return;
    int match=0;
    while(match<total() && match<int(ids.size()) && ids[match]==signature(pages[pageAt(match)]))++match;
    book.changed=match<int(ids.size());
    for(auto &p:cache.at("parts")){
        auto &chap=field(p,"chapters");
        if(!chap.is_array() || chap.empty())break;
        int end=int(val(chap.back(),"last"));
        if(end>match || end<=book.covered || !workAI::valid(p,book.covered+1,end))break;
        book.parts.push_back(p);
        while(book.covered<end)book.keys.push_back(ids[book.covered++]);
    }
    book.ai=book.covered && flag(cache,"mode");
    refresh();
}
void reset(){
    closeSheet();
    if(book.run)book.run->stop=true;
    if(window)KillTimer(window,8);
    book=Book{};
}
// Turning pages or reading an older transcript never changes the lamp.
void keep(const ContextInfo &c){
    if(!c.claude || (book.ctx.claude && (c.at<book.ctx.at || c.session!=book.ctx.session)))return;
    book.ctx=c;
    book.usage=c.used;book.capacity=c.capacity;
}
void load(){
    reset();
    book.usage=context.used;book.capacity=context.capacity;
    keep(context);
    if(testing || demo || storage.empty() || !total())return;
    auto name=key.empty()?session:key;
    if(name.empty())return;
    auto hash=updates::hash(J::array({choice==1?"review-v1":"review-luna-v1",who,name,zh()}).dump());
    if(hash.empty())return;
    book.file=storage/wide("navigator-"+hash.substr(7)+".dat");
    recover(cloud::client::protectedData(book.file));
}
W chapter(){
    if(!book.covered || live || loading)return {};
    int n=total()-indexNow;
    if(n>book.covered)return tr(L"Not reviewed yet",L"此輪尚未分析");
    for(auto &p:book.parts)for(auto &c:p.at("chapters"))
        if(val(c,"first")<=n && val(c,"last")>=n)return L"✦  "+wide(str(c,"title"));
    return {};
}
struct Signal {Color color;W name,why,basis,note;};
const ContextInfo &latest(){return live?context:book.ctx;}
W percent(LL n,LL of){
    auto tenths=lround(min(9999.,1000.*double(n)/double(of)));
    return to_wstring(tenths/10)+(tenths%10?L"."+to_wstring(tenths%10):W{})+L"%";
}
W shortNum(LL n){
    if(n>=1000000 && n%100000==0)return to_wstring(n/1000000)+(n%1000000?L"."+to_wstring(n%1000000/100000):W{})+L"M";
    return n>=1000 && n%1000==0?to_wstring(n/1000)+L"K":num(n);
}
bool estimated(const ContextInfo &c){
    using B=ContextInfo::Basis;
    return c.basis==B::Setting || c.basis==B::History || c.basis==B::Default;
}
// What the percentage is measured against. An estimate never reads as a setting.
W basisText(const ContextInfo &c){
    using B=ContextInfo::Basis;
    W limit;
    if(c.limit>0)limit=c.used<0?tr(L"model limit ",L"模型上限 ")+shortNum(c.limit):
        zh()?L"占模型上限 "+shortNum(c.limit)+L" 的 "+percent(c.used,c.limit):percent(c.used,c.limit)+L" of the "+shortNum(c.limit)+L" model limit";
    auto with=[&](W s){return limit.empty()?s:s+L"  ·  "+limit;};
    switch(c.basis){
    case B::Setting:return with(tr(L"Compact window from settings (inferred)",L"依設定推估壓縮視窗"));
    case B::History:return with(tr(L"Est. compact point, last ",L"估計壓縮點，近 ")+to_wstring(c.samples)+tr(L" auto runs",L" 次中位數"));
    case B::Default:return with(tr(L"Model default window (est.)",L"模型預設壓縮視窗（估計）"));
    case B::Full:return with(tr(L"Auto-compact off in settings",L"設定已關閉自動壓縮"));
    case B::Model:return tr(L"Of the model limit. Auto-compact point unknown.",L"占模型上限，自動壓縮點未知");
    default:return tr(L"Context capacity unknown",L"Context 容量未知");
    }
}
Signal signal(){
    LL u=live?context.used:book.usage,cap=live?context.capacity:book.capacity;
    const auto &ctx=latest();
    const bool claude=ctx.claude;
    const bool limitOnly=claude && ctx.basis==ContextInfo::Basis::Model;
    int pct=u>=0 && cap>0?int(min(999.,100.*u/cap)):-1;
    double recent=0,base=0;
    bool trend=total()>=10;
    for(int i=0;trend && i<10;i++){
        if(pages[i].tokens<0)trend=false;
        (i<5?recent:base)+=pages[i].tokens;
    }
    bool spike=trend && base>0 && recent>=base*1.5;
    W why;
    if(claude && ctx.compacted)why=tr(L"Compacted  ·  waiting for the next request",L"已壓縮，等待下一次請求更新用量");
    else if(u<0)why=tr(L"Context usage unknown",L"Context 用量未知");
    else if(cap<=0)why=L"Context "+num(u)+tr(L"  ·  capacity unknown",L"  ·  容量未知");
    else if(claude)why=W(L"Context ")+(estimated(ctx)?L"≈ ":L"")+percent(u,cap)+L"  ·  "+num(u)+L" / "+num(cap);
    else why=tr(L"Est. pressure ",L"用量壓力估計 ")+to_wstring(pct)+L"%";
    W note;
    if(total())note=to_wstring(total())+tr(L" turns",L" 輪");
    if(spike)note+=W(note.empty()?L"":L"  ·  ")+tr(L"usage up ≥50%",L"近五輪增加 ≥50%");
    W basis=claude?basisText(ctx):W{};
    if(claude && total()>=50)note+=tr(L" (≥50)",L"（達 50 輪）");
    if(!claude && !note.empty())why+=L"  ·  "+note;
    if(pct>=85)return {0xff8499,tr(L"High",L"偏高"),why,basis,note};
    if(pct>=65 || spike || total()>=50)return {0xffcf75,tr(L"Watch",L"留意"),why,basis,note};
    if(claude && ctx.compacted)return {0xb7c5d0,tr(L"Compacted",L"已壓縮"),why,basis,note};
    if(pct<0)return {0xb7c5d0,tr(L"Unknown",L"資料不足"),why,basis,note};
    // A low share of the model limit says nothing about an unknown earlier point.
    if(limitOnly)return {0xb7c5d0,tr(L"Limit only",L"僅知上限"),why,basis,note};
    return {0x65ddc3,tr(L"Healthy",L"健康"),why,basis,note};
}
W advice(int turns,int calls,LL used,LL maxTokens){
    if(used>=0 && maxTokens>0 && double(used)/maxTokens>=.85)
        return tr(L"Check context. Same goal? Try /compact in CLI.",L"先確認上下文。同一任務可在 CLI 用 /compact。");
    if(turns>=100 || calls>=10)
        return tr(L"New goal? Copy a handoff to a new chat.",L"若已換目標，建議複製工作交接後開新對話。");
    return {};
}
W advice(){
    return advice(total(),0,live?context.used:book.usage,live?context.capacity:book.capacity);
}
// The source stays draggable. The entire health pill opens work suggestions.
struct HealthBadge {
    bool narrowHeader=compactHeader();
    float left=narrowHeader?18.f:29.f;
    float x=left+(who?(narrowHeader?76.f:95.f):(narrowHeader?48.f:58.f));
    float end=pages.empty()?width-166:pageX()-6;
    float w;
    explicit HealthBadge(const W &name){
        float text=zh()?float(name.size())*(narrowHeader?11.f:12.f):
            name==L"High"?30.f:name==L"Watch"?39.f:name==L"Healthy"?47.f:
            name==L"Unknown"?58.f:name==L"Limit only"?59.f:70.f;
        w=min(end-x,text+(narrowHeader?28.f:36.f));
    }
    bool contains(float mx,float my)const{return mx>=x && mx<x+w && my>=12 && my<=41;}
};
W reviewProgress(const Run &j){
    auto stage=j.stage.load();
    if(stage==Stage::Confirm)return tr(L"Preview ready · Ctrl+J",L"預覽就緒 · Ctrl+J 查看");
    int n=stage==Stage::Pack?j.packed.load():j.progress.load();
    W label=j.sent?tr(L"API sent",L"API 已送出"):j.online?tr(L"Sending",L"送出中"):tr(L"Local scan",L"本機掃描");
    return label+L"  "+to_wstring(n)+L"/"+to_wstring(j.total)+L"  ·  Ctrl+J";
}
void heading(Color color){
    auto s=signal();
    HealthBadge badge(s.name);
    float x=badge.x,span=badge.w;
    bool hot=book.tip || hover==health;
    label(who?L"Claude Code":L"Codex",badge.left,14,x-badge.left-4,26,color,badge.narrowHeader?11.5f:13.5f,true);
    rect(x,14,span,26,13,well,.86f);
    rect(x,14,span,26,13,s.color,hot?.21f:.075f);
    float pad=badge.narrowHeader?8.f:11.f;
    rect(x+pad,22.5f,9,9,4.5f,s.color);
    float textPad=badge.narrowHeader?22.f:27.f;
    float size=badge.narrowHeader?(!zh() && s.name.size()>=9 && span<94?10.f:11.f):12.f;
    label(s.name,x+textPad,14,span-textPad-4,26,ink,size,true,1);
    W sub=hot?s.why:W{};
    if(live || waiting){
        W status=waiting?tr(L"Needs input",L"等待回覆"):tr(L"Live",L"執行中");
        float room=badge.end-x-span-10;
        if(room>=(waiting?82.f:43.f))label(status,x+span+10,14,room,26,waiting?0xffcf75:muted,12,true);
        else if(!hot)sub=status;
    }else if(!hot && !navigator::state.open)
        sub=book.run?reviewProgress(*book.run):book.readerNotice;
    if(sub.empty())sub=chapter();
    if(sub.empty() && !live)sub=advice();
    float w=width-(canReturn()?198:60);
    if((hover==health || book.tip) && !s.basis.empty()){
        // Same place as the title: usage, what it is measured against, then
        // the other reasons and the advice. No extra window to dismiss.
        W note=s.note,tip=live?W{}:advice();
        if(!tip.empty())note+=(note.empty()?L"":L"  ·  ")+tip;
        label(s.why,29,39,w,21,s.color,14.5f,true);
        label(s.basis,29,58,w,18,ink,12);
        label(note,29,74,w,18,0xe3edf6,12);
        return;
    }
    label(title,29,44,w,sub.empty()?51.f:28.f,ink,title.size()>size_t(w/15)?15.f:19.f,true,0,sub.empty());
    if(!sub.empty())label(sub,30,70,w,22,hover==health || book.tip?s.color:color,12,true);
}
W excerpt(W s,bool *secret=nullptr){
    s=workAI::filter(s,secret);
    if(s.size()>3000){
        s.resize(3000);
        if(IS_HIGH_SURROGATE(s.back()))s.pop_back();
        s+=L" [excerpt]\r\n";
    }
    return s;
}
#include "review_scan.hpp"
void start(bool full=false){
    if(live || book.run || !available())return;
    if(testing || demo){book.notice=tr(L"Offline demo",L"離線展示");paint();return;}
    auto job=make_shared<Run>();
    int from=!full && missing()?book.covered:0;
    vector<Ref> refs;
    for(int i=from;i<total();i++)refs.push_back(navigator::ref(pages[pageAt(i)]));
    job->total=int(refs.size());book.notice.clear();book.readerNotice.clear();book.retry=false;
    if(!SetTimer(window,8,50,nullptr))return;
    book.run=job;
    auto e=source;
    thread([job,e=move(e),refs=move(refs),from]()mutable{
        try{
            Scan scan(*job,refs);
            scan.locate(e);
            scan.pack(from);
        }catch(...){job->error=L"Source unavailable";}
        job->done=true;
    }).detach();
}
void commit(J result,int first,int last){
    if(first==1){book.parts=J::array();book.keys=J::array();book.covered=0;book.expandedAt=0;}
    for(auto &d:result["decisions"])d.erase("confirmed");
    book.parts.push_back(move(result));
    while(book.covered<last)book.keys.push_back(signature(pages[pageAt(book.covered++)]));
    book.ai=true;book.changed=false;book.start=book.cursor=0;
    refresh();save();
}
void detail(int tab);
bool showReviewResult(){
    return navigator::state.open && !navigator::state.sliding && !hiddenForSettings &&
        !closing && !loading && (!window || GetForegroundWindow()==window);
}
void resultPage(W message={}){
    bool handoff=book.run && book.run->handoff;
    book.run.reset();
    if(window)KillTimer(window,8);
    if(!showReviewResult()){
        // Never replace a reply, its selection, or an open search with a modal.
        if(!message.empty())book.notice=message;
        book.readerNotice=!message.empty()?tr(L"Review stopped · Ctrl+J",L"分析停止 · Ctrl+J 查看原因"):
            handoff?tr(L"Handoff ready · Ctrl+J",L"交接就緒 · Ctrl+J 查看"):
                    tr(L"Review ready · Ctrl+J",L"整理完成 · Ctrl+J 查看");
    }else if(handoff && message.empty())detail(workAI::handoffTab);
    else{
        book.tip=true;book.focusAction=2;hover=0;book.feedback=move(message);
    }
    paint();
}
double price(const Run &j,int i){
    return workAI::estimate(j.modelIndex,utf(j.batches[i].text).size(),1);
}
bool budget(const Run &j,int i){
    assist::init();
    double remaining=0;
    for(int n=i;n<int(j.batches.size());n++)remaining+=price(j,n);
    auto &p=assist::prefs;
    return assist::fits(remaining,p) && j.billed+remaining<=assist::limits[p.once]+1e-9;
}
void next(shared_ptr<Run> j){
    if(!currentRun(j))return;
    if(!sameSources(j->batches[j->progress])){
        resultPage(tr(L"Conversation changed · stopped",L"對話紀錄異動，已停止分析"));return;
    }
    if(!budget(*j,j->progress)){
        resultPage(tr(L"Estimate exceeds limit · Settings",L"預估超出上限，請查看設定"));return;
    }
    double held=price(*j,j->progress);
    auto p=assist::prefs;
    int period=p.month;
    p.used+=held;
    if(!assist::write(p)){resultPage(tr(L"Budget unavailable · stopped",L"無法記錄預算，已停止送出"));return;}
    int i=j->progress;
    auto &batch=j->batches[i];
    W text=batch.text;
    if(batch.first>1 && !book.parts.empty()){
        auto &prev=book.parts.back();
        W prevText=wide(str(prev.at("chapters").back(),"title"))+L"\n"+wide(str(prev.at("chapters").back(),"summary"));
        for(auto &item:prev.at("handoff"))prevText+=L"\n"+wide(str(item,"text"));
        text=L"Prior AI summary (context only, never cite earlier numbers):\n"+prevText.substr(0,850)+L"\n"+text;
    }
    j->stage=Stage::Connect;
    auto payload=workAI::request(text,zh(),j->modelIndex,batch.first,batch.last()).dump();
    thread([j,i,period,held,payload=move(payload)]()mutable{
        J result,usage;
        int err=0;
        using workAI::Failure;
        Failure why=Failure::None;
        atomic<bool> batchSent{};
        try{
            if(!j->stop && running){
                result=workAI::send(*j->token,move(payload),&batchSent,&usage,-1,&why,&j->sent);
                if(why==Failure::None){
                    const auto &b=j->batches[i];
                    why=workAI::normalize(result,b.first,b.last());
                }
            }
        }catch(int code){
            err=code;
            why=GetLastError()==ERROR_WINHTTP_TIMEOUT?Failure::Timeout:Failure::Network;
        }catch(...){why=Failure::Invalid;}
        if(result.is_object())result["_usage"]=usage;
        LL input=val(usage,"input_tokens",-1),output=val(usage,"output_tokens",-1);
        double charge=input>=0 && output>=0?workAI::cost(j->modelIndex,input,val(field(usage,"input_tokens_details"),"cached_tokens"),output):(batchSent && !err?held:0.);
        post([j,i,err,why,submitted=batchSent.load(),period,held,charge,result=move(result)]()mutable{
            assist::roll();
            if(assist::prefs.month==period){
                auto p=assist::prefs;
                p.used=max(0.,p.used-held+charge);
                if(!assist::write(p) && charge>held)assist::prefs.used=p.used;
            }
            j->billed+=charge;
            if(!currentRun(j))return;
            j->stage=Stage::Verify;
            auto &b=j->batches[i];
            if(!sameSources(b)){
                resultPage(tr(L"Conversation changed · stopped",L"對話紀錄異動，已停止分析"));return;
            }
            if(why!=workAI::Failure::None || !workAI::valid(result,b.first,b.last())){
                book.retry=true;
                book.notice=L"#"+to_wstring(b.first)+L"–"+to_wstring(b.last())+L" · "+workAI::describe(why,err);
                if(submitted && !err)book.notice+=tr(L" · may be billed",L" · 可能計費");
                resultPage(book.notice);
            }else{
                commit(move(result),b.first,b.last());
                if(++j->progress<j->total)next(j);
                else{
                    j->token.reset();
                    resultPage();
                }
            }
            paint();
        });
    }).detach();
}
void cancel(){
    if(book.run){
        if(book.run->online)book.notice=tr(L"May be billed",L"已取消，可能計費");
        book.run->stop=true;
    }
    book.run.reset();
    book.readerNotice.clear();
    if(window)KillTimer(window,8);
    paint();
}
void tick(){
    auto j=book.run;
    if(!j)return;
    if(!currentRun(j)){cancel();return;}
    if(!j->online && j->done){
        if(!j->error.empty() || j->batches.empty()){
            book.notice=tr(L"Read failed · free",L"讀取失敗，未送出");
            if(showReviewResult())cancel();else resultPage(book.notice);
            return;
        }
        // One credential was caught, so another may have gone unnoticed. Nobody
        // reads the text of an automatic review: show it before it is sent.
        if(j->secrets)j->automatic=false;
        if(j->automatic){
            auto token=assist::key();
            if(!assist::prefs.automatic || !token->ok()){resultPage(tr(L"Check API settings",L"請檢查 API 設定"));return;}
            j->token=move(token);j->total=int(j->batches.size());j->progress=0;
            j->online=true;
            next(j);
        }else{
            j->stage=Stage::Confirm;
            if(showReviewResult()){KillTimer(window,8);preview();return;}
        }
    }
    if(navigator::state.open)paint();
    else if(currentRun(j)){
        auto status=reviewProgress(*j);
        if(status!=book.readerNotice){book.readerNotice=move(status);paint();}
    }
}
} // namespace flow
