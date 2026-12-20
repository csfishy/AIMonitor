// Browser-only OAuth and a one-time desktop rendezvous. The desktop never
// receives a provider credential. Only digests of device sessions go into D1.
const PAIR_TTL = 600, SESSION_TTL = 4 * 3600, ATTEMPTS = 5;
const HEX = /^[a-f0-9]{64}$/;
const clock = () => Math.floor(Date.now() / 1000);
const bytes = n => crypto.getRandomValues(new Uint8Array(n));
const hex = a => [...a].map(x => x.toString(16).padStart(2, '0')).join('');
const random = () => hex(bytes(32));
const encode = s => new TextEncoder().encode(s);
const digest = async s => new Uint8Array(await crypto.subtle.digest('SHA-256', encode(s)));
const hash = async s => hex(await digest(s));
const sql = (env, query, ...args) => env.DB.prepare(query).bind(...args);
const valid = s => typeof s === 'string' && HEX.test(s);
const isProvider = id => id === 'google' || id === 'github';
const providerName = id => id === 'github' ? 'GitHub' : 'Google';
const configured = (env, id) => isProvider(id) &&
    env[id.toUpperCase() + '_CLIENT_ID'] && env[id.toUpperCase() + '_CLIENT_SECRET'];
const isAdmin = (env, profile) => profile.provider === 'github' &&
    /^[1-9]\d*$/.test(profile.subject) && profile.subject === env.ADMIN_GITHUB_ID;
const english = req => !/^zh(?:-|,|;|$)/i.test(req.headers.get('Accept-Language') || '');
const COMMON = {
    'Cache-Control': 'private, no-store',
    'Referrer-Policy': 'no-referrer',
    'X-Content-Type-Options': 'nosniff',
    'X-Frame-Options': 'DENY',
    'Cross-Origin-Resource-Policy': 'same-origin',
    'Content-Security-Policy': "default-src 'none'; base-uri 'none'; frame-ancestors 'none'; " +
        "form-action 'self' https://github.com https://accounts.google.com; style-src 'unsafe-inline'",
};
const json = (data, status = 200) => Response.json(data, {status, headers: COMMON});
const fail = (status, error) => json({error}, status);
const inputError = () => fail(400, 'invalid_request');
const unauthorized = () => fail(401, 'unauthorized');
const originOK = (req, env) => {
    const url = new URL(req.url);
    return url.origin === env.PUBLIC_ORIGIN &&
        (url.protocol === 'https:' || url.origin === 'http://127.0.0.1:8787');
};

async function fields(req, isForm = false) {
    const mime = req.headers.get('Content-Type')?.split(';')[0].trim().toLowerCase();
    if (mime !== (isForm ? 'application/x-www-form-urlencoded' : 'application/json') ||
        !req.body || Number(req.headers.get('Content-Length')) > 2048) return null;
    const reader = req.body.getReader(), data = new Uint8Array(2048);
    let size = 0;
    for (;;) {
        const {done, value} = await reader.read();
        if (done) break;
        if (value.length + size > data.length) {
            await reader.cancel();
            return null;
        }
        data.set(value, size);
        size += value.length;
    }
    try {
        const raw = new TextDecoder('utf-8', {fatal:true}).decode(data.subarray(0, size));
        if (isForm) return Object.fromEntries(new URLSearchParams(raw));
        const obj = JSON.parse(raw);
        return obj && typeof obj === 'object' && !Array.isArray(obj) ? obj : null;
    } catch { return null; }
}

async function start(req, env) {
    const body = await fields(req);
    if (!isProvider(body?.provider) || !valid(body.challenge)) return inputError();
    if (!configured(env, body.provider)) return fail(503, 'provider_unavailable');
    const id = random();
    const pairCode = String(crypto.getRandomValues(new Uint32Array(1))[0] % 1000000).padStart(6, '0');
    await sql(env, `INSERT INTO auth_pairs (id,provider,challenge,pair_hash,phase,expires)
                    VALUES (?,?,?,?,'created',?)`, id, body.provider, body.challenge,
              await hash(id + pairCode), clock() + PAIR_TTL).run();
    return json({id, pairCode, expiresIn:PAIR_TTL, interval:5,
                 url:env.PUBLIC_ORIGIN + '/oauth/pair?id=' + id});
}

