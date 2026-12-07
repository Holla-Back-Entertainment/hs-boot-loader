// FM-1 Rack engines on a D.S.B card. The rules mirror the rack's own loader (engine-bank.h). No DOM.
import { canManageOs, detectCard } from './card.js';
import { getDir, getFile, list, remove, writeEntry, writeFile } from './fs.js';
import { entryChunks, pathError, readZip, UserError } from './zip.js';

export const ENGINE_DIR = 'HS-OS/FM1 Engines';
const LIST = `${ENGINE_DIR}/engines.txt`;
export const SLOTS = 62; // the library holds 64, two of them built in

const validName = (name) => {
  const bytes = new TextEncoder().encode(name).length;
  return bytes >= 6 && bytes <= 240 && !/^[.#]|[/\\\r\n\t\0]/.test(name) && /\.fm1x$/i.test(name) && !pathError(name);
};

export const hasRack = async (root, info) => canManageOs(info) && !!await getDir(root, 'HS-OS');

/** used: listed lines. names: lower-cased names that are listed or already in the folder. */
export async function readRack(root) {
  const file = await getFile(root, LIST);
  const old = new Uint8Array(file ? await file.arrayBuffer() : 0);
  const listed = new TextDecoder().decode(old).split('\n').map((l) => l.replace(/\r$/, ''))
    .filter((l) => l && !l.startsWith('#'));
  const dir = await getDir(root, ENGINE_DIR);
  const files = dir ? (await list(dir)).map(([name]) => name) : [];
  return { old, used: listed.length, names: new Set([...listed, ...files].map((n) => n.toLowerCase())) };
}

/** [{name, file, entry}] from a zip (any folder depth) or one .fm1x file. Nothing is written. */
export async function readEngines(file) {
  if (/\.fm1x$/i.test(file.name)) {
    if (!validName(file.name)) throw new UserError(`"${file.name}" is not a name the rack accepts.`);
    return [{ name: file.name, file, entry: null }];
  }
  const found = new Map();
  for (const entry of await readZip(file)) {
    const name = entry.name.slice(entry.name.lastIndexOf('/') + 1);
    if (entry.dir || !validName(name)) continue;
    if (found.has(name.toLowerCase())) throw new UserError(`The zip holds two engines called "${name}".`);
    found.set(name.toLowerCase(), { name, file, entry });
  }
  if (!found.size) throw new UserError('No .fm1x engines in that zip.');
  return [...found.values()].sort((a, b) => a.name.localeCompare(b.name));
}

/** The first 20 bytes. A zip entry is unpacked to the end, so a damaged one throws here. */
async function head({ file, entry }) {
  if (!entry) return new Uint8Array(await file.slice(0, 20).arrayBuffer());
  const out = new Uint8Array(20);
  let at = 0;
  for await (const chunk of entryChunks(file, entry)) {
    const part = chunk.subarray(0, 20 - at);
    out.set(part, at);
    at += part.length;
  }
  return out.subarray(0, at);
}

// ELF magic, 64-bit class, machine 0x00B7 (AArch64) little-endian.
const isArm64 = (b) => b.length === 20 && b[0] === 0x7f && b[1] === 0x45 && b[2] === 0x4c && b[3] === 0x46
  && b[4] === 2 && b[18] === 0xb7 && b[19] === 0;

/** Adds engines to the card. Every one is checked first; engines.txt is written last. */
export async function installEngines(root, engines) {
  for (const engine of engines) {
    if (!isArm64(await head(engine))) {
      throw new UserError(`"${engine.name}" is not a 64-bit ARM engine. Nothing was written.`);
    }
  }
  // Read the card now: it may have changed since the page drew it.
  if (!await hasRack(root, await detectCard(root))) throw new UserError('This card has no D.S.B rack. Nothing was written.');
  const rack = await readRack(root);
  const clash = engines.find((e) => rack.names.has(e.name.toLowerCase()));
  if (clash) throw new UserError(`"${clash.name}" is already on the card. Nothing was written.`);
  if (rack.used + engines.length > SLOTS) {
    throw new UserError(`The rack has room for ${Math.max(0, SLOTS - rack.used)} more. Nothing was written.`);
  }
  const made = [];
  try {
    for (const { name, file, entry } of engines) {
      const path = `${ENGINE_DIR}/${name}`;
      made.push(path);
      await (entry ? writeEntry(root, path, file, entry) : writeFile(root, path, file));
    }
    const newline = rack.old.length && rack.old.at(-1) !== 10 ? '\n' : '';
    await writeFile(root, LIST, new Blob([rack.old, newline, ...engines.map((e) => `${e.name}\n`)]));
  } catch (e) {
    // Unlisted leftovers would count as "already on the card" and could never be added again.
    // ponytail: a card pulled mid-write can still leave one; delete it on a computer.
    for (const path of made) await remove(root, path).catch(() => {});
    throw e;
  }
}
