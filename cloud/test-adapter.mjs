// Local test helper. Never imported by worker.mjs.
import { DatabaseSync } from "node:sqlite";
import { readFileSync } from "node:fs";

function sqlite(db) {
  return {
    prepare(query) {
      const statement = db.prepare(query);
      function bind(...args) {
        const numbered = query.includes("?1");
        const params = numbered ? [Object.fromEntries(args.map((arg,i) => ["?"+(i+1),arg]))] : args;
        return {
          first: async () => statement.get(...params) ?? null,
          run: async () => ({success:true,meta:statement.run(...params)}),
          all: async () => ({success:true,results:statement.all(...params)})
        };
      }
      return {bind,...bind()};
    },
    async batch(statements) {
      db.exec("BEGIN");
      try {
        const results = await Promise.all(statements.map(s => s.run()));
        db.exec("COMMIT");
        return results;
      } catch (err) {
        db.exec("ROLLBACK");
        throw err;
      }
    }
  };
}

function memoryBucket() {
  const data = new Map();
  return {
    data,
    async put(key,body,options) {
      if (options.onlyIf.etagDoesNotMatch !== "*") throw Error("unsafe put");
      if (data.has(key)) return null;
      const bytes = new Uint8Array(await new Response(body).arrayBuffer());
      const sum = await crypto.subtle.digest("SHA-256",bytes);
      if (Buffer.from(sum).toString("hex") !== options.sha256) throw Error("digest mismatch");
      const object = {size:bytes.length, checksums:{sha256:sum}, body:bytes};
      data.set(key,object);
      return object;
    },
    async head(key) { return data.get(key) ?? null; },
    async get(key) { return data.get(key) ?? null; },
    async delete(keys) { for (const key of [keys].flat()) data.delete(key); }
  };
}

export function fixture() {
  const db = new DatabaseSync(":memory:");
  for (const file of ["auth.sql","schema.sql"]) db.exec(readFileSync(new URL(file,import.meta.url),"utf8"));
  const limiter = {limit:async () => ({success:true})};
  return {
    db, DB:sqlite(db), BUCKET:memoryBucket(), REQUEST_LIMITER:{...limiter}, AUTH_START_LIMITER:{...limiter},
    PUBLIC_ORIGIN:"http://127.0.0.1:8787", ADMIN_GITHUB_ID:"123456789"
  };
}
