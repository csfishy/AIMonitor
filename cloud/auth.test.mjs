// Offline only. D1-compatible statements execute against real SQLite. Provider
// traffic is intercepted inside this test process, never by production flags.
import test from 'node:test';
import assert from 'node:assert/strict';
import { createHash, generateKeyPairSync, sign } from 'node:crypto';
import { fixture } from './test-adapter.mjs';
import worker from './worker.mjs';
import { handleAuth, session, cleanupAuth } from './auth.mjs';

const origin = 'https://login.example.test';
const secret = 'a'.repeat(64);
const sha = (value, encoding='hex') => createHash('sha256').update(value).digest(encoding);
const challenge = sha(secret);
const keys = generateKeyPairSync('rsa',{modulusLength:2048});
const jwk = {...keys.publicKey.export({format:'jwk'}),kid:'test',alg:'RS256',use:'sig'};
function googleID(claims) {
    const part = obj => Buffer.from(JSON.stringify(obj)).toString('base64url');
    const body = part({alg:'RS256',kid:'test'}) + '.' + part(claims);
    return body + '.' + sign('RSA-SHA256',Buffer.from(body),keys.privateKey).toString('base64url');
}

test('desktop provider discovery discloses only readiness flags', async () => {
    const req = new Request(origin+'/v1/auth/providers');
    const env = {PUBLIC_ORIGIN:origin, GITHUB_CLIENT_ID:'test', GOOGLE_CLIENT_ID:'test', GOOGLE_CLIENT_SECRET:'test'};
    assert.deepEqual(await (await handleAuth(req,env)).json(),{github:false,google:true});
    assert.deepEqual(await (await handleAuth(req,{PUBLIC_ORIGIN:origin})).json(),{github:false,google:false});
});

function setup(t, route = handleAuth) {
    const local = fixture(), {db} = local;
    t.after(()=>db.close());
    const env={
        ...local, PUBLIC_ORIGIN:origin, ADMIN_GITHUB_ID:'42',
        GITHUB_CLIENT_ID:'gh', GITHUB_CLIENT_SECRET:'test-gh',
        GOOGLE_CLIENT_ID:'google', GOOGLE_CLIENT_SECRET:'test-google',
    };
    const profile={gh:{id:42,login:'Example',type:'User'},scope:'',google:{}};
    let target;
    t.mock.method(globalThis,'fetch',async (url, options) => {
        assert.equal(options.redirect,'manual');
        if (url==='https://api.github.com/user') {
            assert.equal(options.headers.Authorization,'Bearer mock-provider-access');
            return Response.json(profile.gh);
        }
        if (url==='https://www.googleapis.com/oauth2/v3/certs') return Response.json({keys:[jwk]});
        const params=new URLSearchParams(options.body);
        assert.equal(params.get('code'),'mock-code');
        assert.equal(sha(params.get('code_verifier'),'base64url'),target.get('code_challenge'));
        assert.equal(params.get('redirect_uri'),target.get('redirect_uri'));
        if (url==='https://github.com/login/oauth/access_token') {
            assert.equal(params.get('client_secret'),env.GITHUB_CLIENT_SECRET);
            return Response.json({scope:profile.scope,access_token:'mock-provider-access'});
        }
        assert.equal(url,'https://oauth2.googleapis.com/token');
        assert.equal(params.get('client_secret'),env.GOOGLE_CLIENT_SECRET);
        const iat=Math.floor(Date.now()/1000);
        const id = googleID({iss:'https://accounts.google.com',aud:'google',sub:'42',iat,exp:iat+3600,
                             nonce:target.get('nonce'),name:'Example',...profile.google});
        return Response.json({id_token:profile.corrupt?id.slice(0,-5)+'AAAAA':id});
    });
    const call=(path, init={})=>route(new Request(origin+path,init),env);
    const send=(path,obj)=>call('/v1/auth/'+path,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(obj)});
    const form=(path,obj,cookie='',from=origin)=>call('/oauth/'+path,{
        method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded',Origin:from,Cookie:cookie},
        body:new URLSearchParams(obj).toString()
    });
    async function start(provider='github') {
        const result=await send('start',{provider,challenge});
        assert.equal(result.status,200);
        const {id,url,pairCode}=await result.json();
        assert.match(id,/^[a-f0-9]{64}$/);
        assert.match(pairCode,/^[0-9]{6}$/);
        assert.equal(url,origin+'/oauth/pair?id='+id);
        return {id,pairCode};
    }
    async function open(provider='github') {
        const {id,pairCode} = await start(provider);
        const page=await call('/oauth/pair?id='+id,{headers:{'Accept-Language':'zh-TW'}});
        assert.match(await page.text(),/配對你的電腦/);
        assert.equal(page.headers.get('X-Frame-Options'),'DENY');
        const auth=await form('pair',{id,code:pairCode});
        assert.equal(auth.status,303);
        const url=new URL(auth.headers.get('Location'));
        assert.equal(url.host, provider==='github'?'github.com':'accounts.google.com');
        target=url.searchParams;
        assert.equal(target.get('code_challenge_method'),'S256');
        assert.equal(target.get('scope'),provider==='github'?'':'openid profile');
        const state=target.get('state');
        const set=auth.headers.get('Set-Cookie');
        assert.match(set,/^__Host-.*HttpOnly.*SameSite=Lax.*Secure/);
        const cookie=set.split(';')[0];
        const headers={Cookie:cookie};
        const callback='/oauth/'+provider+'/callback?code=mock-code&state='+state;
        const confirm=decision=>form('confirm',{state,decision},cookie);
        const poll=()=>send('poll',{id,secret});
        return {id,cookie,state,callback,headers,poll,confirm};
    }
    async function authorize(provider='github') {
        const a=await open(provider);
        const result=await call(a.callback,{headers:a.headers});
        assert.equal(result.status,303);
        assert.equal(result.headers.get('Location'),origin+'/oauth/confirm?state='+a.state);
        return a;
    }
    return {db,env,profile,call,send,form,start,open,authorize};
}

