// Install, update, restore and remove one os/<id>/ entry.
import { base, findOs, parent } from './bootloader.js';
import { assertWritableEntry, detectCard, idError, jsonScripts, MARK, META, slug } from './card.js';
import { copyFile, getDir, getFile, list, readJson, readText, remove, walk, writeEntry, writeFile } from './fs.js';
import { entryText, readZip, UserError, verifyEntries } from './zip.js';

// These choose which script the menu runs: a stale one must not survive an update, and they are written last.
const LAUNCHERS = ['os.json', 'autorun.json'];
const OURS = [META, 'hs-hidden'];
// SampleBoot ignores hs-hidden and lists any folder with a start script: these come off first and go back last.
const SCRIPTS = ['autorun.sh', 'autorun.json', 'autorun/autorun.sh', 'autorun/autorun.json'];

/** Throws when menu.c would skip this folder. Returns what os.json says, if anything. */
async function checkLaunchable(zip, files) {
  const byName = new Map(files.map((f) => [f.rel, f.entry]));
  const script = byName.get('autorun.sh') ?? byName.get('autorun/autorun.sh');
  const osJson = byName.get('os.json');
  if (osJson) {
    let json = null;
    if (osJson.size < 4096) {
      try { json = JSON.parse(await entryText(zip, osJson)); } catch (e) { if (!(e instanceof SyntaxError)) throw e; }
    }
    const { name, start, version } = json ?? {};
    const ok = typeof name === 'string' && name && typeof start === 'string' && start && start.length < 256
      && (version === undefined || typeof version === 'string')
      && !start.startsWith('/') && !start.includes('..') && byName.has(start);
    if (!ok) throw new UserError('The menu would not list this: its os.json is not valid or its start script is missing.');
    return json;
  }
  const autorun = byName.get('autorun.json');
  const named = autorun ? jsonScripts(await entryText(zip, autorun)) : [];
  if (!script && !named.some((p) => byName.has(p))) throw new UserError('The menu would not list this: no start script.');
  return {};
}

const suggestId = (root, zipName, json) => {
  const folder = base(root);
  if (folder && !['autorun', 'os', 'card', 'sd'].includes(folder.toLowerCase())) return slug(folder);
  const fromZip = zipName.replace(/\.zip$/i, '').replace(/([-_ ]v?\d[\w.]*)+$/i, '');
  return slug(json.name || fromZip) || 'my-os';
};

/** Reads and validates a developer's zip. Nothing is written. */
export async function planOsZip(zip, zipName, chosenRoot, kind = 'hsboot') {
  const { entries, bundled, choices, sampqol } = await findOs(zip, await readZip(zip), kind);
  const roots = choices.map((c) => c.root);
  const { root, release } = choices.find((c) => c.root === chosenRoot) ?? choices[0];
  // A release copied as it is: only its top scripts and its autorun folder.
  const wanted = (rel) => !release || rel === 'autorun' || rel.startsWith('autorun/') || /^[^/]+\.sh$/.test(rel);
  const prefix = root ? `${root}/` : '';
  // FM1EXXLSAMPLE ships its engines beside autorun/; its start script also looks inside the OS folder, so they go there.
  const home = release || !parent(root) ? '' : `${parent(root)}/`;
  const data = `${home}FM1EXXLSAMPLE`;
  const has = (dir) => entries.some((e) => e.name.startsWith(`${dir}/engines/`));
  const side = !!root && !release ? has(data) && !has(`${prefix}FM1EXXLSAMPLE`) : has(`${prefix}FM1EXXLSAMPLE`);
  const files = [];
  const dirs = [];
  const skipped = new Set();
  for (const entry of entries) {
    if (entry.name === root) continue;
    const extra = side && (entry.name === data || entry.name.startsWith(`${data}/`));
    if (extra || (entry.name.startsWith(prefix) && wanted(entry.name.slice(prefix.length)))) {
      const rel = entry.name.slice(extra ? home.length : prefix.length);
      if (!OURS.includes(rel.toLowerCase())) (entry.dir ? dirs : files).push({ rel, entry });
    } else if (!(entry.dir && `${root}/`.startsWith(`${entry.name}/`))) {
      // report the first folder (or file) that leaves the path to the OS folder
      const parts = entry.name.split('/');
      const on = root.split('/');
      let i = 0;
      while (i < parts.length - 1 && parts[i] === on[i]) i++;
      skipped.add(parts.slice(0, i + 1).join('/') + (i < parts.length - 1 || entry.dir ? '/' : ''));
    }
  }
  const json = await checkLaunchable(zip, files);
  const notes = [
    bundled.length ? `This zip also carries ${bundled.join(' and ')}. That is not copied: your card keeps its own boot menu.` : '',
    sampqol && release && kind !== 'sampleboot' ? 'Copied with its own top autorun.sh, which SampQOL checks. Not tested on HS Boot.' : '',
    kind === 'sampleboot' && /sxl/i.test(zipName) ? 'SampleBoot\'s author says MPC SXL does not start from its menu.' : '',
  ].filter(Boolean);
  const author = [json.author, json.developer].find((v) => typeof v === 'string' && v.trim());
  return {
    zip, zipName, kind, root, roots, notes, files, dirs, skipped: [...skipped].sort(),
    id: side ? 'fm1exxlsample' : suggestId(root, zipName, json),
    developer: author ? author.slice(0, 80) : '',
    bytes: files.reduce((n, f) => n + f.entry.size, 0),
  };
}