async function poll(req, env) {
    const body = await fields(req);
    if (!valid(body?.id) || !valid(body.secret)) return inputError();
    if (body.remember !== undefined && typeof body.remember !== 'boolean') return inputError();
    const lifetime = body.remember === true ? 30*86400 : SESSION_TTL;
    const proof = await hash(body.secret);
    const row = await sql(env, `SELECT provider,subject,name,phase FROM auth_pairs
                                WHERE id=? AND challenge=? AND expires>?`, body.id, proof, clock()).first();
    if (!row) return fail(410, 'expired');
    if (row.phase === 'denied') return fail(403, 'denied');
    if (row.phase !== 'approved') return json({pending:true}, 202);
    const token = random();
    // D1 batch commits atomically. Concurrent polls can both read 'approved',
    // but only the first one can mint a session before deleting the pair.
    const result = await env.DB.batch([
        sql(env, `INSERT INTO auth_sessions (token_hash,user_id,expires)
                  SELECT ?,u.id,? FROM auth_pairs p
                  JOIN auth_users u ON u.provider=p.provider AND u.subject=p.subject
                  WHERE p.id=? AND p.challenge=? AND p.phase='approved' AND p.expires>?`,
            await hash(token), clock() + lifetime, body.id, proof, clock()),
        sql(env, "DELETE FROM auth_pairs WHERE id=? AND challenge=? AND phase='approved'", body.id, proof)
    ]);
    if (result[0].meta.changes !== 1) return fail(410, 'expired');
    return json({token, accountKey:await hash(row.provider+":"+row.subject), name:row.name, admin:isAdmin(env, row), expiresIn:lifetime});
}

async function tokenHash(req) {
    const token = /^Bearer ([a-f0-9]{64})$/i.exec(req.headers.get('Authorization') || '')?.[1];
    return token ? hash(token) : null;
}

export async function session(req, env) {
    if (!originOK(req, env)) return null;
    const key = await tokenHash(req);
    if (!key) return null;
    const row = await sql(env, `SELECT u.id,u.name,u.provider,u.subject FROM auth_sessions s
                                JOIN auth_users u ON u.id=s.user_id
                                WHERE s.token_hash=? AND s.expires>?`, key, clock()).first();
    return row ? {id:row.id, name:row.name, admin:isAdmin(env, row)} : null;
}

export async function cleanupAuth(env) {
    await env.DB.batch(['auth_pairs','auth_sessions'].map(table =>
        sql(env, `DELETE FROM ${table} WHERE rowid IN
                  (SELECT rowid FROM ${table} WHERE expires<=? ORDER BY expires LIMIT 2000)`, clock())));
}

const b64url = data => btoa(String.fromCharCode(...data)).replaceAll('+','-').replaceAll('/','_').replace(/=+$/, '');
function from64(s) {
    if (!/^[A-Za-z0-9_-]+$/.test(s)) throw new Error('Bad token encoding');
    return Uint8Array.from(atob(s.replaceAll('-','+').replaceAll('_','/').padEnd(Math.ceil(s.length/4)*4,'=')), c => c.charCodeAt(0));
}
async function remote(url, init={}) {
    const res = await fetch(url, {...init, redirect:'manual', signal:AbortSignal.timeout(12000)});
    // Workers supports manual redirects. Reject every non-2xx response without following it.
    if (!res.ok) throw new Error('Identity service unavailable');
    return res.json();
}