test('Persistence requires explicit opt-in and expires after thirty days',async t=>{
    const {authorize,send,db}=setup(t);
    const a=await authorize();
    await a.confirm('approve');
    assert.equal((await send('poll',{id:a.id,secret,remember:"false"})).status,400);
    const data=await (await send('poll',{id:a.id,secret,remember:true})).json();
    assert.equal(data.expiresIn,30*86400);
    assert.match(data.accountKey,/^[0-9a-f]{64}$/);
    assert.ok(db.prepare("SELECT expires FROM auth_sessions").get().expires> Date.now()/1000+29*86400);
});

test('GitHub device confirmation, single-use polling, admin revocation and logout',async t=>{
    const {authorize,call,env,db,send}=setup(t);
    const a=await authorize();
    assert.equal((await a.poll()).status,202);
    const confirmation=await call('/oauth/confirm?state='+a.state,{headers:a.headers});
    assert.match(await confirmation.text(),/reviewer access/);
    assert.equal((await a.confirm('approve')).status,200);
    assert.equal((await a.confirm('approve')).status,410);
    const polls=await Promise.all([a.poll(),a.poll()]);
    assert.deepEqual(polls.map(p=>p.status).sort(),[200,410]);
    const {token,name,admin}=await polls.find(p=>p.ok).json();
    assert.match(token,/^[0-9a-f]{64}$/);
    assert.equal(name,'Example');
    assert.equal(admin,true);
    assert.equal((await send('poll',{id:a.id,secret})).status,410);
    assert.equal(db.prepare('SELECT token_hash FROM auth_sessions').get().token_hash,sha(token));
    const headers={Authorization:'Bearer '+token};
    assert.deepEqual(await (await call('/v1/auth/me',{headers})).json(),{name,admin:true});
    env.ADMIN_GITHUB_ID='999';
    assert.deepEqual(await (await call('/v1/auth/me',{headers})).json(),{name,admin:false});
    assert.equal((await call('/v1/auth/logout',{headers,method:'POST'})).status,200);
    assert.equal((await call('/v1/auth/me',{headers})).status,401);
});

test('Google signature and audience, distinct provider identities, safe rendering and stable subject',async t=>{
    const {authorize,call,env,profile}=setup(t);
    async function login(provider) {
        const a=await authorize(provider);
        const html=await (await call('/oauth/confirm?state='+a.state,{headers:a.headers})).text();
        assert.doesNotMatch(html,/<script>/);
        await a.confirm('approve');
        const {token}=await (await a.poll()).json();
        return session(new Request(origin+'/v1/example',{headers:{Authorization:'Bearer '+token}}),env);
    }
    const gh=await login('github');
    const google=await login('google');
    assert.equal(google.name,gh.name);
    assert.notEqual(google.id,gh.id);
    assert.equal(google.admin,false);
    profile.google.name='<script>renamed</script>';
    const renamed=await login('google');
    assert.equal(google.id,renamed.id);
});

test('invalid, expired, replayed or mismatched provider grants never create a user',async t=>{
    const {profile,call,open,db}=setup(t);
    for (const override of [{aud:'wrong'}, {azp:'wrong'}, {iss:'wrong'}, {exp:0}, {iat:1}, {nonce:'wrong'}, {sub:''}, {}]) {
        profile.google=override;
        profile.corrupt=!Object.keys(override).length;
        const a=await open('google');
        assert.equal((await call(a.callback,{headers:a.headers})).status,403);
        assert.equal((await a.poll()).status,403);
    }
    profile.scope='repo';
    const a=await open();
    assert.equal((await call(a.callback,{headers:a.headers})).status,403);
    assert.equal((await call(a.callback,{headers:a.headers})).status,410);
    assert.equal(db.prepare('SELECT count(*) n FROM auth_users').get().n,0);
});

