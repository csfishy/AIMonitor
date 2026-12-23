// Text shared by the inline handoff editor and clipboard.
namespace workAI {
enum {inputTab=1,decisionTab,handoffTab};
W kindName(const S &k){
    if(k=="goal") return tr(L"Goal",L"目標");
    if(k=="done") return tr(L"Reported progress",L"回報進度");
    if(k=="verified") return tr(L"Verification",L"驗證紀錄");
    if(k=="open") return tr(L"Open",L"未完成");
    return tr(L"Next",L"下一步");
}
W handoff(const J &data,int from,int to){
    W out=tr(L"Work handoff · turns ",L"工作交接 · 輪次 ")+to_wstring(from)+L"–"+to_wstring(to)+
        tr(L" (selected excerpts only)",L"（僅依所選節錄）")+L"\r\n";
    for(auto &h:field(data,"handoff"))
        out+=L"\r\n"+kindName(str(h,"kind"))+L"  [#"+to_wstring(val(h,"source"))+L"]\r\n"+wide(str(h,"text"))+L"\r\n";
    for(auto &d:field(data,"decisions")) if(flag(d,"confirmed") && str(d,"status")!="superseded")
        out+=L"\r\n"+tr(L"Confirmed",L"已確認決策")+L"  [#"+to_wstring(val(d,"source"))+L"]\r\n"+wide(str(d,"statement"))+L"\r\n";
    return out;
}
} // namespace workAI
