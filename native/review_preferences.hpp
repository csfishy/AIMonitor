namespace assist {
constexpr double limits[]={.01,.05,.10,.25,.50,1.,2.,5.,10.,25.,50.,100.};
struct Options {
    int model=0,once=1,monthly=7;
    bool automatic=false,configured=false;
    int month=0;
    double used=0;
} prefs;
int month(){
    SYSTEMTIME t{};GetLocalTime(&t);return t.wYear*100+t.wMonth;
}
void roll(){
    if(prefs.month!=month()){prefs.month=month();prefs.used=0;}
}
fs::path file(){return storage/L"review-settings.dat";}
bool loaded=false,unreadable=false;
J read(){
    if(testing || demo || storage.empty())return {};
    return cloud::client::protectedData(file());
}
void init(){
    if(!loaded && !testing && !demo && !storage.empty()){
        auto d=read();
        error_code ec;
        unreadable=!d.is_object() && fs::exists(file(),ec);
        prefs.model=val(d,"model")==1;
        prefs.once=int(clamp<LL>(val(d,"once",1),0,11));
        prefs.monthly=int(clamp<LL>(val(d,"monthly",7),0,11));
        prefs.automatic=flag(d,"auto");
        prefs.configured=!str(d,"key").empty();
        prefs.month=int(val(d,"month"));
        prefs.used=double(val(d,"micro"))/1000000;
        loaded=true;
    }
    roll();
}
bool write(Options o,const W *replacement=nullptr){
    if(testing || demo || storage.empty())return false;
    auto d=read();
    if(!replacement && (unreadable || (prefs.configured && str(d,"key").empty())))return false;
    S k=replacement?utf(*replacement):str(d,"key");
    o.configured=!k.empty();
    if(!o.configured)o.automatic=false;
    J out={{"model",o.model},{"key",k},{"once",o.once},{"monthly",o.monthly},
        {"auto",o.automatic},{"month",o.month},{"micro",llround(o.used*1000000)}};
    bool ok=cloud::client::protectFile(file(),out);
    SecureZeroMemory(k.data(),k.size());
    if(ok){prefs=o;unreadable=false;}
    return ok;
}
shared_ptr<workAI::Secret> key(){
    auto s=make_shared<workAI::Secret>();
    s->value=wide(str(read(),"key"));return s;
}
bool fits(double estimate,const Options &p){
    return estimate<=limits[p.once]+1e-9 && p.used+estimate<=limits[p.monthly]+1e-9;
}
void settings();
}
