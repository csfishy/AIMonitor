// Public v1 names and credits must also be valid Windows pack metadata.
export function edition(packId, version, author) {
  if (typeof packId !== "string" || !/^community\.[a-z0-9][a-z0-9.-]{0,62}$/.test(packId) ||
      packId.endsWith(".") || packId.includes("..") || packId === "community.catalog-v1.json" ||
      /^community\.(aux|nul|prn|con|com\d|lpt\d)(\.|$)/.test(packId)) return null;
  if (typeof version !== "string" ||
      !/^(0|[1-9]\d{0,5})(?:\.(0|[1-9]\d{0,5})){2}$/.test(version) ||
      packId.length - "community.".length + version.length > 68) return null;
  if (typeof author !== "string" || !author.trim() || !author.replace(/[\u200c\u200d]/gu,"").trim() ||
      /[\x00-\x1f\x7f-\x9f\u061c\u200b\u200e\u200f\u2028-\u202e\u2060-\u206f\ud800-\udfff\ufeff]/u.test(author) ||
      new TextEncoder().encode(author).length > 256) return null;
  // Lexical version order without truncating 18-digit version keys in JS.
  return version.split(".").map(x => x.padStart(6,"0")).join("");
}
