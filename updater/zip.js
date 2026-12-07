// Small ZIP reader: central directory + DecompressionStream. Reads through Blob slices.
export const MAX_ENTRY = 500 * 1024 * 1024;
export const LOCK_NAME = '.mpc-sample-deploy.lock'; // the Sample owns it

export class UserError extends Error {}
const fail = (msg) => { throw new UserError(msg); };

/** Why exFAT (or we) cannot hold this relative path, or '' when it is fine. */
export function pathError(path) {
  if (!path) return 'empty name';
  if (path.includes('\\')) return 'backslash in name';
  if (path.startsWith('/')) return 'absolute path';
  if (/^[A-Za-z]:/.test(path)) return 'drive letter';
  for (const part of path.split('/')) {
    if (part === '' || part === '.' || part === '..') return 'unsafe path part';
    if (/[\x00-\x1f\x7f<>:"|?*]/.test(part)) return 'character the card cannot hold';
    if (/[. ]$/.test(part)) return 'name ends in a dot or space';
    if (part.length > 255) return 'name too long';
    if (part.toLowerCase() === LOCK_NAME) return 'reserved lock name';
  }
  return '';
}

const isJunk = (name) => name.split('/').some((p) => p === '__MACOSX' || p === '.DS_Store');
const view = async (blob, from, to) => new DataView(await blob.slice(from, to).arrayBuffer());

/** Returns [{name, dir, size, csize, method, crc, offset}] after validating every entry. */
export async function readZip(blob) {
  const tailStart = Math.max(0, blob.size - 65557);
  const tail = await view(blob, tailStart, blob.size);
  let end = -1;
  for (let i = tail.byteLength - 22; i >= 0; i--) {
    if (tail.getUint32(i, true) === 0x06054b50) { end = i; break; }
  }
  if (end < 0) fail('This is not a zip file, or it is cut short.');
  const count = tail.getUint16(end + 10, true);
  const cdSize = tail.getUint32(end + 12, true);
  const cdOffset = tail.getUint32(end + 16, true);
  const zip64 = end >= 20 && tail.getUint32(end - 20, true) === 0x07064b50;
  if (zip64 || count === 0xffff || cdSize === 0xffffffff || cdOffset === 0xffffffff) fail('Zip64 files are not supported.');
  if (tail.getUint16(end + 4, true) || tail.getUint16(end + 6, true)) fail('Split zips are not supported.');
  if (cdOffset + cdSize > blob.size) fail('The zip is damaged (bad directory).');
  if (cdSize > 32 * 1024 * 1024) fail('The zip has too many files.');

  const cd = await view(blob, cdOffset, cdOffset + cdSize);
  const utf8 = new TextDecoder('utf-8', { fatal: true });
  const entries = [];
  const seen = new Map(); // lower-cased path -> is directory (the card ignores case)
  let at = 0;
  for (let i = 0; i < count; i++) {
    if (at + 46 > cd.byteLength || cd.getUint32(at, true) !== 0x02014b50) fail('The zip is damaged (bad entry).');
    const madeBy = cd.getUint16(at + 4, true) >> 8;
    const flags = cd.getUint16(at + 8, true);
    const method = cd.getUint16(at + 10, true);
    const crc = cd.getUint32(at + 16, true);
    const csize = cd.getUint32(at + 20, true);
    const size = cd.getUint32(at + 24, true);
    const nameLen = cd.getUint16(at + 28, true);
    const skip = cd.getUint16(at + 30, true) + cd.getUint16(at + 32, true);
    const mode = cd.getUint32(at + 38, true) >>> 16;
    const offset = cd.getUint32(at + 42, true);
    if (at + 46 + nameLen > cd.byteLength) fail('The zip is damaged (bad name).');
    let name;
    try {
      name = utf8.decode(new Uint8Array(cd.buffer, cd.byteOffset + at + 46, nameLen));
    } catch { fail('A file name in the zip is not UTF-8.'); }
    at += 46 + nameLen + skip;
    if (isJunk(name)) continue;

    const dir = name.endsWith('/');
    if (dir) name = name.slice(0, -1);
    const bad = pathError(name);
    if (bad) fail(`Unsafe zip: "${name}" (${bad}).`);
    if (flags & 1) fail('Password-protected zips are not supported.');
    if (size === 0xffffffff || csize === 0xffffffff || offset === 0xffffffff) fail('Zip64 files are not supported.');
    if (madeBy === 3 && (mode & 0xf000) === 0xa000) fail(`"${name}" is a link; the card cannot hold links.`);
    if (!dir && method !== 0 && method !== 8) fail(`"${name}" uses an unsupported compression.`);
    if (size > MAX_ENTRY) fail(`"${name}" is over 500 MB. Copy this release to the card by hand.`);
    if (offset + 30 + csize > blob.size) fail('The zip is damaged (data out of range).');
    const key = name.toLowerCase();
    if (seen.has(key) && !(dir && seen.get(key))) fail(`The zip holds "${name}" twice.`);
    seen.set(key, dir);
    entries.push({ name, dir, size, csize, method, crc, offset });
  }
  for (const key of seen.keys()) {
    const parts = key.split('/');
    for (let i = 1; i < parts.length; i++) {
      if (seen.get(parts.slice(0, i).join('/')) === false) fail(`The zip uses "${key}" as both a file and a folder.`);
    }
  }
  return entries;
}

const CRC = Uint32Array.from({ length: 256 }, (_, n) => {
  let c = n;
  for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
  return c >>> 0;
});

/** Yields the entry's bytes in chunks; throws when size or CRC is wrong. */
export async function* entryChunks(blob, e) {
  const head = await view(blob, e.offset, e.offset + 30);
  if (head.getUint32(0, true) !== 0x04034b50) fail(`The zip is damaged at "${e.name}".`);
  const start = e.offset + 30 + head.getUint16(26, true) + head.getUint16(28, true);
  if (start + e.csize > blob.size) fail(`The zip is cut short at "${e.name}".`);
  let stream = blob.slice(start, start + e.csize).stream();
  if (e.method === 8) stream = stream.pipeThrough(new DecompressionStream('deflate-raw'));
  const reader = stream.getReader();
  let crc = 0xffffffff;
  let total = 0;
  try {
    for (;;) {
      let step;
      try { step = await reader.read(); } catch { fail(`"${e.name}" will not unpack.`); }
      if (step.done) break;
      total += step.value.length;
      if (total > e.size) fail(`"${e.name}" is bigger than the zip says.`);
      for (const b of step.value) crc = CRC[(crc ^ b) & 255] ^ (crc >>> 8);
      yield step.value;
    }
  } finally {
    reader.cancel().catch(() => {}); // no-op when finished; frees the stream otherwise
  }
  if (total !== e.size || ((crc ^ 0xffffffff) >>> 0) !== e.crc) fail(`"${e.name}" is damaged (checksum).`);
}

/** Small entries only (scripts, json). */
export async function entryText(blob, e) {
  if (e.size > 1024 * 1024) fail(`"${e.name}" is too big to be a text file.`);
  const parts = [];
  for await (const c of entryChunks(blob, e)) parts.push(c);
  return new Blob(parts).text();
}

/** Unpacks every file once and throws on the first bad one. Run before writing anything. */
export async function verifyEntries(blob, entries) {
  for (const e of entries) {
    if (e.dir) continue;
    for await (const _ of entryChunks(blob, e)) { /* checked as it streams */ }
  }
}
