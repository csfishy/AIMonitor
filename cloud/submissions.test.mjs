import { test } from "node:test";
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { fixture } from "./test-adapter.mjs";
import { d1Bucket } from "./d1-bucket.mjs";
import { seed } from "./seed-owners.mjs";
import { sweep } from "./submissions.mjs";
import worker from "./worker.mjs";
import { snapshot } from "./publication.mjs";

test("gallery authentication stays on GitHub API and refuses redirects",async t=>{
  const env={GITHUB_CLIENT_ID:"mock",GITHUB_CLIENT_SECRET:"fixture"};
  const calls=[];
  t.mock.method(globalThis,"fetch",async(url,init)=>{
    calls.push([new URL(url).hostname,init.redirect,init.headers.Authorization]);
    if(calls.length===1) return Response.json({object:{sha:"b".repeat(40)}});
    if(calls.length===2) return Response.json({schemaVersion:1,collection:"community",catalogVersion:2,companions:[]});
    return Response.redirect("https://example.invalid/");
  });
  const s=await snapshot(env);
  await assert.rejects(s.released({release:"community-sample-v1.0.0"}),/Gallery unavailable/);
  const api=["api.github.com","manual","Basic "+btoa("mock:fixture")];
  assert.deepEqual(calls,[api,["raw.githubusercontent.com","manual",undefined],api]);
});

const DAY = 86400;
const clock = () => Math.floor(Date.now()/1000);
const sha = data => createHash("sha256").update(data).digest("hex");
const zip = bytes => Buffer.concat([Buffer.from("PK\x03\x04"),Buffer.from(bytes)]);
const author = "Koi's 星";
const packId = "community.hoshi";
const creator = "a".repeat(64), another = "b".repeat(64), admin = "c".repeat(64);
const ticket = bytes => ({size:bytes.length,sha256:sha(bytes)});
const edition = (bytes,version="1.0.0") => ({sha256:sha(bytes),action:"approve",author,packId,version});
const mine = "/v1/submissions", queue = "/v1/review";
const upload = id => mine+"/"+id+"/content", download = id => queue+"/"+id+"/content";
const decision = id => queue+"/"+id+"/decision";

test("publication requires verified approval, stable head and public release, then supports delisting",async t=>{
  const {call,submit,db}=setup(t,true);
  const bytes=zip("publication"), id=await submit(bytes), digest=sha("pack");
  const endpoint=queue+"/"+id+"/publication";
  const head="a".repeat(40);
  const preview={action:"preview",operation:"publish",creator:"owner",packId,version:"1.0.0",sha256:sha(bytes),digest};
  const begin={...preview,head,action:"begin"}, finish={...begin,action:"finish"};
  let released=false;
  const doc={collection:"community",schemaVersion:1,catalogVersion:2,companions:[]};
  const item={id:packId,version:"1.0.0",author,sha256:digest,approved:true,builtin:false,official:false,
    release:"community-hoshi-v1.0.0",file:"hoshi.aimon-pet",size:150};
  t.mock.method(globalThis,"fetch",async url=>{
    if(url.endsWith("/git/ref/heads/main")) return Response.json({object:{sha:head}});
    if(url.endsWith("/"+head+"/community/catalog-v1.json")) return Response.json(doc);
    assert.ok(url.endsWith("/releases/tags/"+item.release));
    return Response.json({draft:!released,tag_name:item.release,assets:[{name:item.file,size:item.size,digest:"sha256:"+digest}]});
  });
  await call(admin,decision(id),edition(bytes));
  await call(admin,endpoint,preview,409);
  await call(admin,decision(id),{...edition(bytes),digest,rules:1});
  await call(creator,endpoint,preview,403);
  for(const wrong of [{digest:sha("other")},{creator:"other"},{version:"1.0.1"},{sha256:digest}])
    await call(admin,endpoint,{...preview,...wrong},409);
  db.prepare("UPDATE submissions SET due=? WHERE id=?").run(clock()-1,id);
  await call(admin,endpoint,preview,410);
  db.prepare("UPDATE submissions SET due=? WHERE id=?").run(clock()+DAY,id);
  assert.equal((await call(admin,endpoint,preview)).head,head);
  await call(admin,endpoint,{...begin,head:"b".repeat(40)},409);
  await call(admin,endpoint,begin);
  await call(admin,endpoint,begin,409);
  await call(admin,endpoint,finish,409);
  doc.companions=[item]; doc.catalogVersion++;
  await call(admin,endpoint,finish,409);
  released=true;
  for(let n=0;n<2;n++) assert.equal((await call(admin,endpoint,finish)).phase,"published");
  const mineRow=(await call(creator,mine)).items[0];
  assert.equal(mineRow.phase,"published");
  assert.equal(mineRow.digest,undefined);
  await call(admin,endpoint,{...begin,operation:"withdraw"});
  await call(admin,endpoint,{...finish,operation:"withdraw"},409);
  doc.companions=[]; doc.catalogVersion++;
  assert.equal((await call(admin,endpoint,{...finish,operation:"withdraw"})).phase,"withdrawn");
  assert.equal((await call(creator,mine)).items[0].phase,"withdrawn");
});

