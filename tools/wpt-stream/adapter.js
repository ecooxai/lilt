// Local reporting adapter, not wptrunner. The selected WPT files contain
// synchronous tests or serial promise_tests using no timers or network.
(() => {
    'use strict';
    /* PREDICATES */
    class AssertionError extends Error {}
    function make_message(which, description) {
        return which + ': ' + (description || '');
    }
    const rows = [], promises = [];
    let current;
    for (const predicate of [assert_true, assert_false, assert_equals,
                             assert_array_equals, assert_unreached, assert_throws_js, promise_rejects_js,
                             assert_not_equals, assert_object_equals, assert_throws_exactly, promise_rejects_exactly]) {
        globalThis[predicate.name] = (...args) => {
            current.assertions++;
            try { return predicate(...args); }
            catch (err) { current.reject(err); throw err; }
        };
    }
    function register(name) {
        const row = {
            name: String(name),
            result: 'P',
            assertions: 0,
            reject(err) {
                if (this.result === 'P') {
                    this.result = err instanceof AssertionError ? 'F' :
                        err instanceof TypeError ? 'T' : err instanceof ReferenceError ? 'R' : 'E';
                }
            },
            unreached_func(msg) {
                return () => {
                    const err = new AssertionError(msg);
                    this.reject(err);
                    throw err;
                };
            }
        };
        rows.push(row);
        return row;
    }
    globalThis.test = (fn,name) => {
        const row = current = register(name);
        try { fn.call(row,row); } catch(err) { row.reject(err); }
    };
    globalThis.promise_test = (fn,name) => promises.push([fn,register(name)]);
    globalThis.__finishLocal = async () => {
        for (const [fn,row] of promises) {
            current = row;
            try {
                const result = fn.call(row,row);
                if (!result || typeof result.then !== 'function') throw new AssertionError('Promise expected');
                await result;
            } catch (err) { row.reject(err); }
        }
        let hash = 2166136261;
        for (const row of rows) {
            const name = sanitize_unpaired_surrogates(row.name);
            for (let i = 0; i <= name.length; i++)
                hash = Math.imul(hash ^ (name.charCodeAt(i) || 0), 16777619);
        }
        document.title = 'DOM-' + (hash >>> 0).toString(16) + '-' +
            rows.map(row => row.result + row.assertions).join('.');
    };
})();