// Verify Google's ID token with its signing keys. Never use a key URL from
// the token, and never resolve a provider account by email or display name.
async function googleIdentity(idToken, audience, nonce) {
    if (typeof idToken !== 'string' || idToken.length > 16384) throw new Error('Invalid identity');
    const parts = idToken.split('.');
    if (parts.length !== 3) throw new Error('Invalid identity');
    const decode = s => JSON.parse(new TextDecoder('utf-8', {fatal:true}).decode(from64(s)));
    const header = decode(parts[0]);
    if (header.alg !== 'RS256' || !header.kid) throw new Error('Invalid identity');
    const jwks = await remote('https://www.googleapis.com/oauth2/v3/certs');
    const jwk = jwks.keys.find(k => k.kid === header.kid && k.kty === 'RSA' &&
                                  k.alg === 'RS256' && k.use === 'sig');
    if (!jwk) throw new Error('Unknown issuer key');
    const alg = {name:'RSASSA-PKCS1-v1_5', hash:'SHA-256'};
    const key = await crypto.subtle.importKey('jwk', jwk, alg, false, ['verify']);
    if (!await crypto.subtle.verify(alg, key, from64(parts[2]), encode(parts[0]+'.'+parts[1])))
        throw new Error('Invalid signature');
    const claims = decode(parts[1]);
    const now = clock();
    if (!['https://accounts.google.com','accounts.google.com'].includes(claims.iss) ||
        claims.aud !== audience || (claims.azp !== undefined && claims.azp !== audience) ||
        claims.nonce !== nonce || !Number.isSafeInteger(claims.exp) || claims.exp <= now ||
        !Number.isSafeInteger(claims.iat) || claims.iat > now + 60 || claims.iat < now - PAIR_TTL - 60 ||
        (claims.nbf !== undefined && (!Number.isSafeInteger(claims.nbf) || claims.nbf > now + 60)) ||
        typeof claims.sub !== 'string' || !/^[\x21-\x7e]{1,255}$/.test(claims.sub))
        throw new Error('Invalid identity claims');
    const name = typeof claims.name === 'string'
        ? [...claims.name.replace(/[\p{Cc}\p{Cf}\p{Zl}\p{Zp}]/gu,'').trim()].slice(0,64).join('') : '';
    return {subject:claims.sub, name:name || 'Google'};
}

function callbackUrl(env, provider) {
    return env.PUBLIC_ORIGIN + '/oauth/' + provider + '/callback';
}

async function exchange(env, provider, code, verifier, state) {
    const client = env[provider.toUpperCase() + '_CLIENT_ID'];
    const secret = env[provider.toUpperCase() + '_CLIENT_SECRET'];
    const tokens = await remote(provider === 'github' ? 'https://github.com/login/oauth/access_token'
                                                     : 'https://oauth2.googleapis.com/token', {
        method:'POST', headers:{Accept:'application/json','Content-Type':'application/x-www-form-urlencoded'},
        body:new URLSearchParams({code, code_verifier:verifier, redirect_uri:callbackUrl(env,provider),
                                 grant_type:'authorization_code', client_id:client, client_secret:secret}).toString()
    });
    if (provider === 'google') return googleIdentity(tokens.id_token, client, await hash(state));
    if (tokens.error || tokens.scope || typeof tokens.access_token !== 'string' || !tokens.access_token)
        throw new Error('Unexpected GitHub grant');
    const user = await remote('https://api.github.com/user', {headers:{
        Authorization:'Bearer ' + tokens.access_token, Accept:'application/vnd.github+json', 'User-Agent':'AIMonitor-Community'
    }});
    if (!Number.isSafeInteger(user.id) || user.id < 1 || user.type !== 'User' ||
        typeof user.login !== 'string' || !/^[a-zA-Z0-9_-]{1,100}$/.test(user.login))
        throw new Error('Invalid GitHub identity');
    return {subject:String(user.id), name:user.login};
}

