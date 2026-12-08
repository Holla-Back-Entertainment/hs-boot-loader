import assert from 'node:assert/strict';
import { test } from 'node:test';
import { detectCard, idError, listOses, slug } from './card.js';
import { artFor, cleanCatalog, listingAction, matchRelease, searchCatalog, updateNote } from './catalog.js';
import { FakeDir, hash, makeZip } from './fake.mjs';
import { installEngines, readEngines } from './fm1.js';
import { installLoader, loaderBackup, restoreLoader } from './loader.js';
import { installOs, planOsZip, removeOs, restoreOs } from './os.js';
import { entryText, MAX_ENTRY, readZip, verifyEntries } from './zip.js';

const H = 'a'.repeat(64);
const FW = `FW="${'b'.repeat(64)} ${'c'.repeat(64)}"`;
const script = (pins = ['boot/boot.sh', 'boot/hsboot'], extra = '') =>
  `#!/bin/sh\n# HS Boot (HS Sample OS part 1).\n${FW}\nPINS="${pins.map((p) => `${H}  ${p}`).join('\n')}"\n${extra}`;
const card = (prefix = '', pins) => new FakeDir().seed({
  [`${prefix}autorun.sh`]: script(pins), [`${prefix}autorun.check`]: 'old-check',
  [`${prefix}autorun.json`]: '{}', [`${prefix}boot/boot.sh`]: 'old boot', [`${prefix}os/README.txt`]: 'readme',
});

test('layout detection', async () => {
  const v14 = await detectCard(card());
  assert.deepEqual([v14.kind, v14.layout, v14.prefix], ['hsboot', '1.4', '']);
  const v13 = await detectCard(card('autorun/'));
  assert.deepEqual([v13.kind, v13.layout, v13.prefix], ['hsboot', '1.3', 'autorun/']);
  assert.equal((await detectCard(new FakeDir().seed({ 'Samples/kick.wav': 'x' }))).kind, 'empty');
  const dsb = new FakeDir().seed({ 'autorun.sh': '#!/bin/sh\n# Developer Mode launches this.\n', 'DSB-Performance/files.sha256': '' });
  assert.equal((await detectCard(dsb)).kind, 'unknown');
  const two = card().seed({ 'autorun/autorun.sh': script() });
  assert.equal((await detectCard(two)).kind, 'unknown');
  const other = new FakeDir().seed({ 'autorun.json': '{"path": "launcher.sh"}', 'launcher.sh': '' });
  assert.equal((await detectCard(other)).kind, 'unknown');
  assert.equal((await detectCard(new FakeDir('autorun').seed({ 'autorun.sh': script() }))).kind, 'unknown');
});

test('pins outside boot/ make a custom card, and locked entries are refused', async () => {
  const root = card('autorun/', ['boot/boot.sh', 'os/dsb/start.sh', 'hs-fx.so']);
  root.seed({ 'autorun/os/dsb/start.sh': 'x', 'autorun/os/dsb/os.json': '{"name":"D.S.B","start":"start.sh"}' });
  const info = await detectCard(root);
  assert.equal(info.kind, 'custom');
  const [dsb] = await listOses(root, info);
  assert.deepEqual([dsb.name, dsb.pinned], ['D.S.B', true]);
  await assert.rejects(removeOs(root, info, 'dsb'), /locked/);
  await assert.rejects(removeOs(root, info, 'DSB'), /locked/);
  const plan = await planOsZip(makeZip({ 'autorun.sh': 'echo' }), 'x.zip');
  await assert.rejects(installOs(root, info, plan, 'Dsb'), /locked/);
  await assert.rejects(installLoader(root, makeZip({}), { sha256: H }, '1.3'), /custom card/);
  assert.deepEqual(root.log, []);
});

