// Task result actions. This file is included inside namespace integrated.
namespace actions {
constexpr int exportButton=25, folderButton=26;
constexpr int linkFailed=-1, copyFailed=-2, saveFailed=-3, saved=-4, missing=-5;
float exportX(){return copyX()-88;}
float folderX(){return copyX()-44;}
bool selected(){return anchor!=caret;}
bool canExport(){return !livePage() && !loading && !reply.body.empty();}
W copyValue() {
    if(!selected()) return reply.body;
    return document.selection(min(anchor,caret),max(anchor,caret));
}
void feedback(int action) {
    copied=action;
    if(window) SetTimer(window,2,action<0?2300:1400,nullptr);
}
void copy(int id,const W &value) {feedback(copyText(value)?id:copyFailed);}

// Keep the most recent explicit export only while viewing this result.
W exported;
bool saving=false;
bool writeMarkdown(const fs::path &path,const W &body) {
    if(body.empty() || lower(path.extension().wstring())!=L".md") return false;
    auto bytes=utf(body);
    return !bytes.empty() && saveFile(path,bytes);
}
void saveMarkdown() {
    if(saving || !canExport() || !window) return;
    // A common dialog can run our message loop, including a late reply revision.
    auto job=ticket.load();
    auto body=reply.body;
    wchar_t file[4096]=L"AIMonitor-result.md";
    auto caption=tr(L"Export reply as Markdown",L"匯出回覆為 Markdown");
    OPENFILENAMEW dialog{sizeof(dialog)};
    dialog.hwndOwner=window;
    dialog.lpstrTitle=caption.c_str();
    dialog.lpstrFile=file;dialog.nMaxFile=DWORD(size(file));
    dialog.lpstrFilter=L"Markdown (*.md)\0*.md\0";
    dialog.lpstrDefExt=L"md";
    dialog.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_NOREADONLYRETURN;
    saving=true;
    BOOL chosen=GetSaveFileNameW(&dialog);
    saving=false;
    if(!window || ticket.load()!=job) return;
    if(!chosen) {if(CommDlgExtendedError()) feedback(saveFailed);return;}
    if(!writeMarkdown(file,body)) {feedback(saveFailed);return;}
    exported=file;
    feedback(saved);
}
bool hasFiles(){
    return !exported.empty() || !document.images.empty() ||
           any_of(document.links.begin(),document.links.end(),[](const Link &l){return !l.web;});
}
// Never probe the filesystem while painting. Resolve in reading order on
// explicit click, skipping broken links, URLs and unsupported locations.
W firstFile(){
    if(!exported.empty() && localFile(localPath(exported))) return localPath(exported);
    size_t image=0,link=0;
    while(link<document.links.size() || image<document.images.size()){
        W path;
        if(link==document.links.size() || (image<document.images.size() &&
            document.images[image].first<document.links[link].start)) {
            path=localPath(photos[document.images[image++].second].path);
        } else {
            auto &l=document.links[link++];
            if(l.web) continue;
            path=l.target;
        }
        if(localFile(path)) return path;
    }
    return {};
}
void reveal(){
    auto path=firstFile();
    if(path.empty()) feedback(missing);
    else if(!Link{0,0,path,false}.open()) feedback(linkFailed);
}
int hit(float x,float y){
    if(y<height-60 || y>height-26) return 0;
    if(x>=exportX() && x<exportX()+36 && canExport()) return exportButton;
    if(x>=folderX() && x<folderX()+36 && hasFiles()) return folderButton;
    return 0;
}
void buttons(Color accent){
    float y=height-60;
    for(int id:{exportButton,folderButton}){
        bool save=id==exportButton;
        if(!(save?canExport():hasFiles())) continue;
        float x=save?exportX():folderX();
        Color c=hover==id?accent:ink;
        rect(x,y,36,34,11,c,hover==id?.21f:.075f);
        auto stroke=[&](float a,float b,float d,float e){line(x+a,y+b,x+d,y+e,c,1.6f);};
        if(save){
            stroke(18,8,18,20);stroke(13,15,18,20);stroke(18,20,23,15);
            stroke(10,20,10,25);stroke(10,25,26,25);stroke(26,25,26,20);
        }else{
            stroke(9,10,15,10);stroke(15,10,18,13);stroke(18,13,27,13);
            stroke(27,13,27,24);stroke(27,24,9,24);stroke(9,24,9,10);stroke(9,16,27,16);
        }
    }
}
W hint(){
    if(copied==copyFailed) return tr(L"Copy failed",L"複製失敗");
    if(copied==saveFailed) return tr(L"Could not save .md",L"無法儲存 .md 檔");
    if(copied==linkFailed) return tr(L"Could not open link",L"無法開啟連結");
    if(copied==missing) return tr(L"Local file unavailable",L"找不到可開啟的本機檔案");
    if(copied==saved) return tr(L"Markdown saved",L"已儲存 Markdown");
    if(hover==exportButton) return tr(L"Export .md   Ctrl+S",L"匯出 Markdown   Ctrl+S");
    if(hover==folderButton) return exported.empty()?tr(L"Show first file in folder",L"開啟第一個成果檔的資料夾"):
        tr(L"Show saved Markdown",L"開啟匯出檔的資料夾");
    if(hover>=linkBase && hover<photoBase && hover-linkBase<int(document.links.size()))
        return document.links[hover-linkBase].web?tr(L"Open in browser",L"在瀏覽器中開啟"):tr(L"Show in File Explorer",L"在檔案總管中顯示");
    if(hover>=photoBase) return tr(L"Click to enlarge",L"點一下放大圖片");
    return {};
}
} // namespace actions

