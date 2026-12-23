#pragma once
// Modeless token-bar popup. Keep stable keys, never pointers into the mutable pin list.
namespace tokenbar::railMenu {
constexpr wchar_t klass[]=L"AiNative.TokenBarMenu";
constexpr float pad=7, step=38, head=39, gap=9;
enum ActionId { Empty, Keep, Remove, Follow, Settings, Contrast, Quota, Codex, Claude, Recent, Styles, SetStyle };
constexpr int stylesPage=2;
struct Entry {
    ActionId id;
    W text;
    bool checked=false;
    S key;
};
struct Menu {
    S pin;
    int provider=-1, page=-1, split=-1, hot=-1, pressed=-1, offset=0, count=0, wheel=0;
    bool keyboard=false, synced=false, local=false;
    vector<Entry> rows;
    POINT anchor{},at{};
    float scale=1,width=260;
    int size()const{return int(rows.size());}
    float top(int i)const{return head+(i-offset)*step+(split>=0 && i>=split?gap:0);}
    float height()const{return head+step*count+(split>=0?gap:0.f)+pad;}
    int hit(float x,float y)const {
        if(x<pad || x>=width-pad) return -1;
        if(page>=0 && y>=pad && y<head) return -2;
        for(int i=offset;i<offset+count;++i)
            if(y>=top(i) && y<top(i)+step && rows[i].id!=Empty)return i;
        return -1;
    }
    void place(POINT point,RECT area,float dpi) {
        anchor=point;
        float aw=float(max(1L,area.right-area.left-8)),ah=float(max(1L,area.bottom-area.top-8));
        width=page>=0?332.f:zh()?223.f:259.f;
        count=page<0?size():clamp(int((ah/dpi-head-pad)/step),1,min(9,size()));
        scale=min({dpi,aw/width,ah/height()});
        LONG w=LONG(ceil(width*scale)),h=LONG(ceil(height()*scale)),margin=LONG(ceil(5*scale));
        LONG x=point.x-margin-w,y=point.y+margin;
        if(x<area.left+4)x=point.x+margin;
        if(y+h>area.bottom-4)y=point.y-margin-h;
        at={clamp(x,area.left+4,max(area.left+4,area.right-4-w)),
            clamp(y,area.top+4,max(area.top+4,area.bottom-4-h))};
    }
    void root() {
        if(pin.empty()) {
            rows.push_back({Codex,L"Codex"});
            rows.push_back({Claude,L"Claude"});
        } else {
            synced=store.synced(pin);local=store.local(pin);
            if(!local)rows.push_back({Keep,tr(L"Keep a local pin",L"加入本機釘選")});
            rows.push_back({Remove,synced?tr(L"Hide in AI Monitor only",L"僅在 AI Monitor 隱藏")
                                         :tr(L"Unpin",L"取消釘選")});
            if(synced && local)rows.push_back({Follow,pin.starts_with("claude-code:")?
                tr(L"Return to Claude pins",L"移回 Claude 釘選區"):tr(L"Follow Codex order",L"依 Codex 順序排列")});
        }
        if(!pin.empty()) rows.push_back({Styles,tr(L"Task companion",L"指定精靈"),!store.assigned(pin).empty()});
        split=size();
        if(!pin.empty()) rows.push_back({Contrast,tr(L"Deepen glass tint",L"加深浮窗底色"),store.contrast});
        rows.push_back({Quota,tr(L"Show remaining quota",L"顯示剩餘額度"),pref.barQuota});
        rows.push_back({Settings,tr(L"Token bar settings",L"用量浮窗設定")});
    }
    void styles() {
        page=stylesPage;
        auto selected=store.assigned(pin);
        rows.push_back({SetStyle,tr(L"Use provider settings",L"跟隨預設設定"),selected.empty()});
        for (auto &[id,item] : packs::library.entries) {
            if(item.versions.empty() || item.effective().failed) continue;
            const auto &v=item.effective();
            // Read only metadata when an installed pack isn't already in memory.
            try {
                if(auto art=v.texture.lock()) {
                    if(!art->supports(provider)) continue;
                } else {
                    S data;
                    if(v.memory) data=v.memory->at("manifest.json");
                    else {
                        if(!packs::digestKey(v.key)) continue;
                        auto dir=packs::library.root/L"Packs"/wide(v.key);
                        auto path=dir/L"manifest.json";
                        if((GetFileAttributesW(dir.c_str())|GetFileAttributesW(path.c_str())) &
                           FILE_ATTRIBUTE_REPARSE_POINT) continue;
                        data=packs::bytes(path,packs::MiB);
                    }
                    auto m=packs::manifest(data);
                    auto role=str(m,"role","any");
                    if(str(m,"id")!=id || (role!="any" && role!=(provider?"claude":"codex"))) continue;
                }
            } catch(...) {continue;}
            auto title=item.title.empty()?wide(id):item.title;
            if(id.starts_with("local.")) title+=tr(L" (local)",L"（本機）");
            rows.push_back({SetStyle,title,selected==id,id});
        }
        if(none_of(rows.begin(),rows.end(),[](auto &row){return row.checked;}))
            rows.front().text=tr(L"Use default (pack unavailable)",L"跟隨預設（指定模組無法使用）");
    }
    void recent(int who) {
        page=provider=who;
        set<S> seen;
        auto add=[&](S key,W name){
            if(!pins::validKey(key) || !seen.insert(key).second) return;
            if(auto it=store.titles.find(key);it!=store.titles.end() && !it->second.empty())name=it->second;
            if(name.empty()) name=pins::fallback(key);
            rows.push_back({Recent,clean(name,48),store.local(key),key});
        };
        for(auto &t : ::rows[who]) {
            add(store.canonical(pins::rawKey(who,t.session)),logs::displayPrompt(t));
            if(size()>=20)break;
        }
        if(who)for(auto &[id,link]:store.links) {
            if(size()>=20)break;
            if(!store.conflict.contains(id))add("claude-code:"+id,{});
        }
        if(!size()) rows.push_back({Empty,scanning?tr(L"Loading…",L"讀取中…"):tr(L"No conversations yet",L"尚無對話紀錄")});
    }
    void focus(int index) {
        keyboard=true;hot=index;
        if(index>=0)offset=clamp(offset,max(0,index-count+1),index);
    }
} state;
HWND window{};
Surface pane;
void chevron(float x,float y,int dir,Color c) {
    for(int d:{-1,1})line(x-2*dir,y+d*4,x+2*dir,y,c,1.6f);
}
void icon(ActionId id,float y,Color c) {
    auto stroke=[&](float x,float a,float b,float d){line(26+x,y+a,26+b,y+d,c,1.6f);};
    auto ring=[&](float r,float opacity=1){rt->DrawEllipse(Ellipse({26,y},r,r),brush(c,opacity),1.5f);};
    if(id==Keep || id==Remove) petMenu::glyph(id==Keep?1:2,y,c);
    else if(id==Follow) {
        for(float d:{-5.f,0.f,5.f})stroke(-7,d,2,d);
        stroke(6,-6,6,6);stroke(3,3,6,6);stroke(6,6,9,3);
    } else if(id==Settings) {
        for(float d:{-5.f,0.f,5.f}) {
            float x=d==0?4.f:-3.f;
            stroke(-8,d,x-2,d);stroke(x+2,d,8,d);
            rt->DrawEllipse(Ellipse({26+x,y+d},1.8f,1.8f),brush(c),1.4f);
        }
    } else if(id==Contrast) {
        ring(7);stroke(0,-7,0,7);stroke(-3,-5,-3,5);
    } else if(id==Quota) {
        ring(7);stroke(0,-4,0,0);stroke(0,0,3,2);
    } else {
        ring(7,.35f);ring(4);
    }
}
void draw(const Menu &m) {
    const float w=m.width,h=m.height();
    const auto accentColor=accent(max(0,m.provider));
    pane.begin(int(ceil(w*m.scale)),int(ceil(h*m.scale)),m.scale);
    if(glassui::contrast)rect(0,0,w,h,17,night,1);
    glass(w,h,18,false,true);
    auto heading=m.page==stylesPage?tr(L"Task companion",L"指定精靈"):m.page>=0?ui::provider(m.page):m.pin.empty()?tr(L"Pin a conversation",L"釘選對話"):
        ui::provider(m.provider)+tr(L"  /  Token bar",L"  /  用量浮窗");
    if(m.page>=0) {
        if(m.hot==-2) rect(pad,5,w-pad*2,32,10,night,.45f);
        chevron(25,21,-1,accentColor);
    }
    label(heading,m.page>=0?44.f:19.f,5,w-58,32,accentColor,13,true);
    if(m.split>=0) {
        float y=m.top(m.split)-gap/2;
        line(18,y,w-18,y,mist,1,.22f);
    }
    for(int i=m.offset;i<m.offset+m.count;++i) {
        auto &e=m.rows[i];float y=m.top(i),mid=y+step/2;
        auto c=e.id==Claude?accent(1):accentColor;
        if(i==m.hot) {
            rect(pad,y,w-pad*2,step,11,night,i==m.pressed?.62f:.36f);
            rect(pad,y,w-pad*2,step,11,c,.07f);
            rect(pad,y+10,2.8f,step-20,1.4f,c);
            if(m.keyboard)rt->DrawRoundedRectangle(RoundedRect(box(pad,y,w-pad*2,step),11,11),brush(c,.78f),1);
        }
        bool recent=e.id==Recent || e.id==SetStyle;
        if(!recent && e.id!=Empty)icon(e.id,mid,e.checked || i==m.hot || e.id==Claude || e.id==Codex?c:mist);
        float left=recent || e.id==Empty?19.f:46.f;
        float available=w-left-(e.id==SetStyle?45.f:recent?90.f:e.id==Contrast || e.id==Quota?55.f:35.f);
        label(e.text,left,y+1,available,step,night,14,true);
        label(e.text,left,y,available,step,i==m.hot?c:white,14,true);
        if(e.id==Quota || e.id==Contrast) {
            rect(w-45,mid-8,27,16,8,e.checked?c:mist,e.checked?.9f:.24f);
            rt->FillEllipse(Ellipse({w-(e.checked?26.f:37.f),mid},5.f,5.f),brush(e.checked?night:white));
        } else if(e.id==Codex || e.id==Claude || e.id==Styles) chevron(w-26,mid,1,c);
        else if(recent) {
            if(e.id==Recent) label(wide(e.key.substr(e.key.size()-5)),w-86,y,46,step,mist,12,false,2);
            if(e.checked){line(w-32,mid,w-28,mid+4,c,2);line(w-28,mid+4,w-21,mid-4,c,2);}
        }
    }
    if(m.count<m.size()) {
        float k=m.count*step/m.size();
        rect(w-9,head+m.offset*k,3,m.count*k,1.5f,accentColor,.75f);
    }
    pane.finish();
}
void paint() {
    if(!window)return;
    draw(state);pane.present(window,state.at.x,state.at.y);
}
void close(){if(window)DestroyWindow(window);}
void page(int who,bool keyboard) {
    auto point=state.anchor;
    int old=state.page;
    Menu next;
    next.pin=state.pin; next.provider=state.provider;
    next.local=state.local; next.synced=state.synced;
    state=move(next);
    if(who==stylesPage)state.styles();
    else if(who<0) {
        if(state.pin.empty()) state.provider=-1;
        state.root();
    } else state.recent(who);
    state.place(point,workArea(point),dpiAt(point));
    int target=who<0?max(0,old):state.rows.front().id==Empty?-2:0;
    for(int i=0;i<state.size();++i)
        if((old==stylesPage && state.rows[i].id==Styles) || (who==stylesPage && state.rows[i].checked))
            target=i;
    if(keyboard)state.focus(target);
    else if(who==stylesPage)state.offset=max(0,target-state.count+1);
    paint();
}
void choose(int i) {
    if(i==-2 && state.page>=0){page(-1,state.keyboard);return;}
    if(i<0 || i>=state.size())return;
    auto entry=state.rows[i];
    if(entry.id==Empty)return;
    if(entry.id==Styles){page(stylesPage,state.keyboard);return;}
    if(entry.id==Codex || entry.id==Claude) {page(entry.id==Claude?1:0,state.keyboard);return;}
    auto key=state.pin;
    bool valid=key.empty() || (indexOf(key)>=0 && state.local==store.local(key) && state.synced==store.synced(key));
    close();
    if(!valid)return;
    switch(entry.id) {
    case SetStyle: pets::assignCompanion(key,entry.key);break;
    case Keep: pin(key);break;
    case Remove: store.remove(key);break;
    case Follow: erase(store.manual,key);store.saveLocal();store.dirty=true;break;
    case Contrast: store.contrast=!entry.checked;store.saveLocal();break;
    case Quota: if(pref.barQuota==entry.checked)ui::act(ui::BarQuota);break;
    case Settings: ui::act(ui::BarSettings);break;
    case Recent:
        if(entry.key.starts_with("claude-code:") && store.conflict.contains(entry.key.substr(12)))return;
        if(store.canonical(entry.key)==entry.key)pin(entry.key);
        break;
    default: return;
    }
    manager::refreshBarSettings();refresh();
}
LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM a,LPARAM b) {
    if(w!=window)return DefWindowProcW(w,msg,a,b);
    auto &s=state;
    auto hit=[&]{return s.hit(GET_X_LPARAM(b)/s.scale,GET_Y_LPARAM(b)/s.scale);};
    switch(msg) {
    case WM_DESTROY:
        window=nullptr;
        if(GetCapture()==w)ReleaseCapture();
        view.popup=false;state={};
        if(tokenbar::window) SetTimer(tokenbar::window,Leave,hideDelay,nullptr);
        return 0;
    case WM_ACTIVATE:
        if(LOWORD(a)==WA_INACTIVE)close();
        return 0;
    case WM_CANCELMODE:case WM_CAPTURECHANGED:case WM_DISPLAYCHANGE:case WM_CLOSE:
        close();return 0;
    case WM_KEYDOWN: {
        if(a==VK_ESCAPE){close();return 0;}
        if((a==VK_LEFT || a==VK_BACK) && s.page>=0){page(-1,true);return 0;}
        if(a==VK_RIGHT && s.hot>=0 && s.rows[s.hot].id==Styles){page(stylesPage,true);return 0;}
        if(a==VK_RIGHT && s.page<0 && s.pin.empty() && s.hot>=0 && s.hot<2){page(s.hot,true);return 0;}
        if(a==VK_RETURN || a==VK_SPACE){if(s.hot!=-1)choose(s.hot);return 0;}
        if(s.rows.front().id==Empty)return 0;
        int n=s.size(),i=s.hot;
        if(a==VK_HOME)i=0;
        else if(a==VK_END)i=n-1;
        else if(a==VK_PRIOR)i=max(0,i-s.count);
        else if(a==VK_NEXT)i=min(n-1,max(0,i)+s.count);
        else if(a==VK_UP || (a==VK_TAB && GetKeyState(VK_SHIFT)<0))i=i<0?n-1:(i+n-1)%n;
        else if(a==VK_DOWN || a==VK_TAB)i=i<0?0:(i+1)%n;
        else break;
        s.focus(i);paint();return 0;
    }
    case WM_MOUSEWHEEL:
        if(s.count<s.size()) {
            s.wheel+=GET_WHEEL_DELTA_WPARAM(a);
            s.offset=clamp(s.offset-s.wheel/WHEEL_DELTA*3,0,s.size()-s.count);
            s.wheel%=WHEEL_DELTA;s.hot=s.pressed=-1;paint();
        }
        return 0;
    case WM_MOUSEMOVE: {
        int i=hit();SetCursor(LoadCursorW(nullptr,i==-1?IDC_ARROW:IDC_HAND));
        if(i!=s.hot || s.keyboard){s.hot=i;s.keyboard=false;paint();}
        return 0;
    }
    case WM_LBUTTONDOWN:case WM_RBUTTONDOWN:
        if(hit()==-1){close();return 0;}
        s.hot=s.pressed=hit();s.keyboard=false;paint();return 0;
    case WM_LBUTTONUP:case WM_RBUTTONUP:
        if(s.pressed!=-1 && s.pressed==hit())choose(s.pressed);
        else if(s.pressed!=-1)close();
        return 0;
    }
    return DefWindowProcW(w,msg,a,b);
}
void show(S key,POINT point) {
    close();
    if(!tokenbar::window)return;
    if(!key.empty() && indexOf(key)<0)return;
    petMenu::close();
    state={};state.pin=move(key);
    if(!state.pin.empty())state.provider=state.pin.starts_with("codex:")?0:1;
    state.root();state.place(point,workArea(point),dpiAt(point));
    window=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_LAYERED|WS_EX_TOPMOST,klass,
        tr(L"Token bar",L"用量浮窗").c_str(),WS_POPUP,state.at.x,state.at.y,1,1,host,nullptr,inst,nullptr);
    if(!window)return;
    quotaTip::hide();view.popup=true;view.dwell={};KillTimer(tokenbar::window,Leave);
    paint();
    if(!IsWindowVisible(window)){close();return;}
    SetForegroundWindow(window);
    if(window){SetFocus(window);SetCapture(window);}
}
} // namespace tokenbar::railMenu