test('unsafe zips are refused', async () => {
  const bad = ['/etc/x', '../x', 'a/../../x', 'a\\b', 'C:/x', 'a/b?.txt', 'trail./x', 'a//b', '.mpc-sample-deploy.lock/owner'];
  for (const name of bad) await assert.rejects(readZip(makeZip({ [name]: 'x' })), /Unsafe zip/, name);
  await assert.rejects(readZip(makeZip({ a: { data: 'x', flags: 1 } })), /Password/);
  await assert.rejects(readZip(makeZip({ a: { data: 'x', size: 0xffffffff } })), /Zip64/);
  await assert.rejects(readZip(makeZip({ a: { data: 'x', size: MAX_ENTRY + 1 } })), /500 MB/);
  await assert.rejects(readZip(makeZip({ a: { data: 'x', mode: 0o120777 } })), /link/);
  await assert.rejects(readZip(makeZip({ A: 'x', a: 'y' })), /twice/);
  await assert.rejects(readZip(makeZip({ a: 'x', 'a/b': 'y' })), /both a file and a folder/);
  await assert.rejects(readZip(new Blob(['not a zip at all, sorry'])), /not a zip/);
  const junk = await readZip(makeZip({ '__MACOSX/._a': 'x', 'd/.DS_Store': 'x', 'd/': '', 'd/a': 'hello' }, { comment: 'hi' }));
  assert.deepEqual(junk.map((e) => e.name), ['d', 'd/a']);
  const zip = makeZip({ a: 'hello hello hello', b: { data: 'stored', method: 0 } });
  const [a, b] = await readZip(zip);
  assert.equal(await entryText(zip, a) + await entryText(zip, b), 'hello hello hellostored');
});

test('folder ids follow the menu rules', () => {
  for (const id of ['', 'stock', 'SD-Access', 'hs-akai', 'hs-fx', '.hidden', 'a=b', 'a/b', 'a:b', 'end.', 'x'.repeat(64)]) {
    assert.notEqual(idError(id), '', id);
  }
  assert.equal(idError('melodee'), '');
  assert.equal(slug('  My OS (v2)!  '), 'my-os-v2');
});

test('zip install into os/ takes the shallowest OS folder', async () => {
  const root = card();
  const zip = makeZip({
    'Melodee/autorun/autorun.sh': 'run', 'Melodee/autorun/lib/a.bin': 'bin', 'Melodee/autorun/projects/': '',
    'Melodee/samples/k.wav': 'k', 'Melodee/READ.txt': 'r',
  });
  const plan = await planOsZip(zip, 'melodee-0.13.1.zip');
  assert.deepEqual([plan.root, plan.id], ['Melodee/autorun', 'melodee']);
  assert.deepEqual(plan.skipped, ['Melodee/READ.txt', 'Melodee/samples/']);
  await installOs(root, await detectCard(root), plan, plan.id, { catalogId: 'melodee-sample', tag: 'v0.13.1' });
  const files = await root.dump();
  assert.equal(files['os/melodee/autorun.sh'], 'run');
  assert.equal(files['os/melodee/lib/a.bin'], 'bin');
  assert.ok(!Object.keys(files).some((p) => p.includes('samples') || p.includes('hs-hidden')));
  assert.equal(JSON.parse(files['os/melodee/hs-installed.json']).tag, 'v0.13.1');
  assert.equal(root.log[0], 'write os/melodee/hs-hidden');
  assert.equal(root.log.at(-1), 'remove os/melodee/hs-hidden');
});

test('zips the menu would skip, loaders and bad data are refused before writing', async () => {
  await assert.rejects(planOsZip(makeZip({ 'a.txt': '' }), 'a.zip'), /No OS found/);
  await assert.rejects(planOsZip(makeZip({ 'os.json': '{"name":"x","start":"../s.sh"}' }), 'a.zip'), /would not list/);
  await assert.rejects(planOsZip(makeZip({ 'autorun.sh': script() }), 'a.zip'), /boot loader/);
  const root = card();
  const plan = await planOsZip(makeZip({ 'autorun.sh': 'ok', z: { data: 'zzz', crc: 1 } }), 'a.zip');
  await assert.rejects(installOs(root, await detectCard(root), plan, 'a'), /damaged/);
  assert.deepEqual(root.log, []);
  await assert.rejects(verifyEntries(makeZip({ z: { data: 'zzzz', size: 1 } }), await readZip(makeZip({ z: { data: 'zzzz', size: 1 } }))), /bigger/);
});