/** The existing folder with this name (the card ignores case), else the name itself. */
export async function resolveId(root, info, id) {
  const os = await getDir(root, info.osDir);
  const hit = os && (await list(os)).find(([name]) => name.toLowerCase() === id.toLowerCase());
  if (hit && hit[1].kind !== 'directory') throw new UserError(`${info.osDir}/${hit[0]} is a file, not a folder.`);
  return { id: hit ? hit[0] : id, exists: !!hit };
}

/** A file where the card has a folder (or the reverse) would fail half way through. Refuse before writing. */
async function checkClashes(root, target, plan) {
  const dirs = new Set(plan.dirs.map((d) => d.rel));
  for (const { rel } of plan.files) {
    for (let d = parent(rel); d; d = parent(d)) dirs.add(d);
  }
  let clash = null;
  for (const d of dirs) if (await getFile(root, `${target}/${d}`)) clash = d;
  for (const { rel } of plan.files) if (await getDir(root, `${target}/${rel}`)) clash = rel;
  if (clash) {
    throw new UserError(`"${clash}" changed between file and folder in this release. Nothing was written. `
      + 'Copy anything you saved in that OS folder, remove the OS, then install again.');
  }
}

/** release: {catalogId, tag} when the zip could be matched to a listing, else null. */
export async function installOs(root, _seen, plan, wantedId, release = null) {
  const info = await detectCard(root); // the card may have been swapped since the page read it
  const bad = idError(wantedId, info.kind);
  if (bad) throw new UserError(bad);
  // The folder to pick depends on the boot menu: a zip read for one kind of card is not reused on the other.
  if ((plan.kind === 'sampleboot') !== (info.kind === 'sampleboot')) {
    throw new UserError('The card changed since the zip was read. Nothing was written. Drop the zip again.');
  }
  const { id, exists } = await resolveId(root, info, wantedId);
  assertWritableEntry(info, id);
  await verifyEntries(plan.zip, plan.files.map((f) => f.entry));

  const target = `${info.osDir}/${id}`;
  const back = `hs-rollback/os/${id}`;
  const marker = await readText(root, `${target}/hs-hidden`);
  const partial = marker?.startsWith(MARK) ?? false;
  const userHidden = partial ? marker === `${MARK} user` : marker !== null;
  const incoming = new Set(plan.files.map((f) => f.rel.toLowerCase()));

  await checkClashes(root, target, plan);
  if (!exists) await remove(root, back, true); // a backup left by an earlier OS of this name
  if (exists) {
    // After an unfinished write the folder is a mix: keep the earlier, good backup.
    let manifest = partial ? await readJson(root, `${back}/manifest.json`) : null;
    let old = manifest?.files;
    if (!partial) {
      old = (await walk(await getDir(root, target))).filter((p) => p !== 'hs-hidden');
      await remove(root, back, true);
      for (const rel of old) await copyFile(root, `${target}/${rel}`, root, `${back}/files/${rel}`);
    }
    if (old) {
      const had = new Set(old.map((p) => p.toLowerCase()));
      const added = new Set([...(manifest?.added ?? []), ...plan.files.map((f) => f.rel).filter((r) => !had.has(r.toLowerCase()))]);
      const replaced = old.filter((p) => incoming.has(p.toLowerCase()) || LAUNCHERS.includes(p) || p === META
        || (info.kind === 'sampleboot' && SCRIPTS.includes(p)));
      manifest = { files: old, replaced, added: [...added] };
      await writeFile(root, `${back}/manifest.json`, JSON.stringify(manifest));
    }
  }

  // hs-hidden keeps a half-written entry out of the menu.
  await writeFile(root, `${target}/hs-hidden`, userHidden ? `${MARK} user` : MARK);
  const stale = info.kind === 'sampleboot' ? SCRIPTS : LAUNCHERS.filter((n) => !incoming.has(n));
  for (const name of [...stale, META]) await remove(root, `${target}/${name}`);
  for (const d of plan.dirs) await getDir(root, `${target}/${d.rel}`, true);
  const last = (f) => (LAUNCHERS.includes(f.rel) || SCRIPTS.includes(f.rel) ? 1 : 0);
  try {
    for (const f of [...plan.files].sort((a, b) => last(a) - last(b))) {
      await writeEntry(root, `${target}/${f.rel}`, plan.zip, f.entry);
    }
  } catch (e) {
    // SampleBoot would list a half-written entry, even for an empty script: take every start script off again.
    // ponytail: a card pulled mid-write can still leave one behind; the menu then falls back to stock.
    if (info.kind === 'sampleboot') {
      for (const name of SCRIPTS) await remove(root, `${target}/${name}`).catch(() => {});
    }
    throw e;
  }
  if (release) await writeFile(root, `${target}/${META}`, JSON.stringify(release));
  if (userHidden) await writeFile(root, `${target}/hs-hidden`, '');
  else await remove(root, `${target}/hs-hidden`);
  return { id, updated: exists };
}