test('browser state, origin, PKCE cookie, provider and device proof are all required',async t=>{
    const {open,call,form,send}=setup(t);
    const a=await open();
    assert.equal((await call(a.callback)).status,410);
    assert.equal((await call(a.callback.replace('github','google'),{headers:a.headers})).status,410);
    assert.equal((await call(a.callback,{headers:a.headers})).status,303);
    assert.equal((await call(a.callback,{headers:a.headers})).status,410);
    assert.equal((await send('poll',{id:a.id,secret:'f'.repeat(64)})).status,410);
    assert.equal((await form('confirm',{state:a.state,decision:'approve'},a.cookie,'https://wrong.test')).status,403);
    assert.equal((await a.poll()).status,202);
    assert.equal((await a.confirm('cancel')).status,200);
    assert.equal((await a.poll()).status,403);
});

test('pairing failures are bounded, expiration and scheduled cleanup work',async t=>{
    const {authorize,start,form,call,db,env,send}=setup(t);
    const {id,pairCode}=await start();
    for (let i=0;i<5;i++) await form('pair',{id,code:pairCode==='000000'?'111111':'000000'});
    assert.equal((await form('pair',{id,code:pairCode})).status,410);
    assert.equal((await send('poll',{id,secret})).status,403);
    const a=await authorize();
    await a.confirm('approve');
    const {token}=await (await a.poll()).json();
    db.exec('UPDATE auth_sessions SET expires=0; UPDATE auth_pairs SET expires=0;');
    assert.equal((await call('/v1/auth/me',{headers:{Authorization:'Bearer '+token}})).status,401);
    assert.equal((await send('poll',{id,secret})).status,410);
    await cleanupAuth(env);
    for (const table of ['auth_pairs','auth_sessions'])
        assert.equal(db.prepare('SELECT COUNT(*) n FROM '+table).get().n,0);
});

test('unknown provider, missing config, oversized body, non-canonical origin, browser API calls fail closed',async t=>{
    const {call,send,env}=setup(t);
    assert.equal(await call('/v1/other'),null);
    assert.equal((await send('start',{provider:'other',challenge})).status,400);
    assert.equal((await send('start',{provider:'google',challenge,x:'a'.repeat(2300)})).status,400);
    delete env.GOOGLE_CLIENT_SECRET;
    assert.equal((await send('start',{provider:'google',challenge})).status,503);
    assert.equal((await handleAuth(new Request('https://bad.example/v1/auth/me'),env)).status,403);
    assert.equal((await call('/v1/auth/me',{headers:{Origin:origin}})).status,403);
});
test('Worker dispatch allows browser confirmation and returns only desktop credentials',async t=>{
    const {authorize,call,env}=setup(t,worker.fetch);
    const a=await authorize();
    const approved=await a.confirm('approve');
    assert.equal(approved.status,200);
    assert.match(approved.headers.get('Set-Cookie'),/Max-Age=0/);
    assert.match(approved.headers.get('Cache-Control'),/no-store/);
    const {token,expiresIn}=await (await a.poll()).json();
    assert.equal(expiresIn,14400);
    const headers={Authorization:'Bearer '+token};
    const profile=await (await call('/v1/auth/me',{headers})).json();
    assert.deepEqual(profile,{name:'Example',admin:true});
    assert.equal((await call('/v1/auth/me',{headers:{...headers,Origin:origin}})).status,403);
    for (const url of ['http://login.example.test','http://127.0.0.1:8786','http://localhost:8787','http://127.0.0.1:8787']) {
        env.PUBLIC_ORIGIN=url;
        const res=await worker.fetch(new Request(url+'/v1/auth/me'),env);
        assert.equal(res.status,url==='http://127.0.0.1:8787'?401:403);
    }
});
test('GitHub roles require a verified numeric user ID and remain bound to that ID after rename', async t=>{
    const {authorize, open, call, env, profile}=setup(t);
    async function login() {
        const a=await authorize();
        assert.equal((await a.confirm('approve')).status,200);
        const {token}=await (await a.poll()).json();
        return session(new Request(origin+'/v1/example',{headers:{Authorization:'Bearer '+token}}),env);
    }
    const first=await login();
    profile.gh.login='Renamed';
    const same=await login();
    assert.deepEqual(same,{...first,name:'Renamed'});
    profile.gh={id:19,login:first.name,type:'User'};
    const other=await login();
    assert.equal(other.admin,false);
    assert.notEqual(other.id,first.id);
    for (const gh of [{id:'42',type:'User'},{id:42,type:'Bot'},{type:'User'}]) {
        profile.gh={...gh,login:first.name};
        const a=await open();
        assert.equal((await call(a.callback,{headers:a.headers})).status,403);
        assert.equal((await a.poll()).status,403);
    }
});