test('update keeps user files, makes a rollback, and restore keeps newer saves', async () => {
  const root = card().seed({
    'os/MyOS/autorun.sh': 'v1', 'os/MyOS/autorun.json': '{"path":"old.sh"}', 'os/MyOS/old.sh': 'old',
    'os/MyOS/projects/beat.prj': 'mine', 'os/MyOS/hs-installed.json': '{"catalogId":"m","tag":"1"}',
  });
  const info = await detectCard(root);
  const plan = await planOsZip(makeZip({ 'autorun.sh': 'v2', 'new.bin': 'n' }), 'myos.zip');
  const done = await installOs(root, info, plan, 'myos');
  assert.deepEqual(done, { id: 'MyOS', updated: true });
  let files = await root.dump();
  assert.equal(files['os/MyOS/autorun.sh'], 'v2');
  assert.equal(files['os/MyOS/projects/beat.prj'], 'mine');
  assert.equal(files['os/MyOS/old.sh'], 'old');
  assert.ok(!('os/MyOS/autorun.json' in files), 'a stale launcher must not survive');
  assert.ok(!('os/MyOS/hs-installed.json' in files), 'a stale tag must not survive');
  assert.equal(files['hs-rollback/os/MyOS/files/autorun.sh'], 'v1');
  assert.equal((await listOses(root, info))[0].restorable, true);

  root.seed({ 'os/MyOS/projects/beat.prj': 'newer work' });
  await restoreOs(root, info, 'MyOS');
  files = await root.dump();
  assert.equal(files['os/MyOS/autorun.sh'], 'v1');
  assert.equal(files['os/MyOS/autorun.json'], '{"path":"old.sh"}');
  assert.equal(files['os/MyOS/projects/beat.prj'], 'newer work');
  assert.ok(!('os/MyOS/new.bin' in files) && !('os/MyOS/hs-hidden' in files));
});

test('a cut-off update stays hidden and keeps the good backup', async () => {
  const root = card().seed({ 'os/x/autorun.sh': 'v1', 'os/x/a': 'a1' });
  const info = await detectCard(root);
  const plan = await planOsZip(makeZip({ 'autorun.sh': 'v2', a: 'a2' }), 'x.zip');
  root.log.failOn = 'os/x/autorun.sh';
  await assert.rejects(installOs(root, info, plan, 'x'));
  assert.equal((await listOses(root, info))[0].unfinished, true);
  delete root.log.failOn;
  await installOs(root, info, plan, 'x');
  const files = await root.dump();
  assert.equal(files['hs-rollback/os/x/files/a'], 'a1');
  assert.ok(!('os/x/hs-hidden' in files));
});

test('remove deletes only that entry', async () => {
  const root = card().seed({ 'os/a/autorun.sh': '', 'os/b/autorun.sh': '' });
  await removeOs(root, await detectCard(root), 'a');
  assert.deepEqual(Object.keys(await root.dump()).filter((p) => p.startsWith('os/')).sort(), ['os/README.txt', 'os/b/autorun.sh']);
});

async function release(prefix = '') {
  const files = {
    'autorun.sh': script(), 'autorun.check': 'new-check', 'autorun.json': '{"new":1}', 'boot/boot.sh': 'new boot',
    'boot/hsboot': 'bin', 'os/README.txt': 'new readme', 'os/evil/autorun.sh': 'no', 'dsb-boot.conf': 'THEME=records',
  };
  const zip = makeZip({ [`${prefix}os/`]: '', ...Object.fromEntries(Object.entries(files).map(([k, v]) => [prefix + k, v])) });
  return { zip, rel: { version: '2.0', sha256: await hash(zip) } };
}

