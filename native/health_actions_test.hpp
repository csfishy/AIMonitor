{
    namespace health=integrated::healthUI;
    {
        auto original=uiFlow::who;auto oldWidth=uiFlow::width;
        for(int provider:{0,1})for(float w:{uiFlow::minW,uiFlow::defaultW}){
            uiFlow::who=provider;uiFlow::width=w;
            f::HealthBadge badge(f::signal().name);
            check(uiFlow::hit(31,27)==0 && uiFlow::hit(badge.x+10,27)==f::health &&
                uiFlow::hit(badge.x+badge.w-6,27)==f::health && badge.x+badge.w<uiFlow::pageX() &&
                uiFlow::hit(uiFlow::counterX()+10,29)==uiFlow::navigator::toggle &&
                uiFlow::hit(uiFlow::nextX()+10,29)==9,"Provider drag, health lamp and text, page controls stay separate");
        }
        uiFlow::who=original;uiFlow::width=oldWidth;
    }
    namespace cfg=integrated::assist;
    cfg::Options opts;
    check(!opts.automatic && cfg::fits(.049,opts) && !cfg::fits(.051,opts),"Per-review cap and explicit opt-in");
    opts.used=4.99;
    check(!cfg::fits(.02,opts),"Monthly cap includes earlier calls");
    check(!health::ambiguous() && health::suggestion(true).empty(),"Pending turns suppress stale advice");
    b.usage=91;b.capacity=100;
    check(!health::ambiguous() && health::recommendation().find(L"/compact")!=W::npos,"High pressure handled locally");
    b.usage=70;
    check(health::ambiguous(),"Watch state needs review");
    b.usage=-1;b.capacity=0;
    health::review();
    check(health::open() && health::ready() && uiFlow::hit(74,health::firstY+5)==health::compactAction,
          "Health opens compact command");
    health::keyDown(VK_DOWN);
    check(b.focusAction==1 && uiFlow::hit(75,health::firstY+health::stride()+10)==health::handoffAction,
          "Health selects handoff");
    uiFlow::draw(1);glassTest::example(uiFlow::surface,L"health-actions.png");
    uiFlow::width=uiFlow::minW;uiFlow::height=uiFlow::minH;
    uiFlow::draw(1.25f);glassTest::example(uiFlow::surface,L"health-small.png",1);
    uiFlow::draw(2);glassTest::example(uiFlow::surface,L"health-large.png",2);
    health::keyDown(VK_ESCAPE);
    check(!health::open() && uiFlow::indexNow==3,"Health escape preserves current turn");
    auto latest=b.parts.back();latest["chapters"]=J::array({J{{"first",13},{"last",14},{"title","Review"},{"summary","Current"}}});
    f::commit(latest,13,14);
    health::review();
    check(!b.run && health::open() && !health::suggestion(true).empty() && !health::ambiguous(),"Cached review shows next step without API");
    health::keyDown(VK_ESCAPE);
    uiFlow::live=true;
    health::toggle();health::keyDown(VK_DOWN);
    check(!health::ready() && b.focusAction==2,"Health skips unavailable handoff while live");
    health::keyDown(VK_ESCAPE);
    uiFlow::live=false;
    uiFlow::width=uiFlow::defaultW;uiFlow::height=uiFlow::defaultH;
}
