// samplemods.com listings. Everything here is untrusted text. No DOM.
export const CATALOG_URL = 'https://samplemods.com/catalog.json';
// Only releases this repo documents as an os/ folder drop-in (docs/COMMUNITY-OS.md).
export const DROP_IN_IDS = ['melodee-sample'];
// Systems SampleBoot's author lists as working from autorun/mods/ (pxcm/SampleBoot README, "Works with", 1.0.6).
// Left out: those needing folders at the card top or a sampleboot.inplace file (MPC Simple, Rhythmer, MPC 600 S).
export const SAMPLEBOOT_IDS = ['sampqol-os', 'melodee-sample', 'mpc-sample-tracker', 'am-mod', 'dfos'];

const str = (v) => (typeof v === 'string' ? v : '');
const strings = (v) => (Array.isArray(v) ? v.filter((x) => typeof x === 'string') : []);

// Pictures come only from samplemods' own media folder, whatever the listing says.
const art = (v) => (/^media\/[\w./-]+\.(webp|png|jpe?g)$/i.test(str(v)) && !v.includes('..') ? `https://samplemods.com/${v}` : '');

export function cleanCatalog(raw) {
  if (!Array.isArray(raw)) throw new Error('catalog is not a list');
  return raw.filter((e) => e && str(e.id) && str(e.name)).map((e) => ({
    id: e.id,
    name: e.name,
    art: art(e.thumbs?.[0]) || art(e.logo),
    author: str(e.author),
    description: str(e.description),
    tags: strings(e.tags),
    lines: strings(e.firmware_lines),
    firmware: str(e.firmware),
    tag: str(e.latest_release?.tag),
    website: str(e.website),
    repo: str(e.repo),
    downloads: Array.isArray(e.downloads) ? e.downloads.map((d) => str(d?.url)).filter(Boolean) : [],
  }));
}

export function searchCatalog(catalog, query, line) {
  const words = query.toLowerCase().split(/\s+/).filter(Boolean);
  return catalog.filter((e) => {
    if (line && !e.lines.includes(line)) return false;
    const hay = [e.name, e.author, ...e.tags].join(' ').toLowerCase();
    return words.every((w) => hay.includes(w));
  });
}

export function httpsUrl(value) {
  try {
    const url = new URL(value);
    return url.protocol === 'https:' ? url.href : '';
  } catch { return ''; }
}

/** The one button for a listing. */
export function listingAction(e, kind) {
  const repo = /^[\w.-]+\/[\w.-]+$/.test(e.repo) ? `https://github.com/${e.repo}` : '';
  const page = httpsUrl(e.website) || repo || `https://samplemods.com/mod/${encodeURIComponent(e.id)}/`;
  if (!(kind === 'sampleboot' ? SAMPLEBOOT_IDS : DROP_IN_IDS).includes(e.id)) return { label: 'View', url: page };
  const download = e.downloads.map(httpsUrl).find(Boolean) || (repo && `${repo}/releases`) || page;
  return { label: 'Get zip', url: download };
}

const squash = (s) => s.toLowerCase().replace(/[^a-z0-9]/g, '');

/** {catalogId, tag} only when the zip's file name carries both the project and its latest tag. */
export function matchRelease(catalog, zipName) {
  const file = zipName.toLowerCase().replace(/\.zip$/, '');
  const hits = catalog.filter((e) => {
    const tag = e.tag.toLowerCase().replace(/^v(?=\d)/, '');
    if (!/\d/.test(tag)) return false;
    const escaped = tag.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
    if (!new RegExp(`(^|[^0-9.]|[^0-9]\\.)v?${escaped}(?![0-9a-z]|\\.[0-9])`).test(file)) return false;
    return [e.id, e.name].map(squash).some((k) => k.length >= 4 && squash(file).includes(k));
  });
  return hits.length === 1 ? { catalogId: hits[0].id, tag: hits[0].tag } : null;
}

/** Picture for an installed OS: the listing it came from, else one with the same name. */
export function artFor(os, catalog) {
  const names = [os.id, os.name].map(squash);
  const e = catalog.find((x) => x.id === os.meta?.catalogId) ?? catalog.find((x) => [x.id, x.name].some((k) => names.includes(squash(k))));
  return e?.art ?? '';
}

export function updateNote(meta, catalog) {
  const e = meta && catalog.find((x) => x.id === meta.catalogId);
  return e?.tag && e.tag !== meta.tag ? `samplemods now lists ${e.tag} (you installed ${meta.tag})` : '';
}
