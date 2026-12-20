#pragma once
#include "submission_pack_test.hpp"
#include "submission_queue_test.hpp"

// Reviewer mode is read-only. The JSON report goes only to stdout so a
// malformed submission cannot inject a filename or overwrite a local report.
int validateSubmission(const fs::path &path) {
    J report;
    int code = 0;
    try {
        auto raw = packs::bytes(path, submission::MaxEnvelopeBytes);
        auto doc = submission::inspect(raw);
        report = {{"valid",true},{"submission",move(doc)},{"sha256",updates::hash(raw).substr(7)}};
    } catch (const exception &) {
        code = 1;
        report = {{"valid",false},{"error","Invalid or inaccessible pending submission"}};
    }
    auto text = report.dump(2) + "\n";
    DWORD n{};
    auto out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out && out != INVALID_HANDLE_VALUE)
        WriteFile(out,text.data(),DWORD(text.size()),&n,nullptr);
    return code;
}

int testSubmissions() {
    using namespace manager;
    ofstream log("submission-check.log");
    auto expect = [&](bool ok, const S &msg) {
        log << msg << (ok ? " OK" : " FAIL") << endl;
        require(ok,msg);
    };
    require(testing, "Isolated mode required");
    auto dir = fs::temp_directory_path() / format(L"AIMonitor-Submission-{}-{}",GetCurrentProcessId(),ms());
    require(fs::create_directory(dir),"Test folder unavailable");
    struct Cleanup {
        fs::path path;
        ~Cleanup() { error_code ec; fs::remove_all(path,ec); }
    } cleanup{dir};
    try {
        restore({});
        init();
        navigate(Section::Modules);
        render(1016,742,1);
        expect(target(803,32)==SubmitFile && !submit::localSelection(),"Built-in companions cannot be submitted");
        submit::example();
        auto &d = *submit::draft;
        auto source = fingerprint(d.files);
        auto capture = [&](const W &name) {
            for (int language : {1,2}) {
                pref.lang = language;
                pref.light = language==1;
                ui::theme();
                // Rebuild the localized file headings after changing the capture language.
                if (!d.fileLines.empty()) submit::showFiles(d);
                for (auto [w,h] : {pair{720,500},pair{1500,1050},pair{1016,742}}) {
                    render(w,h,w==1500 ? 1.5f : 1.f);
                    for (auto &b : buttons) {
                        auto r = b.area;
                        require(r.left>=0 && r.top>=0 && r.bottom*zoom<=h+1 && r.right*zoom<=w+1 &&
                                target((r.left+r.right)/2,(r.top+r.bottom)/2)==b.code, "Submission control bounds");
                    }
                }
                glassTest::example(screen,(name+(language==1?L"-en.png":L"-zh.png")).c_str());
            }
        };
        capture(L"submission");
        auto authorField = submit::Layout(1016,742).field(Author);
        expect(target(440,authorField.top+19)==Author && target(876,682)==VerifySubmission,"Submission fields at multiple scales");
        submission::testPack(expect,d.files,d.png);
        auto author = exchange(d.fields.author,{});
        change(VerifySubmission);
        expect(!d.error.empty() && d.step==submit::Edit && !d.checked,"Missing author stays in editor");
        d.fields.author=author;
        change(VerifySubmission);
        if (!d.checked)
            log << utf(d.error) << endl;
        expect(d.checked && d.step==submit::Review && !d.rights,"Validate before asking for rights");
        capture(L"submission-review");
        expect(target(887,103)==submit::ShowFiles,"Review opens the inventory from the sanitized copy");
        change(submit::ShowFiles);
        capture(L"submission-files");
        auto visible = [&](const S &name) {
            return any_of(d.fileLines.begin(), d.fileLines.end(), [&](const submit::FileLine &row) {
                return !row.heading && row.value == wide(name);
            });
        };
        expect(visible("community/catalog-v1.json") && visible("community-owners-v1.json") && visible(d.checked->item.preview) &&
                   visible(d.checked->item.file) && visible("manifest.json") && visible("sprites/closed.png") &&
                   visible("sounds/bell.wav") && !visible("submission.json"),
               "Public file list includes release, thumbnail and closed sprites, excludes the private envelope");
        change(Consent);
        change(SaveSubmission);
        expect(!d.rights && !d.fileLines.empty() && d.step==submit::Review,
               "Cannot consent or save from the file list");
        d.filePage=3;
        change(submit::NextFiles);
        expect(d.fileTop==3,"Public file list pages forward");
        submit::wheel(-1);
        expect(d.fileTop==0,"Mouse wheel returns to the top of the public file list");
        change(SubmitBack);
        expect(d.fileLines.empty() && d.checked && !d.rights && d.step==submit::Review,
               "Back from public files keeps the original review open");
        render(1016,742,1);
        change(SaveSubmission);
        expect(!target(876,682) && d.step==submit::Review && d.saved.empty(),"Repeated click cannot send");
        submission::testQueue(expect,*d.checked,dir);
        change(Consent);
        change(SubmitBack);
        expect(d.step==submit::Edit && !d.rights && !d.checked && d.fields.author==author,"Editing revokes consent");
        d.example = false;
        auto original = gallery::known;
        gallery::known["community.momo"] = gallery::parseCatalog(gallery::communityDemo::catalog(),true).front();
        change(VerifySubmission);
        expect(!d.checked && !d.error.empty(),"Known published version cannot be submitted again");
        gallery::known=move(original);
        change(VerifySubmission);
        change(Consent);
        submit::save({});
        expect(d.step==submit::Review && d.saved.empty(),"Folder cancellation keeps review open");
        submit::save(dir);
        expect(d.step==submit::Saved && d.saved.parent_path()==dir && fs::is_regular_file(d.saved),
               "Private review ZIP written to chosen folder");
        auto received = submission::inspect(bytes(d.saved,submission::MaxEnvelopeBytes));
        expect(received.at("status")=="pending" && received.at("listing")==d.checked->listing &&
               received.at("listing").at("approved")==false,"Independent receiver validates the saved ZIP");
        expect(fingerprint(d.files)==source && library.entries.size()==2,"No source edits or silent installation");
        change(SubmitBack);
        expect(!submit::active() && current==Section::Modules,"Return to companion center");
        // Exercise the actual My packs entry point with an old, metadata-poor local edition.
        auto local = collect({}, &gallery::communityDemo::exhibits().front().archive);
        auto manifest = submission::pack::manifest(local);
        manifest["id"] = "local.original";
        for (auto field : {"author","license","minAppVersion","description"})
            manifest.erase(field);
        local["manifest.json"] = manifest.dump();
        local["LICENSE"] = "Example terms";
        auto art = decode(local,-1);
        library.add(local,art);
        reveal(art->id);
        render(1016,742,1);
        expect(target(803,32)==SubmitLocal,"Local edition offers direct submission");
        change(SubmitLocal);
        expect(submit::active() && !submit::draft->example && submit::draft->fields.slug=="original" &&
               submit::draft->fields.author.empty() && submit::draft->fields.license.empty(),
               "Local submission uses real source and requests missing credits");
        auto &f = submit::draft->fields;
        f.author = "Example creator";
        f.license = "Example terms";
        f.en = "A sample for private review.";
        change(VerifySubmission);
        expect(submit::draft->step==submit::Review,"Validate a legacy local pack with supplied fields");
        change(Consent);
        submit::save(dir);
        auto report = submission::inspect(bytes(submit::draft->saved,submission::MaxEnvelopeBytes));
        auto &row = report.at("listing");
        expect(row.at("id")=="community.original" && row.at("approved")==false &&
               row.at("author")==f.author && row.at("license")==f.license &&
               library.files(library.entries.at(art->id).effective())==local,
               "Submission ID and credits belong only to the private copy");
        auto &edition = library.entries.at(art->id).versions.front();
        edition.galleryDigest = S(64,'a');
        change(SubmitBack);
        expect(!submit::localSelection(),"Receipt-backed download cannot be submitted directly");
        log << "PASS" << endl;
        return 0;
    } catch (const exception &e) {
        log << "FAIL " << e.what() << endl;
        return 1;
    }
}
