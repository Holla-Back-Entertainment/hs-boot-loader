import { canManageOs, detectCard, idError, isPinned, listOses } from './card.js';
import { artFor, CATALOG_URL, cleanCatalog, httpsUrl, listingAction, matchRelease, searchCatalog, updateNote } from './catalog.js';
import { hasRack, installEngines, readEngines, readRack, SLOTS } from './fm1.js';
import { getDir } from './fs.js';
import { installLoader, loaderBackup, restoreLoader } from './loader.js';
import { installOs, planOsZip, removeOs, resolveId, restoreOs } from './os.js';
import { $, ask, button, el, icon } from './ui.js';
import { UserError } from './zip.js';

const state = { root: null, info: null, releases: null, catalog: [], plan: null, rack: null, line: null, busy: false, loaderChanged: false };
const cardName = () => state.root.name || 'Your card';
const releaseFor = (layout) => state.releases?.loader?.[layout];

function status(text, tone = '') {
  const box = $('status');
  box.textContent = text;
  box.className = tone;
  box.hidden = !text;
}

const explain = (e) => {
  if (e instanceof UserError) return e.message;
  console.error(e);
  return `It did not work: ${e.message || e.name}. Check the card is still connected, then try again.`;
};

/** Runs one card operation at a time, then redraws. */
async function work(label, action, done, after = '') {
  if (state.busy) return;
  state.busy = true;
  document.body.classList.add('busy');
  status(`${label}… do not unplug.`, 'warn');
  try {
    await action();
    status(done, 'good');
    $('finish').hidden = false;
    $('finish-text').textContent = state.loaderChanged
      ? 'Eject the card on your computer. The loader changed: when the Sample says "Restart to finish", restart it.'
      : state.info.kind === 'sampleboot'
        ? 'Eject the card on your computer, then switch the Sample off and on.'
        : 'Eject the card on your computer. The Sample returns to the menu.';
    if (after) $('finish-text').textContent += ` ${after}`;
  } catch (e) {
    status(explain(e), 'bad');
  } finally {
    state.busy = false;
    document.body.classList.remove('busy');
    await refresh().catch((e) => status(explain(e), 'bad'));
  }
}

async function chooseCard() {
  if (state.busy) return;
  try {
    state.root = await window.showDirectoryPicker({ mode: 'readwrite', id: 'hs-card' });
    state.plan = state.rack = null;
    $('os-plan').hidden = $('rack-plan').hidden = $('finish').hidden = true;
    state.loaderChanged = false;
    status('');
    state.line = null;
    await refresh();
  } catch (e) {
    if (e.name !== 'AbortError') status(explain(e), 'bad');
  }
}

async function refresh() {
  if (!state.root) return;
  const info = state.info = await detectCard(state.root);
  const kinds = {
    hsboot: ['HS Boot card', `Firmware ${info.layout} layout`],
    custom: ['Custom HS Boot card', 'The loader and its locked entries are never changed. You can add other OSes.'],
    unknown: ['Read-only', info.reason],
    empty: ['No launcher yet', 'Install HS Boot to get started.'],
    sampleboot: ['SampleBoot card', 'OSes go in autorun/mods. SampleBoot itself is left alone: update it from sampleboot.com.'],
  };
  $('card').hidden = false;
  $('card').dataset.kind = info.kind;
  $('card-title').textContent = `${cardName()}: ${kinds[info.kind][0]}`;
  $('card-note').textContent = [kinds[info.kind][1], info.warn].filter(Boolean).join(' ');
  await drawLoader();
  await drawOses();
  await drawRack();
  await drawFm1();
  drawCatalog();
  $('drop-section').hidden = !canManageOs(info);
  // Preselect the firmware filter once per card; later changes are the user's.
  if (info.layout && state.line !== info.layout) {
    $('line').value = state.line = info.layout;
    drawCatalog();
  }
}

