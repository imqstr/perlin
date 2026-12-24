import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';

const loader = fs.readFileSync(new URL('../../platforms/web/static/perlin-loader.js', import.meta.url), 'utf8');
const part = (from, to) => loader.slice(loader.indexOf(from), loader.indexOf(to));
const code = part('  function transactionDone(', '  function rawUrl(') +
  part('  async function fetchSoundsInBackground(', '  async function soundsCached(');

// The engine's file system reports the time of a change in whole seconds.
class Files {
  constructor(clock) { this.clock = clock; this.files = new Map(); this.reads = 0; }
  write(path, text) { this.files.set(path, {bytes: Uint8Array.from(Buffer.from(text)), mtime: Math.floor(this.clock.now / 1000)}); }
  mkdirTree() {}
  writeFile(path, bytes) { this.files.set(path, {bytes: bytes.slice(), mtime: Math.floor(this.clock.now / 1000)}); }
  readFile(path) { this.reads++; return this.files.get(path).bytes.slice(); }
  unlink(path) { this.files.delete(path); }
  children(dir) {
    const names = new Set();
    for (const path of this.files.keys())
      if (path.startsWith(dir + '/')) names.add(path.slice(dir.length + 1).split('/')[0]);
    return [...names];
  }
  readdir(dir) { return ['.', '..', ...this.children(dir)]; }
  stat(path) {
    const file = this.files.get(path);
    if (file) return {mode: 0o100666, size: file.bytes.length, mtime: file.mtime};
    if (this.children(path).length) return {mode: 0o40777, size: 0, mtime: 0};
    throw Object.assign(new Error('missing'), {errno: 44});
  }
}

function database(records, log) {
  return {
    close() {},
    transaction() {
      const tx = {
        objectStore: () => ({
          put(value, key) { log.push(key); records.set(key, structuredClone(value)); },
          delete(key) { log.push('-' + key); records.delete(key); },
          openCursor() {
            log.push('cursor');
            const entries = [...records], request = {};
            let at = 0;
            const step = () => queueMicrotask(() => {
              const entry = entries[at++];
              request.result = entry && {key: entry[0], value: entry[1], continue: step};
              request.onsuccess();
            });
            step();
            return request;
          }
        })
      };
      setImmediate(() => tx.oncomplete?.());
      return tx;
    }
  };
}

function page(clock, records) {
  const log = [], files = new Files(clock);
  const context = vm.createContext({
    DATA_DIR: '/perlin', STATE_STORE: 'state', FILE_STORE: 'files', SKIP_PERSIST: {'perlin.log': 1},
    lastSaved: {}, runtimeReady: true, Module: {FS: files}, Date: {now: () => clock.now}, Uint8Array, console,
    openDb: async () => database(records, log)
  });
  vm.runInContext(code, context);
  return {context, files, log, save: async () => { log.length = 0; await context.saveState(); return log.slice().sort(); }};
}

const text = record => Buffer.from(record.bytes).toString();
const clock = {now: 1_000_000_400};
const records = new Map();

const first = page(clock, records);
first.files.write('/perlin/options.json', 'first options');
first.files.write('/perlin/cache/pipelines', 'compiled');
first.files.write('/perlin/singleplayer/world/level.dat', 'level');
first.files.write('/perlin/perlin.log', 'not saved');
assert.deepEqual(await first.save(), ['cache/pipelines', 'options.json', 'singleplayer/world/level.dat']);
assert.deepEqual(await first.save(), []);

// A new visit restores the files. Nothing changed, so nothing is read or stored again.
clock.now += 3_600_000;
const second = page(clock, records);
await second.context.restoreState(database(records, []));
clock.now += 2_000;
second.context.distrustFreshStamps();
assert.deepEqual(await second.save(), []);
assert.equal(second.files.reads, 0);
assert.equal(Buffer.from(second.files.readFile('/perlin/options.json')).toString(), 'first options');

// Changes of the same length, new files and deleted cache files are still stored.
second.files.write('/perlin/options.json', 'other options');
second.files.write('/perlin/skins/a.png', 'skin');
second.files.unlink('/perlin/cache/pipelines');
second.files.unlink('/perlin/singleplayer/world/level.dat');
assert.deepEqual(await second.save(), ['-cache/pipelines', 'options.json', 'skins/a.png']);
assert.equal(text(records.get('options.json')), 'other options');
assert.equal(text(records.get('singleplayer/world/level.dat')), 'level');

// The engine starts in the second of the restore and changes a file without changing its length.
clock.now += 3_600_000;
const third = page(clock, records);
await third.context.restoreState(database(records, []));
clock.now += 100;
third.context.distrustFreshStamps();
third.files.write('/perlin/options.json', 'third options');
clock.now += 5_000;
assert.ok((await third.save()).includes('options.json'));
assert.equal(text(records.get('options.json')), 'third options');
assert.deepEqual(await third.save(), []);

// Missing sounds are downloaded without another pass over the stored assets.
const sounds = page(clock, new Map());
const loaded = [];
Object.assign(sounds.context, {
  cdnUrl: (manifest, path) => path, rawUrl: (manifest, path) => path,
  fetchWithRetry: async path => { loaded.push(path); return Uint8Array.of(1, 2); }
});
const stored = new Map(), log = [];
await sounds.context.fetchSoundsInBackground(database(stored, log),
  {manifest: {ref: 'r', files: {core: [], sounds: ['a.fsb', 'b.fsb', 'c.fsb']}}, cached: {'b.fsb': 1}});
assert.deepEqual(loaded, ['a.fsb', 'c.fsb']);
assert.deepEqual(log, ['a.fsb', 'c.fsb', '.sounds-cached']);
assert.deepEqual(new Uint8Array(stored.get('a.fsb').bytes), Uint8Array.of(1, 2));
console.log('Web state restore, save and sound download tests passed');
