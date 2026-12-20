import { edition } from "./identity.mjs";
import { transition } from "./publication.mjs";

const DAY = 86400;
const MAX = 35 * 1024 * 1024;
const SHA = /^[a-f0-9]{64}$/;
const RESERVATION = 600;
const storageKey = id => "inbox/" + id + ".zip";

export class ApiError extends Error {
  constructor(status, error) {
    super(error);
    this.status = status;
  }
}
function check(ok, status = 400, error = "invalid_request") {
  if (!ok) throw new ApiError(status, error);
}
function receipt(row, code = 200) {
  return Response.json({ id: row.id, status: row.status }, { status: code });
}

// Require a small, fixed set of fields. Ignore neither embedded paths nor
// undocumented settings. Uploads use the separate streaming endpoint.
async function readJson(req, required, optional = []) {
  check(/^application\/json(?:\s*;|$)/i.test(req.headers.get("Content-Type") || "") && req.body);
  check(!req.headers.has("Content-Encoding"));
  check(Number(req.headers.get("Content-Length")) <= 4096, 413, "too_large");
  const stream = req.body.getReader();
  const buffer = new Uint8Array(4096);
  let offset = 0;
  for (;;) {
    const { done, value } = await stream.read();
    if (done) break;
    if (offset + value.byteLength > buffer.length) {
      await stream.cancel();
      throw new ApiError(413, "too_large");
    }
    buffer.set(value, offset);
    offset += value.byteLength;
  }
  let doc;
  try {
    doc = JSON.parse(new TextDecoder("utf-8", {fatal:true}).decode(buffer.subarray(0,offset)));
  } catch {
    throw new ApiError(400, "invalid_request");
  }
  check(doc && typeof doc === "object" && !Array.isArray(doc) &&
        required.every(k => Object.hasOwn(doc,k)) &&
        Object.keys(doc).every(k => required.includes(k) || optional.includes(k)));
  return doc;
}

async function reserve(req, { DB:db, D1_PREVIEW_STORAGE:preview }, user, now) {
  const { size, sha256 } = await readJson(req, ["sha256", "size"]);
  check(Number.isSafeInteger(size) && size > 0 && typeof sha256 === "string" && SHA.test(sha256));
  check(size <= MAX, 413, "too_large");
  // Expire abandoned tickets before checking the open-count limit. Keep the
  // consumed quota for the full rolling 24 hours even after a failed attempt.
  await db.prepare("UPDATE submissions SET status='expired' WHERE creator=? AND status='uploading' AND due<=?")
    .bind(user.id,now).run();
  const id = crypto.randomUUID().replaceAll("-", "");
  const byteLimit = preview === "1" ? 128 * 1024 * 1024 : 8000000000;
  const objectLimit = preview === "1" ? 128 : 5000;
  const inserted = await db.prepare(`
    INSERT INTO submissions(id,creator,sha256,size,created,status,due)
      SELECT ?1,?2,?3,?4,?5,'uploading',?6
      FROM submission_capacity WHERE singleton=1
        AND bytes+?4<=?8 AND objects<?9
        AND (SELECT count(*) FROM submissions WHERE creator=?2 AND created>?7)<3
        AND (SELECT count(*) FROM submissions WHERE creator=?2 AND status IN ('uploading','receiving','pending'))<3
      ON CONFLICT DO NOTHING RETURNING id,status`)
    .bind(id,user.id,sha256,size,now,now+RESERVATION,now-DAY,byteLimit,objectLimit).first();
  if (inserted) return receipt(inserted,201);

  const previous = await db.prepare(`
    SELECT id,status,size FROM submissions WHERE creator=? AND sha256=?
    AND status IN ('uploading','receiving','pending','approved')`).bind(user.id,sha256).first();
  if (previous) {
    check(previous.size === size,409,"conflict");
    check(previous.status !== "receiving",409,"upload_in_progress");
    return receipt(previous);
  }
  const cap = await db.prepare("SELECT bytes,objects FROM submission_capacity WHERE singleton=1").first();
  check(cap && cap.bytes + size <= byteLimit && cap.objects < objectLimit,503,"capacity");
  const limits=await usage(db,user,now,preview,false);
  throw new ApiError(429, limits.used>=3 ? "daily_limit" : "pending_limit");
}

