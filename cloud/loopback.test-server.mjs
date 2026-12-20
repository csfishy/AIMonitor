// Native transport integration tests only. Never import this file from the Worker.
// Run with AIMONITOR_LOCAL_CLOUD=1 and Node 26+ in a separate test process.
import {createServer} from 'node:http';
import {createHash, randomUUID} from 'node:crypto';
import {Readable} from 'node:stream';
import {pipeline} from 'node:stream/promises';
import {fixture} from './test-adapter.mjs';
import worker from './worker.mjs';

const host = '127.0.0.1', port = 8787, lifetime = 600;
const origin = 'http://' + host + ':' + port;
const maxBytes = 35 * 1024 * 1024;

function seed(env, letter, subject, name) {
    const id = randomUUID();
    const digest = createHash('sha256').update(letter.repeat(64)).digest('hex');
    env.db.prepare('INSERT INTO auth_users(id,provider,subject,name) VALUES (?,?,?,?)')
        .run(id,'github',subject,name);
    env.db.prepare('INSERT INTO auth_sessions(token_hash,user_id,expires) VALUES (?,?,?)')
        .run(digest,id,Math.floor(Date.now()/1000) + lifetime);
}

async function handle(env, req, res) {
    // Match the desktop API only. No browser flows, proxying or external URLs.
    if (req.headers.host !== host + ':' + port || req.headers.origin || req.headers.cookie ||
        !['GET','POST','PUT'].includes(req.method) ||
        !/^\/v1\/(?:auth\/(?:me|logout)|submissions|review)(?:[/?][A-Za-z0-9_/?=&-]*)?$/.test(req.url))
        return res.writeHead(403).end();
    const bytes = Number(req.headers['content-length'] ?? 0);
    if (req.headers['transfer-encoding'] || !Number.isSafeInteger(bytes) ||
        bytes < 0 || bytes > maxBytes || (req.method === 'GET' && bytes))
        return res.writeHead(413).end();
    const request = new Request(origin + req.url, {
        method:req.method, headers:req.headers, duplex:'half',
        body:bytes ? Readable.toWeb(req) : undefined
    });
    const response = await worker.fetch(request,env);
    res.writeHead(response.status,Object.fromEntries(response.headers));
    if (response.body) await pipeline(Readable.fromWeb(response.body),res);
    else res.end();
}

if (import.meta.main) {
    if (process.env.AIMONITOR_LOCAL_CLOUD !== '1')
        throw Error('Set AIMONITOR_LOCAL_CLOUD=1 for the disposable loopback test.');
    globalThis.fetch = async () => { throw Error('Outbound requests disabled in loopback tests'); };
    const env = fixture();
    if (env.PUBLIC_ORIGIN !== origin) throw Error('Expected a loopback-only fixture');
    // Use the actual preview storage implementation by default. Exercise
    // the R2 contract separately with the test adapter's in-memory bucket.
    if (!process.argv.includes('--memory-r2')) {
        delete env.BUCKET;
        env.D1_PREVIEW_STORAGE = '1';
    }
    seed(env,'a','1001','Creator');
    seed(env,'b',env.ADMIN_GITHUB_ID,'Reviewer');
    const server = createServer({requestTimeout:240000}, (req,res) => {
        handle(env,req,res).catch(() => {
            if (res.headersSent) res.destroy();
            else res.writeHead(500).end();
        });
    });
    const stop = () => { server.close(); server.closeAllConnections(); };
    const timer = setTimeout(stop,lifetime * 1000);
    process.once('SIGINT',stop);
    process.once('SIGTERM',stop);
    server.once('close',() => { clearTimeout(timer); env.db.close(); });
    server.listen({host,port,exclusive:true}, () => console.log('Loopback test ready at ' + origin));
}
