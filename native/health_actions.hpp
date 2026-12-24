// Integrated reader sheet. The source app owns context compaction; a copy
// action never injects keystrokes into the user's editor or terminal.
namespace healthUI {
constexpr int compactAction=74,handoffAction=75,continueAction=76,back=77;
constexpr int deep=78,settings=79,copyNext=88,chapters=89;
constexpr float firstY=190;
bool ambiguous(){
    if(!navigator::available() || !flow::missing() || !flow::advice().empty())return false;
    if(flow::signal().color==0xffcf75 || flow::missing()>=20 || flow::book.changed)return true;
    int retries=0;
    for(int i=0;i<min(6,flow::missing());++i){
        auto s=lower(pages[i].prompt.substr(0,400));
        for(auto term:{L"仍然",L"還是",L"再改",L"不對",L"失敗",L"still ",L"again",L"failed"})
            if(s.find(term)!=W::npos){++retries;break;}
    }
    return retries>=2;
}
W suggestion(bool next){
    if(!flow::book.covered || flow::missing() || live)return {};
    auto &items=flow::book.parts.back().at("handoff");
    for(auto kind:next?vector<S>{"next","open"}:vector<S>{"open","done","goal"})
        for(auto &v:items)if(str(v,"kind")==kind)return wide(str(v,"text"));
    return {};
}
W recommendation(){
    if(live)return tr(L"Wait for the current task to finish.",L"等待目前任務完成，再檢查進度。");
    W text=suggestion(true);
    if(!text.empty())return text;
    if(!(text=flow::advice()).empty())return text;
    if(ambiguous())return tr(L"Check for changes in goal or repeated work.",L"建議核對工作目標及近期是否反覆修改。");
    if(flow::latest().claude && flow::signal().color==0xb7c5d0){
        auto &c=flow::latest();
        if(c.compacted)return tr(L"Just compacted. Continue, usage updates with the next reply.",L"剛完成壓縮，可繼續工作，下次回覆後更新用量。");
        if(c.capacity>0)return tr(L"Continue · the auto-compact point is unknown.",L"可繼續工作。自動壓縮點未知，無法判斷是否接近壓縮。");
    }
    if(flow::signal().color==0xb7c5d0)return tr(L"Continue · check context in the source app.",L"可繼續工作，請在原工具確認 Context 用量。");
    return tr(L"Continue working in this conversation.",L"建議在目前對話繼續工作。");
}
float stride(){return min(83.f,(height-firstY-(flow::book.feedback.empty()?55:86))/3);}
bool open(){return flow::book.tip;}
bool browse(){return navigator::available() && !flow::book.run;}
bool ready(){return !live && browse();}
bool canResume(){return external && pref.navigate;}
int hit(float x,float y){
    if(x<26 || x>width-26)return 0;
    if(y>=height-49 && y<=height-12 && x>=width-145)return back;
    if(y>=height-49 && y<=height-12)return x<width/2?deep:chapters;
    if(y>=99 && y<135 && x>width-150)return settings;
    if(y>=137 && y<firstY && !suggestion(true).empty())return copyNext;
    if(y<firstY || y>=firstY+stride()*3)return 0;
    return compactAction+int((y-firstY)/stride());
}
void toggle(){
    auto &b=flow::book;
    if(b.run || navigator::state.sliding || selecting || dragging || pressed || closing)return;
    b.tip=!b.tip;b.focusAction=0;b.feedback.clear();hover=0;
    if(b.tip){
        if(search::state.edit)ShowWindow(search::state.edit,SW_HIDE);
        if(window)SetFocus(window);
    }else if(!navigator::state.open){
        search::fitEditor();
        if(search::state.edit)SetFocus(search::state.edit);
    }
    paint();
}
void launch(bool automatic,bool handoff=false){
    if(!ready())return;
    if(!assist::prefs.configured){assist::settings();return;}
    if(open())toggle();
    if(open())return;
    if(!navigator::state.open)navigator::show(true);
    flow::start();
    if(auto j=flow::book.run){j->automatic=automatic;j->handoff=handoff;}
}
void review(){
    assist::init();
    if(!open())toggle();
    if(!open() || !ready() || !ambiguous())return;
    if(!assist::prefs.configured){assist::settings();return;}
    if(assist::prefs.automatic && !flow::book.retry)launch(true);
}
void draw(Color color){
    auto &b=flow::book;
    auto s=flow::signal();
    bool cached=b.covered && !flow::missing() && !live;
    rect(22,99,width-44,86,14,well,.55f);
    W status=suggestion(false);
    if(status.empty())status=s.name;
    W source=cached?flow::modelName()+L" · "+flow::spent():tr(L"Local",L"本機");
    if(!cached && b.covered)source+=L" · "+to_wstring(flow::missing())+tr(L" new",L" 輪待分析");
    label(source+L"   ·   "+status,31,100,width-187,31,s.color,14,true);
    label(tr(L"AI settings  ›",L"AI 設定  ›"),width-149,100,116,31,hover==settings || (!hover && b.focusAction==6)?ink:color,13,true,2);
    bool copy=!suggestion(true).empty();
    label(recommendation(),31,132,width-(copy?136:62),51,ink,16,true,0,true);
    if(copy)label(tr(L"Copy",L"複製"),width-104,136,70,40,hover==copyNext || (!hover && b.focusAction==5)?ink:color,13,true,2);
    W names[]={tr(L"Compact context",L"整理 Context"),tr(L"Generate handoff",L"產生交接摘要"),tr(L"Continue working",L"繼續目前工作")};
    W detail[]={
        tr(L"Paste /compact in a supported CLI to run it.",L"複製 /compact，貼到支援的 CLI 後執行。"),
        !ready()?tr(L"Available after the task finishes.",L"任務完成後即可整理。"):
        flow::missing()?assist::prefs.configured?tr(L"Preview before sending to OpenAI.",L"先預覽再送出，會使用個人 API 額度。"):tr(L"Set up your OpenAI key first.",L"請先在設定中輸入金鑰。"):
            tr(L"Use the saved review. No API call.",L"使用已儲存的整理，不耗用 API 額度。"),
        canResume()?tr(L"Return to the original conversation.",L"回到原始對話，保留目前的工作脈絡。"):
            tr(L"Return to this reader.",L"返回目前的閱讀位置。")};
    W action[]={tr(L"Copy",L"複製指令"),!ready()?L"—":flow::missing()?!assist::prefs.configured?tr(L"Set up",L"前往設定"):tr(L"Preview",L"預覽"):tr(L"Open",L"開啟"),
        canResume()?tr(L"Open chat",L"原始對話"):tr(L"Resume",L"返回閱讀")};
    for(int i=0;i<3;i++){
        float y=firstY+i*stride(),h=stride()-4;
        bool on=i!=1 || ready();
        if(on && (hover==compactAction+i || (!hover && b.focusAction==i)))
            rect(26,y,width-52,h,12,color,.17f);
        float mid=y+h/2;
        label(names[i],40,h<42?mid-12:mid-23,width-174,23,on?ink:muted,15,true);
        if(h>=42)label(detail[i],40,mid,width-165,22,0xe3edf6,12);
        label(action[i]+(on?L"  ›":L""),width-134,y,94,h,on?color:muted,13,true,2);
    }
    line(29,height-55,width-29,height-55,ink,1,.15f);
    if(!b.feedback.empty())label(b.feedback,30,height-87,width-60,30,0xffcf75,13,true,1);
    float w=width/2-28;
    rect(27,height-49,w,36,12,color,hover==deep || (!hover && b.focusAction==3)?.24f:.13f);
    W deepName=!assist::prefs.configured?tr(L"Set up deep review",L"設定深入 AI 分析"):cached?tr(L"Reanalyze · API",L"重新深入分析 · API"):tr(L"Deep review · API",L"深入 AI 分析");
    if(b.retry && flow::missing())deepName=tr(L"Retry from #",L"從第 ")+to_wstring(b.covered+1)+tr(L" · API",L" 輪重試 · API");
    label(deepName,27,height-49,w,36,ready()?color:muted,13,true,1);
    label(tr(L"Navigator",L"工作導覽"),width/2,height-49,width/2-145,36,hover==chapters || (!hover && b.focusAction==4)?color:browse()?ink:muted,12,true,1);
    label(tr(L"Back  Esc",L"返回  Esc"),width-145,height-49,110,37,hover==back?color:ink,13,true,2);
}
void activate(int id){
    if(id==chapters && browse()){toggle();if(flow::book.covered)flow::book.ai=true;navigator::show(true);return;}
    if(id==settings){assist::settings();return;}
    if(id==deep){launch(false);return;}
    if(id==copyNext){
        flow::book.feedback=copyText(recommendation())?tr(L"Copied next step",L"已複製下一步"):tr(L"Copy failed",L"複製失敗");
        paint();return;
    }
    if(id==back){toggle();return;}
    if(id==compactAction){
        flow::book.feedback=copyText(L"/compact")?tr(L"Copied /compact · run it in the CLI",L"已複製 /compact，請在 CLI 執行"):tr(L"Clipboard unavailable",L"無法複製，請稍後再試");
        paint();
    }else if(id==handoffAction && ready()){
        if(flow::missing()){launch(false,true);return;}
        toggle();
        if(!flow::missing()){flow::detail(workAI::handoffTab);return;}

    }else if(id==continueAction){
        toggle();
        if(navigator::state.open)navigator::show(false);
        if(canResume() && window)resumeSource();
    }
}
void keyDown(WPARAM k){
    auto &i=flow::book.focusAction;
    if(k==VK_ESCAPE){toggle();return;}
    if(k==VK_RETURN){activate(i==3?deep:i==4?chapters:i==5?copyNext:i==6?settings:compactAction+i);return;}
    if(k==VK_UP || k==VK_DOWN || k==VK_TAB){
        int step=k==VK_UP || (k==VK_TAB && GetKeyState(VK_SHIFT)<0)?-1:1;
        do{i=(i+step+7)%7;}while(((i==1 || i==3) && !ready()) || (i==4 && !browse()) || (i==5 && suggestion(true).empty()));
        hover=0;paint();
    }
}
} // namespace healthUI