async function drawLoader() {
  const { info, root } = state;
  const box = $('loader-body');
  const show = state.releases && (info.kind === 'hsboot' || info.kind === 'empty');
  $('loader').hidden = !show;
  if (!show) return;
  box.replaceChildren();
  const layouts = info.layout ? [info.layout] : ['1.3', '1.4'];
  if (info.kind === 'hsboot') {
    box.append(el('p', { text: info.installed ? `Installed: ${info.installed.loader}` : 'Installed version: unknown' }));
    if (info.interrupted) box.append(el('p', { class: 'bad', text: 'The last loader write did not finish. Install again or restore.' }));
  }
  for (const layout of layouts) {
    const rel = releaseFor(layout);
    if (!rel) continue;
    const names = (rel.firmwareNames ?? []).join(', ');
    const same = info.installed?.loader === rel.version && !info.interrupted;
    const verb = info.kind === 'empty' ? 'Install' : same ? 'Reinstall' : 'Update to';
    const label = info.layout ? `${verb} ${rel.version}` : `${verb} for firmware ${layout}`;
    box.append(el('div', { class: 'row' },
      button('download', label, () => loaderClick(layout), { class: same ? '' : 'primary' }),
      el('small', { text: names ? `Stock firmware ${names}` : '' })));
  }
  if (await loaderBackup(root, info)) box.append(button('undo', 'Restore previous', restoreClick));
}

async function loaderClick(layout) {
  const rel = releaseFor(layout);
  const lines = [
    `Version ${rel.version} for the ${layout} layout goes onto "${cardName()}".`,
    'Your OS folders, projects and samples are not touched. Replaced files are backed up first.',
    state.info.pins.includes('boot/hsrecords') ? 'Your menu may look different if this release uses another theme.' : '',
    'It runs with full control (root) of your Sample.',
  ];
  if (!await ask('Install HS Boot?', lines, 'Install')) return;
  await work('Writing the loader', async () => {
    const url = new URL(rel.zip, new URL('releases.json', location.href));
    if (url.origin !== location.origin) throw new UserError('The release is not hosted with this page.');
    const res = await fetch(url, { mode: 'same-origin', cache: 'no-store' });
    if (!res.ok) throw new UserError(`Download failed (${res.status}). Nothing was written.`);
    const zip = await res.blob();
    await installLoader(state.root, zip, rel, layout);
    state.loaderChanged = true;
  }, `HS Boot ${rel.version} is on the card.`);
}

async function restoreClick() {
  if (!await ask('Restore the previous loader?', ['The files from before the last update go back.'], 'Restore')) return;
  await work('Restoring', async () => {
    await restoreLoader(state.root);
    state.loaderChanged = true;
  }, 'The previous loader is back.');
}

async function drawOses() {
  const { info, root } = state;
  const oses = await listOses(root, info);
  $('installed').hidden = info.kind === 'empty';
  $('os-list').replaceChildren(...oses.map((os) => osRow(os)));
  if (!oses.length) $('os-list').append(el('li', { class: 'muted', text: 'No added OSes. The menu still has Stock.' }));
}

function picture(src, fallback) {
  if (!src) return fallback;
  const img = el('img', { class: 'art', src, alt: '', loading: 'lazy', referrerpolicy: 'no-referrer' });
  if (fallback) img.addEventListener('error', () => img.replaceWith(fallback));
  else img.addEventListener('error', () => img.remove());
  return img;
}

function osRow(os) {
  const writable = canManageOs(state.info) && !os.pinned;
  const notes = [
    os.version, `${state.info.osDir}/${os.id}`,
    os.unfinished ? 'unfinished install: drop the zip again' : os.hidden ? 'hidden from the menu' : '',
  ].filter(Boolean).join(' · ');
  const update = updateNote(os.meta, state.catalog);
  return el('li', {},
    picture(artFor(os, state.catalog), icon(os.pinned ? 'lock' : 'disc')),
    el('div', { class: 'grow' },
      el('strong', { text: os.name }),
      el('small', { text: notes }),
      update && el('small', { class: 'warn', text: update })),
    os.pinned && el('span', { class: 'chip', text: 'Locked' }),
    writable && os.restorable && button('undo', 'Restore', () => restoreOsClick(os), { 'aria-label': `Restore previous ${os.name}` }),
    writable && button('trash', 'Remove', () => removeClick(os), { class: 'danger', 'aria-label': `Remove ${os.name}` }));
}