/** Puts back what the last update changed. Files the update did not touch stay as they are now. */
export async function restoreOs(root, _seen, id) {
  const info = await detectCard(root);
  assertWritableEntry(info, id);
  const back = `hs-rollback/os/${id}`;
  const manifest = await readJson(root, `${back}/manifest.json`);
  if (![manifest?.replaced, manifest?.added].every(Array.isArray)) throw new UserError('There is no previous version to restore.');
  for (const rel of manifest.replaced) {
    if (!await getFile(root, `${back}/files/${rel}`)) throw new UserError('The backup is incomplete. Nothing was changed.');
  }
  const target = `${info.osDir}/${id}`;
  const marker = await readText(root, `${target}/hs-hidden`);
  const userHidden = marker !== null && marker !== MARK;
  await writeFile(root, `${target}/hs-hidden`, userHidden ? `${MARK} user` : MARK);
  for (const rel of [...manifest.added, META]) await remove(root, `${target}/${rel}`);
  for (const rel of manifest.replaced) await copyFile(root, `${back}/files/${rel}`, root, `${target}/${rel}`);
  if (userHidden) await writeFile(root, `${target}/hs-hidden`, '');
  else await remove(root, `${target}/hs-hidden`);
  await remove(root, back, true);
}

export async function removeOs(root, _seen, id) {
  const info = await detectCard(root);
  assertWritableEntry(info, id);
  if (!id || id.includes('/') || id === '..' || id === '.') throw new UserError('Bad folder name.');
  const target = `${info.osDir}/${id}`;
  const dir = await getDir(root, target);
  if (dir) {
    // Pulled out halfway, the entry must not start: hide it, then take the start files first (SampleBoot ignores hs-hidden).
    await writeFile(root, `${target}/hs-hidden`, MARK);
    const starts = ['autorun.sh', 'autorun.json', 'autorun.check', 'autorun'];
    const names = (await list(dir)).map(([name]) => name).filter((name) => name !== 'hs-hidden');
    for (const name of [...names.filter((n) => starts.includes(n)), ...names.filter((n) => !starts.includes(n))]) {
      await remove(root, `${target}/${name}`, true);
    }
  }
  await remove(root, target, true);
  await remove(root, `hs-rollback/os/${id}`, true);
}
