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
    reader::live=true;
    navUI::show(true);
    check(!navUI::state.open,"Navigator leaves live tasks alone");
    reader::live=false;reader::indexNow=0;
    reader::width=reader::defaultW;reader::height=reader::defaultH;
    navUI::state={};
}