async function removeClick(os) {
  const lines = [`${state.info.osDir}/${os.id} and everything inside it is deleted from the card, including anything you saved in that folder.`,
    'This cannot be undone.'];
  if (!await ask(`Remove ${os.name}?`, lines, 'Delete')) return;
  await work('Removing', () => removeOs(state.root, state.info, os.id), `${os.name} was removed.`);
}

async function restoreOsClick(os) {
  const lines = ['The files the last update changed go back. Other files stay as they are.'];
  if (!await ask(`Restore ${os.name}?`, lines, 'Restore')) return;
  await work('Restoring', () => restoreOs(state.root, state.info, os.id), `${os.name} is back to the previous version.`);
}

async function takeZip(file, chosenRoot) {
  if (!file || state.busy || !state.info || !canManageOs(state.info)) return;
  try {
    status('Reading the zip…');
    state.plan = await planOsZip(file, file.name, chosenRoot, state.info.kind);
    status('');
    drawPlan();
  } catch (e) {
    state.plan = null;
    $('os-plan').hidden = true;
    status(explain(e), 'bad');
  }
}

function drawPlan() {
  const { plan } = state;
  $('os-plan').hidden = false;
  $('plan-title').textContent = `${plan.zipName}: ${plan.files.length} file${plan.files.length === 1 ? '' : 's'}, ${(plan.bytes / 1e6).toFixed(1)} MB`;
  $('plan-root-row').hidden = plan.roots.length < 2;
  $('plan-root').replaceChildren(...plan.roots.map((r) => el('option', { value: r, text: r || '(top of zip)' })));
  $('plan-root').value = plan.root;
  const old13 = state.info.layout === '1.4' && plan.files.some((f) => f.rel.startsWith('FM1EXXLSAMPLE/'));
  const notes = [old13 ? 'This card uses the 1.4 layout. This build needs firmware 1.3.0.12.' : '', ...plan.notes, plan.skipped.length ? `Not copied, see the developer's guide: ${plan.skipped.join(', ')}` : ''];
  $('plan-skipped').hidden = !notes.some(Boolean);
  $('plan-skipped').textContent = notes.filter(Boolean).join(' ');
  $('os-id').value = plan.id;
  checkId();
  $('os-id').focus();
}

function checkId() {
  const id = $('os-id').value;
  const error = idError(id, state.info.kind) || (isPinned(state.info, id) ? 'That entry is locked by this card.' : '');
  $('id-error').textContent = error;
  $('os-go').disabled = !!error;
}

async function installClick() {
  const { plan } = state;
  const wanted = $('os-id').value;
  let target;
  try { target = await resolveId(state.root, state.info, wanted); } catch (e) { return status(explain(e), 'bad'); }
  const from = plan.developer ? `"${plan.developer}" (as named in the zip, not verified)` : 'an unknown developer';
  const lines = [
    `This runs with full control (root) of your Sample, from ${from}. Only install what you trust.`,
    target.exists ? `${state.info.osDir}/${target.id} exists. It is backed up first; files the new release does not ship are kept.` : '',
  ];
  if (!await ask(target.exists ? `Update ${target.id}?` : `Install ${target.id}?`, lines, target.exists ? 'Update' : 'Install')) return;
  await work('Copying', async () => {
    await installOs(state.root, state.info, plan, wanted, matchRelease(state.catalog, plan.zipName));
    state.plan = null;
    $('os-plan').hidden = true;
  }, `${target.id} is on the card.`);
}