function setup(t,d1=false) {
  const env = fixture();
  const db = env.db;
  t.after(()=>db.close());
  if (d1) {
    env.D1_PREVIEW_STORAGE="1";
    delete env.BUCKET;
  }
  for (const [user,subject,key] of [["owner","12",creator],["other","13",another],["moderator",env.ADMIN_GITHUB_ID,admin]]) {
    db.prepare("INSERT INTO auth_users VALUES (?,'github',?,?)").run(user,subject,user);
    db.prepare("INSERT INTO auth_sessions VALUES (?,?,?)").run(sha(key),user,clock()+DAY);
  }
  async function call(key,path,body,expected=200,headers={}) {
    const binary = Buffer.isBuffer(body);
    const payload = binary ? body : JSON.stringify(body);
    const req = new Request(env.PUBLIC_ORIGIN+path,{
      method:binary ? "PUT" : body ? "POST" : "GET",
      body:payload,headers:{
        ...(key ? {Authorization:"Bearer "+key} : {}),
        ...(payload ? {"Content-Type":binary ? "application/zip" : "application/json",
          "Content-Length":String(Buffer.byteLength(payload))} : {}),
        ...headers
      }
    });
    const res = await worker.fetch(req,env);
    assert.equal(res.headers.get("Cache-Control"),"private, no-store");
    const result = res.headers.get("Content-Type") === "application/zip"
      ? Buffer.from(await res.arrayBuffer()) : await res.json();
    if (res.status !== expected) assert.fail(path+" expected "+expected+", got "+res.status+" "+JSON.stringify(result).slice(0,350));
    return result;
  }
  async function submit(bytes,key=creator) {
    const {id,status} = await call(key,mine,ticket(bytes),201);
    assert.match(id,/^[a-f0-9]{32}$/);
    assert.equal(status,"uploading");
    assert.deepEqual(await call(key,upload(id),bytes),{id,status:"pending"});
    return id;
  }
  return {env,db,call,submit};
}

