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
    {
        // Invented values in the formats that real credentials use. Some are
        // split so that secret scanners do not report this file.
        bool hidden=true,noticed=true,kept=true;
        for(auto line:{L"key AKIA" L"IOSFODNN7EXAMPLE",L"xoxb-000000000000-fake",L"AIza" L"SyFAKEFAKEFAKEFAKEFAKEFAKEFAKEFAKE0",
                       L"glpat" L"-FAKEFAKEFAKEFAKEFAKE",L"gho" L"_FAKEFAKEFAKEFAKEFAKEFAKEFAKEFAKEFAKE",L"npm_FAKE0FAKE0FAKE0FAKE0FAKE0",
                       L"eyJhbGciOiJIUzI1NiJ9.eyJzdWIiOiJmYWtlIn0.ZmFrZQ",L"用這把金鑰sk-proj-FAKE1234FAKE1234FAKE",
                       L"aws_secret_access_key: abc/def+ghi",L"\"token\": \"fake\"",L"client_secret: fake",L"密碼：fake1234",L"密碼是 fake1234",
                       L"**Password**: hunter2",L"deploy --token abcdef",L"config['token'] = 'fakefake'",L"The passphrase is correct-horse-9",
                       L"Set-Cookie: sid=fake",L"curl with Bearer fake12345678",L"postgres://user:fake@db.example/x",L"redis://:fake@host:6379",
                       L"token: 123456789:AAFAKEFAKEFAKEFAKEFAKEFAKEFAKE",L"\"token\": \"1234567890abcdef\"",L"token: 4/0AFAKEfakeFAKE",L"token: 7|FAKE0FAKE0FAKE0",
                       L"token: 1234-5678-9012-3456",L"token: 1234/5678/9012",L"token: 123456789012345",L"token: 1234.FAKE",L"token: 1234!FAKEfake",L"token: 1234,FAKEfake",
                       L"SECRET_KEY=fake-1234",L"secretKey: fake1234",L"SECRET_KEY_BASE=fake1234",L"DB_PASS=fake1234",L"db_pass: 123456"}){
            bool secret=false;
            hidden&=ai::filter(line,&secret)==L"[redacted]\r\n";
            noticed&=secret;
        }
        check(hidden && noticed,"AI preview removes common credential formats");
        for(auto line:{L"the task-list is ready",L"check disk-usage first",L"import sk-learn-compatible estimators",L"Tokens: 1234 used",
                       L"總 token：12,345",L"token = 3.2k",L"token is expired",L"The tokenizer: bert",L"權杖用量：12345",
                       L"see https://example.com:8080/path@v2",L"ASIAPACIFICREGIONREPORT",L"token: 3.2k/200k (1.6%)",L"\"token\": 1234, \"id\": 5",
                       L"Token：約 12,345 個",L"token: 5000~6000",L"token: true",L"(token: 512).",L"{\"token\":1234,\"id\":5}",L"{\"token\":\"1234\",\"id\":5}",L"token: 1,234.5k, id: 5",L"PASS: 12 tests"}){
            bool secret=false;
            kept&=ai::filter(line,&secret)==W(line)+L"\r\n" && !secret;
        }
        check(kept,"AI preview keeps ordinary words and usage figures");
        bool secret=false;
        auto pem=ai::filter(L"before\n-----BEGIN PRIVATE KEY-----\nMIIEfake\nfakefake\n-----END PRIVATE KEY-----\nafter",&secret);
        check(pem==L"before\r\n[redacted]\r\nafter\r\n" && secret,"AI preview removes a key file as a whole");
        secret=false;
        check(ai::filter(L"Token:\n  fake12345\nnext",&secret)==L"Token:\r\n[redacted]\r\nnext\r\n" && secret,
              "AI preview removes a value on the line after its name");
        secret=false;
        check(ai::filter(L"C:\\Users\\demo\n/home/demo\n~/.ssh/config\nAdd a password field",&secret)==
                  L"[redacted]\r\n[redacted]\r\n[redacted]\r\n[redacted]\r\n" && !secret,
              "Local paths and mere mentions are removed without counting as credentials");
        W wide;
        while(wide.size()<6000)wide+=L"sk-token:";
        check(ai::filter(W(6000,L'a')).starts_with(L"aaa") && ai::filter(wide)==L"[redacted]\r\n","AI preview handles one very long line");
    }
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
