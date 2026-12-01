/** @file storage.js
 * @brief Pilote la synchronisation IDBFS et conserve les réponses hors mémoire C++.
 */
Module['tinytracksCreateStore'] = function (fs, idbfs) {
    const root = '/tinytracks-user';
    const limit = 32 * 1024 * 1024;
    let mounted = false;
    let initialized = false;
    let poisoned = false;
    let status = 0;
    let result = new Uint8Array(0);
    let discard = false;

    // Une confirmation n'est publiée qu'après la transaction IndexedDB de syncfs.
    const sync = (populate) => new Promise((resolve, reject) => {
        fs.syncfs(populate, error => error ? reject(error) : resolve());
    });
    const finish = (code, bytes = new Uint8Array(0)) => {
        status = discard ? 0 : code;
        result = discard ? new Uint8Array(0) : bytes;
        discard = false;
    };
    const run = async (key, bytes, write) => {
        if (!idbfs || poisoned) {
            finish(6);
            return;
        }
        try {
            if (!mounted) {
                fs.mkdirTree(root);
                fs.mount(idbfs, {}, root);
                mounted = true;
            }
            if (!initialized) {
                await sync(true);
                initialized = true;
            }
            const path = root + '/' + key + '.json';
            if (write) {
                const temporary = path + '.tmp';
                fs.writeFile(temporary, bytes);
                fs.rename(temporary, path);
                try {
                    await sync(false);
                } catch (error) {
                    // Ne pas synchroniser ultérieurement un état local dont la validation a échoué.
                    poisoned = true;
                    throw error;
                }
                finish(2);
            } else if (!fs.analyzePath(path).exists) {
                finish(3);
            } else if (fs.stat(path).size > limit) {
                finish(4);
            } else {
                finish(2, fs.readFile(path));
            }
        } catch (error) {
            finish(5);
        }
    };
    return {
        begin(key, bytes, write) {
            if (status !== 0) return 0;
            status = 1;
            if (!/^[A-Za-z0-9_-]{1,128}$/.test(key) || bytes.length > limit) {
                finish(5);
            } else {
                void run(key, bytes.slice(), write);
            }
            return 1;
        },
        status: () => status,
        size: () => result.length,
        copy(target) {
            if (status !== 2 || target.length !== result.length) return 0;
            target.set(result);
            return 1;
        },
        clear() {
            if (status === 1) {
                discard = true;
            } else {
                finish(0);
            }
        }
    };
};