for (const d1 of [false,true]) {
  test((d1?"D1":"R2")+" private upload, admin review, replay, expiry and cleanup",async t=>{
    const {env,db,call,submit}=setup(t,d1);
    const bytes = zip(Buffer.alloc(1024*1024+97,80));
    const id = await submit(bytes);
    if (d1) assert.equal(db.prepare("SELECT count(*) AS n FROM submission_parts").get().n,2);
    assert.equal((await call(creator,mine,ticket(bytes))).id,id);
    assert.equal((await call(creator,upload(id),bytes)).status,"pending");
    assert.equal((await call(another,mine)).items.length,0);
    assert.equal((await call(another,upload(id),bytes,404)).error,"not_found");
    await call(creator,download(id),undefined,403);
    await call(creator,queue,undefined,403);
    await call(creator,decision(id),edition(bytes),403);
    const item=(await call(admin,queue)).items[0];
    assert.equal(item.creator,"owner");
    assert.deepEqual(await call(admin,download(id)),bytes);
    await call(admin,decision(id),edition(zip("wrong")),409);
    await call(admin,decision(id),{...edition(bytes),packId:"../unsafe"},400);
    const result = await call(admin,decision(id),edition(bytes));
    assert.equal(result.status,"approved");
    assert.deepEqual(await call(admin,decision(id),edition(bytes)),result);
    await call(admin,decision(id),edition(bytes,"1.0.1"),409);
    assert.equal((await call(admin,queue)).items.length,0);
    assert.equal((await call(admin,queue+"?status=approved")).items[0].packId,packId);
    assert.deepEqual(await call(admin,download(id)),bytes);
    assert.equal((await call(creator,mine)).items[0].author,author);
    assert.equal(db.prepare("SELECT count(*) AS n FROM submission_events WHERE outcome='approved'").get().n,1);
    db.prepare("UPDATE submissions SET due=1").run();
    await call(admin,download(id),undefined,404);
    await worker.scheduled({},env);
    await worker.scheduled({},env);
    assert.equal(db.prepare("SELECT bytes FROM submission_capacity").get().bytes,0);
    if (d1) assert.equal(db.prepare("SELECT count(*) AS n FROM submission_parts").get().n,0);
    else assert.equal(env.BUCKET.data.size,0);
    await sweep({...env,BUCKET:env.BUCKET ?? d1Bucket(env.DB)},clock()+181*DAY);
    assert.equal(db.prepare("SELECT count(*) AS n FROM submissions").get().n,0);
    assert.equal(db.prepare("SELECT count(*) AS n FROM submission_events").get().n,0);
    assert.equal(db.prepare("SELECT creator FROM submission_owners").get().creator,"owner");
  });

  test((d1?"D1":"R2")+" bad digest cannot enter queue or consume capacity after cleanup",async t=>{
    const {env,call,db}=setup(t,d1);
    const bytes=zip("one");
    const {id}=await call(creator,mine,ticket(bytes),201);
    await call(creator,upload(id),bytes,400,{"Content-Length":"0"});
    await call(creator,upload(id),bytes,400,{"Content-Encoding":"gzip"});
    assert.equal((await call(creator,upload(id),zip("two"),422)).error,"invalid_upload");
    assert.equal((await call(creator,mine)).items[0].status,"failed");
    assert.equal((await call(admin,queue)).items.length,0);
    await worker.scheduled({},env);
    assert.equal(db.prepare("SELECT objects FROM submission_capacity").get().objects,0);
    assert.equal(db.prepare("SELECT count(*) AS n FROM submission_parts").get().n,0);
  });
}

test("Authentication, browser origin, IP throttling and fail-closed storage",async t=>{
  const {env,call}=setup(t);
  await call(null,mine,undefined,401);
  await call(another,queue,undefined,403,{"X-Admin":"true"});
  await call(creator,mine,undefined,403,{Origin:"https://example.org"});
  env.AUTH_START_LIMITER.limit=async()=>({success:false});
  await call(null,"/v1/auth/start",{},429);
  env.D1_PREVIEW_STORAGE="1";
  await call(creator,mine,undefined,503);
  env.REQUEST_LIMITER.limit=async()=>({success:false});
  await call(creator,mine,undefined,429);
});

test("Schema validation, rolling quota and reservation expiry", async t=>{
  const {call,db}=setup(t);
  const a = zip("one");
  await call(creator,mine,{...ticket(a),size:35*1024*1024+1},413);
  await call(creator,mine,{...ticket(a),owner:"other"},400);
  await call(creator,mine,{...ticket(a),sha256:"?"},400);
  await call(creator,mine,{...ticket(a),extra:"x".repeat(4200)},413);
  const {id}=await call(creator,mine,ticket(a),201);
  assert.equal((await call(creator,mine,ticket(a))).id,id);
  db.prepare("UPDATE submissions SET due=0").run();
  await call(creator,upload(id),a,410);
  await call(creator,mine,ticket(a),201);
  await call(creator,mine,ticket(zip("two")),201);
  assert.equal((await call(creator,mine,ticket(zip("three")),429)).error,"daily_limit");
  assert.ok((await call(creator,"/v1/usage")).retryAt>clock());
  db.prepare("UPDATE submissions SET created=1").run();
  await call(creator,mine,ticket(zip("three")),201);
  assert.equal((await call(creator,mine,ticket(zip("four")),429)).error,"pending_limit");
});

