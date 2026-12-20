// Only the reviewer can request a transition. Never accept a URL or GitHub credentials.
export async function snapshot(env={}) {
  const repo = "csfishy/AIMonitor-Gallery";
  const headers = {"User-Agent":"AIMonitor-Gallery-Review"};
  async function read(url) {
    // This Workers compatibility date supports manual redirects. Reject 3xx via !ok.
    const requestHeaders={...headers};
    // Authenticate only fixed GitHub API reads. Raw content must always be anonymous.
    if(url.startsWith("https://api.github.com/repos/"+repo+"/") &&
       env.GITHUB_CLIENT_ID && env.GITHUB_CLIENT_SECRET) {
      requestHeaders.Authorization="Basic "+btoa(env.GITHUB_CLIENT_ID+":"+env.GITHUB_CLIENT_SECRET);
    }
    const r = await fetch(url,{headers:requestHeaders,redirect:"manual",cache:"no-store",signal:AbortSignal.timeout(12000)});
    if (!r.ok || +r.headers.get("Content-Length") > 1048576) throw Error("Gallery unavailable");
    const raw=await r.text();
    if(raw.length>1048576) throw Error("Catalog too large");
    return JSON.parse(raw);
  }
  const head=(await read("https://api.github.com/repos/"+repo+"/git/ref/heads/main")).object.sha;
  if(!/^[0-9a-f]{40}$/.test(head)) throw Error("Bad head");
  const doc=await read("https://raw.githubusercontent.com/"+repo+"/"+head+"/community/catalog-v1.json");
  if(doc.schemaVersion!==1 || doc.collection!=="community" || !Number.isSafeInteger(doc.catalogVersion) ||
     doc.catalogVersion<1 || !Array.isArray(doc.companions) || doc.companions.length>512)
    throw Error("Bad catalog");
  async function released(item) {
    if(!/^community-[a-z0-9.-]+$/.test(item.release)) return false;
    const info=await read("https://api.github.com/repos/"+repo+"/releases/tags/"+item.release);
    return !info.draft && !info.prerelease && info.tag_name===item.release &&
      info.assets?.some(a=>a.name===item.file && a.size===item.size && a.digest==="sha256:"+item.sha256);
  }
  return {head,doc,released};
}

export async function transition(db,user,id,now,body,check,read=snapshot) {
  const {action,sha256,digest,creator,packId,version,head,operation}=body;
  check(user.admin===true,403,"forbidden");
  check(["preview","begin","finish"].includes(action) && ["publish","withdraw"].includes(operation));
  const row=await db.prepare(`SELECT s.*,p.digest,p.rules,p.actor,p.phase,p.base,p.last_catalog
    FROM submissions s JOIN publications p ON p.submission=s.id
    JOIN submission_owners o ON o.pack_id=s.pack_id AND o.creator=s.creator AND o.author=s.author
    WHERE s.id=? AND s.status='approved' AND (s.version_key=o.version_key OR p.phase IN ('published','withdrawing'))`)
    .bind(id).first();
  check(row && row.actor===user.id && row.rules===1 && row.sha256===sha256 && row.digest===digest &&
    row.creator===creator && row.pack_id===packId && row.version===version,409,"conflict");
  const remove=operation==="withdraw";
  const active=remove?"withdrawing":"publishing", done=remove?"withdrawn":"published";
  check(row.phase===active || row.phase===done || row.phase===(remove?"published":"ready"),409,"conflict");
  if(!remove && row.phase==="ready") check(row.due>now,410,"expired");
  const live=await read();
  const matches=live.doc.companions.filter(i=>i.id===packId);
  check(matches.length<=1 && live.doc.catalogVersion>=row.last_catalog,409,"conflict");
  const item=matches[0];
  const identical=item && item.version===version && item.author===row.author && item.sha256===digest &&
    item.approved===true && item.official===false && item.builtin===false;
  const slug=packId.slice("community.".length);
  let released=false;
  if(!remove && identical && item.release==="community-"+slug+"-v"+version && item.file===slug+".aimon-pet"){
    try { released=await live.released(item); } catch { /* A draft may not yet be visible. */ }
  }
  const complete=remove ? !item && live.doc.catalogVersion>row.last_catalog : released;
  if(action==="preview"){
    check(!remove || identical || (row.phase===active && complete),409,"conflict");
    return Response.json({id,head:live.head,previous:item?.version??"",phase:row.phase,catalog:live.doc.catalogVersion,released});
  }
  if(action==="begin"){
    check(live.head===head && (!remove || identical || (row.phase===active && complete)),409,"conflict");
    check(row.phase!==done && (remove || row.due>now),409,"conflict");
  } else {
    check(complete && (row.phase===active || row.phase===done),409,"conflict");
    if(row.phase===done) return Response.json({id,phase:done});
  }
  const phase=action==="begin"?active:done;
  const result=await db.prepare(`UPDATE publications SET phase=?1,base=?2,changed=?3,
    last_catalog=CASE WHEN ?1 IN ('published','withdrawn') THEN ?4 ELSE last_catalog END
    WHERE submission=?5 AND phase=?6 AND actor=?7 AND digest=?8
    AND EXISTS (SELECT 1 FROM submissions s JOIN submission_owners o ON o.pack_id=s.pack_id
      WHERE s.id=?5 AND o.creator=s.creator AND o.author=s.author AND (s.version_key=o.version_key OR ?9=1))
    AND (?1 NOT IN ('publishing','withdrawing') OR NOT EXISTS (SELECT 1 FROM publications other WHERE other.submission<>?5
      AND other.phase IN ('publishing','withdrawing') AND other.changed>?10))
    AND (?1 NOT IN ('publishing','withdrawing') OR changed<=?10 OR phase NOT IN ('publishing','withdrawing'))
    RETURNING submission`).bind(phase,live.head,now,live.doc.catalogVersion,id,row.phase,user.id,digest,+remove,now-300).first();
  check(result,409,"conflict");
  return Response.json({id,phase});
}
