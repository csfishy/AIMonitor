namespace flow {
int limitRows(){return max(0,int(book.list.size())-navigator::capacity());}
void moveTo(int i){
    book.cursor=clamp(i,0,max(0,int(book.list.size())-1));
    book.start=clamp(book.start,max(0,book.cursor-navigator::capacity()+1),min(book.cursor,limitRows()));
}
void activate(int i){
    if(i<0 || i>=int(book.list.size()))return;
    auto item=book.list[i];
    if(item.first>0){
        book.expandedAt=book.expandedAt==item.first?0:item.first;
        refresh();moveTo(i);paint();
    }else if(item.last)visit(item.last-1);
}
// Keep the first two targets stationary when a model switch loads a saved review.
struct Footer {
    float reviewW=clamp((width-56)*.18f,76.f,128.f);
    float modelX=28+reviewW+6;
    float modelW=clamp((width-56)*.22f,105.f,132.f);
    float rest=modelX+modelW+6;
    float step=(width-28-rest+5)/3;
    float closeX=width-163;
    int hit(float x) const {
        if(x<28 || x>=width-28)return 0;
        if(x<modelX-3)return organize;
        if(x<rest-3)return changeModel;
        if(!book.covered)return x>=closeX?toggle:0;
        int ids[]={decisions,transfer,toggle};
        return ids[clamp(int((x-rest+2.5f)/step),0,2)];
    }
};
void draw(Color color){
    using navigator::top;
    auto j=book.run;
    auto button=[&](int id,float x,float y,float w,W name,bool selected=false){
        rect(x,y,w,34,11,color,hover==id?.26f:selected?.19f:.09f);
        label(name,x,y,w,34,color,13,true,1);
    };
    if(!book.ai || j || live){
        navigator::draw(color);
    }
    if(!j)book.readerNotice.clear();
    if(live){
        label(tr(L"AI review is available when this task ends.",L"這項任務完成後即可使用 AI 整理。"),
              30,height-49,width-201,34,muted,13);
        button(toggle,width-163,height-49,135,tr(L"Close   Esc",L"返回訊息   Esc"));
        return;
    }
    if(j){
        bool sent=j->sent.load();
        Stage stage=j->stage.load();
        if(stage==Stage::Connect && sent)stage=Stage::Analyze;
        int n=stage==Stage::Pack?j->packed.load():j->progress.load();
        int all=max(1,j->total);
        float fraction=clamp(float(n)/all,0.f,1.f);
        W caption;
        switch(stage){
        case Stage::Locate:caption=tr(L"Locating local transcripts",L"正在尋找本機對話紀錄");break;
        case Stage::Read:caption=tr(L"Matching prompts and replies",L"本機讀取 · 配對提問與回覆");break;
        case Stage::Pack:caption=tr(L"Preparing excerpts",L"整理節錄與分批");break;
        case Stage::Confirm:caption=tr(L"Waiting for approval",L"等待確認送出");break;
        case Stage::Connect:caption=tr(L"Connecting to OpenAI",L"正在連線至 OpenAI");break;
        case Stage::Analyze:caption=tr(L"OpenAI · batches completed",L"OpenAI 分析 · 已完成批次");break;
        case Stage::Verify:caption=tr(L"Checking sources",L"正在核對來源");break;
        }
        float y=height-117;
        rect(23,y,width-46,110,18,well,.995f);
        label(caption,37,y+6,width-231,25,ink,14,true);
        W amount=to_wstring(n)+L" / "+to_wstring(all)+L"   "+to_wstring(100LL*n/all)+L"%";
        label(amount,width-190,y+6,152,25,color,14,true,2);
        float span=width-76;
        rect(38,y+37,span,5,2,ink,.15f);
        if(n)rect(38,y+37,span*fraction,5,2,color,.94f);
        if(stage!=Stage::Confirm && n<all){
            float x=38+span*fraction;
            rect(x-2,y+34,5,11,2,color,.65f+.3f*sinf(ms()%1600*.003927f));
        }
        W billing=sent?tr(L"API sent · charges possible",L"API 已送出，可能已計費"):
            j->online?tr(L"Sending · billing pending",L"送出中，費用待確認"):
            tr(L"Local only · no API charges",L"僅本機處理 · 尚未使用 API 額度");
        label(billing,38,y+53,width-202,42,sent?0xffcf75:0xe3edf6,13,true,0,true);
        button(navigator::organize,width-152,height-60,115,tr(L"Cancel",L"取消"));
        return;
    }

    Footer bar;
    rect(24,height-57,width-48,50,15,well,.99f);
    button(organize,28,height-49,bar.reviewW,tr(L"AI review",L"AI 整理"));
    button(changeModel,bar.modelX,height-49,bar.modelW,modelName());
    if(!book.covered){
        if(book.changed || !book.notice.empty()){
            rect(width-240,101,214,39,10,well);
            label(book.notice.empty()?tr(L"Changed",L"紀錄異動"):book.notice,width-237,101,205,39,ink,12,true,2);
        }
        if(bar.closeX-bar.rest>=172)
            label(tr(L"↑ ↓ Select    Enter Open",L"↑ ↓ 選擇    Enter 開啟"),bar.rest,height-49,bar.closeX-bar.rest,34,muted,13,false,1);
        button(toggle,bar.closeX,height-49,135,tr(L"Close   Esc",L"返回訊息   Esc"));
        return;
    }
    if(book.ai){
        moveTo(book.cursor);
        label(tr(L"AI review",L"AI 工作整理"),30,99,150,44,ink,16,true);
        for(int k=0;k<navigator::capacity() && book.start+k<int(book.list.size());++k){
            int i=book.start+k;
            auto &row=book.list[i];
            float y=top+k*pitch;
            if(i==book.cursor || hover==rowBase+k)rect(27,y,width-73,45,10,color,i==book.cursor?.18f:.1f);
            if(row.first<0){
                auto &p=pages[pageAt(row.last-1)];
                auto text=p.standalone?tr(L"Background reply",L"背景回覆"):p.prompt.empty()?logs::promptPreview(p.deferred):p.prompt.substr(0,220);
                if(text==L"…" && window)SetTimer(window,7,180,nullptr);
                label(L"#"+to_wstring(row.last),40,y,60,44,row.last>book.covered?0xffcf75:color,13,true);
                label(text.empty()?L"—":text,102,y,width-162,44,ink,14);
            }else{
                W prefix=row.first>0?(book.expandedAt==row.first?L"⌄  ":L"›  "):L"✦  ";
                label(prefix+row.caption,37,y,width-182,22,row.first?ink:color,14,true);
                if(row.first>0)label(to_wstring(row.first)+L"–"+to_wstring(row.last),width-147,y,90,22,color,12,true,2);
                label(row.detail,56,y+21,width-117,22,0xe3edf6,12);
            }
        }
        if(limitRows()){
            float h=railHeight(),bar=max(20.f,h*navigator::capacity()/book.list.size());
            rect(width-35,top,4,h,2,ink,.09f);
            rect(width-35,top+(h-bar)*book.start/limitRows(),4,bar,2,color,.9f);
        }
    }
    rect(width-251,101,226,39,10,well,.98f);
    W progress=to_wstring(book.covered)+L"/"+to_wstring(total());
    if(missing())progress+=L"  +"+to_wstring(missing())+(book.changed?tr(L" changed",L" 異動"):tr(L" new",L" 新增"));
    label(book.notice.empty()?progress:book.notice,width-250,101,125,39,missing()?0xffcf75:ink,12,true,1);
    button(mode,width-122,103,95,book.ai?tr(L"Original",L"原始紀錄"):tr(L"AI view",L"AI 整理"));
    W names[]={tr(L"Decisions",L"重要決策"),tr(L"Handoff",L"工作交接"),tr(L"Back",L"返回訊息")};
    int ids[]={decisions,transfer,toggle};
    for(int i=0;i<3;i++)button(ids[i],bar.rest+i*bar.step,height-49,bar.step-5,names[i]);
}
int hit(float x,float y){
    if(y>=12 && y<=41 && HealthBadge(signal().name).contains(x,y))return health;
    if(!navigator::state.open)return 0;
    // The local list stays interactive above the progress panel.
    if(book.run)return y>=height-60 && y<=height-26 && x>=width-152 && x<=width-37?organize:0;
    if(live)return y>=height-49 && y<=height-15 && x>=width-163 && x<=width-28?toggle:0;
    if(y>=height-52 && y<=height-12)return Footer{}.hit(x);
    if(!book.covered)return 0;
    if(y>=103 && y<=137 && x>=width-122 && x<=width-27)return mode;
    if(book.ai && y>=navigator::top && y<navigator::top+railHeight()){
        if(x>=width-45 && x<width-20)return 68;
        if(x>=28 && x<width-45)return rowBase+int((y-navigator::top)/pitch);
    }
    return 0;
}
bool keypress(WPARAM k){
    if(k==VK_ESCAPE)return false;
    if(live || book.run || !book.ai)return false;
    if(k==VK_RETURN)activate(book.cursor);
    else if(k==VK_HOME)moveTo(0);
    else if(k==VK_END)moveTo(int(book.list.size()));
    else if(k==VK_DOWN || k==VK_UP || k==VK_PRIOR || k==VK_NEXT)
        moveTo(book.cursor+(k==VK_UP || k==VK_PRIOR?-1:1)*(k==VK_UP || k==VK_DOWN?1:navigator::capacity()));
    paint();return true;
}
} // namespace flow
