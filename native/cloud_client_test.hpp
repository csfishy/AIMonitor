#pragma once
namespace cloud {
inline void testClient(auto &check) {
    using namespace client;
    const S base(production), id(64,'a'), url=base+"/oauth/pair?id="+id;
    auto rejects=[](auto run, string_view code="cloud-invalid") {
        try { run(); } catch (const runtime_error &e) { return code==e.what(); }
        return false;
    };
    check(!signedIn() && !admin() && name().empty() && pairCode().empty(), "cloud session starts empty");
    check(!allowed(base) && !allowed("https://example.org") && (origin().empty() || origin()==loopback),
          "self-test cannot contact live cloud services");
    check(rejects([] { login("github",{}); },"cloud-config") &&
          rejects([] { api("GET","/v1/review"); },"cloud-login"),
          "cloud self-test opens no browser and anonymous calls stop before transport");
    check(validPath("/v1/review?limit=20&cursor=1700000000_abcdef") &&
          validPath("/v1/submissions/abc-123/content") &&
          !validPath("/v1/../oauth") && !validPath("/v1/abc%0d%0a") &&
          !validPath("/v1//other") && !validPath("/v1/\\other") &&
          !validPath("/v1/test\r\nX-Test") && !validPath("https://example.org/v1/me") &&
          !validPath("/v1/"+S(1024,'a')), "cloud API accepts only bounded local paths");
    check(validPair(base,id,url,"002134") && !validPair(base,id,url,"12345") &&
          !validPair(base,id,url,"12345X") && !validPair(base,id,url+"&extra=yes","123456") &&
          !validPair(base,id,url+"#fragment","123456") && !validPair(base,id,url+" ","123456") &&
          !validPair(base,id,url+S(1,'\0'),"123456") &&
          !validPair(base,S(64,'b'),url,"123456") &&
          !validPair(base,S(64,'Z'),base+"/oauth/pair?id="+S(64,'Z'),"123456"),
          "cloud browser URL binds one request ID and preserves leading code zeros");
    const S other=base+".example.org";
    check(!validPair(base,id,other+"/oauth/pair?id="+id,"123456") &&
          !validPair(other,id,other+"/oauth/pair?id="+id,"123456") &&
          !validPair(S(loopback),id,S(loopback)+"/oauth/pair?id="+id,"123456"),
          "cloud browser rejects lookalike origins and loopback");
    const S secret=createSecret();
    check(hex64(secret) && hex64(updates::hash(secret).substr(7)) && !hex64(S(63,'a')) &&
          !hex64(S(64,'A')), "cloud device challenge and proof use lowercase hex");
    check(asJson(Reply{201,R"({"items":[{"id":"one"},{"id":"two"}]})"}).at("items").size()==2 &&
          rejects([] { asJson(Reply{202,"{}"}); }) && rejects([] { object("[]"); }) &&
          rejects([] { object(R"({"user":{"id":1,"id":2}})"); }) &&
          rejects([] { object(R"({"name":"x"})"+S(1,'\0')); }) &&
          rejects([] { object(S(jsonLimit,' ')+"{}"); }) &&
          rejects([] { object(R"({"deep":)"+S(15,'[')+S(15,']')+"}"); }),
          "cloud JSON rejects ambiguity, malformed responses and excess size or depth");
    J person={{"name","  Ava\nLee  "},{"admin",false},{"expiresIn",14400}};
    auto session=makeAccount(person,id);
    check(!session.admin && session.display==L"Ava Lee" && session.expires>ms() &&
          rejects([&] { makeAccount(person,"invalid"); }),
          "cloud session validates token shape and display name");
    person["admin"]="true";
    check(rejects([&] { makeAccount(person,id); }), "cloud admin role must be Boolean");
    person["admin"]=true;
    person["expiresIn"]=2592000;
    check(makeAccount(person,id,false,true).expires>ms()+2591000000LL && rejects([&]{makeAccount(person,id);}),"30 days requires opt-in");
    person["expiresIn"]=14401;
    check(rejects([&] { makeAccount(person,id); }) &&
          rejects([] { secondsField(J{{"seconds",1.5}},"seconds",1,5); }),
          "cloud login rejects invalid lifetime");
    check(rejects([] { fail(302); },"cloud-unavailable") && rejects([] { fail(401); },"cloud-login") &&
          rejects([] { fail(403); },"cloud-denied") && rejects([] { fail(409); },"cloud-conflict") &&
          rejects([] { fail(410); },"cloud-timeout") && rejects([] { fail(429); },"cloud-limit"),
          "cloud errors expose local codes only");
}
} // namespace cloud
