{
    namespace ai=integrated::workAI;
    ai::Batch b{7,{{0,"session","a"},{0,"session","b"}},L"TURN 7\r\nUSER\r\nTest"};
    auto other=b;other.refs[1].session="different";
    check(!b.identity().empty() && b.identity()!=other.identity(),"AI cache isolates source sessions");
    auto body=ai::request(b.text,true,0,7,8);
    check(body["store"]==false && body["text"]["format"]["strict"]==true && body["input"]==utf(b.text) &&
          !body.contains("tools") && !body.contains("api_key"),"AI request contains only reviewed content and fixed settings");
    auto clean=ai::filter(L"summary\n~~~cpp\nprivateData\n~~~\nBearer ABC123\nC:\\Users\\private\nend");
    check(clean.find(L"private")==W::npos && clean.find(L"ABC123")==W::npos &&
          clean.find(L"end")!=W::npos,"AI preview removes fences, credentials and paths");
    auto data=J::parse(R"json({"chapters":[{"first":7,"last":8,"title":"Review","summary":"Revisit the design"}],
      "decisions":[{"source":8,"statement":"Use native UI","reason":"Keyboard","status":"explicit"}],
      "handoff":[{"kind":"open","source":7,"text":"Check a narrow window"}]})json");
    J msg={{"type","message"},{"content",J::array({J{{"type","output_text"},{"text",data.dump()}}})}};
    J envelope={{"status","completed"},{"output",J::array({msg})}};
    check(ai::valid(ai::decode(envelope),7,8),"AI accepts structured chapters decisions and handoff");
    {
        auto req=ai::request(L"TURN 7\nTURN 8\nTURN 9\nTURN 10",true,1,7,10);
        auto &props=req["text"]["format"]["schema"]["properties"];
        check(props["starts"]["required"].size()==4 && props["starts"]["properties"]["turn_7"]["type"]=="object" &&
            props["handoff"]["items"]["properties"]["source"]["enum"]==J::array({7,8,9,10}) &&
            props["decisions"]["items"]["properties"]["source"]["enum"]==J::array({7,8,9,10}),"Incremental schema uses absolute batch turns");
        J raw=data;raw.erase("chapters");
        J start={{"title","Plan"},{"summary","Ready"}};
        raw["starts"]={{"turn_7",start},{"turn_8",nullptr},{"turn_9",nullptr},{"turn_10",start}};
        auto cleanBatch=raw;
        check(ai::normalize(cleanBatch,7,10)==ai::Failure::None && cleanBatch["chapters"].size()==2 &&
              cleanBatch["chapters"][0]["last"]==9 && cleanBatch["chapters"][1]["first"]==10 &&
              ai::valid(cleanBatch,7,10),"Resume at turn seven with deterministic coverage in numeric order");
        J bad=raw;bad["starts"]["turn_7"]=nullptr;
        check(ai::normalize(bad,7,10)==ai::Failure::Chapter,"Reject missing first chapter without guessing");
        bad=raw;bad["decisions"][0]["source"]=6;
        check(ai::normalize(bad,7,10)==ai::Failure::Citation,"Reject citations to previous batches");
        auto partial=envelope;
        partial["status"]="incomplete";partial["incomplete_details"]={{"reason","max_output_tokens"}};
        ai::Failure why{};
        check(ai::decode(partial,&why).is_null() && why==ai::Failure::Limit,"Output limit is distinct from network failure");
        auto rejected=envelope;rejected["output"][0]["content"][0]["type"]="refusal";
        check(ai::decode(rejected,&why).is_null() && why==ai::Failure::Refused,"Refusal never enters a checkpoint");
        auto broken=envelope;broken["output"][0]["content"][0]["text"]="{";
        check(ai::decode(broken,&why).is_null() && why==ai::Failure::Invalid,"Malformed reply reported separately");
    }
    envelope["status"]="incomplete";
    check(!ai::valid(ai::decode(envelope),7,8),"AI rejects truncated output");
    check(ai::handoff(data,7,8).find(L"Use native UI")==W::npos,"AI suggestions require user confirmation");
    data["decisions"][0]["confirmed"]=true;
    check(ai::handoff(data,7,8).find(L"Use native UI")!=W::npos,"AI confirmed decision enters handoff");
    data["decisions"][0]["source"]=11;
    check(!ai::valid(data,7,8),"AI rejects unknown citations");
    data["decisions"][0]["source"]=8;
    data["chapters"][0]["first"]=8;
    check(!ai::valid(data,7,8),"AI rejects missing chapter coverage");
    data["chapters"][0]["first"]=7;
    check(body["model"]=="gpt-6-luna" && ai::request(b.text,true,1,7,8)["model"]=="gpt-5.4-mini", "Default Luna and selectable mini");
    check(abs(ai::cost(0,12000,0,2000)-.0022)<.000001 && abs(ai::cost(1,12000,0,2000)-.018)<.000001 &&
        abs(ai::cost(0,1000,1000,0)-.00001)<.000001 && ai::estimate(0,9000,2)<ai::estimate(1,9000,2), "Model pricing and cached inputs");
}
