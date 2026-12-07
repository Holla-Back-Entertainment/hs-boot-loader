// What is on this card, and what may be touched. No DOM.
import { getDir, getFile, list, readJson, readText } from './fs.js';
import { isHsBoot, isSampleBoot, isSampleBootTop } from './bootloader.js';
import { pathError, UserError } from './zip.js';

export { isHsBoot };

// menu.h reserves these folder names (stock, sd-access and the two optional built-ins).
export const RESERVED_IDS = ['stock', 'sd-access', 'hs-akai', 'hs-fx', 'hs-manage'];
export const MARK = 'hs-updater'; // content of hs-hidden while a write is unfinished
export const META = 'hs-installed.json';

/** The same rules as good_folder() in menu.c, plus what exFAT can hold. '' = fine. */
export function idError(id, kind) {
  if (!id) return 'Type a folder name.';
  if (!/^[\x20-\x7e]+$/.test(id)) return 'Use plain letters, numbers, spaces, - _ and dots.';
  if (id.startsWith('.')) return 'The name cannot start with a dot.';
  if (kind === 'sampleboot' && id.startsWith('_')) return 'SampleBoot hides names that start with "_".';
  if (id.includes('/')) return 'The name cannot contain a slash.';
  if (id.includes('=')) return 'The name cannot contain "=".';
  if (new TextEncoder().encode(id).length > 63) return 'The name is too long (63 characters at most).';
  if (RESERVED_IDS.includes(id.toLowerCase())) return `"${id}" is reserved by the menu.`;
  const bad = pathError(id);
  return bad ? `Not allowed: ${bad}.` : '';
}

export const slug = (text) => String(text).toLowerCase().replace(/[^a-z0-9._-]+/g, '-')
  .replace(/^[-._]+/, '').slice(0, 63).replace(/[-._]+$/, '');

/** Paths named in `<sha256>  <path>` lines (sha256sum format, as autorun.sh pins them). */
export const parsePins = (text) => [...text.matchAll(/\b[0-9a-f]{64} [ *]([^"'\r\n]+)/g)]
  .map((m) => m[1].trim().replace(/^\.\//, ''));

export function isPinned(info, id) {
  const low = id.toLowerCase();
  return info.pins.some((p) => {
    const path = p.toLowerCase();
    return path.startsWith(`os/${low}/`) || path === `boot/${low}.sh`;
  });
}

export const canManageOs = (info) => ['hsboot', 'custom', 'sampleboot'].includes(info.kind);

/** autorun.json "path" values that are scripts, as menu.c reads them. */
export const jsonScripts = (text) => [...text.matchAll(/"path"\s*:\s*"([^"]*)"/g)].map((m) => m[1])
  .filter((p) => p && p.length < 256 && !p.startsWith('/') && !p.includes('..') && !p.includes('\\') && !/(^|\/)\.(\/|$)/.test(p));

async function foreignLauncher(dir) {
  const json = await readText(dir, 'autorun.json');
  for (const path of json ? jsonScripts(json) : []) {
    if (path !== 'autorun.sh' && await getFile(dir, path)) return true;
  }
  return false;
}

/**
 * kind: hsboot | custom (HS Boot header, pins outside boot/) | sampleboot | unknown (read-only) | empty.
 * layout: '1.3' (autorun/ folder) | '1.4' (card root) | null. prefix: where os/ and boot/ live.
 */
export async function detectCard(root) {
  const info = { kind: 'empty', layout: null, prefix: '', pins: [], installed: null, interrupted: false, reason: '', osDir: 'os', warn: '' };
  const atRoot = await readText(root, 'autorun.sh');
  const inFolder = await readText(root, 'autorun/autorun.sh');
  const unknown = (reason) => Object.assign(info, { kind: 'unknown', reason });

  if (atRoot !== null && root.name === 'autorun') {
    return unknown('This looks like the autorun folder itself. Choose the card, not a folder inside it.');
  }
  // SampleBoot keeps the same layout on both firmwares; its card-root autorun.sh only forwards to the folder.
  if (inFolder !== null && isSampleBoot(inFolder) && !(atRoot !== null && isHsBoot(atRoot))) {
    const warn = atRoot !== null && !isSampleBootTop(atRoot)
      ? 'The autorun.sh at the top of this card is not SampleBoot\'s, so its menu will not appear on firmware 1.4.' : '';
    return Object.assign(info, { kind: 'sampleboot', prefix: 'autorun/', osDir: 'autorun/mods', warn });
  }
  if (atRoot !== null && inFolder !== null) {
    return unknown('This card has two launchers (card root and autorun folder). It is left alone.');
  }
  const text = atRoot ?? inFolder;
  if (text === null) {
    const folder = await getDir(root, 'autorun');
    if (await foreignLauncher(root) || (folder && await foreignLauncher(folder))) {
      return unknown('This card starts something else. It is left alone.');
    }
    return info;
  }
  info.layout = atRoot !== null ? '1.4' : '1.3';
  info.prefix = atRoot !== null ? '' : 'autorun/';
  info.osDir = `${info.prefix}os`;
  if (!isHsBoot(text)) {
    return unknown('This card runs a launcher that is not HS Boot (for example a custom D.S.B card). It is shown read-only so nothing breaks.');
  }
  info.pins = parsePins(text);
  info.kind = info.pins.some((p) => !p.startsWith('boot/') || p.includes('..')) ? 'custom' : 'hsboot';
  const meta = await readJson(root, `${info.prefix}${META}`);
  info.installed = typeof meta?.loader === 'string' ? meta : null;
  info.interrupted = !await getFile(root, `${info.prefix}autorun.check`);
  return info;
}

const firstLines = (text) => (text ?? '').replace(/^﻿/, '').split('\n').slice(0, 2).map((l) => l.trim());

/** The card's OS folders, named the way its boot menu names them. */
export async function listOses(root, info) {
  const os = await getDir(root, info.osDir);
  if (!os) return [];
  const out = [];
  for (const [id, dir] of await list(os)) {
    const sampleboot = info.kind === 'sampleboot';
    if (dir.kind !== 'directory' || id.startsWith('.') || (sampleboot && id.startsWith('_'))) continue;
    const json = sampleboot ? null : await readJson(dir, 'os.json');
    const [record, sub] = sampleboot ? [] : firstLines(await readText(dir, 'dsb-record.txt'));
    const [sample] = firstLines(await readText(dir, 'sampleboot.txt') ?? await readText(dir, 'autorun/sampleboot.txt'));
    const hidden = await readText(dir, 'hs-hidden');
    const meta = await readJson(dir, META);
    out.push({
      id,
      name: record || (typeof json?.name === 'string' && json.name) || sample || id,
      version: sub || (typeof json?.version === 'string' ? json.version : ''),
      pinned: isPinned(info, id),
      hidden: hidden !== null,
      unfinished: hidden?.startsWith(MARK) ?? false,
      meta: typeof meta?.tag === 'string' ? meta : null,
      restorable: !!await getFile(root, `hs-rollback/os/${id}/manifest.json`),
    });
  }
  return out.sort((a, b) => (a.id < b.id ? -1 : 1));
}

export function assertWritableEntry(info, id) {
  if (!canManageOs(info)) throw new UserError('This card is read-only here.');
  if (isPinned(info, id)) throw new UserError(`"${id}" is locked by this card's launcher. It is left alone.`);
}
