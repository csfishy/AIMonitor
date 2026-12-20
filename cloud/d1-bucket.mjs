// Opt-in private D1 preview. One incoming file at a time per claimed ticket.
// Staged parts stay invisible until the caller atomically promotes the ticket.
// D1's JS binding converts BLOBs to numeric arrays. Compact base64 keeps each
// query below the row limit without building million-element JS arrays.
const CHUNK = 1024 * 1024;
function idOf(key) {
  const id = /^inbox\/([0-9a-f]{32})\.zip$/.exec(key)?.[1];
  if (!id) throw Error("Invalid object key");
  return id;
}

export function d1Bucket(db) {
  return {
    async put(key,stream,options) {
      const id = idOf(key);
      const row = await db.prepare("SELECT size,sha256 FROM submissions WHERE id=? AND status='receiving'")
        .bind(id).first();
      if (!row || row.sha256 !== options.sha256 || options.onlyIf.etagDoesNotMatch !== "*") return null;
      const digest = typeof crypto.DigestStream === "function" ? new crypto.DigestStream("SHA-256") : null;
      const writer = digest?.getWriter();
      // Node's Web Crypto lacks the Workers DigestStream extension.
      const local = digest ? null : new Uint8Array(row.size);
      const chunk = new Uint8Array(CHUNK);
      const reader = stream.getReader();
      let filled = 0, total = 0, part = 0;
      try {
        for (;;) {
          const {value,done} = await reader.read();
          if (done) break;
          if (total + value.byteLength > row.size) throw Error("Length mismatch");
          if (writer) await writer.write(value);
          else local.set(value,total);
          for (let offset = 0; offset < value.length;) {
            const length = Math.min(CHUNK-filled,value.length-offset);
            chunk.set(value.subarray(offset,offset+length),filled);
            offset += length;
            filled += length;
            total += length;
            if (filled === CHUNK || total === row.size) {
              if (!part && (filled < 4 || chunk[0] !== 80 || chunk[1] !== 75 ||
                  chunk[2] !== 3 || chunk[3] !== 4)) throw Error("Expected ZIP");
              const inserted = await db.prepare(
                "INSERT INTO submission_parts(submission,part,payload) SELECT id,?,? FROM submissions " +
                "WHERE id=? AND status='receiving' RETURNING part")
                .bind(part++,chunk.subarray(0,filled).toBase64(),id).first();
              if (!inserted) throw Error("Expired upload");
              filled = 0;
            }
          }
        }
      } finally {
        if (writer) await writer.close();
        reader.releaseLock();
      }
      const sha256 = digest ? await digest.digest : await crypto.subtle.digest("SHA-256",local);
      if (total !== row.size || new Uint8Array(sha256).toHex() !== row.sha256) throw Error("Digest mismatch");
      return {size:total,checksums:{sha256}};
    },
    // Never recover an interrupted write by assuming the staged parts are valid.
    async head() { return null; },
    async get(key) {
      const id = idOf(key);
      const row = await db.prepare("SELECT size,sha256 FROM submissions WHERE id=? AND status IN ('pending','approved')")
        .bind(id).first();
      if (!row) return null;
      let part = 0, offset = 0;
      const body = new ReadableStream({
        async pull(controller) {
          const record = await db.prepare("SELECT payload FROM submission_parts WHERE submission=? AND part=?")
            .bind(id,part++).first();
          if (!record) throw Error("Missing part");
          const bytes = Uint8Array.fromBase64(record.payload);
          if (bytes.length !== Math.min(CHUNK,row.size-offset)) throw Error("Invalid part");
          controller.enqueue(bytes);
          offset += bytes.length;
          if (offset === row.size) controller.close();
        }
      });
      // The review client always hashes the complete body again before use.
      const checksums = {sha256:Uint8Array.fromHex(row.sha256).buffer};
      if (typeof FixedLengthStream === "function") {
        const fixed = new FixedLengthStream(row.size);
        void body.pipeTo(fixed.writable).catch(() => {});
        return {size:row.size,checksums,body:fixed.readable};
      }
      return {size:row.size,checksums,body};
    },
    async delete(keys) {
      const ids = [keys].flat().map(idOf);
      await db.prepare("DELETE FROM submission_parts WHERE submission IN (SELECT value FROM json_each(?))")
        .bind(JSON.stringify(ids)).run();
    }
  };
}
