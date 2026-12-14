// Local synchronous reporting adapter, not wptrunner. The generator inserts
// unmodified predicate functions from the pinned upstream testharness.js.
(() => {
    'use strict';
    /* PREDICATES */
    class AssertionError extends Error {}
    function make_message(which, description) {
        return which + ': ' + (description || '');
    }

    const rows = [], names = [];
    let current;
    for (const predicate of [assert_true, assert_false, assert_equals, assert_not_equals,
                             assert_array_equals, assert_class_string, assert_unreached, assert_throws_js]) {
        globalThis[predicate.name] = (...args) => {
            current.assertions++;
            try {
                return predicate(...args);
            } catch (err) {
                current.reject(err);
                throw err;
            }
        };
    }

    globalThis.setup = init => init();
    globalThis.test = (fn, name) => {
        const cleanups = [];
        const row = {
            assertions: 0,
            result: 'P',
            reject(err) {
                if (this.result === 'P') {
                    this.result = err instanceof AssertionError ? 'F' :
                        err instanceof TypeError ? 'T' : err instanceof ReferenceError ? 'R' : 'E';
                }
            },
            step_func(cb) {
                return function(...args) {
                    try { return cb.apply(this, args); } catch (err) { row.reject(err); }
                };
            },
            add_cleanup(cb) { cleanups.push(cb); }
        };
        current = row;
        rows.push(row);
        names.push(name === undefined ? document.title : String(name));
        try { fn.call(row, row); } catch (err) { row.reject(err); }
        for (const cb of cleanups) {
            try { cb.call(row); } catch (err) { row.reject(err); }
        }
    };
    globalThis.__finishLocal = () => {
        // Title is the only common output channel. Fold UTF-16 names in order;
        // full upstream names are archived from Chrome's original harness.
        let hash = 2166136261;
        for (const name of names) {
            for (let i = 0; i <= name.length; i++)
                hash = Math.imul(hash ^ (name.charCodeAt(i) || 0), 16777619);
        }
        document.title = 'DOM-' + (hash >>> 0).toString(16) + '-' +
            rows.map(row => row.result + row.assertions).join('.');
    };
})();
