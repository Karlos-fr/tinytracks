/** @file test_web_storage.js
 * @brief Recette du protocole asynchrone avec système de fichiers IDBFS simulé.
 */
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const context = {Module: {}, Uint8Array};
vm.runInNewContext(fs.readFileSync(path.join(__dirname, '../platforms/web/storage.js'), 'utf8'), context);
const create = context.Module.tinytracksCreateStore;

// Le disque simulé est partagé entre sessions, les fichiers locaux ne le sont pas.
function fakeFs(disk) {
    const files = new Map();
    const callbacks = [];
    return {
        callbacks,
        mkdirTree() {}, mount() {},
        syncfs(populate, callback) {
            callbacks.push((error) => {
                if (!error) {
                    const [from, to] = populate ? [disk, files] : [files, disk];
                    to.clear();
                    for (const [key, bytes] of from) to.set(key, bytes.slice());
                }
                callback(error);
            });
        },
        writeFile(key, value) { files.set(key, value.slice()); },
        rename(from, to) { files.set(to, files.get(from)); files.delete(from); },
        analyzePath(key) { return {exists: files.has(key)}; },
        stat(key) { return {size: files.get(key).length}; },
        readFile(key) { return files.get(key).slice(); }
    };
}

async function main() {
    const disk = new Map();
    const first = fakeFs(disk);
    const store = create(first, {});
    const bytes = Uint8Array.of(1, 0, 3);
    assert.equal(store.begin('world', bytes, true), 1);
    bytes[0] = 9;
    assert.equal(store.status(), 1);
    assert.equal(store.begin('world', bytes, false), 0);
    first.callbacks.shift()(null);
    await Promise.resolve();
    assert.equal(store.status(), 1);
    assert.equal(disk.size, 0);
    first.callbacks.shift()(null);
    await Promise.resolve();
    assert.equal(store.status(), 2);
    assert.equal(store.size(), 0);
    store.clear();
    const second = fakeFs(disk);
    const reopened = create(second, {});
    assert.equal(reopened.begin('world', new Uint8Array(), false), 1);
    second.callbacks.shift()(null);
    await Promise.resolve();
    assert.equal(reopened.status(), 2);
    const result = new Uint8Array(reopened.size());
    assert.equal(reopened.copy(result), 1);
    assert.deepEqual([...result], [1, 0, 3]);
    reopened.clear();
    reopened.begin('missing', new Uint8Array(), false);
    assert.equal(reopened.status(), 3);
    reopened.clear();
    reopened.begin('world', Uint8Array.of(7), true);
    assert.equal(reopened.status(), 1);
    second.callbacks.shift()(new Error('quota'));
    await Promise.resolve();
    assert.equal(reopened.status(), 5);
    reopened.clear();
    reopened.begin('world', Uint8Array.of(8), true);
    assert.equal(reopened.status(), 6);
    assert.deepEqual([...disk.values()][0], Uint8Array.of(1, 0, 3));
    const abandonedFs = fakeFs(disk);
    const abandoned = create(abandonedFs, {});
    abandoned.begin('world', new Uint8Array(), false);
    abandoned.clear();
    assert.equal(abandoned.begin('world', new Uint8Array(), false), 0);
    abandonedFs.callbacks.shift()(null);
    await Promise.resolve();
    assert.equal(abandoned.status(), 0);
    console.log('IDBFS protocol (simulated filesystem): PASS');
}
main().catch(error => { console.error(error); process.exitCode = 1; });
