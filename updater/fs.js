// Helpers over FileSystemDirectoryHandle. Paths are '/'-separated and relative.
import { entryChunks, LOCK_NAME, pathError, UserError } from './zip.js';

const missing = (e) => e?.name === 'NotFoundError' || e?.name === 'TypeMismatchError';
const orNull = async (promise) => {
  try { return await promise; } catch (e) { if (missing(e)) return null; throw e; }
};

export async function getDir(root, path, create = false) {
  let dir = root;
  for (const part of path ? path.split('/') : []) {
    dir = await orNull(dir.getDirectoryHandle(part, { create }));
    if (!dir) return null;
  }
  return dir;
}

const split = (path) => {
  const at = path.lastIndexOf('/');
  return [path.slice(0, Math.max(at, 0)), path.slice(at + 1)];
};

export async function getFile(root, path) {
  const [dirPath, name] = split(path);
  const dir = await getDir(root, dirPath);
  const handle = dir && await orNull(dir.getFileHandle(name));
  return handle ? handle.getFile() : null;
}

export const readText = async (root, path) => {
  const file = await getFile(root, path);
  return file && file.size <= 1024 * 1024 ? file.text() : null;
};

export async function readJson(root, path) {
  const text = await readText(root, path);
  if (text === null) return null;
  try { return JSON.parse(text); } catch { return null; }
}

/** The one place bytes reach the card. `data` is a string, Blob or async iterable of chunks. */
export async function writeFile(root, path, data) {
  const bad = pathError(path);
  if (bad) throw new UserError(`Refusing to write "${path}" (${bad}).`);
  const [dirPath, name] = split(path);
  const dir = await getDir(root, dirPath, true);
  if (!dir) throw new UserError(`"${dirPath}" is a file on the card, not a folder.`);
  const handle = await dir.getFileHandle(name, { create: true });
  const out = await handle.createWritable();
  try {
    if (typeof data === 'string' || data instanceof Blob) await out.write(data);
    else for await (const chunk of data) await out.write(chunk);
    await out.close();
  } catch (e) {
    await out.abort().catch(() => {}); // keep the original error
    throw e;
  }
}

export const writeEntry = (root, path, zip, entry) => writeFile(root, path, entryChunks(zip, entry));

export async function copyFile(from, fromPath, to, toPath) {
  const file = await getFile(from, fromPath);
  if (!file) throw new UserError(`"${fromPath}" is missing on the card.`);
  await writeFile(to, toPath, file);
}

export async function remove(root, path, recursive = false) {
  if (path.split('/').includes(LOCK_NAME)) throw new UserError('The lock folder belongs to the Sample.');
  const [dirPath, name] = split(path);
  const dir = await getDir(root, dirPath);
  if (!dir) return;
  await orNull(dir.removeEntry(name, { recursive }));
}

/** [[name, handle]] of a directory. */
export async function list(dir) {
  const out = [];
  for await (const pair of dir.entries()) out.push(pair);
  return out;
}

/** Every file below dir, as relative paths. */
export async function walk(dir, prefix = '') {
  const out = [];
  for (const [name, handle] of await list(dir)) {
    if (name === LOCK_NAME) continue;
    if (handle.kind === 'directory') out.push(...await walk(handle, `${prefix}${name}/`));
    else out.push(prefix + name);
  }
  return out;
}
