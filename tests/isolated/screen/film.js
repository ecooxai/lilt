/* Preload an ordered, silent fragmented MP4 in six ordinary cross-origin GETs.
 * Playback remains under the native video control. State changes below
 * are driven by real decoded presentation timestamps, not a timer. */
(() => {
    const box = document.getElementById('panel');
    const screen = document.getElementById('film');
    const prefix = box.getAttribute('data-endpoint');
    const stream = new MediaSource();
    const set = name => {
        box.className = name;
        document.title = name;
    };
    screen.src = URL.createObjectURL(stream);
    stream.onsourceopen = () => {
        const video = stream.addSourceBuffer('video/mp4; codecs="avc1.42C01E"');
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
        video.onupdateend = pump;
        pump();
    };
    stream.onsourceended = () => set('ready');
    screen.addEventListener('loadedmetadata', () => {
        if (screen.videoWidth !== 480 || screen.videoHeight !== 270 ||
            screen.duration !== 1 || !screen.muted) throw Error('metadata');
    });
    let started = false;
    screen.addEventListener('playing', () => {
        started = true;
        set('frame0');
    });
    screen.addEventListener('timeupdate', () => {
        if (!started) throw Error('clock without playback');
        const elapsed = Math.round(screen.currentTime * 4);
        if (elapsed >= 0 && elapsed < 4) set('frame' + elapsed);
    });
    screen.addEventListener('ended', () => {
        if (screen.currentTime !== screen.duration || !screen.ended) throw Error('end');
        set('ended');
    });
})();