const escape = s => s.replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;');
const translate = req => (en, zh) => english(req) ? en : zh;
const cookieKey = (env, state) => (env.PUBLIC_ORIGIN.startsWith('https:') ? '__Host-' : '') + 'aimon-' + state;
function setCookie(env, state, value) {
    return cookieKey(env, state) + '=' + value + '; Path=/; HttpOnly; SameSite=Lax; Max-Age=' +
           (value ? PAIR_TTL : 0) + (env.PUBLIC_ORIGIN.startsWith('https:') ? '; Secure' : '');
}
function getCookie(req, env, state) {
    if (!valid(state)) return null;
    const key = cookieKey(env, state) + '=';
    const cookies = (req.headers.get('Cookie') || '').split(';').map(x=>x.trim()).filter(x=>x.startsWith(key));
    if (cookies.length !== 1) return null;
    const value = cookies[0].slice(key.length);
    return valid(value) ? value : null;
}
function page(req, title, description, content='', status=200, extra={}) {
    return new Response(`<!doctype html><html lang="${english(req)?'en':'zh-TW'}"><head>
<meta charset="UTF-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>${title} · AI Monitor</title>
<style>
*{box-sizing:border-box}body{margin:0;min-height:100vh;display:grid;place-items:center;padding:20px;color:#efF9FF;
font:16px/1.6 "Segoe UI","Microsoft JhengHei",sans-serif;background:radial-gradient(ellipse at 92% 5%,#1c645f,transparent 55%),
radial-gradient(ellipse at 5% 97%,#2c4279,transparent 55%),#101c2c}
main{max-width:430px;width:100%;padding:clamp(20px,6vw,36px);background:#13273bdd;
border:1px solid #9ce3ed4d;border-radius:24px;box-shadow:0 20px 50px #0003}
header{display:flex;align-items:center;gap:12px;font-size:17px;font-weight:650}
i{width:34px;height:34px;border-radius:11px;background:linear-gradient(#67f4dc 0 0) 7px 10px/20px 5px no-repeat,
linear-gradient(#ffb268 0 0) 7px 19px/14px 5px no-repeat,#375266}
h1{font-size:25px;line-height:1.3;margin:26px 0 10px}
p{color:#c2d5e4;margin:0;overflow-wrap:anywhere}form{margin-top:22px;display:grid;gap:14px}
input,button{width:100%;border:0;padding:13px;border-radius:12px;font:inherit}
input{text-align:center;background:#0c1b2d;color:#fff;letter-spacing:.35em;font-size:25px;font-weight:600;border:1px solid #72a6b0}
button{font-weight:650;background:#73f8dd;color:#0b3440;cursor:pointer}
button:hover{background:#b9fff1}button[value=cancel]{background:#254155;color:#fff}
:focus-visible{outline:3px solid #ffbc71;outline-offset:3px}
</style></head><body><main><header><i></i>AI Monitor</header>
<h1>${title}</h1><p>${escape(description)}</p>${content}</main></body></html>`, {
        status, headers:{...COMMON, 'Referrer-Policy':'same-origin', 'Content-Type':'text/html; charset=utf-8', ...extra}
    });
}
function expired(req, status=410) {
    const t=translate(req);
    return page(req, t('Sign-in unavailable','無法完成登入'),
                t('Close this tab and start again from AI Monitor.', '請關閉此分頁，回到 AI Monitor 重新登入。'), '', status);
}