test("D1 preview byte and object limits, rejected non-ZIP prefix",async t=>{
  const {call,db}=setup(t,true);
  const blob=Buffer.from("ordinary data");
  const {id}=await call(creator,mine,ticket(blob),201);
  await call(creator,upload(id),blob,422);
  db.prepare("UPDATE submission_capacity SET bytes=134217728").run();
  await call(creator,mine,ticket(zip("a")),503);
  db.prepare("UPDATE submission_capacity SET bytes=0, objects=128").run();
  await call(creator,mine,ticket(zip("b")),503);
});

test("Cursor order and fixed rejection reasons respect visibility",async t=>{
  const {call,submit}=setup(t);
  const a=zip("first"), b=zip("second");
  const id=await submit(a);
  await submit(b);
  for (const [path,key] of [[mine,creator],[queue,admin]]) {
    const first=await call(key,path+"?limit=1");
    const second=await call(key,path+"?limit=1&cursor="+first.next);
    assert.notEqual(second.items[0].id,first.items[0].id);
    assert.equal(second.next,"");
    await call(key,path+"?cursor=invalid",undefined,400);
  }
  const rejection={sha256:sha(a),action:"reject",reason:"metadata",feedback:"請補充授權"};
  const stats=await call(creator,"/v1/usage");
  assert.equal(stats.used,2);
  assert.equal(stats.pending,2);
  assert.equal(stats.bytes,undefined);
  assert.equal((await call(admin,"/v1/usage")).waiting,2);
  for(const feedback of ["a".repeat(301),"x\n","\u202e",{}])
    await call(admin,decision(id),{...rejection,feedback},400);
  await call(admin,decision(id),{...edition(a),feedback:"invalid"},400);
  await call(admin,decision(id),{...rejection,reason:"freeform"},400);
  assert.equal((await call(admin,decision(id),rejection)).status,"rejected");
  assert.equal((await call(creator,mine)).items.find(x=>x.id===id).reason,"metadata");
  assert.equal((await call(creator,mine)).items.find(x=>x.id===id).feedback,rejection.feedback);
  assert.equal((await call(another,mine)).items.length,0);
  await call(admin,decision(id),{...rejection,feedback:"changed"},409);
  await call(admin,download(id),undefined,404);
  await call(admin,decision(id),edition(a),409);
});

test("Existing ID belongs to the approved identity and requires increasing version",async t=>{
  const {call,submit}=setup(t);
  const a=zip("a"), b=zip("b"), c=zip("c");
  const one=await submit(a), two=await submit(b), impostor=await submit(c,another);
  await call(admin,decision(one),edition(a));
  for (const version of ["0.9.9","1.0.0"]) await call(admin,decision(two),edition(b,version),409);
  await call(admin,decision(two),{...edition(b,"1.0.1"),author:"Other"},409);
  await call(admin,decision(impostor),edition(c,"4.0.0"),409);
  await call(admin,decision(two),edition(b,"1.0.10"));
});

test("Offline registry seed reserves removed and live IDs, including Unicode apostrophes",async t=>{
  const {db,call,submit}=setup(t);
  const metadata={author,version:"1.0.0"};
  const bytes=Buffer.from(JSON.stringify({companions:[{id:packId,...metadata}]}));
  const registry={schemaVersion:1,catalogSha256:sha(bytes),owners:{[packId]:metadata,"community.retired":metadata}};
  assert.throws(()=>seed(registry,Buffer.from("invalid")));
  assert.throws(()=>seed({...registry,owners:{}},bytes));
  db.exec(seed(registry,bytes));
  const row=db.prepare("SELECT * FROM submission_owners WHERE pack_id=?").get(packId);
  assert.equal(row.creator,null);
  assert.equal(row.author,author);
  const data=zip("new"), id=await submit(data);
  await call(admin,decision(id),edition(data,"2.0.0"),409);
  await call(admin,decision(id),{...edition(data,"2.0.0"),packId:"community.retired"},409);
});

