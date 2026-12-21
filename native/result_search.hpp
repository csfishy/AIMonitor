// Included in namespace integrated. Positions are UTF-16 offsets in the
// rendered document, or relative to a cell's own DirectWrite layout.
namespace search {
constexpr int toggle=20, fieldId=21, previous=22, next=23, dismiss=24;
constexpr int maxLength=256;
float buttonX(){return width-160;}
float controlsX(){return width-144;}
float countX(){return controlsX()-116;}
struct Match {
    UINT32 pos;
    int row=-1, cell=-1;
    UINT32 inCell=0;
};
struct State {
    bool open=false, composing=false, wasFollowing=false;
    W query;
    vector<Match> matches;
    int current=0;
    HWND edit{};
    HFONT font{};
    int fontSize{};
} state;

// The prompt, timestamps and headings are not part of the reply. The body
// is interleaved with table cells, which use blank rows in document.text.
vector<DWRITE_TEXT_RANGE> updates;
UINT32 bodyStart{};
void indexText() {
    auto &s=state;
    s.matches.clear();
    if(!s.open || s.query.empty() || !layout) {s.current=0;return;}
    W needle=s.query;
    CharLowerBuffW(needle.data(),DWORD(needle.size()));
    auto scan=[&](wstring_view text,UINT32 start,int row=-1,int cell=-1) {
        if(text.size()<needle.size()) return;
        W folded(text);
        CharLowerBuffW(folded.data(),DWORD(folded.size()));
        for(size_t at=0;(at=folded.find(needle,at))!=W::npos;at+=needle.size()) {
            if(row<0) s.matches.push_back({start+UINT32(at)});
            else s.matches.push_back({start,row,cell,UINT32(at)});
        }
    };
    wstring_view text(document.text);
    for(auto range:updates) scan(text.substr(range.startPosition,range.length),range.startPosition);
    UINT32 from=bodyStart;
    for(int i=0;i<int(document.grids.size());++i) {
        auto &r=document.grids[i];
        scan(text.substr(from,r.start-from),from);
        for(int j=0;j<int(r.cells.size());++j) scan(r.cells[j].value,r.start,i,j);
        from=r.end;
    }
    scan(text.substr(from),from);
    s.current=clamp(s.current,0,max(0,int(s.matches.size())-1));
}
struct Location {IDWriteTextLayout *text; UINT32 pos; float x,y;};
Location locate(const Match &m) {
    if(m.row<0) return {layout.Get(),m.pos,32,0};
    auto &r=document.grids[m.row];
    auto cell=r.cells[m.cell].layout.Get();
    DWRITE_TEXT_METRICS metrics{};
    cell->GetMetrics(&metrics);
    return {cell,m.inCell,41+bodyWidth()*m.cell/r.cells.size(),r.y+(r.height-metrics.height)/2};
}
void jump(int step=0) {
    auto &s=state;
    int n=int(s.matches.size());
    if(!n) return;
    s.current=(s.current+step+n)%n;
    auto loc=locate(s.matches[s.current]);
    DWRITE_HIT_TEST_METRICS metric{};
    float x,y;
    if(SUCCEEDED(loc.text->HitTestTextPosition(loc.pos,FALSE,&x,&y,&metric)))
        offset=clamp(loc.y+y-(viewHeight()-metric.height)*.4f,0.f,limit);
    following=easing=false;
    anchor=caret=0;
}
void highlights() {
    auto &s=state;
    if(s.matches.empty()) return;
    // Restrict work to visible lines, even for very common single characters.
    auto atY=[](float y) {
        DWRITE_HIT_TEST_METRICS m{};
        BOOL trailing,inside;
        layout->HitTestPoint(0,max(0.f,y),&trailing,&inside,&m);
        return m.textPosition;
    };
    UINT32 first=atY(offset-26);
    UINT32 last=offset+52>=limit?UINT32(document.text.size()):atY(offset+viewHeight()+52);
    // A wrapped match may start above the visible lines.
    first-=min(first,UINT32(s.query.size()));
    for(auto &r:document.grids) if(r.start<first && r.end>first){first=r.start;break;}
    auto it=lower_bound(s.matches.begin(),s.matches.end(),first,[](const Match &m,UINT32 v){return m.pos<v;});
    vector<DWRITE_HIT_TEST_METRICS> spans(8);
    for(;it!=s.matches.end() && it->pos<=last;++it) {
        auto loc=locate(*it);
        UINT32 n=0;
        auto measure=[&]{return loc.text->HitTestTextRange(loc.pos,UINT32(s.query.size()),loc.x,
            contentY-offset+loc.y,spans.data(),UINT32(spans.size()),&n);};
        auto hr=measure();
        if(n>spans.size()){spans.resize(n);hr=measure();}
        if(FAILED(hr)) continue;
        bool active=it-s.matches.begin()==s.current;
        for(UINT32 i=0;i<n;++i) {
            auto &r=spans[i];
            rect(r.left,r.top+1,r.width,r.height-2,3,active?0xffac47:0xffdf79,active?.55f:.22f);
            if(active) line(r.left,r.top+r.height-1,r.left+r.width,r.top+r.height-1,0xffde91,2);
        }
    }
}
void icon(Color color) {
    float x=buttonX();
    bool hot=hover==toggle || state.open;
    rect(x,12,38,34,12,hot?color:ink,hot?.19f:.075f);
    Color c=hot?color:ink;
    rect(x+11,21,13,13,6.5f,c,0,c,1.8f);
    line(x+22,32,x+28,38,c,1.9f);
    if(hover==toggle && !state.open) {
        rect(x-42,49,122,27,9,0x071629,.98f);
        label(tr(L"Find   Ctrl+F",L"搜尋   Ctrl+F"),x-42,49,122,27,ink,12,true,1);
    }
}
void bar(Color color) {
    auto &s=state;
    rect(28,101,controlsX()-35,34,12,well,1,color,1);
    if(!s.edit) label(s.query,41,101,countX()-44,34,ink,15);
    W count=s.query.empty()?L"Ctrl+F":s.matches.empty()?tr(L"No matches",L"找不到結果"):
        to_wstring(s.current+1)+L" / "+to_wstring(s.matches.size());
    label(count,countX(),101,108,34,s.query.empty()?muted:s.matches.empty()?Color(0xffc395):color,12,true,1);
    for(int id=previous;id<=dismiss;++id) {
        float x=controlsX()+(id-previous)*40;
        bool enabled=id==dismiss || !s.matches.empty();
        rect(x,101,36,34,11,hover==id && enabled?color:ink,hover==id && enabled?.22f:.07f);
        Color c=enabled?ink:muted;
        if(id==dismiss) {
            line(x+13,113,x+23,123,c,1.7f);line(x+23,113,x+13,123,c,1.7f);
        }else {
            float dy=id==previous?3.f:-3.f;
            line(x+12,118+dy,x+18,118-dy,c,1.8f);
            line(x+18,118-dy,x+24,118+dy,c,1.8f);
        }
    }
}
int hitBar(float x) {
    if(x<28 || x>=width-28) return 0;
    return x<controlsX()?fieldId:previous+int((x-controlsX())/40);
}
} // namespace search