for (const [layout, prefix] of [['1.4', ''], ['1.3', 'autorun/']]) {
  test(`loader update ${layout}: order, untouched os/, restore`, async () => {
    const root = card(prefix).seed({
      [`${prefix}os/mine/autorun.sh`]: 'mine', [`${prefix}dsb-boot.conf`]: 'THEME=sdcard',
      [`${prefix}last-boot.log`]: 'log', '.mpc-sample-deploy.lock/owner': 'sample',
    });
    const before = await root.dump();
    const { zip, rel } = await release(prefix);
    await assert.rejects(installLoader(root, zip, { ...rel, sha256: H }, layout), /checksum/);
    assert.deepEqual(root.log, []);

    await installLoader(root, zip, rel, layout);
    const log = root.log.filter((l) => !l.includes('hs-rollback'));
    assert.equal(log[0], `remove ${prefix}autorun.check`);
    assert.deepEqual(log.slice(-2), [`write ${prefix}autorun.sh`, `write ${prefix}autorun.check`]);
    assert.ok(root.log.indexOf('write hs-rollback/loader/manifest.json') < root.log.indexOf(`remove ${prefix}autorun.check`));
    assert.deepEqual(log.filter((l) => l.includes('os/')), [`write ${prefix}os/README.txt`]);
    assert.ok(!log.some((l) => /dsb-boot|\.log|deploy\.lock/.test(l)));
    const after = await root.dump();
    assert.equal(after[`${prefix}boot/boot.sh`], 'new boot');
    assert.equal(after[`${prefix}os/mine/autorun.sh`], 'mine');
    assert.equal(after[`${prefix}dsb-boot.conf`], 'THEME=sdcard');
    assert.equal(after[`hs-rollback/loader/files/boot/boot.sh`], 'old boot');
    assert.deepEqual(JSON.parse(after[`${prefix}hs-installed.json`]), { loader: '2.0', layout });

    root.log.length = 0;
    await restoreLoader(root);
    assert.equal(root.log.filter((l) => l.startsWith('write')).at(-1), `write ${prefix}autorun.check`);
    assert.deepEqual(await root.dump(), before);
  });
}

test('a cut-off loader write has no autorun.check and keeps the good backup', async () => {
  const root = card();
  const { zip, rel } = await release();
  root.log.failOn = 'boot/hsboot';
  await assert.rejects(installLoader(root, zip, rel, '1.4'));
  assert.ok(!('autorun.check' in await root.dump()));
  assert.equal((await detectCard(root)).interrupted, true);
  delete root.log.failOn;
  await installLoader(root, zip, rel, '1.4');
  assert.equal((await root.dump())['hs-rollback/loader/files/boot/boot.sh'], 'old boot');
});

test('first install on an empty card', async () => {
  const root = new FakeDir().seed({ 'Samples/k.wav': 'k' });
  const { zip, rel } = await release('autorun/');
  await installLoader(root, zip, rel, '1.3');
  const info = await detectCard(root);
  assert.deepEqual([info.kind, info.layout], ['hsboot', '1.3']);
  assert.equal((await root.dump())['autorun/dsb-boot.conf'], 'THEME=records');
  assert.equal(await loaderBackup(root, info), null);
});

test('catalogue: search, buttons and version claims', () => {
  const catalog = cleanCatalog([
    { id: 'melodee-sample', name: 'Melodee', author: 'keremimo', tags: ['vst'], firmware_lines: ['1.3', '1.4'], latest_release: { tag: 'v0.13.1' }, repo: 'keremimo/melodee-sample' },
    { id: 'other', name: 'Other', website: 'javascript:alert(1)', firmware_lines: ['1.4'], tags: null },
    null,
  ]);
  assert.equal(searchCatalog(catalog, 'kerem vst', '1.3').length, 1);
  assert.equal(searchCatalog(catalog, '', '1.4').length, 2);
  assert.deepEqual(listingAction(catalog[0]), { label: 'Get zip', url: 'https://github.com/keremimo/melodee-sample/releases' });
  assert.deepEqual(listingAction(catalog[1]), { label: 'View', url: 'https://samplemods.com/mod/other/' });
  assert.deepEqual(matchRelease(catalog, 'melodee-v0.13.1.zip'), { catalogId: 'melodee-sample', tag: 'v0.13.1' });
  assert.equal(matchRelease(catalog, 'melodee-0.13.10.zip'), null);
  assert.equal(matchRelease(catalog, 'melodee.zip'), null);
  assert.equal(updateNote({ catalogId: 'melodee-sample', tag: 'v0.13.1' }, catalog), '');
  assert.match(updateNote({ catalogId: 'melodee-sample', tag: 'v0.12' }, catalog), /v0\.13\.1/);
});