async function drawRack() {
  const show = await hasRack(state.root, state.info);
  $('rack-body').hidden = !show;
  $('rack-none').hidden = show;
  $('rack-none').textContent = 'This card has no FM1 Rack.';
  if (!show) return;
  const { used, names } = await readRack(state.root);
  $('rack-count').textContent = `${used} of ${SLOTS} slots used`;
  $('rack-plan').hidden = !state.rack;
  if (!state.rack) return;
  const { engines, picked } = state.rack;
  $('rack-list').replaceChildren(...engines.map((engine) => {
    const present = names.has(engine.name.toLowerCase());
    if (present) picked.delete(engine);
    const box = el('input', { type: 'checkbox' });
    box.checked = picked.has(engine);
    box.disabled = present;
    box.addEventListener('change', () => {
      if (box.checked) picked.add(engine);
      else picked.delete(engine);
      countPicked();
    });
    const label = engine.name.slice(0, -'.fm1x'.length);
    return el('li', {}, el('label', {}, box, el('span', { class: 'grow', text: label }),
      present && el('small', { text: 'already on the card' })));
  }));
  filterRack();
  countPicked();
}

/** The FM1EXXLSAMPLE card: can it be added here, and is it on the card already (under any folder name)? */
async function drawFm1() {
  const { info, root } = state;
  const can = canManageOs(info);
  let found = null;
  for (const os of can ? await listOses(root, info) : []) {
    if (await getDir(root, `${info.osDir}/${os.id}/FM1EXXLSAMPLE/engines`)) found = os;
  }
  $('fm1-add').disabled = !can;
  $('fm1-warn').hidden = info.layout !== '1.4';
  $('fm1-state').textContent = found
    ? `${found.unfinished ? 'Unfinished install, add the zip again' : 'Already installed'}: ${info.osDir}/${found.id}`
    : can ? 'Not on this card yet.'
      : info.kind === 'empty' ? 'Install HS Boot first (Sample OS & mods tab).' : 'This card is read-only here.';
}

function filterRack() {
  const query = $('rack-query').value.trim().toLowerCase();
  for (const row of $('rack-list').children) row.hidden = !row.textContent.toLowerCase().includes(query);
}

function countPicked() {
  const n = state.rack.picked.size;
  $('rack-go-label').textContent = `Add ${n} to rack`;
  $('rack-go').disabled = !n;
}

async function takeEngines(file) {
  if (!file || state.busy || !state.info || $('rack-body').hidden) return;
  try {
    status('Reading the file…');
    state.rack = { engines: await readEngines(file), picked: new Set() };
    $('rack-query').value = '';
    status('');
  } catch (e) {
    state.rack = null;
    status(explain(e), 'bad');
  }
  await drawRack().catch((e) => status(explain(e), 'bad'));
}

async function rackClick() {
  const picked = [...state.rack.picked];
  let free;
  try { free = SLOTS - (await readRack(state.root)).used; } catch (e) { return status(explain(e), 'bad'); }
  if (picked.length > free) return status(`The rack has room for ${Math.max(0, free)} more. Untick some.`, 'bad');
  const what = `${picked.length} engine${picked.length === 1 ? '' : 's'}`;
  const lines = [
    'These are programs that run with full control of your Sample.',
    'They were made by their firmware authors and packaged by sunskiefer/FM1EXXL.',
    'Not all of them are tested in the D.S.B rack.',
  ];
  if (!await ask(`Add ${what} to the rack?`, lines, 'Add')) return;
  await work('Copying', async () => {
    await installEngines(state.root, picked);
    state.rack = null;
  }, `${what} added to the rack.`, 'On the Sample: open the FM1 Rack library.');
}

let shown = 12;
function drawCatalog() {
  if (!state.catalog.length) return;
  const hits = searchCatalog(state.catalog, $('query').value, $('line').value);
  $('results').replaceChildren(...hits.slice(0, shown).map((e) => {
    const action = listingAction(e, state.info?.kind);
    const url = httpsUrl(action.url);
    return el('li', {},
      picture(e.art),
      el('div', { class: 'grow' },
        el('strong', { text: e.name }),
        el('small', { text: [e.author && `by ${e.author}`, e.firmware && `firmware ${e.firmware}`, e.tag].filter(Boolean).join(' · ') }),
        el('p', { text: e.description })),
      url && el('a', { class: 'btn', href: url, target: '_blank', rel: 'noopener noreferrer', 'aria-label': `${action.label}: ${e.name}` },
        icon(action.label === 'Get zip' ? 'download' : 'open'), el('span', { text: action.label })));
  }));
  $('count').textContent = `${hits.length} found`;
  $('more').hidden = hits.length <= shown;
}

