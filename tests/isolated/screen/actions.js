/* A one-turn fetch originating in this page's click handler. No URL is
 * accepted from a test action. The response selects the palette. */
(() => {
    const scene = document.getElementById('frame');
    const load = document.getElementById('load');
    const reset = document.getElementById('reset');
    const source = document.getElementById('gate').getAttribute('data-endpoint');
    let used = false, state = 'idle';
    const paint = next => {
        state = next;
        scene.className = (next === 'gold' || next === 'mint') ? 'ready ' + next : next;
        document.title = next;
    };
    if (!document.currentScript.defer || innerWidth !== 800 || innerHeight !== 600)
        throw new Error('startup');
    paint(state);
    load.addEventListener('click', () => {
        if (document.hidden || used) return;
        used = true;
        fetch(source, {credentials: 'omit', mode: 'cors'}).then(response => {
            if (!response.ok || response.type !== 'cors' || response.status !== 200 ||
                response.headers.get('content-type') !== 'application/json')
                throw new Error('resource');
            return response.json();
        }).then(data => {
            if (data.palette !== 'gold' && data.palette !== 'mint')
                throw new Error('palette');
            paint(data.palette);
        }).catch(() => paint('blocked'));
    });
    reset.addEventListener('click', () => { if (!document.hidden) paint('reset'); });
    document.addEventListener('visibilitychange', () => {
        if (document.hidden) {
            scene.className = 'sleep';
            document.title = 'sleep';
        } else paint(state);
    });
})();
