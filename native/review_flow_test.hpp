{
    namespace f=integrated::flow;
    namespace uiFlow=integrated;
    {
        const S id="11111111-2222-4333-8444-555555555555";
        auto path=fs::current_path()/L"review-scan-fixture.jsonl";
        S log=J{{"type","session_meta"},{"payload",{{"id",id}}}}.dump()+"\n";
        vector<uiFlow::navigator::Ref> refs;
        for(int i=1;i<=257;i++){
            auto n=to_string(i);
            refs.push_back({0,id,"cx:"+n});
            for(auto kind:{"task_started","user_message","task_complete"})
                log+=J{{"type","event_msg"},{"payload",{{"type",kind},{"turn_id",n},{"message","Question "+n},{"last_agent_message","Answer "+n}}}}.dump()+"\n";
        }
        check(saveFile(path,log),"Create review fixture");
        f::Run local;
        f::Scan scan(local,refs);
        ++uiFlow::ticket; // Simulate a page read after starting a local review.
        auto before=ms();
        scan.read(path,id,false);scan.read(path,id,false);
        scan.pack(0);
        report<<"257 review turns, "<<scan.reads<<" read, "<<ms()-before<<" ms"<<endl;
        check(scan.reads==1 && local.progress==257 && local.packed==257 && local.batches.size()==22 &&
            local.batches.back().text.find(L"Answer 257")!=W::npos,"257 turns in one pass, ordered and batched");
        local.stop=true;
        bool stopped=false;
        try{scan.check();}catch(int){stopped=true;}
        check(stopped,"Page changes keep scans alive, an explicit stop still cancels them");
        vector<uiFlow::navigator::Ref> tail{refs.back()};
        f::Run inc;f::Scan delta(inc,tail);delta.read(path,id,false);delta.pack(256);
        check(inc.batches.size()==1 && inc.batches.front().first==257 &&
            inc.batches.front().text.find(L"Answer 256")==W::npos,"Incremental scan only packs requested turns");
        S cl=R"({"type":"user","sessionId":"xyz","uuid":"u","message":{"role":"user","content":"Please explain"}})" "\n"
             R"({"type":"assistant","sessionId":"xyz","uuid":"a","message":{"role":"assistant","id":"m","stop_reason":"end_turn","content":[{"type":"text","text":"First"}]}})" "\n"
             R"({"type":"assistant","sessionId":"xyz","uuid":"b","message":{"role":"assistant","id":"m","stop_reason":"end_turn","content":[{"type":"text","text":"Second"}]}})" "\n";
        check(saveFile(path,cl),"Claude review fixture");
        vector<uiFlow::navigator::Ref> cRefs{{1,"xyz","cl:xyz:u"}};
        f::Run cj;f::Scan claude(cj,cRefs);claude.read(path,"xyz",true);
        check(cj.progress==1 && claude.text[0].find(L"First")!=W::npos && claude.text[0].find(L"Second")!=W::npos,
            "Review waits for Claude split final lines");
        fs::remove(path);
    }

    check(f::advice(20,1,-1,0).empty() && !f::advice(257,1,-1,0).empty() &&
          !f::advice(3,10,-1,0).empty() && f::advice(3,1,90,100).find(L"/compact")!=W::npos,
          "Advice distinguishes long history, many batches and high pressure");
    auto &b=f::book;
    uiFlow::pages.clear();uiFlow::indexNow=0;
    for(int n=14;n>0;--n)uiFlow::pages.push_back({to_string(n),"test",L"確認工作階段與測試結果",L""});
    f::reset();
    check(f::signal().color==0xb7c5d0,"Unknown health without telemetry");
    b.capacity=100;b.usage=0;
    check(f::signal().color==0x65ddc3,"Zero pressure is known");
    b.usage=100;
    check(f::signal().color==0xff8499,"High estimated pressure");
    b.usage=71;
    {
        using B=ContextInfo::Basis;
        auto keepPages=uiFlow::pages;
        const int wasLang=pref.lang;
        auto put=[&](LL used,LL cap,B basis,LL limit=1000000,int turns=37){
            uiFlow::pages.clear();
            for(int n=turns;n>0;--n)uiFlow::pages.push_back({to_string(n),"test",L"確認工作階段與測試結果",L""});
            f::reset();
            ContextInfo c;
            c.claude=true;c.model=L"claude-opus-5-6";c.session="test";c.at=100;
            c.used=used;c.capacity=cap;c.basis=basis;c.limit=limit;c.samples=5;
            f::keep(c);
            return f::signal();
        };
        auto noUse=put(-1,400000,B::Default),noCap=put(183141,0,B::None,0);
        check(noUse.color==0xb7c5d0 && noCap.color==0xb7c5d0 && noUse.why!=noCap.why && noCap.why.find(L"183,141")!=W::npos,
            "Missing usage and missing capacity are told apart, usage stays visible");
        const pair<LL,unsigned> levels[]={{0,0x65ddc3},{64,0x65ddc3},{65,0xffcf75},{84,0xffcf75},{85,0xff8499}};
        check(all_of(begin(levels),end(levels),[&](auto &v){return put(v.first,100,B::Full,100).color==v.second;}),"Claude lamp thresholds");
        auto ssm=put(183141,400000,B::Default);
        check(ssm.color==0x65ddc3 && ssm.why.find(L"45.8%")!=W::npos && ssm.why.find(L"≈")!=W::npos && ssm.basis.find(L"18.3%")!=W::npos,
            "A 400K window reads 45.8% and healthy, the model share is only a supplement");
        auto only=put(183141,1000000,B::Model);
        check(only.color==0xb7c5d0 && only.why.find(L"18.3%")!=W::npos && !uiFlow::healthUI::recommendation().empty(),
            "A low share of the model limit is not called healthy");
        check(put(900000,1000000,B::Model).color==0xff8499,"A high share of the model limit is high at any compact point");
        check(put(-1,0,B::None,0,50).color==0xffcf75 && put(10000,400000,B::Default,1000000,50).color==0xffcf75,"Fifty turns still ask for attention");
        put(300000,400000,B::Default);
        ContextInfo old=f::book.ctx;old.used=5;old.at=50;f::keep(old);
        ContextInfo foreign=f::book.ctx;foreign.session="other";foreign.used=5;foreign.at=500;f::keep(foreign);
        f::keep({});
        check(f::book.usage==300000,"Older, foreign and empty snapshots keep the conversation's lamp");
        uiFlow::indexNow=5;f::choice=1;
        check(f::signal().color==0xffcf75,"Turning pages or changing the review model keeps the lamp");
        f::choice=0;uiFlow::indexNow=0;
        ContextInfo gone=f::book.ctx;gone.used=-1;gone.compacted=true;gone.at=600;f::keep(gone);
        check(f::signal().color==0xb7c5d0 && f::advice().empty(),"Compaction clears the lamp and its advice");
        int oldWho=uiFlow::who,oldHover=uiFlow::hover;
        uiFlow::who=1;
        struct Shot{LL used,cap;B basis;LL limit;const wchar_t *file;};
        for(auto &v:{Shot{183141,368730,B::History,1000000,L"claude-context.png"},Shot{330000,368730,B::History,1000000,L"claude-context-high.png"},
                     Shot{183141,1000000,B::Model,1000000,L"claude-context-limit.png"},Shot{-1,0,B::None,0,L"claude-context-unknown.png"}}){
            put(v.used,v.cap,v.basis,v.limit);
            uiFlow::hover=f::health;uiFlow::width=uiFlow::defaultW;uiFlow::height=uiFlow::defaultH;
            uiFlow::draw(1);glassTest::example(uiFlow::surface,v.file);
        }
        {
            // The model name shares the footer with elapsed time and tokens.
            auto oldContext=uiFlow::context;auto oldSubtitle=uiFlow::subtitle;
            put(183141,400000,B::Default);
            uiFlow::context=f::book.ctx;uiFlow::subtitle=L"1h 24m 36s  ·  12,298,593 tokens";uiFlow::hover=0;
            for(bool narrow:{true,false}){
                uiFlow::width=narrow?uiFlow::minW:uiFlow::defaultW;uiFlow::height=narrow?uiFlow::minH:uiFlow::defaultH;
                uiFlow::draw(1);glassTest::example(uiFlow::surface,narrow?L"claude-footer-small.png":L"claude-footer.png");
            }
            uiFlow::context=oldContext;uiFlow::subtitle=oldSubtitle;
        }
        for(bool z:{true,false}){
            pref.lang=z?2:1;
            put(312000,368730,B::History);
            f::book.tip=true;uiFlow::hover=0;
            uiFlow::width=uiFlow::minW;uiFlow::height=uiFlow::minH;
            uiFlow::draw(1.25f);glassTest::example(uiFlow::surface,z?L"claude-panel-small-zh.png":L"claude-panel-small-en.png",z?-1:1);
            uiFlow::width=uiFlow::defaultW;uiFlow::height=uiFlow::defaultH;
            uiFlow::draw(2);glassTest::example(uiFlow::surface,z?L"claude-panel-200-zh.png":L"claude-panel-200-en.png",z?-1:1);
        }
        {
            bool pinned=pref.resultPinned;
            f::book.tip=false;uiFlow::hover=0;pref.lang=1;
            for(float scale:{1.f,1.25f,2.f}){
                uiFlow::width=scale==1.25f?uiFlow::minW:uiFlow::defaultW;
                uiFlow::height=scale==1.25f?uiFlow::minH:uiFlow::defaultH;
                uiFlow::who=scale==1.f?0:1;
                pref.resultPinned=true;
                uiFlow::draw(scale);
                glassTest::example(uiFlow::surface,scale==1.f?L"header-codex.png":scale==2.f?L"header-claude.png":L"header-narrow.png");
                check(uiFlow::hit(uiFlow::pinX()+19,29)==uiFlow::pinButton,"Pin keeps its hit area at each scale");
            }
            pref.resultPinned=pinned;
        }
        uiFlow::who=oldWho;uiFlow::hover=oldHover;
        pref.lang=wasLang;
        uiFlow::pages=keepPages;f::reset();
        b.capacity=100;b.usage=71;
    }
    J sample=J::parse(R"json({"chapters":[{"first":1,"last":5,"title":"工作導覽設計","summary":"確認鍵盤操作與原始提問的定位方式。"},{"first":6,"last":12,"title":"改善長對話效能","summary":"測試大型紀錄的延遲載入及閱讀位置還原。"}],"decisions":[],"handoff":[{"source":12,"kind":"next","text":"檢查縮放後的閱讀位置，並測試新增輪次。"}]})json");
    sample["_usage"]={{"input_tokens",12000},{"output_tokens",2000}};
    f::commit(sample,1,12);
    check(f::spent()==L"USD 0.00220","Review cost uses response usage");
    J saved={{"keys",b.keys},{"mode",true},{"parts",b.parts}};
    f::reset();f::recover(saved);
    check(b.ai && f::missing()==2 && b.covered==12,"Review restores mode and pending suffix");
    uiFlow::indexNow=3;
    check(f::chapter().find(L"改善")!=W::npos,"Reader shows chapter for selected turn");
    uiFlow::navigator::show(true);
    uiFlow::draw(1);glassTest::example(uiFlow::surface,L"review-book.png");
    uiFlow::width=uiFlow::minW;uiFlow::height=uiFlow::minH;
    f::choice=1;
    uiFlow::draw(1.25f);glassTest::example(uiFlow::surface,L"review-small.png",1);
    f::choice=0;
    auto footerY=uiFlow::height-32;
    check(uiFlow::hit(52,footerY)==uiFlow::navigator::organize && uiFlow::hit(155,footerY)==f::changeModel &&
        uiFlow::hit(252,footerY)==f::decisions && uiFlow::hit(325,footerY)==f::transfer &&
        uiFlow::hit(400,footerY)==uiFlow::navigator::toggle && uiFlow::hit(uiFlow::width-90,65)!=f::changeModel,
        "Narrow review footer separates model and actions, no header switch");
    b.run=make_shared<f::Run>();b.run->stage=f::Stage::Read;b.run->progress=16;b.run->total=257;
    uiFlow::draw(2);glassTest::example(uiFlow::surface,L"review-scan.png",2);
    namespace navReview=uiFlow::navigator;
    check(navReview::top+navReview::railHeight()<=uiFlow::height-117 &&
        uiFlow::hit(115,navReview::top+9)==navReview::rowBase &&
        uiFlow::hit(uiFlow::width-33,navReview::top+9)==navReview::track &&
        uiFlow::hit(uiFlow::width-81,uiFlow::height-43)==navReview::organize &&
        !f::keypress(VK_DOWN) && !f::keypress(VK_RETURN),
        "Scanning leaves list rows, rail, keyboard and cancel accessible without overlap");
    b.run->sent=true;b.run->online=true;b.run->stage=f::Stage::Analyze;b.run->progress=3;b.run->total=22;
    uiFlow::draw(1);glassTest::example(uiFlow::surface,L"review-sent.png");
    uiFlow::width=uiFlow::defaultW;uiFlow::height=uiFlow::defaultH;
    auto reviewing=b.run;
    reviewing->handoff=true;
    navReview::visit(2);
    ++uiFlow::ticket;
    f::tick();
    check(uiFlow::indexNow==11 && !navReview::state.open && f::currentRun(reviewing) &&
          b.readerNotice.find(L"3/22")!=W::npos,"API review continues while a historical reply is open");
    uiFlow::workAI::Batch sourceBatch{3,{navReview::ref(uiFlow::pages[11])},L""};
    check(f::sameSources(sourceBatch),"A page change keeps the original batch references");
    sourceBatch.refs.front().session="different";
    check(!f::sameSources(sourceBatch),"A changed session cannot receive another review's result");
    uiFlow::draw(1);glassTest::example(uiFlow::surface,L"review-heading.png");
    auto oldOffset=uiFlow::offset;
    f::resultPage();
    check(!f::currentRun(reviewing) && !b.tip && !f::sheet.tab && !b.readerNotice.empty() &&
          uiFlow::indexNow==11 && uiFlow::offset==oldOffset,"Background handoff completion preserves the reader");
    auto manual=b.run=make_shared<f::Run>();
    manual->batches.push_back({3,{navReview::ref(uiFlow::pages[11])},L"TURN 3"});
    manual->done=true;
    f::tick();
    check(!manual->online && !manual->sent && !manual->token && manual->stage==f::Stage::Confirm &&
          !f::sheet.tab && !b.tip,"Hidden manual review waits for preview and explicit submission");
    f::cancel();
    check(manual->stop && !f::scanning(),"Cancel detaches a pending review");
    navReview::goBack();
    check(uiFlow::indexNow==3,"Returning to the original reply survives a background review");
    {
        auto wasWho=uiFlow::who;
        uiFlow::live=true;uiFlow::waiting=true;uiFlow::who=1;
        uiFlow::width=uiFlow::minW;uiFlow::height=uiFlow::minH;
        f::HealthBadge badge(f::signal().name);
        b.notice.clear();f::start();
        check(badge.x+badge.w<uiFlow::pageX() && !b.run && b.notice.empty() &&
            uiFlow::hit(uiFlow::counterX()+8,29)==navReview::toggle,
            "Live narrow reader keeps paging controls clear and cannot start a new review");
        uiFlow::draw(1.25f);glassTest::example(uiFlow::surface,L"live-history-header.png");
        uiFlow::who=wasWho;uiFlow::live=uiFlow::waiting=false;
        uiFlow::width=uiFlow::defaultW;uiFlow::height=uiFlow::defaultH;
    }
    #include "health_actions_test.hpp"
    f::reset();uiFlow::pages.back().id="changed";f::recover(saved);
    check(b.changed && !b.covered,"Edited history invalidates dependent batches");
    f::reset();uiFlow::indexNow=0;uiFlow::navigator::state={};
}