function intact(object,row) {
  const sum = object?.checksums?.sha256;
  return object?.size === row.size && sum?.byteLength === 32 &&
    Array.from(new Uint8Array(sum), n => n.toString(16).padStart(2,"0")).join("") === row.sha256;
}

async function upload(req, { DB:db, BUCKET:bucket }, user, id, now) {
  const row = await db.prepare("SELECT id,size,sha256,status,due FROM submissions WHERE id=? AND creator=?")
    .bind(id,user.id).first();
  check(row,404,"not_found");
  check(req.body && !req.headers.has("Content-Encoding") &&
        /^application\/(zip|octet-stream)(?:\s*;|$)/i.test(req.headers.get("Content-Type") || ""));
  check(req.headers.get("Content-Length") === String(row.size));
  if (row.status === "pending" || row.status === "approved") return receipt(row);
  check(row.status !== "receiving",409,"upload_in_progress");
  check(row.status === "uploading" && row.due > now,410,"expired");

  // Single winner, even if multiple PUTs race. R2 receives the original
  // fixed-length request stream and validates its SHA-256 on write.
  const won = await db.prepare(`UPDATE submissions SET status='receiving',due=? WHERE
    id=? AND creator=? AND status='uploading' AND due>? RETURNING id`)
    .bind(now+3600,id,user.id,now).first();
  check(won,409,"conflict");
  const key = storageKey(id);
  let object;
  try {
    object = await bucket.put(key,req.body,{
      onlyIf:{ etagDoesNotMatch:"*" }, sha256:row.sha256,
      httpMetadata:{contentType:"application/zip", cacheControl:"private, no-store"}
    });
  } catch {
    // If storage confirmed the bytes before the caller lost its connection,
    // recover the exact object. Never overwrite a previously reserved key.
    object = await bucket.head(key);
  }
  if (!intact(object,row)) {
    await db.prepare("UPDATE submissions SET status='failed',due=? WHERE id=? AND status='receiving'")
      .bind(now,id).run();
    throw new ApiError(422,"invalid_upload");
  }
  const pending = await db.prepare(`UPDATE submissions SET status='pending',due=? WHERE
    id=? AND status='receiving' RETURNING id,status`).bind(now+30*DAY,id).first();
  if (!pending) {
    await bucket.delete(key);
    throw new ApiError(410,"expired");
  }
  return receipt(pending);
}

async function list(params,db,user,review,now) {
  check([...params.keys()].every(k => k === "limit" || k === "cursor" || (review && k === "status")));
  const status = params.get("status") ?? "pending";
  check(["pending","approved"].includes(status));
  const limit = Number(params.get("limit") ?? 20);
  const cursor = params.get("cursor");
  check(Number.isInteger(limit) && limit >= 1 && limit <= 50);
  check(!cursor || /^\d{1,11}_[a-f0-9]{32}$/.test(cursor));
  const [sec,key] = cursor ? cursor.split("_") : [review ? 0 : 99999999999,""];
  // Oldest first for the desk. Reverse order for a creator's receipt list.
  const proof = `(SELECT phase FROM publications WHERE submission=submissions.id) AS phase, due`;
  const stmt = review ? db.prepare(`SELECT id,sha256,size,status,created,creator,${proof},
      (SELECT digest FROM publications WHERE submission=submissions.id AND rules=1 AND actor=?) AS digest,
      COALESCE(pack_id,'') AS packId, COALESCE(author,'') AS author, COALESCE(version,'') AS version
    FROM submissions WHERE status=? AND (due>? OR EXISTS (SELECT 1 FROM publications
        WHERE submission=submissions.id AND phase IN ('publishing','published','withdrawing')))
      AND NOT EXISTS (SELECT 1 FROM publications WHERE submission=submissions.id AND phase IN ('withdrawn','superseded'))
      AND (created,id)>(?,?)
    ORDER BY created,id LIMIT ?`).bind(user.id,status,now,+sec,key,limit+1)
  : db.prepare(`SELECT id,sha256,size,created,reason,feedback,${proof},
      COALESCE(pack_id,'') AS packId, COALESCE(author,'') AS author, COALESCE(version,'') AS version,
      CASE WHEN status IN ('uploading','receiving','pending') AND due<=? THEN 'expired'
           WHEN status='receiving' THEN 'uploading' ELSE status END AS status
    FROM submissions WHERE creator=? AND (created,id)<(?,?) ORDER BY created DESC,id DESC LIMIT ?`)
    .bind(now,user.id,+sec,key,limit+1);
  const { results } = await stmt.all();
  const items = results.slice(0,limit);
  const last = items.at(-1);
  return Response.json({items,next:results.length > limit ? last.created + "_" + last.id : ""});
}

