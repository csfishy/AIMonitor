// Included in namespace integrated. The directory uses the existing local page
// index. Future chapters and decision citations can target these same anchors.
void selectPage(int next);
void paint();
namespace navigator {
constexpr int organize=30;
constexpr int toggle=27, resume=28, rowBase=31, track=29;
constexpr float top=146, pitch=48;
struct Ref {
    int provider;
    S session, id;
};
Ref ref(const Page &p) { return {who,p.session,p.id}; }
int resolve(const Ref &r) {
    if(r.provider!=who) return -1;
    for(int i=0;i<int(pages.size());++i)
        if(pages[i].session==r.session && pages[i].id==r.id) return i;
    return -1;
}
struct Bookmark {
    Ref target;
    reading::Mark mark;
    W query;
    int match{};
    bool find{}, prompt{}, progress{};
};
struct State {
    bool open{}, sliding{};
    float grip{};
    int first{}, cursor{}, wheel{};
    optional<Bookmark> back;
} state;
int count(){return int(pages.size());}
int capacity(){return max(1,int((height-top-(flow::scanning()?117:60))/pitch));}
int lastStart(){return max(0,count()-capacity());}
bool available(){return !loading && indexNow>=0 && indexNow<count();}
int pageAt(int ordinal){return count()-1-ordinal;}
void focus(int ordinal) {
    state.cursor=clamp(ordinal,0,max(0,count()-1));
    state.first=clamp(state.first,max(0,state.cursor-capacity()+1),min(state.cursor,lastStart()));
}
void scrollBy(int delta) {
    state.first=clamp(state.first+delta,0,lastStart());
    focus(clamp(state.cursor,state.first,state.first+capacity()-1));
}
float railHeight(){return capacity()*pitch;}
float thumbSize(){return max(20.f,railHeight()*capacity()/max(1,count()));}
float thumbY(){return top+(railHeight()-thumbSize())*state.first/max(1,lastStart());}
void scrollTrack(float y){
    int first=int(lround((y-top-state.grip)*lastStart()/max(1.f,railHeight()-thumbSize())));
    scrollBy(first-state.first);
    paint();
}
void beginDrag(float y){
    float dy=y-thumbY();
    state.grip=dy>=0 && dy<=thumbSize()?dy:thumbSize()/2;
    state.sliding=true;
    SetCapture(window);
    scrollTrack(y);
}
float backX(){return width-158;}
bool canReturn(){return state.back && indexNow>=0 && indexNow<count() &&
    (pages[indexNow].id!=state.back->target.id || pages[indexNow].session!=state.back->target.session);}
int hit(float x,float y) {
    if(available() && y>=12 && y<=46 && x>=counterX() && x<nextX()) return toggle;
    if(canReturn() && x>=backX() && x<width-28 && y>=53 && y<=85) return resume;
    if(!state.open) return 0;
    if(y>=top && y<top+capacity()*pitch){
        if(x>=width-45 && x<=width-20 && lastStart()) return track;
        int row=int((y-top)/pitch);
        if(x>=28 && x<width-45 && state.first+row<count()) return rowBase+row;
    }
    return 0;
}
void header(Color color){
    if(!canReturn()) return;
    rect(backX(),53,130,32,11,color,hover==resume?.23f:.1f);
    auto name=live?(waiting?tr(L"Needs input",L"回到待回覆"):tr(L"Back to live",L"回到進行中")):
        state.back->target.id==turn?tr(L"Latest reply",L"回到最新回覆"):tr(L"← Back to turn",L"← 返回原輪次");
    label(name,backX(),53,130,32,color,13,true,1);
}
void draw(Color color) {
    focus(state.cursor);
    label(tr(L"Work navigator",L"工作導覽"),32,100,width-210,40,ink,17,true);
    label(tr(L"Local",L"本機目錄")+L"  ·  "+to_wstring(state.first+1)+L"–"+
        to_wstring(min(count(),state.first+capacity()))+L" / "+to_wstring(count()),width-208,100,175,40,muted,13,false,2);
    bool pending=false;
    for(int i=0;i<capacity() && state.first+i<count();++i) {
        int ordinal=state.first+i, index=pageAt(ordinal);
        auto &p=pages[index];
        float y=top+i*pitch;
        bool current=indexNow==index, selected=ordinal==state.cursor;
        if(selected || hover==rowBase+i || current)
            rect(27,y,width-73,pitch-3,11,color,selected?.19f:hover==rowBase+i?.13f:.07f);
        if(current) rect(27,y+9,3,pitch-21,1.5f,color);
        label(to_wstring(ordinal+1),32,y,46,pitch-3,current?color:muted,13,true,1);
        auto text=p.standalone?tr(L"Background reply",L"背景回覆"):p.prompt.empty()?logs::promptPreview(p.deferred):p.prompt.substr(0,220);
        if(p.prompt.empty() && p.deferred && p.deferred->requested && p.deferred->text.empty()) pending=true;
        for(auto &c:text) if(c<32) c=L' ';
        if(text.empty() || text==L"—") text=tr(L"Prompt unavailable",L"無法讀取提問");
        label(text,85,y,width-245,pitch-3,ink,14,current);
        bool active=live && index==0;
        W status=active?(waiting?tr(L"Needs input",L"等待回覆"):tr(L"Live",L"進行中")):
            current?tr(L"Reading",L"閱讀中"):p.time?date(p.time):L"";
        label(status,width-160,y,103,pitch-3,current || active?color:muted,12,current || active,2);
    }
    if(lastStart()){
        float h=railHeight(), bar=thumbSize();
        rect(width-35,top,4,h,2,ink,.08f);
        rect(width-35,thumbY(),4,bar,2,color,.85f);
    }
    if(pending && window) SetTimer(window,7,180,nullptr);
    line(28,height-60,width-28,height-60,ink,1,.14f);
}
void show(bool open) {
    if(state.sliding || (open && !available())) return;
    state.open=open;hover=0;
    if(open){
        state.wheel=0;
        state.first=pageAt(indexNow)-capacity()/2;
        focus(pageAt(indexNow));
        if(search::state.edit) ShowWindow(search::state.edit,SW_HIDE);
        if(window) SetFocus(window);
    }else {
        search::fitEditor();
        if(search::state.edit) SetFocus(search::state.edit);
    }
    paint();
}
void visit(int ordinal){
    if(state.sliding || !available() || ordinal<0 || ordinal>=count()) return;
    int target=pageAt(ordinal);
    if(target==indexNow){show(false);return;}
    if(!state.back) state.back=Bookmark{ref(pages[indexNow]),reading::capture(),
        search::state.query,search::state.current,search::state.open,expanded,showTrail};
    state.open=false;hover=0;
    selectPage(target);
}
void restore(){
    if(!available() || !state.back || resolve(state.back->target)!=indexNow) return;
    auto b=move(*state.back);
    state.back.reset();
    expanded=b.prompt;showTrail=b.progress;
    prepare();
    if(b.find && window){
        search::show();
        if(search::state.edit){
            SetWindowTextW(search::state.edit,b.query.c_str());
            search::state.current=clamp(b.match,0,max(0,int(search::state.matches.size())-1));
        }
    }
    reading::position(b.mark);
}
void goBack(){
    if(!canReturn()) return;
    int index=resolve(state.back->target);
    if(index<0){state.back.reset();paint();return;}
    state.open=false;hover=0;
    selectPage(index);
}
void keyDown(WPARAM key){
    if(state.sliding) return;
    switch(key){
    case VK_ESCAPE:show(false);return;
    case VK_RETURN:visit(state.cursor);return;
    case VK_UP:focus(state.cursor-1);break;
    case VK_DOWN:focus(state.cursor+1);break;
    case VK_HOME:focus(0);break;
    case VK_END:focus(count()-1);break;
    case VK_NEXT:focus(state.cursor+capacity());break;
    case VK_PRIOR:focus(state.cursor-capacity());break;
    default:return;
    }
    hover=0;paint();
}
} // namespace navigator