test('a removed OS leaves no backup for the next one to restore', async () => {
  const root = card();
  const info = await detectCard(root);
  const zip = async (files) => planOsZip(makeZip(files), 'a.zip');
  await installOs(root, info, await zip({ 'autorun.sh': 'A1' }), 'x');
  await installOs(root, info, await zip({ 'autorun.sh': 'A2' }), 'x');
  await removeOs(root, info, 'x');
  await installOs(root, info, await zip({ 'autorun.sh': 'B', 'new.sh': 'n' }), 'x');
  assert.equal((await listOses(root, info))[0].restorable, false);
});

test('file/folder swaps are refused before writing, and a swapped card is re-read', async () => {
  const root = card();
  const info = await detectCard(root);
  await installOs(root, info, await planOsZip(makeZip({ 'autorun.sh': '1', 'lib/a.so': 'a' }), 'a.zip'), 'x');
  const writes = root.log.length;
  const swapped = await planOsZip(makeZip({ 'autorun.sh': '2', lib: 'file' }), 'a.zip');
  await assert.rejects(installOs(root, info, swapped, 'x'), /file and folder/);
  assert.equal(root.log.length, writes);
  const dsb = card('', ['boot/boot.sh', 'os/dsb/start.sh']);
  const plan = await planOsZip(makeZip({ 'autorun.sh': 'e', 'HS-Hidden': 'z' }), 'x.zip');
  assert.deepEqual(plan.files.map((f) => f.rel), ['autorun.sh']);
  await assert.rejects(installOs(dsb, info, plan, 'dsb'), /locked/); // stale info from the other card
  assert.notEqual(idError('dſb'), '');
});

const SB = '#!/bin/sh\n# SAMPLEBOOT\n';
const SB_TOP = '#!/bin/sh\n# SampleBoot on 1.4\nexec /bin/sh "$(dirname -- "$0")/autorun/autorun.sh"\n';
const sbCard = (top = SB_TOP) => new FakeDir().seed({
  'autorun.sh': top, 'autorun/autorun.sh': SB, 'autorun/mods/_template/sampleboot.txt': 't',
  'autorun/mods/Melodee 0.10/autorun.sh': 'old', 'autorun/mods/Melodee 0.10/sampleboot.txt': 'Melodee\n',
});

test('a SampleBoot card is managed in autorun/mods and its loader is left alone', async () => {
  const root = sbCard();
  const info = await detectCard(root);
  assert.deepEqual([info.kind, info.osDir, info.warn], ['sampleboot', 'autorun/mods', '']);
  assert.deepEqual((await listOses(root, info)).map((o) => o.name), ['Melodee']);
  assert.match((await detectCard(sbCard('#!/bin/sh\n# something else\n'))).warn, /will not appear/);
  await assert.rejects(installLoader(root, makeZip({}), { sha256: H }, '1.4'), /SampleBoot/);
  // a release with a top autorun.sh beside autorun/ is copied as it is
  const zip = makeZip({
    'qol/autorun.sh': 'top', 'qol/autorun/autorun.sh': 'in', 'qol/autorun/autorun.json': '{}',
    'qol/autorun/autorun.check': 'c', 'qol/MPC-Stuff/x': 'x',
  });
  const plan = await planOsZip(zip, 'qol.zip', undefined, info.kind);
  assert.deepEqual(plan.files.map((f) => f.rel).sort(),
    ['autorun.sh', 'autorun/autorun.check', 'autorun/autorun.json', 'autorun/autorun.sh']);
  assert.deepEqual(plan.skipped, ['qol/MPC-Stuff/']);
  await assert.rejects(installOs(root, info, plan, '_x'), /hides/);
  await installOs(root, info, plan, 'QOL');
  assert.equal((await listOses(root, info)).length, 2);
  await removeOs(root, info, 'QOL');
  assert.equal((await listOses(root, info)).length, 1);
});

