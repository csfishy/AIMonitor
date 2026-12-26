// Included in integrated::flow. Keep the original display order independently
// of file order, and only retain the excerpts needed for the preview.

struct Scan {
    Run &run;
    const vector<Ref> &refs;
    map<S,map<S,size_t>> wanted;
    vector<W> text;
    set<fs::path> visited;
    int reads=0;
    explicit Scan(Run &job,const vector<Ref> &rows):run(job),refs(rows),text(rows.size()){
        for(size_t i=0;i<refs.size();i++)wanted[refs[i].session][refs[i].id]=i;
    }
    void check()const{
        if(run.stop || !running)throw 0;
    }
    void read(const fs::path &path,const S &id,bool claude){
        check();
        if(!visited.insert(path.lexically_normal()).second)return;
        auto &targets=wanted.at(id);
        map<size_t,W> local;
        Reply p;p.session=id;
        function<void(const Reply&)> collect=[&](const Reply &r){
            auto it=targets.find(r.pageId());
            if(!r.match || it==targets.end() || r.body.empty() || !text[it->second].empty())return;
            if(!local.contains(it->second))++run.progress;
            bool secret=false;
            local[it->second]=L"USER\r\n"+excerpt(r.prompt,&secret)+L"ASSISTANT\r\n"+excerpt(r.body,&secret)+L"\r\n";
            if(secret)run.secrets=true;
        };
        ++reads;
        run.stage=Stage::Read;
        bool ok=logs::visitLines(path,[&](const S &line){
            check();
            if(line.empty())return;
            if(claude){
                if(!claudeRelevant(line,id))return;
            }else if(!reviewRecord(line))return;
            auto row=parse(line);
            S force;
            if(claude && str(row,"type")=="user"){
                S candidate="cl:"+id+":"+str(row,"uuid");
                if(targets.contains(candidate))force=move(candidate);
            }
            p.read(row,claude,force,&collect);
        });
        if(!ok){run.progress-=int(local.size());return;}
        collect(p);
        for(auto &[i,value]:local)text[i]=move(value);
    }
    void locate(const Event &e){
        bool claude=e.who!=0;
        map<S,vector<fs::path>> files;
        auto add=[&](const fs::path &path){
            check();
            if(claude){
                auto name=path.filename();
                if(name.extension()==L".zst")name=name.stem();
                S id=utf(name.stem().wstring());
                if(name.extension()==L".jsonl" && wanted.contains(id) &&
                   path.parent_path().parent_path()==claudeRoot/L"projects")files[id].push_back(path);
            }else for(auto &[id,ids]:wanted)if(codexFile(path,id))files[id].push_back(path);
        };
        if(claude)logs::walk(claudeRoot/L"projects",add);
        else{logs::walk(codexRoot/L"sessions",add);logs::walk(codexRoot/L"archived_sessions",add);}
        for(auto &[id,targets]:wanted){
            auto &paths=files[id];
            if(claude){
                map<fs::path,fs::file_time_type> dates;
                for(auto &path:paths){error_code ec;dates[path]=fs::last_write_time(path,ec);}
                sort(paths.begin(),paths.end(),[&](auto &a,auto &b){return dates.at(a)>dates.at(b);});
            }else sort(paths.begin(),paths.end(),[](auto &a,auto &b){return a.filename()>b.filename();});
            if(!e.transcript.empty() && (claude?e.conversation==id:codexFile(e.transcript,id)))
                paths.insert(paths.begin(),e.transcript);
            for(auto &path:paths){
                read(path,id,claude);
                if(all_of(targets.begin(),targets.end(),[&](auto &t){return !text[t.second].empty();}))break;
            }
        }
    }
    void pack(int from){
        if(run.progress!=int(refs.size()))throw 0;
        run.stage=Stage::Pack;
        size_t bytes=0;
        for(size_t i=0;i<refs.size();i++){
            check();
            int n=from+int(i)+1;
            W item=L"TURN "+to_wstring(n)+L"\r\n"+move(text[i]);
            size_t size=utf(item).size();
            auto &v=run.batches;
            if(v.empty() || v.back().refs.size()>=12 || bytes+size>21000){
                v.push_back({n,{},{}});bytes=0;
            }
            v.back().text+=item;bytes+=size;
            v.back().refs.push_back(refs[i]);
            ++run.packed;
        }
    }
};