test("A single upload wins a concurrent PUT and cannot be replaced",async t=>{
  const {env,call}=setup(t);
  const bytes=zip("first");
  const {id}=await call(creator,mine,ticket(bytes),201);
  const original=env.BUCKET.put;
  const gate=Promise.withResolvers();
  const resume=Promise.withResolvers();
  env.BUCKET.put=async (...args)=>{
    gate.resolve();
    await resume.promise;
    return original(...args);
  };
  const first=call(creator,upload(id),bytes);
  await gate.promise;
  assert.equal((await call(creator,upload(id),zip("other"),409)).error,"upload_in_progress");
  assert.equal((await call(creator,mine,ticket(bytes),409)).error,"upload_in_progress");
  resume.resolve();
  assert.equal((await first).status,"pending");
  assert.equal((await call(creator,upload(id),zip("other"))).status,"pending");
  assert.deepEqual(await call(admin,download(id)),bytes);
});

test("Expired queue rows cannot be read or approved and failed deletion retains capacity",async t=>{
  const {env,db,call,submit}=setup(t);
  const bytes=zip("file"), id=await submit(bytes);
  db.prepare("UPDATE submissions SET due=0").run();
  await call(admin,download(id),undefined,404);
  await call(admin,decision(id),edition(bytes),410);
  assert.equal((await call(admin,queue)).items.length,0);
  assert.equal((await call(creator,mine)).items[0].status,"expired");
  const remove=env.BUCKET.delete;
  env.BUCKET.delete=async()=>{throw Error("outage")};
  await assert.rejects(sweep(env,clock()),/outage/);
  assert.equal(db.prepare("SELECT bytes FROM submission_capacity").get().bytes,bytes.length);
  env.BUCKET.delete=remove;
  await sweep(env,clock());
  assert.equal(db.prepare("SELECT bytes FROM submission_capacity").get().bytes,0);
});

test("Workers digest and fixed-length stream interfaces can span disjoint D1 chunk boundaries",async t=>{
  const {env,call}=setup(t,true);
  class Digest extends WritableStream {
    constructor(name) {
      assert.equal(name,"SHA-256");
      const hash=createHash("sha256");
      const completed=Promise.withResolvers();
      super({write:value=>{hash.update(value)},close:()=>completed.resolve(Uint8Array.from(hash.digest()).buffer)});
      this.digest=completed.promise;
    }
  }
  class Fixed extends TransformStream {
    constructor(size) {
      let left=size;
      super({transform(chunk,controller){left-=chunk.length; controller.enqueue(chunk)},flush(){assert.equal(left,0)}});
    }
  }
  if (!crypto.DigestStream) { crypto.DigestStream=Digest; t.after(()=>delete crypto.DigestStream); }
  if (!globalThis.FixedLengthStream) { globalThis.FixedLengthStream=Fixed; t.after(()=>delete globalThis.FixedLengthStream); }
  const bytes=zip(Buffer.alloc(2*1024*1024+1,91));
  const {id}=await call(creator,mine,ticket(bytes),201);
  const stream=new ReadableStream({start(c) {
    for (let n=0;n<bytes.length;n+=65413) c.enqueue(bytes.subarray(n,n+65413));
    c.close();
  }});
  const req=new Request(env.PUBLIC_ORIGIN+upload(id),{method:"PUT",duplex:"half",body:stream,
    headers:{Authorization:"Bearer "+creator,"Content-Type":"application/zip","Content-Length":String(bytes.length)}});
  assert.equal((await worker.fetch(req,env)).status,200);
  assert.deepEqual(await call(admin,download(id)),bytes);
});
