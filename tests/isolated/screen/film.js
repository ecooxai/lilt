/* Fetch an ordered fragmented movie in six ordinary cross-origin GETs.
 * Playback remains under the native video control. State changes below
 * are driven by real decoded presentation timestamps, not a timer. */
(() => {
    const box = document.getElementById('panel');
    const screen = document.getElementById('film');
    const prefix = box.getAttribute('data-endpoint');
    const progressive = prefix.endsWith('/stream/');
    const stream = new MediaSource();
    let resume = null;
    const set = name => {
        box.className = name;
        document.title = name;
    };
    screen.src = URL.createObjectURL(stream);
    stream.onsourceopen = () => {
        const video = stream.addSourceBuffer(progressive ?
            'video/mp4; codecs="avc1.42C01E,mp4a.40.2"' : 'video/mp4; codecs="avc1.42C01E"');
        let at = 0;
        const load = async () => {
            if (at === 6) {
                stream.endOfStream();
                return;
            }
            const response = await fetch(prefix + at++, {credentials:'omit', mode:'cors'});
            if (!response.ok || response.type !== 'cors' ||
                response.headers.get('content-type') !== 'video/mp4') throw Error('chunk');
            const bytes = await response.arrayBuffer();
            if (!response.bodyUsed || !bytes.byteLength) throw Error('empty');
            video.appendBuffer(bytes);
        };
        const pump = () => load().catch(() => set('blocked'));
        video.onupdateend = () => {
            if (progressive && at === 4) {
                // Let the native control activate the playable prefix.
                // The first advancing timeupdate, not a timer, asks for more.
                set('ready');
                resume = pump;
            } else pump();
        };
        pump();
    };
    stream.onsourceended = () => { if (!progressive) set('ready'); };
    screen.addEventListener('loadedmetadata', () => {
        if (screen.videoWidth !== 480 || screen.videoHeight !== 270 ||
            (!progressive && screen.duration !== 1) || !screen.muted) throw Error('metadata');
    });
    let started = false;
    screen.addEventListener('playing', () => {
        started = true;
        set('frame0');
    });
    screen.addEventListener('timeupdate', () => {
        if (!started) throw Error('clock without playback');
        const elapsed = Math.round(screen.currentTime * 4);
        if (resume && elapsed > 0) {
            const loadNext = resume;
            resume = null;
            loadNext();
        }
        if (elapsed >= 0 && elapsed < 4) set('frame' + elapsed);
    });
    screen.addEventListener('ended', () => {
        if (screen.currentTime !== screen.duration || !screen.ended) throw Error('end');
        set('ended');
    });
})();
