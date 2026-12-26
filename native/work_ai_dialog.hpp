// Same layered reader. Native child fields support IME, selection and password masking.
namespace flow {
using workAI::inputTab;
using workAI::decisionTab;
using workAI::handoffTab;
constexpr int changeModel=80,apply=81,dismissSheet=82,prior=83,after=84,cite=85,clearKey=86;
constexpr wchar_t separator[]=L"\r\n--- AI MONITOR BATCH ---\r\n";
struct Sheet {
    int tab{},cursor{},fontSize{};
    HWND edit{},secret{};
    HFONT font{};
    size_t bytes{};
    W message;
    vector<pair<int,int>> positions;
} sheet;
W modelName(){return wide(workAI::rates[choice].id);}
W money(double v){return format(L"USD {:.5f}",v);}
W spent(){
    if(!book.covered)return {};
    double sum=0;
    for(auto &p:book.parts){
        auto &u=field(p,"_usage");
        LL in=val(u,"input_tokens",-1),out=val(u,"output_tokens",-1);
        if(in<0 || out<0)return tr(L"Usage unavailable",L"無用量紀錄");
        sum+=workAI::cost(choice,in,val(field(u,"input_tokens_details"),"cached_tokens"),out);
    }
    return money(sum);
}
void closeSheet(){
    auto old=move(sheet);sheet={};
    for(HWND h:{old.edit,old.secret})if(h && IsWindow(h))DestroyWindow(h);
    if(old.font)DeleteObject(old.font);
}
W value(HWND h){
    W s(GetWindowTextLengthW(h)+1,0);
    s.resize(GetWindowTextW(h,s.data(),int(s.size())));
    return s;
}
void edited(){
    if(sheet.tab==inputTab){
        sheet.bytes=utf(value(sheet.edit)).size();
        sheet.message.clear();paint();
    }
}
void sheetAction(int id);
LRESULT CALLBACK fieldProc(HWND h,UINT m,WPARAM a,LPARAM b,UINT_PTR,DWORD_PTR){
    if(m==WM_KEYDOWN){
        if(a==VK_ESCAPE){sheetAction(dismissSheet);return 0;}
        if(a==VK_TAB && sheet.secret){SetFocus(h==sheet.edit?sheet.secret:sheet.edit);return 0;}
        if(a==VK_F4 && sheet.tab==inputTab){sheetAction(changeModel);return 0;}
    }
    if(m==WM_CHAR && (a==VK_TAB || a==VK_ESCAPE))return 0;
    return DefSubclassProc(h,m,a,b);
}
void fitSheet(){
    int size=int(lround(14*dpi));
    if(size!=sheet.fontSize){
        HFONT f=CreateFontW(-size,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        if(f){
            for(HWND h:{sheet.edit,sheet.secret})if(h)SendMessageW(h,WM_SETFONT,WPARAM(f),FALSE);
            if(sheet.font)DeleteObject(sheet.font);
            sheet.font=f;sheet.fontSize=size;
        }
    }
    auto place=[](HWND h,float x,float y,float w,float ht){
        SetWindowPos(h,HWND_TOP,lround(x*dpi),lround(y*dpi),lround(w*dpi),lround(ht*dpi),SWP_SHOWWINDOW|SWP_NOACTIVATE);
    };
    bool preview=sheet.tab==inputTab;
    float y=preview?167.f:149.f;
    place(sheet.edit,37,y,width-74,height-y-(preview?152:86));
    if(sheet.secret)place(sheet.secret,132,height-131,width-236,23);
}
void sheetText(const W &s){SetWindowTextW(sheet.edit,s.c_str());}
bool beginSheet(int tab){
    if(!window)return false;
    if(search::state.edit)ShowWindow(search::state.edit,SW_HIDE);
    closeSheet();sheet.tab=tab;hover=0;
    auto make=[](DWORD style,int id){
        auto h=CreateWindowExW(WS_EX_LAYERED,L"EDIT",L"",WS_CHILD|WS_TABSTOP|style,0,0,1,1,window,HMENU(INT_PTR(id)),inst,nullptr);
        if(h && (!SetWindowSubclass(h,fieldProc,1,0)||!SetLayeredWindowAttributes(h,0,255,LWA_ALPHA))){
            DestroyWindow(h);return HWND{};
        }
        return h;
    };
    sheet.edit=make(ES_MULTILINE|ES_WANTRETURN|ES_AUTOVSCROLL|(tab==decisionTab?ES_READONLY:0),760);
    if(tab==inputTab)sheet.secret=make(ES_PASSWORD|ES_AUTOHSCROLL,761);
    if(!sheet.edit || (tab==inputTab && !sheet.secret) ||
       !editRail::attach(sheet.edit, [](HWND){return editRail::Style{dpi,0x13283c,tokenbar::accent(who)};})){
        closeSheet();book.notice=tr(L"Editor failed",L"無法建立輸入欄");cancel();return false;
    }
    SendMessageW(sheet.edit,EM_SETLIMITTEXT,0,0);
    if(sheet.secret)SendMessageW(sheet.secret,EM_SETLIMITTEXT,512,0);
    fitSheet();SetFocus(sheet.edit);return true;
}
void preview(){
    if(!beginSheet(inputTab))return;
    W text;
    for(auto &b:book.run->batches){
        if(!text.empty())text+=separator;
        text+=b.text;
    }
    sheetText(text);sheet.bytes=utf(text).size();
    if(book.run->secrets)
        sheet.message=tr(L"Possible credentials were removed. Check the text before sending.",
                         L"已移除疑似金鑰或密碼的內容，請先核對再送出。");
    paint();
}
J &decision(){
    auto [p,i]=sheet.positions.at(sheet.cursor);
    return book.parts.at(p).at("decisions").at(i);
}
void renderDecision(){
    if(sheet.positions.empty()){sheetText(tr(L"No decisions found.",L"尚未辨識到決策。"));return;}
    auto &d=decision();
    auto status=str(d,"status");
    W s=status=="superseded"?tr(L"Replaced",L"已取代"):flag(d,"confirmed")?tr(L"Confirmed",L"已確認"):
        status=="proposed"?tr(L"Proposed",L"提案"):tr(L"Needs review",L"待核對");
    sheetText(s+L"  ·  #"+to_wstring(val(d,"source"))+L"\r\n\r\n"+wide(str(d,"statement"))+L"\r\n\r\n"+wide(str(d,"reason")));
}
void detail(int tab){
    if(!book.covered || !beginSheet(tab))return;
    if(tab==handoffTab)sheetText(workAI::handoff(join(),1,book.covered));
    else{
        int p=0;
        for(auto &part:book.parts){
            for(int i=0;i<int(part.at("decisions").size());++i)sheet.positions.emplace_back(p,i);
            ++p;
        }
        renderDecision();
    }
    paint();
}
void leave(){
    bool preview=sheet.tab==inputTab;
    closeSheet();
    if(preview)cancel();
    if(window)SetFocus(window);
    search::fitEditor();hover=0;paint();
}
void switchModel(){
    if(book.run)return;
    auto usage=book.usage,cap=book.capacity;
    choice=1-choice;
    load();book.usage=usage;book.capacity=cap;hover=0;
}
void submitPreview(){
    auto j=book.run;
    if(!currentRun(j) || j->online || sheet.tab!=inputTab || testing || demo)return;
    auto secret=make_shared<workAI::Secret>();
    secret->value=value(sheet.secret);
    if(secret->value.empty() && assist::prefs.configured)secret=assist::key();
    W editedText=value(sheet.edit);
    if(!secret->ok() || editedText.find(secret->value)!=W::npos){
        sheet.message=tr(L"Check the key and preview.",L"請檢查金鑰及預覽內容。");return;
    }
    size_t start=0;
    vector<W> parts;
    for(auto &b:j->batches){
        auto end=editedText.find(separator,start);
        W part=editedText.substr(start,end-start);
        if(utf(part).size()>21000){sheet.message=tr(L"Batch exceeds 21,000 bytes.",L"單批超過 21,000 位元組。");return;}
        for(int n=b.first;n<=b.last();++n)
            if(part.find(L"TURN "+to_wstring(n)+L"\r\n")==W::npos){
                sheet.message=tr(L"Keep TURN markers.",L"請保留 TURN 編號。");return;
            }
        parts.push_back(move(part));
        if(end==W::npos){start=W::npos;break;}
        start=end+wcslen(separator);
    }
    if(start!=W::npos || parts.size()!=j->batches.size()){
        sheet.message=tr(L"Keep batch separators.",L"請保留分批線。");return;
    }
    for(size_t i=0;i<parts.size();i++)j->batches[i].text=move(parts[i]);
    j->token=move(secret);j->progress=0;j->total=int(parts.size());j->online=true;
    closeSheet();SetFocus(window);
    if(!SetTimer(window,8,50,nullptr)){cancel();return;}
    next(j);
}
void sheetAction(int id){
    if(id==dismissSheet || id==1){leave();return;}
    if(sheet.tab==inputTab){
        if(id==changeModel){
            auto j=book.run;
            if(!currentRun(j) || j->online)return;
            if(j->batches.front().first>1){
                sheet.message=tr(L"Incremental review. Go back to switch.",L"增量分析請返回目錄切換模型。");paint();return;
            }
            auto editor=move(sheet);sheet={};
            book.run.reset();switchModel();
            sheet=move(editor);book.run=j;j->modelIndex=choice;
            sheet.message.clear();
        }else if(id==clearKey){SetWindowTextW(sheet.secret,L"");SetFocus(sheet.secret);}
        else if(id==apply)submitPreview();
    }else if(sheet.tab==handoffTab && id==apply){
        sheet.message=copyText(value(sheet.edit))?tr(L"Copied",L"已複製"):tr(L"Copy failed",L"複製失敗");
    }else if(sheet.tab==decisionTab && !sheet.positions.empty()){
        if(id==prior || id==after){
            sheet.cursor=clamp(sheet.cursor+(id==prior?-1:1),0,int(sheet.positions.size())-1);
            renderDecision();
        }else if(id==apply && str(decision(),"status")!="superseded"){
            auto &d=decision();d["confirmed"]=!flag(d,"confirmed");save();renderDecision();
        }else if(id==cite){
            int n=int(val(decision(),"source"));leave();navigator::visit(n-1);return;
        }
    }
    paint();
}
void sheetKey(WPARAM k){
    if(k==VK_ESCAPE)leave();
    else if(k==VK_F4 && sheet.tab==inputTab)sheetAction(changeModel);
    else if(k==VK_TAB)SetFocus(sheet.edit);
}
int sheetHit(float x,float y){
    if(sheet.tab==inputTab && y>=99 && y<=133 && x>=28 && x<186)return changeModel;
    if(sheet.tab==inputTab && y>=height-138 && y<=height-104 && x>=width-98 && x<width-28)return clearKey;
    if(y<height-60 || y>height-22 || x<28 || x>width-28)return 0;
    if(x<119)return dismissSheet;
    if(x>=width-166)return apply;
    if(sheet.tab==decisionTab)return x<166?prior:x<207?after:cite;
    return 0;
}
void drawSheet(Color color){
    bool input=sheet.tab==inputTab,dec=sheet.tab==decisionTab;
    auto button=[&](int id,float x,float y,float w,W text){
        rect(x,y,w,34,11,color,hover==id?.27f:.13f);
        label(text,x,y,w,34,color,13,true,1);
    };
    line(28,96,width-28,96,ink,1,.15f);
    float y=input?167.f:149.f;
    rect(28,y-7,width-56,height-y-(input?138:72),12,well,.97f);
    W action;
    if(input){
        int calls=int(book.run->batches.size());
        button(changeModel,28,100,158,modelName()+L"  ⇄");
        W price=money(workAI::estimate(choice,sheet.bytes,calls));
        label(to_wstring(calls)+tr(L" calls · est. ",L" 批 · 預估 ")+price,190,100,width-219,34,ink,14,true,2);
        label(tr(L"Remove secrets. Keep TURN and batch markers.",L"送出前請刪除機密，保留 TURN 編號與分批線。"),30,135,width-60,22,ink,13);
        label(assist::prefs.configured?tr(L"Saved key",L"已存金鑰"):L"OpenAI key",31,height-137,97,33,ink,13,true);
        rect(125,height-137,width-223,34,9,well);
        button(clearKey,width-92,height-137,64,tr(L"Clear",L"清除"));
        label(!sheet.message.empty()?sheet.message:book.covered && book.run->batches.front().first==1?
             tr(L"Not sent · replaces this model’s review",L"尚未送出 · 重新分析會取代此模型的整理"):
             tr(L"Blank uses saved key · may include prior summary",L"留空使用已存金鑰 · 各批可能附前批摘要"),
             30,height-101,width-60,36,ink,12,false,0,true);
        action=tr(L"Send to OpenAI",L"送出至 OpenAI");
    }else{
        W heading=dec?tr(L"Decisions",L"重要決策"):tr(L"Handoff",L"工作交接");
        if(dec && !sheet.positions.empty())heading+=L"  "+to_wstring(sheet.cursor+1)+L"/"+to_wstring(sheet.positions.size());
        label(heading,30,100,width-254,38,ink,15,true);
        label(modelName()+L" · "+spent(),width-248,100,218,38,color,12,true,2);
        if(dec && !sheet.positions.empty()){
            button(prior,124,height-59,36,L"‹");button(after,166,height-59,36,L"›");
            button(cite,208,height-59,width-379,tr(L"Source",L"原文"));
            if(str(decision(),"status")!="superseded")action=flag(decision(),"confirmed")?tr(L"Undo",L"取消確認"):tr(L"Confirm",L"確認決策");
        }else if(!dec){
            label(sheet.message.empty()?tr(L"Edits are temporary",L"編輯僅保留到返回"):sheet.message,124,height-59,width-298,34,ink,12);
            action=tr(L"Copy",L"複製交接");
        }
    }
    button(dismissSheet,28,height-59,90,tr(L"Back",L"返回"));
    if(!action.empty())button(apply,width-166,height-59,138,action);
}
} // namespace flow
