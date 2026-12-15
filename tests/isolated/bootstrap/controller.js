// No source or data request, stream or playback. The control only requests a start.
(function () {
    if (window.phase !== 1 || document.currentScript.id !== 'boot') throw Error();
    const mode = JSON.parse(document.getElementById('model').textContent).mode;
    const host = document.getElementById('player');
    const signal = document.getElementById('signal');
    // Exercise the installed policy before creating any controls.
    let blocked = false;
    try { host.innerHTML = '<span>Untrusted</span>'; }
    catch (error) { blocked = error instanceof TypeError; }
    if (!blocked || host.firstChild) throw Error();
    const policy = trustedTypes.createPolicy('notice', {createHTML: s => s});
    host.innerHTML = policy.createHTML('<span>Lesson</span>');
    if (host.firstChild.textContent !== 'Lesson') throw Error();
    const movie = document.createElement('video');
    const button = document.createElement('button');
    movie.id = 'clip';
    button.id = 'request';
    button.textContent = 'Play';
    if (mode === 'hidden') button.className = 'external';
    if (mode !== 'detached') host.appendChild(movie);
    host.appendChild(button);
    if (mode !== 'silent') button.addEventListener('click', function (event) {
        if (event.target !== button || movie.parentNode !== host || window.phase !== 2) throw Error();
        window.phase = 3;
        document.title = 'Requested';
        signal.className = 'requested';
        button.textContent = 'Requested';
    });
    signal.className = 'ready';
    window.phase = 2;
})();
