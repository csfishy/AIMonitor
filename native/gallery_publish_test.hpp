#pragma once
namespace galleryPublish {
void testPublisher(const fs::path &dir,const m::Candidate &candidate,const function<void(bool,const S&)> &check){
    require(testing,"Tests only");
    auto seed=m::store::emptyCatalog();
    seed["catalogVersion"]=1;
    S raw=seed.dump(),ref(40,'a'),archive,thumb;
    J reg={{"schemaVersion",1},{"owners",J::object()},{"catalogSha256",m::store::hashOf(raw)}},release;
    int commits=0,uploads=0,patches=0;
    auto listing=candidate.doc.at("listing");
    auto id=str(listing,"id");
    auto decoded=[](const S &data){
        S val(data.size(),'\0');
        DWORD n=DWORD(val.size());
        require(CryptStringToBinaryA(data.data(),DWORD(data.size()),CRYPT_STRING_BASE64,(BYTE*)val.data(),&n,nullptr,nullptr),"decode");
        val.resize(n); return val;
    };
    m::initialize(dir,raw);
    auto db=m::open(dir);
    m::approve(db,candidate);
    auto rev=m::revision(db);
    auto report=execute(exe,dir,L"--validate-revision \""+rev.wstring()+L"\" --against \""+
                        (rev/L"private"/L"base.json").wstring()+L"\"",{},20000);
    check(flag(J::parse(report),"valid") && decoded(b64("繁體中文"))=="繁體中文","Hidden child and UTF-8 transport");
    bool interrupt=true;
    Publisher service{[&](const S &method,const S &url,const S &body,bool binary)->S{
        if(url==api+"git/ref/heads/main")return J{{"object",J{{"sha",ref}}}}.dump();
        if(url=="graphql"){
            auto req=J::parse(body);
            if(str(req,"query").starts_with("query")){
                auto blob=[](S text){return J{{"text",text},{"isTruncated",false}};};
                J repoData={{"object",blob(raw)},{"owners",blob(reg.dump())},{"preview",J{{"oid",S(40,'e')}}}};
                return J{{"data",J{{"repository",repoData}}}}.dump();
            }
            auto input=req.at("variables").at("input");
            require(input.at("expectedHeadOid")==ref,"Unpinned mutation");
            auto files=input.at("fileChanges").at("additions");
            require(files.size()==(commits?2:3),"Extra files");
            for(auto &f:files){
                auto path=str(f,"path"),contents=str(f,"contents");
                if(path=="community/catalog-v1.json")raw=decoded(contents);
                else if(path=="community-owners-v1.json")reg=J::parse(decoded(contents));
                else if(path==str(listing,"preview"))thumb=contents;
                else throw runtime_error("Unexpected public file");
            }
            require(reg.at("catalogSha256")==m::store::hashOf(raw),"Registry drift");
            ref=S(40,char('b'+commits++));
            return J{{"data",J{{"createCommitOnBranch",J{{"commit",J{{"oid",ref}}}}}}}}.dump();
        }
        if(url==api+"git/blobs/"+S(40,'e'))return J{{"content",thumb}}.dump();
        if(url.starts_with(api+"releases?"))return release.is_null()?"[]":J::array({release}).dump();
        if(url==api+"releases"){
            release=J::parse(body); release["assets"]=J::array();release["id"]=17;
            return release.dump();
        }
        if(url=="https://uploads.github.com/"+api+"releases/17/assets?name="+str(listing,"file") && binary){
            ++uploads; archive=body;
            release["assets"].push_back(J{{"id",18},{"name",listing.at("file")},{"size",body.size()},{"state","uploaded"}});
            return "{}";
        }
        if(url==api+"releases/assets/18" && binary)return archive;
        if(url==api+"releases/17"){
            if(method=="PATCH"){
                if(interrupt)throw runtime_error("interrupted");
                release["draft"]=false;++patches;
            }
            return release.dump();
        }
        throw runtime_error("Unknown mock endpoint");
    }};
    auto fails=[&](const S &reason){
        try{service.run(rev,ref,db.head);}catch(const exception &e){return reason==e.what();}
        return false;
    };
    auto old=reg;
    reg["catalogSha256"]=S(64,'0');
    check(fails("publish-owners")&&!uploads&&!commits,"Registry conflict blocks writes");
    reg=old;
    check(fails("interrupted")&&commits==1&&uploads==1&&flag(release,"draft"),"Interruption leaves verified draft");
    interrupt=false;
    auto published=service.run(rev,ref,db.head);
    check(published==raw&&commits==1&&uploads==1&&patches==1&&!flag(release,"draft")&&
          decoded(thumb)==candidate.preview&&archive==candidate.archive,"Resume promotes exact draft once");
    auto knownBefore=gallery::known;
    gallery::Browser b;
    b.acceptPublished(dir,published);
    b.selectFeed(dir,true);
    b.visible=true;
    check(b.loadSaved()&&b.items.size()==1&&b.items.front().id==id,"Verified edition visible without manual refresh");
    b.catalog.provide(published);
    m::withdraw(db,id,"Test delisting");
    rev=m::revision(db);
    auto withdrawn=service.run(rev,ref,db.head);
    check(commits==2 && uploads==1 && reg.at("owners").contains(id) &&
        J::parse(withdrawn).at("companions").empty(),"Native delisting retains ownership");
    b.acceptPublished(dir,withdrawn);
    b.acceptPublished(dir,published);
    check(!b.catalog.active() && b.loadSaved() && b.items.empty() && b.unlisted() && b.wanted==id &&
          !gallery::known.contains(id) && b.latest.version==3,"Stale cache cannot revive a removed pack");
    b.leave(); gallery::known=move(knownBefore);
    check(service.run(rev,ref,db.head)==withdrawn && commits==2,"Repeated withdrawal makes no second commit");
}
} // namespace galleryPublish
