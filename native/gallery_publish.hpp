#pragma once
// Public repository transport. Never read OAuth secrets, invoke a shell, or put
// creator text on a command line. JSON and archive bytes use binary handles.
namespace galleryPublish {
using packs::require;
namespace m=moderation;
constexpr size_t MB=1024*1024;
const S repo="csfishy/AIMonitor-Gallery", api="repos/"+repo+"/";
S b64(const S &data) {
    DWORD size=0;
    constexpr DWORD flags=CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF;
    auto p=reinterpret_cast<const BYTE*>(data.data());
    require(data.size()<=2*MB && CryptBinaryToStringA(p,DWORD(data.size()),flags,nullptr,&size),"publish-data");
    S out(size,'\0');
    require(CryptBinaryToStringA(p,DWORD(data.size()),flags,out.data(),&size),"publish-data");
    out.resize(size);
    return out;
}
fs::path cli() {
    wchar_t base[MAX_PATH]{};
    require(SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_PROGRAM_FILES,nullptr,SHGFP_TYPE_CURRENT,base)),"publish-tools");
    auto path=fs::path(base)/L"GitHub CLI"/L"gh.exe";
    require(fs::is_regular_file(path),"publish-tools");
    return path;
}
void scratch(Handle &h,const fs::path &root) {
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
    unsigned long long nonce{};
    require(BCryptGenRandom(nullptr,(PUCHAR)&nonce,sizeof nonce,BCRYPT_USE_SYSTEM_PREFERRED_RNG)==0,"publish-io");
    auto file=root/format(L".transfer-{:016x}",nonce);
    h.h=CreateFileW(file.c_str(),GENERIC_READ|GENERIC_WRITE,0,&sa,CREATE_NEW,
                    FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
    require(h.h!=INVALID_HANDLE_VALUE,"publish-io");
}
S execute(const fs::path &app,const fs::path &dir,W args,const S &body,DWORD timeout) {
    Handle input,output,err;
    scratch(input,dir); scratch(output,dir); scratch(err,dir);
    DWORD n=0;
    require(body.size()<=35*MB && WriteFile(input.h,body.data(),DWORD(body.size()),&n,nullptr) &&
            n==body.size() && SetFilePointerEx(input.h,{},nullptr,FILE_BEGIN),"publish-io");
    STARTUPINFOEXW si{};
    si.StartupInfo.cb=sizeof(si);
    si.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput=input.h; si.StartupInfo.hStdOutput=output.h; si.StartupInfo.hStdError=err.h;
    SIZE_T bytes=0;
    InitializeProcThreadAttributeList(nullptr,1,0,&bytes);
    vector<BYTE> memory(bytes);
    si.lpAttributeList=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(memory.data());
    require(InitializeProcThreadAttributeList(si.lpAttributeList,1,0,&bytes),"publish-io");
    struct Clear { LPPROC_THREAD_ATTRIBUTE_LIST list; ~Clear(){DeleteProcThreadAttributeList(list);} } clear{si.lpAttributeList};
    HANDLE handles[]{input.h,output.h,err.h};
    require(UpdateProcThreadAttribute(si.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
            handles,sizeof handles,nullptr,nullptr),"publish-io");
    Handle job(CreateJobObjectW(nullptr,nullptr));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    require(job.h && SetInformationJobObject(job.h,JobObjectExtendedLimitInformation,&limits,sizeof limits),"publish-io");
    W cmd=L"\""+app.wstring()+L"\" "+args;
    PROCESS_INFORMATION pi{};
    require(CreateProcessW(app.c_str(),cmd.data(),nullptr,nullptr,TRUE,
            CREATE_NO_WINDOW|CREATE_SUSPENDED|EXTENDED_STARTUPINFO_PRESENT,nullptr,dir.c_str(),
            &si.StartupInfo,&pi),"publish-tools");
    Handle proc(pi.hProcess), mainThread(pi.hThread);
    if(!AssignProcessToJobObject(job.h,proc.h)){
        TerminateProcess(proc.h,1);
        throw runtime_error("publish-io");
    }
    require(ResumeThread(mainThread.h)!=DWORD(-1),"publish-tools");
    require(WaitForSingleObject(proc.h,timeout)==WAIT_OBJECT_0,"publish-time");
    auto read=[](HANDLE file,size_t maxSize){
        LARGE_INTEGER length{};
        require(GetFileSizeEx(file,&length) && length.QuadPart>=0 && size_t(length.QuadPart)<=maxSize &&
                SetFilePointerEx(file,{},nullptr,FILE_BEGIN),"publish-io");
        S data(size_t(length.QuadPart),'\0');
        DWORD got{};
        require(ReadFile(file,data.data(),DWORD(data.size()),&got,nullptr)&&got==data.size(),"publish-io");
        return data;
    };
    DWORD code=1;
    if(!GetExitCodeProcess(proc.h,&code)||code){
        // Never display or persist the raw CLI diagnostic.
        auto why=read(err.h,MB);
        if(why.find("HTTP 401")!=S::npos || why.find("gh auth login")!=S::npos) throw runtime_error("publish-auth");
        if(why.find("HTTP 403")!=S::npos) throw runtime_error("publish-access");
        throw runtime_error("publish-github");
    }
    return read(output.h,35*MB);
}
using Exchange=function<S(const S&,const S&,const S&,bool)>;
struct Publisher {
    Exchange send;
    J json(const S &url,const J &body=nullptr,const S &method="POST") const {
        auto result=J::parse(send(body.is_null()?"GET":method,url,body.is_null()?S{}:body.dump(),false));
        require(!result.contains("errors"),"publish-github");
        return result;
    }
    S head() const {return json(api+"git/ref/heads/main").at("object").at("sha").get<S>();}
    J snapshot(const S &ref,const S &preview) const {
        const S query=R"(query($path:String!,$owners:String!,$image:String!){
          repository(owner:"csfishy",name:"AIMonitor-Gallery"){
            object(expression:$path){... on Blob{text isTruncated}}
            owners:object(expression:$owners){... on Blob{text isTruncated}}
            preview:object(expression:$image){oid}
          }})";
        return json("graphql",J{{"query",query},{"variables",J{{"path",ref+":community/catalog-v1.json"},
            {"owners",ref+":community-owners-v1.json"},{"image",ref+":"+preview}}}}).at("data").at("repository");
    }
    static S blob(const J &node){
        auto raw=str(node,"text");
        require(!raw.empty() && raw.size()<=MB && !flag(node,"isTruncated",true),"publish-data");
        return raw;
    }
    static J registry(const J &remote,const S &live) {
        // A legacy repository without an ownership ledger needs the manual migration tool.
        auto reg=J::parse(blob(remote.at("owners")));
        require(val(reg,"schemaVersion")==1 && reg.at("owners").is_object() &&
                str(reg,"catalogSha256")==m::store::hashOf(live),"publish-owners");
        auto catalog=m::store::parseCatalog(live);
        for(auto &row:catalog.at("companions")){
            auto &entry=reg.at("owners").at(str(row,"id"));
            require(str(entry,"version")==str(row,"version") && str(entry,"author")==str(row,"author"),"publish-owners");
        }
        return reg;
    }
    static void owner(J &reg,const J &row){
        auto &owners=reg.at("owners");
        auto id=str(row,"id");
        if(owners.contains(id)){
            auto &prior=owners.at(id);
            require(str(prior,"author")==str(row,"author") &&
                packs::version(str(prior,"version"))<packs::version(str(row,"version")),"publish-owners");
        }
        owners[id]=J{{"version",row.at("version")},{"author",row.at("author")}};
    }
    // A draft cannot be found reliably by the public tag endpoint.
    J findRelease(const S &tag) const {
        J found;
        for(int page=1;page<=100;++page){
            auto list=json(api+"releases?per_page=100&page="+to_string(page));
            require(list.is_array(),"publish-data");
            for(auto &release:list) if(str(release,"tag_name")==tag){
                require(found.is_null(),"publish-asset");
                found=release;
            }
            if(list.size()<100)return found;
        }
        throw runtime_error("publish-asset");
    }
    struct Draft { S url; LL asset=0; J expected; };
    static void identity(const J &r,const J &expected){
        for(auto key:{"name","tag_name","body","draft","prerelease"})
            require(r.at(key)==expected.at(key),"publish-asset");
        require(val(r,"id")>0 && r.at("assets").is_array(),"publish-asset");
    }
    Draft prepare(const J &row,const S &bytes,const S &ref,bool done) const {
        auto tag=str(row,"release"),file=str(row,"file"),id=str(row,"id");
        auto slug=id.substr(S("community.").size());
        require(submission::pack::validSlug(slug,str(row,"version")) && file==slug+".aimon-pet" &&
            tag=="community-"+slug+"-v"+str(row,"version") && m::store::hashOf(bytes)==str(row,"sha256"),"publish-data");
        J spec={{"tag_name",tag},{"name",id+" - "+tag},{"body","Reviewed companion for AIMonitor. SHA-256: "+str(row,"sha256")},
                {"draft",true},{"prerelease",false},{"make_latest","false"},{"target_commitish",ref}};
        auto r=findRelease(tag);
        if(r.is_null()){
            require(!done,"publish-asset");
            r=json(api+"releases",spec);
        }else spec["draft"]=r.at("draft").get<bool>();
        identity(r,spec);
        S rid=to_string(val(r,"id")),url=api+"releases/"+rid;
        if(r.at("assets").empty() && flag(r,"draft") && !done)
            send("POST","https://uploads.github.com/"+url+"/assets?name="+file,bytes,true);
        auto verified=json(url);
        identity(verified,spec);
        auto &assets=verified.at("assets");
        require(val(verified,"id")==val(r,"id") && assets.size()==1,"publish-asset");
        auto &a=assets.at(0);
        auto aid=val(a,"id");
        require(aid>0 && str(a,"state")=="uploaded" && str(a,"name")==file && val(a,"size")==LL(bytes.size()) &&
                send("GET",api+"releases/assets/"+to_string(aid),{},true)==bytes,"publish-asset");
        return flag(verified,"draft") ? Draft{url,aid,spec}:Draft{};
    }
    void promote(const Draft &draft) const {
        auto r=json(draft.url);
        identity(r,draft.expected);
        auto &assets=r.at("assets");
        require(api+"releases/"+to_string(val(r,"id"))==draft.url && assets.size()==1 &&
                val(assets.at(0),"id")==draft.asset,"publish-asset");
        auto published=json(draft.url,J{{"draft",false},{"make_latest","false"}},"PATCH");
        require(!flag(published,"draft",true) && val(published,"id")==val(r,"id"),"publish-asset");
    }
    S run(const fs::path &dir,const S &ref,const S &history) const {
        auto root=dir.parent_path().parent_path();
        require(!fs::exists(root/L"practice-only"),"publish-data");
        m::store::plain(root);
        Handle lock(CreateFileW((root/L".publish.lock").c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
                        FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr));
        require(lock.h!=INVALID_HANDLE_VALUE,"publish-busy");
        m::validateRevision(dir);
        auto db=m::open(root);
        auto n=size_t(stoul(dir.filename().wstring()));
        require(db.head==history && m::currentDecision(db,n) && head()==ref,"cloud-conflict");
        auto &d=db.history.at(n-1);
        auto id=str(d,"id"), action=str(d,"action");
        auto preview="community/"+id.substr(S("community.").size())+"/preview.png";
        auto remote=snapshot(ref,preview);
        auto live=blob(remote.at("object"));
        auto reg=registry(remote,live);
        auto projected=m::project(db,n,live);
        bool done=str(projected,"state")=="done";
        require(done || str(projected,"state")=="apply","cloud-conflict");
        auto &catalog=projected.at("catalog");
        auto raw=m::store::encode(catalog);
        require(raw.size()<=MB,"publish-data");
        auto confirm=[&]{
            require(m::open(root).head==history && head()==ref,"cloud-conflict");
            m::validateRevision(dir);
        };
        J additions=J::array();
        auto add=[&](const S &path,const S &data){
            require(data.size()<=MB*2,"publish-data");
            additions.push_back(J{{"path",path},{"contents",b64(data)}});
        };
        add("community/catalog-v1.json",raw);
        Draft draft;
        if(action=="approve"){
            auto row=m::store::findRow(catalog,id);
            require(row && str(*row,"preview")==preview,"publish-data");
            if(!done)owner(reg,*row);
            auto file=dir/L"release"/wide(str(*row,"release"))/wide(str(*row,"file"));
            auto image=m::store::load(dir/L"public"/wide(preview),2*MB);
            require(m::store::hashOf(image)==str(*row,"previewSha256"),"publish-data");
            if(done) {
                auto oid=str(remote.at("preview"),"oid");
                require(oid.size()==40 && oid.find_first_not_of("0123456789abcdef")==S::npos,"publish-data");
                auto content=str(json(api+"git/blobs/"+oid),"content");
                erase(content,'\n'); erase(content,'\r');
                require(content==b64(image),"publish-data");
            }
            add(preview,image);
            draft=prepare(*row,m::store::load(file,submission::handoff::MaxPack),ref,done);
        }else require(action=="withdraw" && !m::store::findRow(catalog,id),"publish-data");
        reg["catalogSha256"]=m::store::hashOf(raw);
        auto owners=reg.dump();
        require(owners.size()<=MB,"publish-owners");
        add("community-owners-v1.json",owners);
        S committed=ref;
        if(!done){
            confirm();
            J input={{"branch",J{{"repositoryNameWithOwner",repo},{"branchName","main"}}},
                     {"expectedHeadOid",ref},{"message",J{{"headline","Community catalog "+
                       to_string(val(d,"catalogVersion"))+" - "+action+" "+id}}},
                     {"fileChanges",J{{"additions",additions}}}};
            auto reply=json("graphql",J{{"query","mutation($input:CreateCommitOnBranchInput!){createCommitOnBranch(input:$input){commit{oid}}}"},
                                        {"variables",J{{"input",input}}}});
            committed=str(reply.at("data").at("createCommitOnBranch").at("commit"),"oid");
            require(committed.size()==40 && committed.find_first_not_of("0123456789abcdef")==S::npos,"publish-github");
        }
        if(!draft.url.empty()){
            require(head()==committed && m::open(root).head==history,"cloud-conflict");
            m::validateRevision(dir);
            promote(draft);
        }
        return raw;
    }
};

struct Tool {
    fs::path app=cli();
    void run(const fs::path &dir,const S &ref,const S &history) const {
        auto root=storage/L"CommunityReview";
        require(!testing && !demo && dir.parent_path()==root/m::store::index,"cloud-denied");
        auto deadline=ms()+240000;
        Publisher publisher{[&](const S &method,const S &endpoint,const S &payload,bool binary){
            require((endpoint.starts_with(api)||endpoint=="graphql"||endpoint.starts_with("https://uploads.github.com/"+api)) &&
                    endpoint.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_:/?=&")==S::npos,
                    "publish-data");
            W args=L"api --hostname github.com "+wide(endpoint)+L" --method "+wide(method);
            if(method!="GET") args+=L" --input -";
            if(binary) args+=method=="GET"?L" -H \"Accept: application/octet-stream\"":L" -H \"Content-Type: application/octet-stream\"";
            auto left=deadline-ms();
            require(left>0,"publish-time");
            return execute(app,root,args,payload,DWORD(left));
        }};
        publisher.run(dir,ref,history);
    }
};
} // namespace galleryPublish
