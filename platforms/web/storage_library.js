/** @file storage_library.js
 * @brief Relie les imports C++ au service IDBFS initialisé à la première demande.
 */
mergeInto(LibraryManager.library, {
    $tinytracksStore: null,
    $tinytracksGetStore__deps: ['$tinytracksStore', '$FS', '$IDBFS'],
    $tinytracksGetStore: function () {
        if (!tinytracksStore) {
            tinytracksStore = Module['tinytracksCreateStore'](FS, IDBFS);
        }
        return tinytracksStore;
    },
    tinytracks_web_begin__deps: ['$tinytracksGetStore', '$UTF8ToString'],
    tinytracks_web_begin: function (key, data, size, write) {
        return tinytracksGetStore().begin(UTF8ToString(key), HEAPU8.subarray(data, data + size), !!write);
    },
    tinytracks_web_status__deps: ['$tinytracksGetStore'],
    tinytracks_web_status: function () { return tinytracksGetStore().status(); },
    tinytracks_web_size__deps: ['$tinytracksGetStore'],
    tinytracks_web_size: function () { return tinytracksGetStore().size(); },
    tinytracks_web_copy__deps: ['$tinytracksGetStore'],
    tinytracks_web_copy: function (data, size) {
        return tinytracksGetStore().copy(HEAPU8.subarray(data, data + size));
    },
    tinytracks_web_clear__deps: ['$tinytracksGetStore'],
    tinytracks_web_clear: function () { tinytracksGetStore().clear(); }
});
