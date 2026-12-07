// Test helpers: an in-memory FileSystemDirectoryHandle and a tiny zip writer.
import { createHash } from 'node:crypto';
import { crc32, deflateRawSync } from 'node:zlib';

const err = (name) => Object.assign(new Error(name), { name });

class FakeFile {
  kind = 'file';
  data = new Blob([]);
  constructor(name, path, log) { Object.assign(this, { name, path, log }); }
  async getFile() { return this.data; }
  async createWritable() {
    const parts = [];
    return {
      write: async (chunk) => { parts.push(chunk); },
      abort: async () => {},
      close: async () => {
        if (this.log.failOn === this.path) throw err('NotReadableError');
        this.data = new Blob(parts);
        this.log.push(`write ${this.path}`);
      },
    };
  }
}

export class FakeDir {
  kind = 'directory';
  items = new Map();
  constructor(name = 'CARD', path = '', log = []) { Object.assign(this, { name, path, log }); }
  find(name) { // exFAT ignores case
    const key = [...this.items.keys()].find((k) => k.toLowerCase() === name.toLowerCase());
    return key === undefined ? null : [key, this.items.get(key)];
  }
  get(name, Type, create) {
    const hit = this.find(name);
    if (hit) {
      if (!(hit[1] instanceof Type)) throw err('TypeMismatchError');
      return hit[1];
    }
    if (!create) throw err('NotFoundError');
    const made = new Type(name, this.path ? `${this.path}/${name}` : name, this.log);
    this.items.set(name, made);
    return made;
  }
  async getDirectoryHandle(name, o = {}) { return this.get(name, FakeDir, o.create); }
  async getFileHandle(name, o = {}) { return this.get(name, FakeFile, o.create); }
  async removeEntry(name, o = {}) {
    const hit = this.find(name);
    if (!hit) throw err('NotFoundError');
    if (hit[1] instanceof FakeDir && hit[1].items.size && !o.recursive) throw err('InvalidModificationError');
    this.items.delete(hit[0]);
    this.log.push(`remove ${hit[1].path}`);
  }
  async *entries() { yield* this.items.entries(); }

  /** Set up files without logging them. */
  seed(files) {
    for (const [path, text] of Object.entries(files)) {
      const parts = path.split('/');
      const name = parts.pop();
      const dir = parts.reduce((d, p) => d.get(p, FakeDir, true), this);
      dir.get(name, FakeFile, true).data = new Blob([text]);
    }
    return this;
  }
  /** {path: text} of every file. */
  async dump(prefix = '') {
    const out = {};
    for (const [name, h] of this.items) {
      if (h instanceof FakeDir) Object.assign(out, await h.dump(`${prefix}${name}/`));
      else out[prefix + name] = await h.data.text();
    }
    return out;
  }
}

/** files: {name: content | {data, flags, method, size, mode}}; a name ending in / is a folder. */
export function makeZip(files, { comment = '' } = {}) {
  const local = [];
  const central = [];
  let offset = 0;
  for (const [name, value] of Object.entries(files)) {
    const o = typeof value === 'string' || Buffer.isBuffer(value) ? { data: value } : value;
    const data = Buffer.from(o.data ?? '');
    const method = o.method ?? (data.length ? 8 : 0);
    const packed = method === 8 ? deflateRawSync(data) : data;
    const label = Buffer.from(name);
    const fields = Buffer.alloc(26); // version..extra length, shared by both headers
    fields.writeUInt16LE(20, 0);
    fields.writeUInt16LE((o.flags ?? 0) | 0x800, 2);
    fields.writeUInt16LE(method, 4);
    fields.writeUInt32LE(o.crc ?? crc32(data), 10);
    fields.writeUInt32LE(packed.length, 14);
    fields.writeUInt32LE(o.size ?? data.length, 18);
    fields.writeUInt16LE(label.length, 22);
    const head = Buffer.alloc(4);
    head.writeUInt32LE(0x04034b50);
    local.push(head, fields, label, packed);
    const cd = Buffer.alloc(46);
    cd.writeUInt32LE(0x02014b50);
    cd.writeUInt16LE(0x0314, 4); // made by unix
    fields.copy(cd, 6);
    cd.writeUInt32LE(((o.mode ?? 0o100644) << 16) >>> 0, 38);
    cd.writeUInt32LE(offset, 42);
    central.push(cd, label);
    offset += 30 + label.length + packed.length;
  }
  const dir = Buffer.concat(central);
  const end = Buffer.alloc(22);
  end.writeUInt32LE(0x06054b50);
  end.writeUInt16LE(central.length / 2, 8);
  end.writeUInt16LE(central.length / 2, 10);
  end.writeUInt32LE(dir.length, 12);
  end.writeUInt32LE(offset, 16);
  end.writeUInt16LE(comment.length, 20);
  return new Blob([...local, dir, end, comment]);
}

export const hash = async (blob) => createHash('sha256').update(Buffer.from(await blob.arrayBuffer())).digest('hex');
