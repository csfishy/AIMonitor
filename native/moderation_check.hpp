#pragma once
#include "moderation_store_test.hpp"
#include "moderation_inbox_test.hpp"

#include "moderation_publish.hpp"

J revisionReport(fs::path dir,const fs::path &against={}) {
    using namespace moderation;
    dir=fs::absolute(dir).lexically_normal();
    if (dir.filename().empty()) dir=dir.parent_path();
    packs::require(!fs::exists(dir.parent_path().parent_path()/L"practice-only"),"Practice revision");
    // Read the small record first, verify the complete snapshot and bind the
    // report to the exact record we just checked.
    auto record=dir/L"private"/L"decision.json";
    auto original=store::load(record,8192);
    validateRevision(dir);
    packs::require(store::load(record,8192)==original,"Review decision changed");
    auto d=J::parse(original);
    auto db=moderation::open(dir.parent_path().parent_path());
    auto n=size_t(stoul(dir.filename().wstring()));
    require(n && db.history.at(n-1)==d,store::invalid);
    J result={{"valid",true},{"publishable",currentDecision(db,n)},{"historyHead",db.head},
              {"action",d.at("action")},{"id",d.at("id")},{"catalogVersion",d.at("catalogVersion")},
              {"sha256",d.at("catalogSha256")},{"baseSha256",d.at("baseSha256")}};
    if (!against.empty()) {
        auto projection=project(db,n,store::load(against));
        if (projection.contains("catalog")) {
            projection["catalogText"]=store::encode(projection.at("catalog"));
            projection["catalogSha256"]=store::hashOf(str(projection,"catalogText"));
            projection.erase("catalog");
        }
        result["projection"]=move(projection);
    }
    return result;
}
int validateRevisionCli(const fs::path &dir,const fs::path &against={}) {
    J result;
    int code=0;
    try {
        result=revisionReport(dir,against);
    } catch (const exception &) {
        result={{"valid",false},{"error","Invalid or unpublished review revision"}};
        code=1;
    }
    auto text=result.dump(-1,' ',true)+"\n";
    DWORD n{};
    auto out=GetStdHandle(STD_OUTPUT_HANDLE);
    if (out && out!=INVALID_HANDLE_VALUE) WriteFile(out,text.data(),DWORD(text.size()),&n,nullptr);
    return code;
}
int testModeration() {
    using namespace manager;
    namespace rv=manager::review;
    ofstream log("moderation-check.log");
    auto check=[&](bool ok,const S &label) {
        log<<label<<(ok?" OK":" FAIL")<<endl;
        require(ok,label);
    };
    require(testing,"Isolated mode required");
    auto dir=fs::temp_directory_path()/format(L"AIMonitor-ReviewChecks-{}-{}",GetCurrentProcessId(),ms());
    require(fs::create_directory(dir),"Test folder unavailable");
    struct Cleanup {
        fs::path dir;
        ~Cleanup() { rv::stop(); error_code ec; fs::remove_all(dir,ec); }
    } cleanup{dir};
    try {
        restore({});
        init();
        navigate(Section::Modules);
        auto raw=rv::fixture(0);
        auto candidate=moderation::read(raw);
        moderation::testStore(check,dir,candidate);
        auto root=dir/L"example",box=dir/L"drop";
        moderation::initialize(root,{});
        auto db=moderation::open(root);
        require(fs::create_directory(box),"Cannot create test inbox");
        moderation::testInbox(check,box,db,raw);
        moderation::approve(db,candidate);
        auto report=revisionReport(moderation::revision(db));
        check(report.at("valid")==true && report.at("action")=="approve" &&
              report.at("id")=="community.momo" && report.at("catalogVersion")==1 &&
              report.at("sha256")==db.history.back().at("catalogSha256") &&
              report.at("baseSha256")==db.history.back().at("baseSha256"),"Offline approval report matches publishing tool");
        auto &listing=db.catalog.at("companions").front();
        auto released=gallery::parseCatalog(db.catalog.dump(),true);
        auto item=released.front();
        auto source=moderation::revision(db);
        auto content=bytes(source/L"release"/wide(item.release)/wide(item.file),submission::MaxEnvelopeBytes);
        auto picture=bytes(source/L"public"/wide(item.preview),2*MiB);
        gallery::verifyPreview(item,picture);
        auto pack=collect({},&content);
        auto art=decode(pack,-1);
        gallery::verifyPack(item,*art);
        check(listing.at("approved")==true && content==candidate.archive && picture==candidate.preview &&
              item.community && !item.builtin,"Published projection opens with the real gallery reader");
        moderation::withdraw(db,item.id,"Availability");
        auto retired=revisionReport(source);
        check(revisionReport(moderation::revision(db)).at("action")=="withdraw" &&
              retired.at("valid")==true && retired.at("publishable")==false,
              "Withdrawn approval remains auditable but cannot publish");
        check(moderation::project(db,2,"null").at("state")=="cancelled" &&
              moderation::project(db,2,readFile(source/L"private"/L"catalog.json")).at("state")=="apply",
              "Cancel unpublished approval or delist a public one");
        auto another=moderation::read(rv::fixture(1));
        moderation::approve(db,another);
        auto filtered=moderation::project(db,3,"null");
        check(filtered.at("catalog").at("companions").size()==1 &&
              filtered.at("catalog").at("companions").front().at("id")==another.doc.at("listing").at("id") &&
              moderation::project(db,3,filtered.at("catalog").dump()).at("state")=="done",
              "Later approval skips cancelled editions and retries without republishing");
        auto otherDesk = dir/L"ordered";
        moderation::initialize(otherDesk,{});
        auto pending=moderation::open(otherDesk);
        moderation::approve(pending,candidate);
        moderation::approve(pending,another);
        auto fails=[](auto op){try { op(); } catch (const exception &) {return true;} return false;};
        check(fails([&]{moderation::project(pending,2,"null");}) &&
              moderation::project(pending,1,pending.catalog.dump()).at("state")=="done",
              "Do not skip active approvals and allow draft completion after another publication");
        {
            Handle publishing(CreateFileW((otherDesk/L".publish.lock").c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
                FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr));
            check(publishing.h!=INVALID_HANDLE_VALUE && fails([&]{moderation::withdraw(pending,item.id,"Retire");}) &&
                  pending.history.size()==2,"Exclusive publication prevents concurrent decision writes");
        }
        moderation::withdraw(pending,item.id,"Retire");
        auto projected=moderation::project(pending,2,"null");
        check(projected.at("catalog").at("companions")==filtered.at("catalog").at("companions") &&
              fails([&]{moderation::project(pending,1,"null");}),
              "Projection filters a cancelled row from another pending approval's original snapshot");
        auto altered=projected.at("catalog");
        altered["companions"][0]["name"]="Unreviewed";
        check(fails([&]{moderation::project(pending,2,altered.dump());}),"Unreviewed remote row cannot be adopted");
        auto capture=[&](const W &name) {
            for (int lang : {1,2}) {
                pref.lang=lang;
                pref.light=lang==1;
                ui::theme();
                for (auto [w,h]:{pair{720,500},pair{1500,1050},pair{1016,742}}) {
                    render(w,h,w==1500?1.5f:1.f);
                    for (auto &b:buttons) {
                        auto r=b.area;
                        require(r.left>=0 && r.top>=0 && r.right*zoom<=w+1 && r.bottom*zoom<=h+1 &&
                               target((r.left+r.right)/2,(r.top+r.bottom)/2)==b.code,"Review control bounds");
                    }
                }
                glassTest::example(screen,(name+(lang==1?L"-en.png":L"-zh.png")).c_str());
            }
        };
        rv::state=make_unique<rv::Session>();
        capture(L"review-setup");
        rv::stop();
        rv::start(true);
        auto &s=*rv::state;
        auto home=s.disposable;
        check(s.rows.size()==2 && s.sample && s.db.history.size()==1,"Practice inbox and isolated catalog");
        bool refused=false;
        try {revisionReport(moderation::revision(s.db));} catch (...) { refused=true; }
        check(refused,"Practice revisions stay offline");
        change(rv::Approve);
        check(!s.confirm && s.tab==rv::Pending,"Approve requires both independent checks");
        auto language = zh();
        change(rv::Language);
        check(zh()!=language && s.sample && !s.credits && !s.content,"Review UI switches languages in place");
        change(rv::Details);
        capture(L"review-details");
        change(rv::Back);
        change(rv::NextPose);
        change(rv::PlayPose);
        check(s.sample->pose==1 && s.sample->playing,"Reviewer can check the pack's own actions");
        change(rv::PlayPose);
        change(rv::EyeToggle);
        check(s.sample->closed,"Review playback can keep eyes shut");
        capture(L"review-closed");
        change(rv::EyeToggle);
        change(rv::CreditCheck);
        change(rv::ContentCheck);
        change(rv::Approve);
        check(s.credits && !s.content && !s.confirm,"Unreviewed media blocks content sign-off and approval");
        auto reviewMedia=[&](bool screenshots) {
            auto &m=s.sample->media;
            change(rv::Inspect);
            change(rv::Reviewed);
            check(s.inspecting && !m.items.front().checked,"Unrendered media cannot be marked as reviewed");
            change(rv::NextAsset);
            change(rv::Back);
            change(rv::Inspect);
            check(m.cursor==0,"Skipping an asset does not count as review");
            bool foundClosed=false, paired=false, audioFailure=false;
            for (size_t n=0;n<m.items.size();++n) {
                auto &item=m.items.at(n);
                require(s.inspecting && m.cursor==n,"Review must visit every sheet, frame and clip");
                if (screenshots && item.key=="sprites/closed.png") capture(L"review-sheets");
                else if (screenshots && item.kind==rv::Frames && !paired) capture(L"review-frames");
                else if (screenshots && item.kind==rv::Sounds) capture(L"review-audio");
                else render(920,640,1.f);
                if (item.key=="sprites/closed.png") {
                    foundClosed=true;
                    change(rv::ActualPixels);
                    render(920,640,1.f);
                    change(rv::NextTile);
                    render(920,640,1.f);
                    check(m.actual && m.tileCount>1 && m.tile==1 && !item.checked,
                          "Full-resolution inspection pans across a large sheet without checking it");
                    change(rv::ActualPixels);
                    render(920,640,1.f);
                }
                if (item.kind==rv::Frames) {
                    auto &f=s.sample->art->actions.at(item.key).frames.at(item.frame);
                    paired|=f.closedImage && f.closedImage!=f.image;
                }
                if (item.kind!=rv::Sounds) {
                    change(rv::Reviewed);
                } else {
                    change(rv::Reviewed);
                    require(!item.checked && m.cursor==n,"Audio cannot use the image check command");
                    // Native tests are silent. Check the failure path first,
                    // then simulate the return from a successful sound driver.
                    change(rv::ListenCue);
                    audioFailure=m.failed && m.cursor==n && !item.checked && !m.complete();
                    if (m.finish(true)) change(rv::Back);
                }
            }
            check(foundClosed && paired && m.complete() && !s.inspecting,
                  "Complete inspection includes original sheets and closed-eye frames");
            check(audioFailure,"Failed playback keeps the same sound pending");
        };
        reviewMedia(true);
        change(rv::ContentCheck);
        capture(L"review");
        float x=840,y=681;
        change(target(x,y));
        capture(L"review-confirm");
        check(s.confirm==rv::Approve && target(x,y)==rv::Back,"Second click at the same position cancels");
        change(target(x,y));
        check(!s.confirm && s.rows.size()==2,"Cancelled decision changes nothing");
        auto from=s.rows[0].path;
        auto unchanged=bytes(from,submission::MaxEnvelopeBytes);
        change(rv::Approve);
        require(saveFile(from,rv::fixture(1)),"Change test submission");
        change(rv::Confirm);
        check(s.error && !s.sample && s.db.history.size()==1,"A different ZIP cannot inherit review checks");
        require(saveFile(from,unchanged),"Restore test fixture");
        change(rv::RefreshInbox);
        check(s.sample && !s.sample->media.complete() && !s.content,"Rescan resets the media checklist");
        reviewMedia(false);
        change(rv::ContentCheck);
        change(rv::CreditCheck);
        change(rv::Approve);
        change(rv::Confirm);
        check(s.tab==rv::Log && s.count()==2 && s.rows.size()==1,"Approval generates one decision");
        capture(L"review-history");
        change(rv::InboxTab);
        change(rv::Reject);
        change(rv::Confirm);
        check(s.confirm==rv::Reject && s.rows.size()==1,"Rejection requires a reason");
        change(rv::Reason);
        change(rv::Confirm);
        check(s.rows.empty() && val(s.db.catalog,"catalogVersion")==2,"Rejection is private");
        change(rv::ListedTab);
        capture(L"review-catalog");
        change(rv::Withdraw);
        capture(L"review-withdraw");
        change(rv::FourthReason);
        change(rv::Confirm);
        check(s.db.catalog.at("companions").size()==1 && s.db.history.size()==4 &&
              val(s.db.catalog,"catalogVersion")==3,"Withdrawal advances only the public revision");
        change(rv::RefreshInbox);
        check(s.rows.empty() && fs::exists(from) && library.entries.size()==2,
              "Refresh leaves decisions, input files and local installations intact");
        rv::stop();
        check(!fs::exists(home),"Practice folder removed");
        log<<"PASS"<<endl;
        return 0;
    } catch (const exception &e) {
        log<<"FAIL "<<e.what()<<endl;
        return 1;
    }
}
