#pragma once
// Companion-only, non-modal popup. Never retain a Pet pointer across messages.
namespace petMenu {
constexpr wchar_t klass[]=L"AiNative.CompanionMenu";
constexpr float pad=6,row=40,gap=7;
struct Menu {
    vector<tokenbar::PinChoice> items;
    int who{},hot=-1,pressed=-1;
    bool keyboard{};
    float scale=1,width{};
    POINT at{};
    S id,key;
    unsigned long long generation{};
    float top(int i)const {return pad+i*row+(i?gap:0);}
    float height()const {return top(int(items.size())-1)+row+pad;}
    void setup(int provider,const S &pin) {
        who=provider;key=pin;
        items=tokenbar::pinChoices(key);
        items.insert(items.begin(),{3,tr(L"Put companion away",L"收起精靈")});
        width=zh()?156.f:222.f;
        for(auto &item:items) if(item.id==1) width=zh()?242.f:284.f;
    }
    int hit(float x,float y)const {
        if(x<pad || x>=width-pad) return -1;
        for(int i=0;i<int(items.size());++i)
            if(y>=top(i) && y<top(i)+row) return i;
        return -1;
    }
    void place(POINT point,RECT area,float dpi) {
        scale=min({dpi,(area.right-area.left-8)/width,(area.bottom-area.top-8)/height()});
        LONG w=LONG(ceil(width*scale)),h=LONG(ceil(height()*scale)),space=LONG(ceil(5*scale));
        LONG x=point.x-w-space,y=point.y+space;
        if(x<area.left+4) x=point.x+space;
        if(y+h>area.bottom-4) y=point.y-h-space;
        at={clamp(x,area.left+4,area.right-w-4),clamp(y,area.top+4,area.bottom-h-4)};
    }
} state;
HWND window{};
Surface pane;

void glyph(int id,float y,Color c) {
    auto stroke=[&](float x,float a,float x2,float b){line(26+x,y+a,26+x2,y+b,c,1.65f);};
    if(id==3) {
        stroke(0,-8,0,3); stroke(-5,-2,0,3); stroke(0,3,5,-2);
        stroke(-8,2,-8,7);stroke(-8,7,8,7);stroke(8,7,8,2);
    } else {
        stroke(-5,-7,5,-7);stroke(-3,-7,-3,-1);stroke(3,-7,3,-1);
        stroke(-3,-1,-6,2);stroke(3,-1,6,2);stroke(-6,2,6,2);stroke(0,2,0,8);
        if(id==2) {
            line(18,y-8,34,y+8,0x102133,4);
            stroke(-8,-8,8,8);
        }
    }
}
void draw(const Menu &m) {
    float w=m.width,h=m.height();
    auto color=tokenbar::accent(m.who);
    pane.begin(int(ceil(w*m.scale)),int(ceil(h*m.scale)),m.scale);
    tokenbar::glass(w,h,18,false,true);
    if(m.items.size()>1) line(17,49.5f,w-17,49.5f,0xe3edf6,1,.18f);
    for(int i=0;i<int(m.items.size());++i) {
        auto &item=m.items[i];
        float y=m.top(i);
        if(i==m.hot) {
            rect(pad,y,w-2*pad,row,12,0x051122,m.pressed==i?.58f:.35f);
            rect(pad,y,w-2*pad,row,12,color,.075f);
            rect(7,y+11,2.8f,18,1.4f,color);
            if(m.keyboard)
                rt->DrawRoundedRectangle(RoundedRect(box(pad,y,w-2*pad,row),12,12),brush(color,.75f),1);
        }
        glyph(item.id,y+20,i==m.hot || !i?color:0xe3edf6);
        label(item.text,46,y+1,w-57,row,0x061525,14,true);
        label(item.text,46,y,w-57,row,0xf4fbff,14,true);
    }
    pane.finish();
}
void paint() {
    if(!window) return;
    draw(state);
    pane.present(window,state.at.x,state.at.y);
}
void close() {
    if(window) DestroyWindow(window);
}
void choose(int index) {
    if(!window || index<0 || index>=int(state.items.size())) return;
    auto item=state.items[index];
    auto key=state.key,id=state.id;
    auto generation=state.generation;
    close();
    auto p=pets::findId(id);
    if(!p || p->generation!=generation || p->exitAt) return;
    if(item.id==3) {integrated::dismiss(id,generation);return;}
    auto raw=pins::rawKey(p->e.who,p->e.conversation);
    if(raw.empty() || pins::store.canonical(raw)!=key) return;
    for(auto &a:tokenbar::pinChoices(key))
        if(a.id==item.id && a.text==item.text) {
            tokenbar::applyPinChoice(item.id,key,p->e.target);
            return;
        }
}
LRESULT CALLBACK proc(HWND w,UINT m,WPARAM a,LPARAM b) {
    if(w!=window) return DefWindowProcW(w,m,a,b);
    auto &s=state;
    auto hit=[&]{return s.hit(GET_X_LPARAM(b)/s.scale,GET_Y_LPARAM(b)/s.scale);};
    switch(m) {
    case WM_DESTROY:
        window=nullptr;
        if(GetCapture()==w) ReleaseCapture();
        tokenbar::view.popup=false;
        if(tokenbar::window) SetTimer(tokenbar::window,tokenbar::Leave,tokenbar::hideDelay,nullptr);
        state={};
        return 0;
    case WM_ACTIVATE:
        if(LOWORD(a)==WA_INACTIVE) close();
        return 0;
    case WM_CANCELMODE: case WM_CAPTURECHANGED: case WM_DISPLAYCHANGE:
    case WM_CLOSE: close();return 0;
    case WM_KEYDOWN: {
        int n=int(s.items.size());
        if(a==VK_ESCAPE) {close();return 0;}
        if(a==VK_RETURN || a==VK_SPACE) {choose(s.hot);return 0;}
        if(a==VK_HOME) s.hot=0;
        else if(a==VK_END) s.hot=n-1;
        else if(a==VK_DOWN || a==VK_TAB) s.hot=(s.hot+1)%n;
        else if(a==VK_UP) s.hot=s.hot<0?n-1:(s.hot+n-1)%n;
        else break;
        s.keyboard=true;paint();return 0;
    }
    case WM_MOUSEMOVE: {
        int i=hit();
        SetCursor(LoadCursorW(nullptr,i<0?IDC_ARROW:IDC_HAND));
        if(i!=s.hot || s.keyboard) {s.hot=i;s.keyboard=false;paint();}
        return 0;
    }
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN:
        if(hit()<0) {close();return 0;}
        s.keyboard=false;s.hot=s.pressed=hit();paint();return 0;
    case WM_LBUTTONUP: case WM_RBUTTONUP:
        if(s.pressed>=0 && s.pressed==hit()) choose(s.pressed);
        else if(s.pressed>=0) close();
        return 0;
    case WM_TIMER: {
        auto p=pets::findId(s.id);
        if(!p || p->exitAt || p->generation!=s.generation) close();
        return 0;
    }
    }
    return DefWindowProcW(w,m,a,b);
}
void show(const pets::Pet &root,POINT point) {
    close();
    auto raw=pins::rawKey(root.e.who,root.e.conversation);
    state.setup(root.e.who,raw.empty()?S{}:pins::store.canonical(raw));
    state.id=root.e.id;state.generation=root.generation;
    state.place(point,workArea(point),dpiAt(point));
    window=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_LAYERED|WS_EX_TOPMOST,klass,state.items.front().text.c_str(),
        WS_POPUP,state.at.x,state.at.y,1,1,host,nullptr,inst,nullptr);
    if(!window) return;
    tokenbar::quotaTip::hide();
    tokenbar::view.popup=true;
    if(tokenbar::window) KillTimer(tokenbar::window,tokenbar::Leave);
    paint();
    if(!IsWindowVisible(window)) {close();return;}
    SetForegroundWindow(window);
    if(!window) return;
    SetFocus(window);
    SetCapture(window);
    SetTimer(window,1,250,nullptr);
}
} // namespace petMenu