async function pair(req, env, url) {
    const post = req.method === 'POST';
    const form = post ? await fields(req,true) : null;
    const id = post ? form?.id : url.searchParams.get('id');
    if (!valid(id)) return expired(req);
    const row = await sql(env, `SELECT provider FROM auth_pairs WHERE id=? AND expires>? AND phase='created'`, id, clock()).first();
    if (!row || !configured(env,row.provider)) return expired(req);
    const t=translate(req), provider=row.provider;
    if (post && /^[0-9]{6}$/.test(form.code)) {
        const state=random(), verifier=random(), pairHash=await hash(id+form.code);
        const result = await sql(env, `UPDATE auth_pairs SET phase='oauth',pair_hash=NULL,browser_hash=?
            WHERE phase='created' AND id=? AND pair_hash=? AND expires>? AND attempts<?`,
            await hash(state + verifier), id, pairHash, clock(), ATTEMPTS).run();
        if (result.meta.changes === 1) {
            const target = new URL(provider === 'github' ? 'https://github.com/login/oauth/authorize'
                                                        : 'https://accounts.google.com/o/oauth2/v2/auth');
            target.search = new URLSearchParams({
                client_id:env[provider.toUpperCase() + '_CLIENT_ID'], redirect_uri:callbackUrl(env,provider),
                response_type:'code', state, code_challenge:b64url(await digest(verifier)), code_challenge_method:'S256',
                ...(provider === 'google' ? {scope:'openid profile', nonce:await hash(state), prompt:'select_account'}
                                          : {scope:''})
            });
            return new Response(null, {status:303, headers:{...COMMON,Location:target.href,
                'Set-Cookie':setCookie(env,state,verifier)}});
        }
        const bad = await sql(env, `UPDATE auth_pairs SET attempts=attempts+1,
            phase=CASE WHEN attempts+1>=? THEN 'denied' ELSE phase END
            WHERE phase='created' AND id=? AND expires>? RETURNING phase`, ATTEMPTS,id,clock()).first();
        if (bad?.phase !== 'created') return expired(req);
    }
    return page(req, post ? t('Check your pairing code','配對碼錯誤，請重新輸入') : t('Pair your desktop','配對你的電腦'),
        t('Enter the six digits shown in AI Monitor on your own desktop. Never use a code sent by someone else.',
          '請輸入自己電腦上 AI Monitor 顯示的六位數配對碼。請勿輸入別人傳給你的配對碼。'),
        `<form action="/oauth/pair" method="post">
        <input type="hidden" name="id" value="${id}">
        <input name="code" aria-label="${t('Pairing code','配對碼')}" inputmode="numeric" pattern="[0-9]{6}"
          placeholder="000000" maxlength="6" autocomplete="off" required autofocus>
        <button>${t('Continue with ','使用 ') + providerName(provider) + t('',' 登入')}</button></form>`, post ? 400 : 200);
}

async function callback(req, env, url, provider) {
    const state = url.searchParams.get('state'), verifier = getCookie(req,env,state);
    if (!verifier || !configured(env,provider)) return expired(req);
    const binding = await hash(state + verifier);
    const row = await sql(env, `UPDATE auth_pairs SET phase='checking' WHERE browser_hash=? AND provider=?
                       AND phase='oauth' AND expires>? RETURNING id`, binding, provider, clock()).first();
    if (!row) return expired(req);
    try {
        const code = url.searchParams.get('code');
        if (!code || code.length > 4096 || url.searchParams.has('error')) throw new Error('Denied');
        const profile = await exchange(env,provider,code,verifier,state);
        const result = await sql(env, `UPDATE auth_pairs SET phase='confirm',subject=?,name=?
            WHERE id=? AND phase='checking' AND expires>?`, profile.subject,profile.name,row.id,clock()).run();
        if (result.meta.changes !== 1) return expired(req);
        // Strip the authorization code from the address bar before consent.
        return new Response(null,{status:303,headers:{...COMMON,Location:env.PUBLIC_ORIGIN+'/oauth/confirm?state='+state}});
    } catch {
        await sql(env, "UPDATE auth_pairs SET phase='denied',browser_hash=NULL WHERE id=? AND phase='checking'",row.id).run();
        return expired(req,403);
    }
}

