// Offline import for a trusted pair of files from the same public gallery commit.
import { readFileSync, writeFileSync } from "node:fs";
import { createHash } from "node:crypto";
import { edition } from "./identity.mjs";

export function seed(registry,catalogBytes) {
  const owners = registry?.owners;
  if (registry?.schemaVersion !== 1 || !owners || Array.isArray(owners) || typeof owners !== "object" ||
      registry.catalogSha256 !== createHash("sha256").update(catalogBytes).digest("hex"))
    throw Error("Catalog and registry mismatch");
  const catalog = JSON.parse(new TextDecoder("utf-8",{fatal:true}).decode(catalogBytes));
  if (!Array.isArray(catalog?.companions)) throw Error("Missing catalog");
  for (const entry of catalog.companions) {
    if (!Object.hasOwn(owners,entry.id) || owners[entry.id].author !== entry.author ||
        owners[entry.id].version !== entry.version) throw Error("Unverified catalog entry");
  }
  return Object.entries(owners).map(([id,{version,author}]) => {
    const order = edition(id,version,author);
    if (!order) throw Error("Invalid owner metadata");
    const credit = Buffer.from(author).toString("hex");
    return "INSERT OR IGNORE INTO submission_owners(pack_id,creator,author,version,version_key) " +
           "VALUES('" + id + "',NULL,CAST(X'" + credit + "' AS TEXT),'" + version + "','" + order + "');";
  }).join("\n") + "\n";
}

if (import.meta.main) {
  const [, , owners,catalog,output] = process.argv;
  if (!output) throw Error("Usage: node seed-owners.mjs registry.json catalog.json seed.local.sql");
  writeFileSync(output,seed(JSON.parse(readFileSync(owners,"utf8")),readFileSync(catalog)),{flag:"wx"});
}
