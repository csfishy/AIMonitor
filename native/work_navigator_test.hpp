{
    namespace reader=integrated;
    namespace navUI=integrated::navigator;
    reader::pages.clear();
    reader::live=reader::loading=false;
    reader::indexNow=10;
    for(int i=500;i>0;--i)
        reader::pages.push_back({to_string(i),"fixture",L"Review task "+to_wstring(i),L"",{},1700000000+i});
    reader::reply.body=W(3500,L'甲')+L"閱讀標記"+W(3000,L'乙');
    reader::prepare();
    reader::offset=reader::textY(UINT32(reader::document.text.find(L"閱讀標記")))+4;
    auto initialOffset=reader::offset;
    navUI::show(true);
    check(navUI::state.open && navUI::state.cursor==489 &&
        reader::hit(reader::pageX()+60,29)==navUI::toggle,"Navigator opens on current turn");
    navUI::keyDown(VK_HOME);
    check(navUI::state.first==0 && navUI::pageAt(0)==499,"Navigator chronological order");
    navUI::scrollTrack(navUI::top+navUI::railHeight());
    check(navUI::state.first==navUI::lastStart(),"Navigator scroll bounded");
    navUI::focus(11);
    check(reader::hit(100,navUI::top+(11-navUI::state.first)*navUI::pitch+10)>=navUI::rowBase,
          "Navigator visible row target");
    const W samples[]={L"比較兩次建置的測試結果",L"請找出捲動時卡頓的原因",L"調整工作導覽的版面與字級",L"加入返回原輪次的快捷操作",L"在較窄的視窗中測試長標題",L"保留使用者選取的搜尋結果",L"檢查雙擊能否召回精靈",L"整理這次更新的內容"};
    for(int i=0;i<8;i++) reader::pages[navUI::pageAt(i+11)].prompt=samples[i];
    reader::draw(1);
    glassTest::example(reader::surface,L"work-navigator.png");
    reader::width=reader::minW;reader::height=reader::minH;
    reader::draw(1.25f);
    glassTest::example(reader::surface,L"work-navigator-small.png",1);
    check(navUI::capacity()>=3 && navUI::state.cursor==11,"Navigator keeps selection on resize");
    reader::width=reader::defaultW;reader::height=reader::defaultH;
    reader::draw(2);
    glassTest::example(reader::surface,L"work-navigator-200.png",2);
    navUI::keyDown(VK_RETURN);
    check(reader::indexNow==488 && !navUI::state.open && navUI::canReturn(),"Navigator visits turn 12");
    reader::pages.insert(reader::pages.begin(),{"501","fixture",L"New task",L""});
    ++reader::indexNow;
    auto longBody=W(3500,L'甲')+L"閱讀標記"+W(3000,L'乙');
    reader::indexNow=11;
    reader::reply.body=longBody;
    reader::prepare();
    navUI::restore();
    check(initialOffset>0 && abs(reader::offset-initialOffset)<2,"Navigator restores exact reading line");
    navUI::show(true);
    navUI::visit(11);
    navUI::goBack();
    check(reader::indexNow==11 && !navUI::state.back,"Navigator restores by identity after insertion");
    auto previousKey=reader::key;
    auto previousWho=reader::who;
    for(int provider:{0,1}) {
        auto savedRows=move(rows[provider]);
        TaskRow older{};older.session="live-history";older.id="previous";older.end=500;
        older.prompt=L"Earlier decision";
        auto foreign=older;foreign.session="another";
        auto duplicate=older;duplicate.id="running";
        rows[provider]={duplicate,foreign,older};
        reader::key="live-history";
        Event event{provider,Work,provider?"cl:live-history:running":"cx:running",{},"live-history"};
        event.task=L"Review the decision";event.summary=L"Working";
        event.context.used=85;event.context.capacity=100;
        logs::Timeline timeline;timeline.add(123,L"First update");
        reader::loadTask(event,true,ms(),timeline);
        check(reader::livePage() && reader::pages.size()==2 && reader::pages[1].prompt==older.prompt &&
            reader::hit(reader::pageX()+10,29)==8 && reader::hit(reader::counterX()+5,29)==navUI::toggle,
            "Live history isolates session, de-duplicates the active page and exposes page controls");
        navUI::show(true);
        check(navUI::state.open && navUI::state.cursor==1 && !reader::healthUI::ready() && reader::healthUI::browse(),
            "Live history allows navigation without offering AI submission for incomplete turns");
        reader::width=reader::minW;reader::height=reader::minH;
        reader::draw(1.25f);
        if(provider)glassTest::example(reader::surface,L"live-navigator-small.png",1);
        reader::width=reader::defaultW;reader::height=reader::defaultH;
        navUI::visit(0);
        check(reader::live && !reader::streaming() && reader::indexNow==1 && navUI::canReturn() &&
            reader::actions::canExport() && reader::reply.prompt==older.prompt,"Live history shows the selected completed turn");
        auto oldBody=reader::reply.body,oldStats=reader::subtitle;
        auto job=reader::ticket.load();
        timeline.add(456,L"Later progress");
        event.phase=Wait;event.summary=L"Which release?";
        reader::updateTask(event,true,0,timeline);
        check(reader::waiting && reader::reply.body==oldBody && reader::ticket==job &&
            reader::subtitle==oldStats && reader::flow::signal().color==0xff8499,
            "Live history keeps selection, stats and latest pressure while awaiting input");
        reader::draw(2);
        if(!provider)glassTest::example(reader::surface,L"live-history.png",2);
        navUI::goBack();
        check(reader::livePage() && reader::waiting && reader::reply.body==event.summary &&
            reader::reply.trail.rows.size()==2 && reader::ticket!=job && !navUI::state.back,
            "Live history returns to the latest question and supersedes outstanding reads");
        reader::selectPage(1);
        event.phase=Work;event.summary=L"Continuing";
        reader::updateTask(event,true,0,timeline);
        check(!reader::waiting && reader::indexNow==1 && navUI::canReturn(),"Live history stays put after resuming");
        reader::selectPage(0);
        check(reader::streaming() && reader::reply.trail.rows.size()==2 && reader::reply.body==event.summary,
            "Live history restores the active timeline with the next arrow");
        reader::selectPage(1);
        event.phase=Done;event.duration=12000;event.tokens=999;
        reader::updateTask(event,false,0,timeline);
        check(!reader::live && reader::indexNow==1 && reader::reply.body==oldBody &&
            reader::subtitle==oldStats && reader::pages.front().tokens==999 && navUI::canReturn() &&
            reader::healthUI::ready(),"Live history stays on the older result after completion");
        rows[provider]=move(savedRows);
    }
    reader::key=previousKey;reader::who=previousWho;reader::source={};reader::turn.clear();reader::session.clear();
    reader::live=reader::waiting=false;reader::indexNow=0;
    reader::width=reader::defaultW;reader::height=reader::defaultH;
    navUI::state={};
}