async function confirm(req, env, url) {
    const post = req.method === 'POST';
    const body = post ? await fields(req,true) : null;
    const state = post ? body?.state : url.searchParams.get('state');
    const cookie = getCookie(req,env,state);
    if (!cookie) return expired(req);
    const binding=await hash(state+cookie);
    const t=translate(req);
    if (!post) {
        const profile = await sql(env, `SELECT provider,subject,name FROM auth_pairs
            WHERE browser_hash=? AND phase='confirm' AND expires>?`,binding,clock()).first();
        if (!profile) return expired(req);
        return page(req, t('Confirm desktop sign-in','確認桌面程式登入'),
            providerName(profile.provider) + ' · ' + profile.name +
            (isAdmin(env,profile) ? t(' (reviewer access)','（審核者權限）') : '') +
            t('. Only approve a request you started on your own computer.','。請確認是你本人在自己的電腦上發起的登入。'),
            `<form method="post" action="/oauth/confirm">
            <input type="hidden" name="state" value="${state}">
            <button name="decision" value="approve">${t('Sign in to AI Monitor','登入 AI Monitor')}</button>
            <button name="decision" value="cancel">${t('Cancel','取消')}</button></form>`);
    }
    if (!['approve','cancel'].includes(body.decision)) return expired(req,400);
    const approve=body.decision==='approve', now=clock();
    const update = sql(env, `UPDATE auth_pairs SET phase=?,browser_hash=NULL
        WHERE browser_hash=? AND phase='confirm' AND expires>?`, approve?'approved':'denied',binding,now);
    const result = approve ? (await env.DB.batch([
        sql(env, `INSERT INTO auth_users(id,provider,subject,name)
                  SELECT ?,provider,subject,name FROM auth_pairs WHERE browser_hash=? AND phase='confirm' AND expires>?
                  ON CONFLICT(provider,subject) DO UPDATE SET name=excluded.name`,crypto.randomUUID(),binding,now),
        update
    ]))[1] : await update.run();
    if (result.meta.changes !== 1) return expired(req);
    return page(req, approve?t('Desktop authorized','已授權桌面程式'):t('Sign-in cancelled','已取消登入'),
                t('Close this tab and return to AI Monitor.','請關閉此分頁，回到 AI Monitor。'),'',200,
                {'Set-Cookie':setCookie(env,state,'')});
}

export async function handleAuth(req, env) {
    const url=new URL(req.url), path=url.pathname;
    if (!path.startsWith('/oauth/') && !path.startsWith('/v1/auth/')) return null;
    const browser=path.startsWith('/oauth/'), post=req.method==='POST';
    try {
        if (!originOK(req,env)) return fail(403,'untrusted_origin');
        if (browser && post && req.headers.get('Origin') !== env.PUBLIC_ORIGIN) return expired(req,403);
        if (!browser && req.headers.has('Origin')) return fail(403,'desktop_only');
        if (req.method==='GET' && path==='/v1/auth/providers')
            return json({github:Boolean(configured(env,'github')), google:Boolean(configured(env,'google'))});
        if (post && path==='/v1/auth/start') return await start(req,env);
        if (post && path==='/v1/auth/poll') return await poll(req,env);
        if (req.method==='GET' && path==='/v1/auth/me') {
            const user=await session(req,env);
            return user ? json({name:user.name,admin:user.admin}) : unauthorized();
        }
        if (post && path==='/v1/auth/logout') {
            const key=await tokenHash(req);
            if (!key) return unauthorized();
            await sql(env,'DELETE FROM auth_sessions WHERE token_hash=?',key).run();
            return json({ok:true});
        }
        if (post || req.method==='GET') {
            if (path==='/oauth/pair') return await pair(req,env,url);
            if (path==='/oauth/confirm') return await confirm(req,env,url);
        }
        const provider=/^\/oauth\/(github|google)\/callback$/.exec(path)?.[1];
        if (!post && req.method==='GET' && provider) return await callback(req,env,url,provider);
        return fail(404,'not_found');
    } catch {
        // No callback URLs, bearer tokens or provider responses in errors.
        return browser ? expired(req,503) : fail(503,'auth_unavailable');
    }
}
