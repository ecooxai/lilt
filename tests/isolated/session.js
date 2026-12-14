/* Application fixture: the external consumer runs only after the startup
 * model exists. This script cannot fetch, navigate, or open any devices. */
(() => {
    const frame = document.getElementById('frame');
    const toggle = document.getElementById('switch');
    const test = (ok) => { if (!ok) throw Error("state"); };
    const model = new window.PanelModel();
    const hold = window.PanelModel.prototype.commit;
    test(document.currentScript && document.currentScript.defer);
    test(model.order === 'started' && toggle.checked === false);
    const box = document.getElementById('stage').getBoundingClientRect();
    test(box.left === 48 && box.top === 56 && box.width === 704 && box.height === 396);
    test(innerWidth === 800 && innerHeight === 600);
    model.commit(frame, 'idle', 'Waiting');
    toggle.addEventListener('click', function(event) {
        test(event.target === toggle && this === toggle && !document.hidden);
        test(model.order === 'waiting');
        model.order = 'click';
    });
    toggle.addEventListener('input', () => {
        test(model.order === 'click'); model.order = 'input';
    });
    toggle.addEventListener('change', () => {
        test(model.order === 'input');
        model.order = 'changing';
        const value = toggle.checked;
        Promise.resolve().then(() => {
            test(hold === window.PanelModel.prototype.commit && model.order === 'changing');
            test(value === (model.count % 2 === 0) && value === toggle.checked);
            const step = ++model.count;
            if (step > 1) test(model.phase === 2);
            model.commit(frame, value ? 'ready' : 'back',
                       value ? (step === 1 ? 'Selected' : 'Revisited') : 'Returned');
        });
    });
    document.addEventListener('visibilitychange', () => {
        test(model.order === 'waiting' && model.count === 1);
        const hidden = ++model.phase === 1;
        test(hidden === document.hidden);
        test(document.visibilityState === (hidden ? 'hidden' : 'visible'));
        model.commit(frame, hidden ? 'dim' : 'ready', hidden ? 'Suspended' : 'Resumed');
    });
})();