async function download({ DB:db, BUCKET:bucket },id,now) {
  const row = await db.prepare(`SELECT size,sha256 FROM submissions WHERE id=?
    AND status IN ('pending','approved') AND due>?`).bind(id,now).first();
  check(row,404,"not_found");
  const obj = await bucket.get(storageKey(id));
  check(intact(obj,row),503,"unavailable");
  return new Response(obj.body,{headers:{
    "Content-Type":"application/zip","Content-Length":String(row.size),
    "Content-Disposition":'attachment; filename="' + id + '.zip"'
  }});
}

async function decide(req,db,user,id,now) {
  const {action,sha256,reason="",feedback="",packId="",version="",author="",digest,rules} = await readJson(req,
    ["action","sha256"], ["feedback","reason","packId","version","author","digest","rules"]);
  check(typeof sha256 === "string" && SHA.test(sha256));
  const accepted = action === "approve";
  check(typeof feedback==="string" && [...feedback].length<=300 && (!accepted || feedback==="") &&
    !/[\p{Cc}\p{Cf}\p{Cs}\u2028\u2029]/u.test(feedback));
  const attest = digest!==undefined || rules!==undefined;
  check(!attest || (accepted && rules===1 && typeof digest==="string" && SHA.test(digest)));
  async function record(result) {
    if(!attest) return receipt(result);
    // If interrupted after the decision, a repeat must match all original fields.
    const proof=await db.prepare(`INSERT INTO publications(submission,actor,digest,rules,changed)
       SELECT id,?1,?2,1,?3 FROM submissions WHERE id=?4 AND reviewer=?1 AND sha256=?5
         AND status='approved' AND due>?3
       ON CONFLICT(submission) DO UPDATE SET rules=1 WHERE actor=?1 AND digest=?2 AND rules=1
       RETURNING submission`).bind(user.id,digest,now,id,sha256).first();
    check(proof,409,"conflict");
    return Response.json({id,status:"approved",rules:1});
  }
  const state = accepted ? "approved" : "rejected";
  check(accepted ? reason === "" : action === "reject" && ["rights","metadata","content","other"].includes(reason));
  const key = edition(packId,version,author);
  check(key || (!accepted && packId === "" && version === "" && author === ""));
  // The desktop checks the digest of the real ZIP, not the uploader's title.
  // D1 applies the decision, immutable owner check and audit row atomically.
  const changed = await db.prepare(`
    UPDATE submissions SET status=?1,reviewer=?2,decision_at=?3,reason=?4,feedback=?12,
      pack_id=?5,version=?6,version_key=?7,author=?8,due=?9
    WHERE id=?10 AND sha256=?11 AND status='pending' AND due>?3
      AND (?1='rejected' OR NOT EXISTS (
         SELECT 1 FROM submission_owners o WHERE o.pack_id=?5 AND
           (o.creator IS NULL OR o.creator<>submissions.creator OR o.author<>?8 OR o.version_key>=?7)
      )) RETURNING id,status`)
    .bind(state,user.id,now,reason,packId,version,key,author,now+7*DAY,id,sha256,feedback).first();
  if (changed) return record(changed);
  const row = await db.prepare("SELECT * FROM submissions WHERE id=?").bind(id).first();
  check(row,404,"not_found");
  check(row.sha256 === sha256,409,"conflict");
  if (row.status === "pending") {
    check(row.due > now,410,"expired");
    throw new ApiError(409,"owner_conflict");
  }
  check(row.status === state && row.reviewer === user.id && row.reason === reason && row.feedback === feedback &&
        row.pack_id === packId && row.author === author && row.version === version,409,"conflict");
  return record(row);
}