test('an update cut off on a SampleBoot card leaves no start script', async () => {
  const root = sbCard();
  const info = await detectCard(root);
  const plan = await planOsZip(makeZip({ 'autorun/autorun.sh': 'new', 'autorun/big.bin': 'b' }), 'm.zip', undefined, info.kind);
  root.log.failOn = 'autorun/mods/Melodee 0.10/big.bin';
  await assert.rejects(installOs(root, info, plan, 'Melodee 0.10'));
  const mods = await (await root.getDirectoryHandle('autorun')).getDirectoryHandle('mods');
  await assert.rejects((await mods.getDirectoryHandle('Melodee 0.10')).getFileHandle('autorun.sh'), /NotFound/);
});

test('a zip that carries a boot menu gives up only the OS inside it', async () => {
  const dual = makeZip({ 'pack/os.json': '{"name":"Dual","start":"s.sh"}', 'pack/s.sh': 's', 'sb/autorun/autorun.sh': 'x' });
  assert.equal((await planOsZip(dual, 'd.zip', undefined, 'hsboot')).root, 'pack');
  assert.equal((await planOsZip(dual, 'd.zip', undefined, 'sampleboot')).root, 'sb/autorun');
  const bundled = makeZip({
    'autorun.sh': SB_TOP, 'autorun/autorun.sh': SB, 'autorun/autorun.json': '{}', 'autorun/autorun.check': 'c',
    'autorun/sampleboot/sampleboot.sh': 'l', 'autorun/mods/_template/sampleboot.txt': 't',
    'autorun/mods/Cool/autorun/autorun.sh': 'os',
  });
  for (const kind of ['hsboot', 'sampleboot']) {
    const plan = await planOsZip(bundled, 'cool.zip', undefined, kind);
    assert.deepEqual([plan.root, plan.files.map((f) => f.rel)], ['autorun/mods/Cool/autorun', ['autorun.sh']], kind);
    assert.match(plan.notes[0], /SampleBoot/);
  }
  await assert.rejects(planOsZip(makeZip({ 'autorun/autorun.sh': SB }), 'sb.zip'), /boot loader/);
  await assert.rejects(planOsZip(makeZip({ 'autorun.sh': script() }), 'hs.zip'), /boot loader/);
});

test('review cases: failed script write, leftover SampleBoot folder, OS that mentions HS Boot', async () => {
  const root = sbCard();
  const info = await detectCard(root);
  const zip = makeZip({ 'q/autorun/autorun.sh': 'in', 'q/autorun.sh': 'top' });
  root.log.failOn = 'autorun/mods/q/autorun.sh';
  await assert.rejects(installOs(root, info, await planOsZip(zip, 'q.zip', undefined, info.kind), 'q'));
  const q = await (await (await root.getDirectoryHandle('autorun')).getDirectoryHandle('mods')).getDirectoryHandle('q');
  await assert.rejects(q.getFileHandle('autorun.sh'), /NotFound/);
  await assert.rejects((await q.getDirectoryHandle('autorun')).getFileHandle('autorun.sh'), /NotFound/);
  assert.equal((await detectCard(card().seed({ 'autorun/autorun.sh': SB }))).kind, 'unknown');
  const os = makeZip({ 'myos/autorun.sh': '#!/bin/sh\n# Runs from stock or from the HS Boot menu.\n' });
  assert.equal((await planOsZip(os, 'myos.zip')).root, 'myos');
});

