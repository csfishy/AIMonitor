#pragma once
#include "gallery_publish_test.hpp"
int testCloud(bool local) {
    using namespace manager;
    namespace pc=manager::portal;
    namespace rv=manager::review;
    ofstream log(local?"cloud-loopback-check.log":"cloud-check.log");
    auto check=[&](bool ok,const S &label) {
        log<<label<<(ok?" OK":" FAIL")<<endl;
        require(ok,label);
    };
    try {
        require(testing && !demo && (!local || cloud::client::localTest()),"Isolated test environment required");
        restore({}); init(); navigate(Section::Modules);
        auto capture=[&](const W &name) {
            for (int lang:{1,2}) {
                pref.lang=lang; pref.light=lang==1; ui::theme();
                for (auto [w,h]:{pair{720,500},pair{1500,1050},pair{1016,742}}) {
                    render(w,h,w==1500?1.5f:1.f);
                    for (auto &b:buttons) {
                        auto r=b.area;
                        require(r.left>=0 && r.top>=0 && r.right*zoom<=w+1 && r.bottom*zoom<=h+1 &&
                                target((r.left+r.right)/2,(r.top+r.bottom)/2)==b.code,"Cloud control bounds");
                    }
                }
                if (!local) glassTest::example(screen,(name+(lang==1?L"-en.png":L"-zh.png")).c_str());
            }
        };
        capture(L"cloud-entry");
        change(pc::Open);
        capture(L"cloud-login");
        check(pc::active() && !pc::signedIn(),"Optional sign-in stays offline on entry");
        change(pc::Back);
        if (!local) {
            pc::startDemo();
            capture(L"cloud-practice");
            change(pc::Submit);
            change(SubmitBack);
            check(pc::active() && !submit::active(),"Back from draft returns to the practice desk");
            change(pc::Submit);
            change(VerifySubmission);
            change(pc::Send);
            check(submit::active() && !pc::active() && submit::draft->checked,"Consent required before submission");
            change(Consent);
            capture(L"cloud-draft");
            change(pc::Send);
            capture(L"cloud-confirm");
            check(pc::active() && pc::desk.composing && pc::desk.samples.size()==1,"Final confirmation required");
            change(pc::ConfirmSend);
            check(!submit::active() && pc::desk.samples.size()==2 && pc::desk.page.items.size()==1,"Private practice receipt");
            capture(L"cloud-receipt");
        } else {
            cloud::localTestSession(S(64,'a'));
            check(!cloud::admin() && cloud::signedIn(),"Creator role from session");
            auto zip=rv::fixture(0);
            auto key=pc::transfer(zip);
            check(pc::transfer(zip)==key && pc::load(pc::Mine,{}).items.size()==1,"WinHTTP ZIP upload and replay");
            bool denied=false;
            try {cloud::api("GET","/v1/review?limit=20");}
            catch (const exception &e) {denied=S(e.what())=="cloud-denied";}
            check(denied,"Worker denies non-admin inbox");
            pc::transfer(rv::fixture(1));
            cloud::localTestSession(S(64,'b'));
            check(cloud::admin() && pc::load(pc::Mine,{}).items.empty(),"Admin creator list isolated");
            change(pc::Open);
        }
        change(pc::Queue);
        check(pc::desk.page.items.size()==2,"Two pending review ZIPs");
        capture(L"cloud-queue");
        change(pc::Row);
        check(rv::state && rv::state->sample && rv::state->remote,"Downloaded ZIP accepted by native verifier");
        capture(L"cloud-review");
        change(rv::Approve);
        check(!rv::state->confirm,"Unreviewed assets prevent approval");
        change(rv::Reject);
        change(rv::Confirm);
        check(rv::state && rv::state->reason<0,"Rejection requires reason");
        change(rv::Reason);
        capture(L"cloud-reject");
        change(rv::Confirm);
        check(!rv::state && pc::desk.page.items.size()==1,"Reject advances queue");
        change(pc::Row);
        check(rv::state && rv::state->sample,"Second ZIP decodes");
        for (auto &i:rv::state->sample->media.items) i.checked=true; // Full media interaction covered by --moderation-check.
        change(rv::CreditCheck); change(rv::ContentCheck); change(rv::Approve);
        capture(L"cloud-approve");
        change(rv::Confirm);
        check(!rv::state && pc::desk.page.items.empty(),"Approval is recorded privately");
        change(pc::Approved);
        check(pc::desk.page.items.size()==1 && !pc::downloadTicket(pc::desk.page.items.front()).empty(),
              "Approved artifact remains available for handoff");
        capture(L"cloud-approved");
        if(!local) {
            change(pc::PublishRow);
            check(bool(pc::publishing::current),"Release preview available");
            capture(L"cloud-publish");
            {
                auto dir=fs::temp_directory_path()/format(L"AIMonitor-Publish-{}-{}",GetCurrentProcessId(),ms());
                require(fs::create_directory(dir),"Test directory unavailable");
                struct Temp {fs::path d; ~Temp(){error_code ec;fs::remove_all(d,ec);}} cleanup{dir};
                auto &plan=*pc::publishing::current;
                auto pack=moderation::read(pc::downloadTicket(plan.t));
                galleryPublish::testPublisher(dir/L"桌面測試 gallery",pack,check);
                moderation::initialize(dir,{});
                auto db=moderation::open(dir);
                auto rev=pc::publishing::stage(db,plan,&pack);
                moderation::validateRevision(rev);
                auto again=moderation::open(dir);
                check(pc::publishing::stage(again,plan,&pack)==rev && again.history.size()==1,"Retry reuses exact approval");
                plan.removing=true;
                auto delist=pc::publishing::stage(again,plan,nullptr);
                moderation::validateRevision(delist);
                check(pc::publishing::stage(again,plan,nullptr)==delist && again.history.size()==2,"Retry reuses exact withdrawal");
                plan.removing=false;
            }
            change(pc::Back);
            check(!pc::publishing::current && pc::desk.page.items[0].phase=="ready","Cancel changes nothing");
            change(pc::PublishRow);
            change(pc::ReleaseNow);
            check(pc::desk.page.items[0].phase=="published","Publish approved practice pack");
            change(pc::PublishRow);
            capture(L"cloud-delist");
            change(pc::ReleaseNow);
            check(pc::desk.page.items[0].phase=="withdrawn","Delist approved practice pack");
        } else check(pc::desk.page.items[0].digest.size()==64,"Approval proof returned to reviewer");
        if (local) {
            cloud::localTestSession(S(64,'a'));
            change(pc::Mine);
            check(pc::desk.page.items.size()==2 && !pc::admin(),"Creator can retrieve results without reviewer privileges");
            change(pc::Logout);
            check(!cloud::signedIn() && pc::desk.page.items.empty(),"Logout clears private data");
        } else {
            change(pc::Mine);
            check(pc::desk.page.items.at(0).reason=="rights","Creator sees rejection reason");
            auto expired=pc::desk.samples.front();
            expired.key=S(32,'a');
            expired.hash=moderation::store::hashOf("invalid");
            expired.size=7;
            expired.status="pending";
            pc::desk.fixtures[expired.key]="invalid";
            pc::desk.samples.insert(pc::desk.samples.begin(),expired);
            change(pc::Queue);
            change(pc::Row);
            check(rv::state && !rv::state->sample && !rv::canApprove(),"Invalid archive cannot be approved");
            change(rv::Reject);
            capture(L"cloud-invalid");
            change(rv::SecondReason);
            change(rv::Confirm);
            check(!rv::state && pc::desk.page.items.empty(),"Invalid archive can be rejected safely");
            pc::reset();
            check(!pc::active() && pc::desk.samples.empty(),"No persistent practice data");
        }
        log<<"PASS"<<endl;
        return 0;
    } catch (const exception &e) {
        log<<"Failed: "<<e.what()<<" "<<utf(pc::desk.note)<<endl;
        return 1;
    }
}