namespace reading {
// Do not store titles, paths, search terms, or the text itself. Identify a
// completed reply independently of the companion that opened it.
S identity(int provider,const S &conversation,const S &result) {
    if(conversation.empty() || result.empty() || result.starts_with("rest:")) return {};
    return updates::hash(J::array({provider,conversation,result}).dump());
}
S current(){
    if(livePage() || loading || !layout || !reply.match || reply.body.empty()) return {};
    return identity(who,reply.session.empty()?session:reply.session,reply.pageId());
}
struct Mark {
    UINT32 pos{};
    float inset{};
    bool beforeBody{},prompt{},progress{};
};
Mark capture() {
    Mark mark{};
    if(!layout || limit<=0) return mark;
    BOOL trailing{},inside{};
    DWRITE_HIT_TEST_METRICS m{};
    if(FAILED(layout->HitTestPoint(0,offset+1,&trailing,&inside,&m))) return mark;
    mark.beforeBody=m.textPosition<search::bodyStart;
    mark.pos=m.textPosition-(mark.beforeBody?0:search::bodyStart);
    mark.inset=offset-m.top;
    mark.prompt=expanded;
    mark.progress=showTrail || (search::state.open && !reply.trail.rows.empty());
    return mark;
}
void position(Mark mark){
    if(!layout || !limit) return;
    auto start=mark.beforeBody?0:search::bodyStart;
    UINT32 length=UINT32(document.text.size());
    auto pos=start+min(mark.pos,length-start);
    offset=clamp(textY(pos)+mark.inset,0.f,limit);
}
constexpr size_t capacity=80;
fs::path path(){return storage/L"result-positions.json";}
J loadMarks(const fs::path &file){
    error_code ec;
    if(fs::file_size(file,ec)<=65536 && !ec) {
        auto data=loadJson(file);
        if(data.is_array() && data.size()<=capacity) return data;
    }
    return J::array();
}
bool store(const fs::path &file,const S &id,const Mark *mark){
    if(id.empty()) return false;
    auto rows=loadMarks(file);
    J result=J::array();
    if(mark) result.push_back({{"id",id},{"pos",mark->pos},{"inset",lround(mark->inset)},
        {"before",mark->beforeBody},{"prompt",mark->prompt},{"progress",mark->progress}});
    for(auto &row:rows) if(result.size()<capacity && row.is_object() && str(row,"id")!=id)
        result.push_back(row);
    return result==rows || saveFile(file,result.dump());
}
void remember(){
    if(demo || testing || storage.empty() || !window) return;
    S id=current();
    if(id.empty() || !limit) return;
    auto mark=capture();
    store(path(),id,offset>0?&mark:nullptr);
}
void restore(){
    if(demo || testing || storage.empty() || !window || search::state.open) return;
    S id=current();
    if(id.empty()) return;
    for(auto &row:loadMarks(path())) if(str(row,"id")==id) {
        Mark mark{UINT32(clamp(val(row,"pos"),0LL,LL(UINT32_MAX))),
            float(clamp(val(row,"inset"),-1LL,26LL)),flag(row,"before"),flag(row,"prompt"),flag(row,"progress")};
        bool prompt=mark.prompt && !reply.prompt.empty();
        bool progress=mark.progress && !reply.trail.rows.empty();
        if(expanded!=prompt || showTrail!=progress) {
            expanded=prompt;showTrail=progress;prepare();
        }
        position(mark);
        return;
    }
}
void leave(){
    remember();
    actions::exported.clear();
}
} // namespace reading
