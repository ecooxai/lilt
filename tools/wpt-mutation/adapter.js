// Local reporting adapter, not wptrunner. The selected WPT files contain
// sync tests or single-checkpoint observer callbacks, no timers or network.
(() => {
    'use strict';
    /* PREDICATES */
    class AssertionError extends Error {}
    function make_message(which, description) {
        return which + ': ' + (description || '');
    }
    const rows = [];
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
            pending: false,
            step(fn, ...args) {
                const before=current;
                current=this;
                try { return fn.apply(this,args); }
                catch (err) { this.reject(err); }
                finally { current=before; }
            },
            done() { this.pending=false; },
            step_func_done(fn) {
                return (...args) => { this.step(fn,...args); this.done(); };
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
    globalThis.async_test = (fn,name) => {
        const initial=typeof fn==='function';
        const row=register(initial ? name : fn);
        row.pending=true;
        if (initial) row.step(fn,row);
        return row;
    };
    globalThis.__finishLocal = async () => {
        // Complete only same-turn cases. An absent callback is never a pass.
        await Promise.resolve();
        await Promise.resolve();
        for (const row of rows) if (row.pending && row.result==='P') row.result='U';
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
