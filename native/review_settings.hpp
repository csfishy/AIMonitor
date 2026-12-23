// General > AI assistance, rendered by the settings window.
namespace aiPage {
namespace cfg=integrated::assist;
namespace api=integrated::workAI;
constexpr int enter=28100,back=28101,model=28102,automatic=28103,once=28104,monthly=28105,
    removeKey=28106,saveKey=28107,probe=28108,editKey=28109;
bool visible=false,eraseKey=false;
HWND edit{};
HFONT font{};
int fontSize{},generation{};
cfg::Options draft;
W message;
void leave(){
    ++generation;visible=false;
    if(edit){DestroyWindow(edit);edit=nullptr;}
    if(font){DeleteObject(font);font=nullptr;}
    fontSize=0;
}
LRESULT CALLBACK proc(HWND h,UINT m,WPARAM a,LPARAM b,UINT_PTR,DWORD_PTR){
    if(m==WM_KEYDOWN && (a==VK_ESCAPE || a==VK_TAB || a==VK_RETURN)){
        SetFocus(window);focus=a==VK_TAB?probe:saveKey;
        if(a==VK_ESCAPE)leave();
        InvalidateRect(window,nullptr,FALSE);return 0;
    }
    return DefSubclassProc(h,m,a,b);
}
void draw(BoxF b){
    cfg::roll();
    auto &p=ui::colors;
    float x=b.left+30,y=b.top+18,w=b.right-x-30;
    reading.paint(b.left,b.top,b.right-b.left,b.bottom-b.top,18);
    label(tr(L"AI assistance",L"AI 輔助"),x,y,w-140,38,p.ink,20,true);
    button(back,x+w-122,y,122,36,tr(L"Back",L"返回一般設定"));
    line(x,y+51,x+w,y+51,p.muted,1,.3f);
    W status=eraseKey?tr(L"Remove on save",L"儲存後移除"):cfg::prefs.configured?
        tr(L"Saved · leave blank to keep",L"已儲存，留空保留原金鑰"):tr(L"Not set",L"尚未設定");
    label(L"OpenAI API Key   ·   "+status,x,y+62,w,26,p.ink,15,true);
    glassui::well(x,y+96,w-273,40,10);
    int sz=max(10,int(16*zoom));
    if(edit && fontSize!=sz){
        auto f=CreateFontW(-sz,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        SendMessageW(edit,WM_SETFONT,WPARAM(f),TRUE);
        if(font)DeleteObject(font);
        font=f;fontSize=sz;
    }
    if(edit)SetWindowPos(edit,HWND_TOP,lround((x+11)*zoom),lround((y+105)*zoom),lround((w-295)*zoom),lround(24*zoom),SWP_NOACTIVATE|SWP_SHOWWINDOW);
    button(probe,x+w-260,y+96,138,40,tr(L"Test access",L"測試連線"));
    button(removeKey,x+w-111,y+96,111,40,tr(L"Remove",L"移除金鑰"),eraseKey);
    label(tr(L"Windows DPAPI · Stored locally for this Windows user.",L"透過 Windows DPAPI 加密，僅保存在本機使用者帳戶。"),x,y+140,w,24,p.muted,13);
    auto row=[&](int id,float dy,W name,W value){
        label(name,x,y+dy,w-233,36,p.ink,15,true);
        button(id,x+w-221,y+dy,221,36,value+L"   ⇄");
    };
    row(model,176,tr(L"Default model",L"預設模型"),wide(api::rates[draft.model].id));
    row(automatic,223,tr(L"Allow automatic sending when AI Review needs more context",L"按下 AI Review 且需要深入判斷時，允許自動送出"),
        draft.automatic?tr(L"On",L"已啟用"):tr(L"Off",L"關閉"));
    label(tr(L"Sends Codex or Claude Code excerpts and prior summaries to OpenAI without preview. API charges apply.",
             L"啟用後會略過預覽，將 Codex 或 Claude Code 對話節錄及前批摘要傳至 OpenAI，可能產生 API 費用。"),x,y+266,w,27,p.ink,13);
    row(once,305,tr(L"Estimated limit per review",L"單次預估費用上限"),format(L"USD {:.2f}",cfg::limits[draft.once]));
    row(monthly,352,tr(L"Estimated monthly limit",L"每月預估費用上限"),format(L"USD {:.2f}",cfg::limits[draft.monthly]));
    label(tr(L"This month · local estimate incl. reservations   ",L"本月本機估計（含預留）   ")+integrated::flow::money(cfg::prefs.used),
        x,y+404,w,32,p.ink,15,true);
    label(tr(L"Estimates only. Check OpenAI billing for final charges.",L"達預估上限時暫停送出。實際收費以 OpenAI 帳單為準。"),x,y+436,w,24,p.muted,13);
    label(message,x,b.bottom-70,w-190,42,p.accent,14,true);
    button(saveKey,x+w-174,b.bottom-70,174,42,tr(L"Save",L"儲存設定"),true);
}
void handle(int code){
    if(code==back)leave();
    else if(code==enter){
        leave();cfg::init();draft=cfg::prefs;eraseKey=false;message.clear();
        edit=CreateWindowExW(WS_EX_LAYERED,L"EDIT",L"",WS_CHILD|WS_TABSTOP|ES_PASSWORD|ES_AUTOHSCROLL,
            0,0,1,1,window,HMENU(INT_PTR(editKey)),inst,nullptr);
        if(!edit || !SetWindowSubclass(edit,proc,1,0) || !SetLayeredWindowAttributes(edit,0,255,LWA_ALPHA)){leave();return;}
        SendMessageW(edit,EM_SETLIMITTEXT,512,0);
        visible=true;focus=0;
    }else if(!visible)return;
    else{
        ++generation;message.clear();
        if(code==model)draft.model=1-draft.model;
        if(code==automatic)draft.automatic=!draft.automatic;
        if(code==once)draft.once=(draft.once+1)%12;
        if(code==monthly)draft.monthly=(draft.monthly+1)%12;
        if(code==removeKey){SetWindowTextW(edit,L"");eraseKey=true;draft.automatic=false;}
        if(code==probe || code==saveKey){
            auto token=make_shared<api::Secret>();
            token->value=integrated::flow::value(edit);
            bool replace=eraseKey || !token->value.empty();
            if(!replace && cfg::prefs.configured)token=cfg::key();
            if(!token->ok() && (!token->value.empty() || draft.automatic || code==probe || (!replace && cfg::prefs.configured)))
                message=tr(L"Enter a valid OpenAI API key.",L"請先輸入有效的 OpenAI API Key。");
            else if(code==probe){
                message=tr(L"Checking model access…",L"正在確認模型存取權…");
                if(!testing && !demo)thread([token,m=draft.model,g=generation]{
                    int status=0;
                    try{api::send(*token,"",nullptr,nullptr,m);status=200;}catch(int e){status=e;}catch(...){}
                    post([g,status]{
                        if(!visible || g!=generation)return;
                        message=status==200?tr(L"Model lookup succeeded",L"模型查詢成功"):tr(L"Lookup failed · ",L"模型查詢失敗 · ")+to_wstring(status);
                        InvalidateRect(window,nullptr,FALSE);
                    });
                }).detach();
            }else if(integrated::flow::book.run)message=tr(L"Finish the current review first.",L"請先完成目前的分析。");
            else{
                cfg::roll();draft.month=cfg::prefs.month;draft.used=cfg::prefs.used;
                if(cfg::write(draft,replace?&token->value:nullptr)){
                    SetWindowTextW(edit,L"");eraseKey=false;draft=cfg::prefs;
                    message=tr(L"Saved",L"已儲存");
                    namespace f=integrated::flow;
                    if(f::choice!=draft.model){
                        bool tip=f::book.tip;
                        if(integrated::window && !f::sheet.tab){f::switchModel();f::book.tip=tip;}
                        else if(!integrated::window)f::choice=draft.model;
                    }
                    if(integrated::window)integrated::paint();
                }else message=tr(L"Unable to save",L"儲存失敗");
            }
        }
    }
    InvalidateRect(window,nullptr,FALSE);
}
}
