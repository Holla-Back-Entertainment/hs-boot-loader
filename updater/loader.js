// Install, update and restore the HS Boot loader itself. autorun.check is always written last:
// until then the firmware rejects the card and stock boots.
import { detectCard, isHsBoot, META, parsePins } from './card.js';
import { copyFile, getDir, getFile, readJson, remove, writeEntry, writeFile } from './fs.js';
import { entryText, readZip, UserError, verifyEntries } from './zip.js';

const BACK = 'hs-rollback/loader';
const END = ['autorun.sh', 'autorun.check'];
const allowed = (rel) => [...END, 'autorun.json', 'dsb-boot.conf', 'os/README.txt'].includes(rel)
  || (rel.startsWith('boot/') && !rel.endsWith('.log'));

export async function sha256(blob) {
  const hash = await crypto.subtle.digest('SHA-256', await blob.arrayBuffer());
  return [...new Uint8Array(hash)].map((b) => b.toString(16).padStart(2, '0')).join('');
}

/** Checks the download and returns what would be written, with paths relative to the card root. */
export async function planLoader(zip, release, layout) {
  if (await sha256(zip) !== String(release.sha256).toLowerCase()) {
    throw new UserError('The download does not match its checksum. Nothing was written.');
  }
  const prefix = layout === '1.3' ? 'autorun/' : '';
  const entries = await readZip(zip);
  const files = entries.filter((e) => !e.dir && e.name.startsWith(prefix) && allowed(e.name.slice(prefix.length)))
    .map((entry) => ({ rel: entry.name.slice(prefix.length), entry }));
  const byName = new Map(files.map((f) => [f.rel, f.entry]));
  if (![...END, 'autorun.json'].every((n) => byName.has(n))) {
    throw new UserError(`This release is not a ${layout} HS Boot card. Nothing was written.`);
  }
  const script = await entryText(zip, byName.get('autorun.sh'));
  if (!isHsBoot(script) || parsePins(script).some((p) => !p.startsWith('boot/'))) {
    throw new UserError('This release is not a plain HS Boot loader. Nothing was written.');
  }
  await verifyEntries(zip, files.map((f) => f.entry));
  return { zip, prefix, files, pins: parsePins(script) };
}

function assertPlain(info, layout) {
  if (info.kind === 'custom') throw new UserError('This is a custom card. Its loader is never changed here.');
  if (info.kind === 'sampleboot') throw new UserError('This card runs SampleBoot. HS Boot is not installed over it.');
  if (info.kind === 'unknown') throw new UserError(info.reason);
  if (info.layout && info.layout !== layout) throw new UserError(`This card uses the ${info.layout} layout.`);
}

export async function installLoader(root, zip, release, layout) {
  const info = await detectCard(root); // fresh look: the card may have changed since the page drew it
  assertPlain(info, layout);
  const plan = await planLoader(zip, release, layout);
  const { prefix } = plan;

  const files = [];
  for (const f of plan.files) {
    if (f.rel === 'dsb-boot.conf' && await getFile(root, prefix + f.rel)) continue; // the user's theme
    files.push(f);
  }

  // Back up unless an earlier write was cut off (the card is a mix then; keep the older backup).
  if (!(info.kind === 'hsboot' && info.interrupted)) {
    const replaced = [];
    const added = [];
    for (const rel of [...files.map((f) => f.rel), META]) {
      (await getFile(root, prefix + rel) ? replaced : added).push(rel);
    }
    if (replaced.length) {
      await remove(root, BACK, true);
      for (const rel of replaced) await copyFile(root, prefix + rel, root, `${BACK}/files/${rel}`);
      await writeFile(root, `${BACK}/manifest.json`,
        JSON.stringify({ layout, from: info.installed?.loader ?? null, replaced, added }));
    }
  }

  await remove(root, `${prefix}autorun.check`);
  for (const f of files.filter((x) => !END.includes(x.rel))) await writeEntry(root, prefix + f.rel, zip, f.entry);
  await getDir(root, `${prefix}os`, true);
  await writeFile(root, prefix + META, JSON.stringify({ loader: String(release.version), layout }));
  for (const rel of END) await writeEntry(root, prefix + rel, zip, files.find((f) => f.rel === rel).entry);
}

/** The backup, when it holds a whole previous loader. */
export async function loaderBackup(root, info) {
  if (info.kind !== 'hsboot') return null;
  const m = await readJson(root, `${BACK}/manifest.json`);
  return m && m.layout === info.layout && Array.isArray(m.added) && Array.isArray(m.replaced) && m.replaced.includes('autorun.sh')
    ? m : null;
}

export async function restoreLoader(root) {
  const info = await detectCard(root);
  assertPlain(info, info.layout);
  const m = await loaderBackup(root, info);
  if (!m) throw new UserError('There is no previous loader to restore.');
  for (const rel of m.replaced) {
    if (!await getFile(root, `${BACK}/files/${rel}`)) throw new UserError('The backup is incomplete. Nothing was changed.');
  }
  const { prefix } = info;
  const back = (rel) => copyFile(root, `${BACK}/files/${rel}`, root, prefix + rel);
  await remove(root, `${prefix}autorun.check`);
  for (const rel of m.replaced.filter((r) => !END.includes(r))) await back(rel);
  for (const rel of m.added.filter((r) => r === META || r.startsWith('boot/'))) await remove(root, prefix + rel);
  for (const rel of END.filter((r) => m.replaced.includes(r))) await back(rel);
  await remove(root, BACK, true);
}