async function loadExtras() {
  const json = async (url, init) => {
    const res = await fetch(url, init);
    if (!res.ok) throw new Error(`${url}: ${res.status}`);
    return res.json();
  };
  // Both are optional: the page works without them.
  await Promise.all([
    json('releases.json', { cache: 'no-store' }).then((r) => { state.releases = r?.loader ? r : null; })
      .catch((e) => console.info('No loader releases here.', e)),
    json(CATALOG_URL, { credentials: 'omit', referrerPolicy: 'no-referrer' }).then((raw) => {
      state.catalog = cleanCatalog(raw);
      $('find').hidden = false;
    }).catch((e) => console.info('Catalogue unavailable.', e)),
  ]);
  drawCatalog();
  if (!state.busy) await refresh();
}

if (!window.showDirectoryPicker) {
  $('choose').disabled = true;
  status('This browser cannot open your card. Use Chrome or Edge on a computer.', 'bad');
}
$('choose').addEventListener('click', chooseCard);
const tabs = [...document.querySelectorAll('[role=tab]')];
function pickTab(tab) {
  for (const t of tabs) {
    t.setAttribute('aria-selected', t === tab);
    t.tabIndex = t === tab ? 0 : -1;
    $(t.getAttribute('aria-controls')).hidden = t !== tab;
  }
}
tabs.forEach((tab, i) => {
  tab.addEventListener('click', () => pickTab(tab));
  tab.addEventListener('keydown', (e) => {
    const to = { ArrowLeft: i - 1, ArrowRight: i + 1, Home: 0, End: tabs.length - 1 }[e.key];
    if (to === undefined) return;
    e.preventDefault();
    const next = tabs[(to + tabs.length) % tabs.length];
    pickTab(next);
    next.focus();
  });
});
$('fm1-add').addEventListener('click', () => $(state.info ? 'file' : 'choose').click()); // no card yet: pick one first
$('file').addEventListener('change', (e) => { takeZip(e.target.files[0]); e.target.value = ''; });
function dropZone(drop, take) {
  for (const type of ['dragenter', 'dragover']) drop.addEventListener(type, (e) => { e.preventDefault(); drop.classList.add('over'); });
  for (const type of ['dragleave', 'drop']) drop.addEventListener(type, () => drop.classList.remove('over'));
  drop.addEventListener('drop', (e) => { e.preventDefault(); take(e.dataTransfer.files[0]); });
}
dropZone($('drop'), takeZip);
dropZone($('rack-drop'), takeEngines);
$('rack-file').addEventListener('change', (e) => { takeEngines(e.target.files[0]); e.target.value = ''; });
$('rack-query').addEventListener('input', filterRack);
$('rack-go').addEventListener('click', rackClick);
$('rack-cancel').addEventListener('click', () => { state.rack = null; $('rack-plan').hidden = true; });
// A zip dropped beside the box must not navigate away.
for (const type of ['dragover', 'drop']) window.addEventListener(type, (e) => e.preventDefault());
window.addEventListener('beforeunload', (e) => { if (state.busy) e.preventDefault(); });
$('plan-root').addEventListener('change', (e) => takeZip(state.plan.zip, e.target.value));
$('os-id').addEventListener('input', checkId);
$('os-go').addEventListener('click', installClick);
$('os-cancel').addEventListener('click', () => { state.plan = null; $('os-plan').hidden = true; });
$('query').addEventListener('input', () => { shown = 12; drawCatalog(); });
$('line').addEventListener('change', () => { shown = 12; drawCatalog(); });
$('more').addEventListener('click', () => { shown += 12; drawCatalog(); });
loadExtras().catch((e) => status(explain(e), 'bad'));