test('a broken backup note or a "./" script path on the card is a refusal, not a crash', async () => {
  const root = card().seed({ 'hs-rollback/os/x/manifest.json': '{}', 'os/x/autorun.sh': 'x' });
  await assert.rejects(restoreOs(root, await detectCard(root), 'x'), /no previous version/);
  assert.equal((await detectCard(new FakeDir().seed({ 'autorun.json': '{"path":"./x.sh"}' }))).kind, 'empty');
});

test('artwork comes only from samplemods media', () => {
  const [good, bad] = cleanCatalog([
    { id: 'melodee-sample', name: 'Melodee', thumbs: ['media/melodee-sample/thumbs/1.webp'] },
    { id: 'x', name: 'X', thumbs: ['https://evil.test/a.png'], logo: 'media/../a.png' },
  ]);
  assert.equal(good.art, 'https://samplemods.com/media/melodee-sample/thumbs/1.webp');
  assert.equal(bad.art, '');
  assert.equal(artFor({ id: 'Melodee', name: 'Melodee' }, [bad, good]), good.art);
});

const elf = (machine = 0xb7) => Buffer.from([0x7f, 0x45, 0x4c, 0x46, 2, ...Array(13).fill(0), machine, 0, 1, 2, 3]);
const pack = async (files) => readEngines(Object.assign(makeZip(files), { name: 'pack.zip' }));

test('rack engines: written before engines.txt, whose old lines are kept', async () => {
  const root = card().seed({ 'HS-OS/FM1 Engines/engines.txt': '# mine\r\nold.fm1x' });
  const engines = await pack({ 'P/engines/b.fm1x': elf(), 'P/engines/a.fm1x': elf(), 'P/covers/a.png': 'x' });
  await installEngines(root, engines);
  assert.deepEqual(root.log, ['a.fm1x', 'b.fm1x', 'engines.txt'].map((n) => `write HS-OS/FM1 Engines/${n}`));
  assert.equal((await root.dump())['HS-OS/FM1 Engines/engines.txt'], '# mine\r\nold.fm1x\na.fm1x\nb.fm1x\n');
});

test('rack engines: one that is not 64-bit ARM refuses the whole selection', async () => {
  const root = card().seed({ 'HS-OS/x': '' });
  const engines = await pack({ 'good.fm1x': elf(), 'intel.fm1x': elf(0x3e) });
  await assert.rejects(installEngines(root, engines), /intel\.fm1x.*Nothing was written/);
  assert.deepEqual(root.log, []);
});

for (const wrap of ['', 'FM1EXXLSAMPLE-v0.0.4-test/']) {
  test(`engines beside autorun/ go into the OS folder and an update keeps saves (${wrap || 'no wrapper'})`, async () => {
    const files = {
      'autorun/autorun.sh': 'run', 'autorun/autorun.json': '{}', 'autorun/autorun.check': 'c',
      'FM1EXXLSAMPLE/engines/a.fm1x': 'engine', 'FM1EXXLSAMPLE/covers/a.png': 'png', 'FM1EXXLSAMPLE/saves/': '',
      'FM1EXXLSAMPLE/LICENSES/MIT': 'mit',
    };
    const zip = makeZip(Object.fromEntries(Object.entries(files).map(([k, v]) => [wrap + k, v])));
    const plan = await planOsZip(zip, 'FM1EXXLSAMPLE-v0.0.4-test.zip');
    assert.deepEqual([plan.root, plan.id, plan.skipped, plan.bytes], [`${wrap}autorun`, 'fm1exxlsample', [], 18]);
    const root = card('autorun/');
    const info = await detectCard(root);
    await installOs(root, info, plan, plan.id);
    root.seed({ 'autorun/os/fm1exxlsample/FM1EXXLSAMPLE/saves/mine.sav': 'mine' });
    await installOs(root, info, plan, plan.id);
    const after = await root.dump();
    assert.equal(after['autorun/os/fm1exxlsample/autorun.sh'], 'run');
    assert.equal(after['autorun/os/fm1exxlsample/FM1EXXLSAMPLE/engines/a.fm1x'], 'engine');
    assert.equal(after['autorun/os/fm1exxlsample/FM1EXXLSAMPLE/saves/mine.sav'], 'mine');
  });
}