async function usage(db,user,now,preview,admin) {
  const stats=await db.prepare(`SELECT COUNT(*) AS used, COALESCE(MIN(created)+86400,0) AS retryAt
    FROM submissions WHERE creator=? AND created>?`).bind(user.id,now-DAY).first();
  const {pending}=await db.prepare(`SELECT COUNT(*) AS pending FROM submissions
    WHERE creator=? AND status IN ('uploading','receiving','pending') AND due>?`).bind(user.id,now).first();
  const {bytes,objects}=await db.prepare("SELECT bytes,objects FROM submission_capacity WHERE singleton=1").first();
  const maxBytes=preview==="1"?128*1024*1024:8000000000,maxCount=preview==="1"?128:5000;
  const free=objects>=maxCount?0:Math.min(MAX,Math.max(0,maxBytes-bytes));
  const data={...stats,pending,free};
  if(admin) {
    const summary=await db.prepare(`SELECT COUNT(*) AS waiting,COALESCE(MIN(created),0) AS oldest
      FROM submissions WHERE status='pending' AND due>?`).bind(now).first();
    const ready=await db.prepare(`SELECT COUNT(*) AS ready,COALESCE(MIN(s.due),0) AS deadline
      FROM submissions s LEFT JOIN publications p ON p.submission=s.id
      WHERE s.status='approved' AND s.due>? AND (p.phase IS NULL OR p.phase IN ('ready','publishing'))`).bind(now).first();
    const live=await db.prepare("SELECT COUNT(*) AS live FROM publications WHERE phase='published'").first();
    Object.assign(data,{bytes,objects,maxBytes,maxCount,...summary,...ready,...live});
  }
  return data;
}

export async function route(req,env,user,now,readPublicGallery) {
  const { pathname:path, searchParams:query } = new URL(req.url);
  if (path==="/v1/usage" && req.method==="GET")
    return Response.json(await usage(env.DB,user,now,env.D1_PREVIEW_STORAGE,user.admin===true));
  if (path === "/v1/submissions") {
    if (req.method === "POST") return reserve(req,env,user,now);
    if (req.method === "GET") return list(query,env.DB,user,false,now);
  }
  const ticket = path.match(/^\/v1\/submissions\/([a-f0-9]{32})\/content$/);
  if (ticket && req.method === "PUT") return upload(req,env,user,ticket[1],now);
  if (path === "/v1/review" || path.startsWith("/v1/review/")) {
    check(user.admin === true,403,"forbidden");
    if (path === "/v1/review" && req.method === "GET") return list(query,env.DB,user,true,now);
    const job = path.match(/^\/v1\/review\/([a-f0-9]{32})\/(content|decision|publication)$/);
    if (job?.[2]==="publication" && req.method==="POST") {
      const body=await readJson(req,["action","operation","sha256","digest","creator","packId","version"],["head"]);
      return transition(env.DB,user,job[1],now,body,check,readPublicGallery);
    }
    if (job?.[2] === "content" && req.method === "GET") return download(env,job[1],now);
    if (job?.[2] === "decision" && req.method === "POST") return decide(req,env.DB,user,job[1],now);
  }
  throw new ApiError(404,"not_found");
}

export async function sweep({ DB:db, BUCKET:bucket },now) {
  // Bounded cron work. Expire entries before deleting, then release capacity
  // only once deletion succeeded. Retried deletes are safe after any failure.
  await db.prepare(`UPDATE submissions SET status='expired' WHERE id IN (
    SELECT id FROM submissions WHERE removed IS NULL AND due<=?
      AND status IN ('uploading','receiving','pending') ORDER BY due LIMIT 100)`).bind(now).run();
  const {results} = await db.prepare(`SELECT id FROM submissions WHERE removed IS NULL
    AND due<=? AND status IN ('failed','expired','approved','rejected') ORDER BY due LIMIT 100`)
    .bind(now).all();
  if (results.length) {
    await bucket.delete(results.map(row => storageKey(row.id)));
    await db.prepare(`UPDATE submissions SET removed=? WHERE removed IS NULL AND id IN
      (SELECT value FROM json_each(?))`).bind(now,JSON.stringify(results.map(r=>r.id))).run();
  }
  await db.prepare(`DELETE FROM submissions WHERE id IN (
    SELECT id FROM submissions WHERE removed IS NOT NULL AND removed<?
    AND NOT EXISTS (SELECT 1 FROM publications WHERE submission=submissions.id AND phase IN ('published','withdrawing'))
    LIMIT 200)`).bind(now-90*DAY).run();
  await db.prepare(`DELETE FROM submission_events WHERE sequence IN (
    SELECT sequence FROM submission_events WHERE at<? LIMIT 500)`).bind(now-180*DAY).run();
}
