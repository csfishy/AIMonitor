import { handleAuth, session, cleanupAuth } from "./auth.mjs";
import { ApiError, route, sweep } from "./submissions.mjs";
import { d1Bucket } from "./d1-bucket.mjs";
import { snapshot } from "./publication.mjs";

function storage(env) {
  if (env.D1_PREVIEW_STORAGE === "1") {
    if (env.BUCKET) throw new Error("Ambiguous storage");
    return { DB:env.DB, BUCKET:d1Bucket(env.DB), D1_PREVIEW_STORAGE:"1" };
  }
  if (!env.BUCKET) throw new Error("Missing storage");
  return env;
}

async function dispatch(request,env) {
  const url = new URL(request.url);
  if (url.origin !== env.PUBLIC_ORIGIN ||
      (url.protocol !== "https:" && url.origin !== "http://127.0.0.1:8787"))
    throw new ApiError(403,"untrusted_origin");
  const key = request.headers.get("CF-Connecting-IP") || "unknown";
  if (!(await env.REQUEST_LIMITER.limit({key})).success ||
      (url.pathname === "/v1/auth/start" && !(await env.AUTH_START_LIMITER.limit({key})).success))
    throw new ApiError(429,"rate_limited");
  const oauth = await handleAuth(request,env);
  if (oauth) return oauth;
  if (request.headers.has("Origin")) throw new ApiError(403,"desktop_only");
  const user = await session(request,env);
  if (!user) throw new ApiError(401,"unauthorized");
  return route(request,storage(env),user,Math.floor(Date.now()/1000),()=>snapshot(env));
}

export default {
  async fetch(request,env) {
    let response;
    try {
      response = await dispatch(request,env);
    } catch (err) {
      response = err instanceof ApiError
        ? Response.json({error:err.message},{status:err.status})
        : Response.json({error:"unavailable"},{status:503});
    }
    response.headers.set("Cache-Control","private, no-store");
    response.headers.set("X-Content-Type-Options","nosniff");
    response.headers.set("Referrer-Policy",response.headers.get("Referrer-Policy") || "no-referrer");
    return response;
  },
  async scheduled(_event,env) {
    await Promise.all([cleanupAuth(env),sweep(storage(env),Math.floor(Date.now()/1000))]);
  }
};
