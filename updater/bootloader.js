// Which boot menu a card or a developer's zip carries, and which folder in a zip is the OS. No DOM.
// SampleBoot (MIT, pxcm/SampleBoot): launcher autorun/autorun.sh marked "# SAMPLEBOOT", OSes in
// autorun/mods/<name>/, folders starting "_" or "." hidden.
import { entryText, UserError } from './zip.js';

const headLines = (text) => text.split('\n').slice(0, 5);
export const isHsBoot = (text) => headLines(text).some((l) => l.startsWith('#') && l.includes('HS Boot'));
export const isSampleBoot = (text) => headLines(text).some((l) => /^# (SAMPLEBOOT|MPC_BOOT_SELECTOR)\b/.test(l.trim()));
/** The card-root autorun.sh SampleBoot ships for firmware 1.4. */
export const isSampleBootTop = (text) => text.includes('SampleBoot') && text.includes('autorun/autorun.sh');

export const parent = (path) => path.slice(0, Math.max(path.lastIndexOf('/'), 0));
export const base = (path) => path.slice(path.lastIndexOf('/') + 1);
const under = (dir, path) => !dir || path === dir || path.startsWith(`${dir}/`);
const depth = (dir) => (dir ? dir.split('/').length : 0);
const shallowest = (dirs) => {
  const least = Math.min(...dirs.map(depth));
  return dirs.filter((d) => depth(d) === least);
};

/** Takes any boot menu out of the zip, keeping only the OS folders stored inside it. */
async function dropLoaders(zip, entries) {
  let left = entries;
  const bundled = new Set();
  for (const e of entries.filter((x) => !x.dir && base(x.name) === 'autorun.sh' && x.size < 65536)) {
    const text = await entryText(zip, e);
    // An OS script may mention HS Boot in a comment; the loader's own autorun.sh also carries its PINS.
    const kind = isSampleBoot(text) ? 'SampleBoot' : isHsBoot(text) && /^PINS="/m.test(text) ? 'HS Boot' : null;
    if (!kind) continue;
    bundled.add(kind);
    const dir = parent(e.name);
    const store = `${dir ? `${dir}/` : ''}${kind === 'SampleBoot' ? 'mods' : 'os'}/`;
    const top = kind === 'SampleBoot' && base(dir) === 'autorun'
      ? `${parent(dir) ? `${parent(dir)}/` : ''}autorun.sh` : null;
    left = left.filter((x) => {
      if (x.name === top) return false;
      if (!under(dir, x.name)) return true;
      const inside = x.name.startsWith(store) ? x.name.slice(store.length).split('/') : [];
      return inside.length > 1 && !/^[._]/.test(inside[0]);
    });
  }
  return { entries: left, bundled: [...bundled] };
}

/**
 * The OS folders a zip offers to a card of this kind.
 * A choice is {root, release}: release = copy the folder's top scripts plus its autorun/ (SampleBoot 1.0.6 layout).
 */
export async function findOs(zip, all, kind) {
  const { entries, bundled } = await dropLoaders(zip, all);
  const files = entries.filter((e) => !e.dir);
  const dirsWith = (name) => [...new Set(files.filter((e) => base(e.name) === name).map((e) => parent(e.name)))];
  const has = new Set(files.map((e) => e.name));
  const join = (dir, name) => (dir ? `${dir}/${name}` : name);

  // As SampleBoot's add_mod.py: the firmware's own json + check pair, else a folder named autorun.
  const signed = dirsWith('autorun.json').filter((d) => has.has(join(d, 'autorun.check')));
  const firmware = signed.length ? signed : dirsWith('autorun.sh').filter((d) => base(d) === 'autorun');
  const native = dirsWith('os.json'); // an HS Boot entry: only HS Boot can start it
  const plain = dirsWith('autorun.sh').length ? dirsWith('autorun.sh') : dirsWith('autorun.json');

  const order = kind === 'sampleboot' ? [firmware, plain] : [native, firmware, plain];
  const dirs = order.find((list) => list.length) ?? [];
  if (!dirs.length) {
    if (bundled.length) throw new UserError(`This zip is a boot loader (${bundled.join(', ')}) with no OS in it. Your card keeps its own.`);
    if (native.length) throw new UserError('This release is made for HS Boot only (os.json). SampleBoot cannot start it.');
    throw new UserError('No OS found in this zip (no autorun.sh or os.json). See the developer\'s guide.');
  }
  const sampqol = files.some((e) => /^mpcqol[-\w]*\.so$/.test(base(e.name))); // checks its own top autorun.sh
  const choices = shallowest(dirs).map((dir) => {
    const release = base(dir) === 'autorun' && has.has(join(parent(dir), 'autorun.sh'))
      && (kind === 'sampleboot' || sampqol);
    return { root: release ? parent(dir) : dir, release };
  });
  return { entries, bundled, choices, sampqol };
}
