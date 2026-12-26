// SPDX-License-Identifier: GPL-2.0-or-later
// Videos on a machine without a GPU. The engine enlarges each picture in a way so slow that no processor of the iPad's kind
// keeps up (project_log.md, D80); what has the screen's own pixels it passes on quickly. So, while a video plays, a canvas
// in its place and of just that size shows its pictures. The video stays where it is, unseen, with its sound; captions and
// buttons, which pages put above it, are above the canvas too. The engine's own controls are part of the video and unseen
// with it, so a touch brings the video itself back for as long as they show. And a video that fills the screen by itself,
// not in a box of the page's, has nothing above it: that one is left to the engine.
(() => {
    if (!HTMLVideoElement.prototype.requestVideoFrameCallback)
        return;
    const LEAST = 200; // points wide; what is smaller costs little
    const CONTROLS = 4000; // ms, a little longer than the engine shows its controls after a touch
    const known = new WeakSet();
    function serve(video) {
        if (known.has(video))
            return;
        known.add(video);
        let canvas = null, pen = null, waiting = 0, opacity = "", spoiled = false, touched = -CONTROLS;
        const end = () => {
            if (!canvas)
                return;
            canvas.remove(); canvas = pen = null;
            video.style.opacity = opacity;
        };
        const place = () => { // object-fit: contain, as videos have it unless told otherwise. False: leave it to the engine
            const w = video.offsetWidth, h = video.offsetHeight, style = getComputedStyle(video);
            if (w < LEAST || !video.videoWidth || !video.parentNode || !/^(contain|scale-down)$/.test(style.objectFit) || style.visibility !== "visible" || document.pictureInPictureElement === video
                || video.matches(":fullscreen") || (video.controls && performance.now() - touched < CONTROLS))
                return false;
            const scale = Math.min(w / video.videoWidth, h / video.videoHeight), dots = window.devicePixelRatio;
            const cw = Math.round(video.videoWidth * scale), ch = Math.round(video.videoHeight * scale);
            const left = video.offsetLeft + Math.round((w - cw) / 2), top = video.offsetTop + Math.round((h - ch) / 2);
            if (!canvas) {
                canvas = document.createElement("canvas");
                canvas.setAttribute("aria-hidden", "true");
                pen = canvas.getContext("2d", { alpha: false });
                if (!pen) { canvas = null; return false; }
                opacity = video.style.opacity;
                video.style.setProperty("opacity", "0", "important");
            }
            if (canvas.previousSibling !== video)
                video.after(canvas);
            if (canvas.width !== Math.round(cw * dots) || canvas.height !== Math.round(ch * dots)) {
                canvas.width = Math.round(cw * dots); canvas.height = Math.round(ch * dots);
            }
            const text = `all:initial;position:absolute;display:block;pointer-events:none;left:${left}px;top:${top}px;width:${cw}px;height:${ch}px;z-index:${style.zIndex};transform:${style.transform}`;
            if (canvas.dataset.at !== text) { canvas.style.cssText = canvas.dataset.at = text; }
            return true;
        };
        const picture = () => {
            waiting = 0;
            if (spoiled || video.paused || video.ended)
                return; // the last picture stays until something changes
            try {
                if (place()) pen.drawImage(video, 0, 0, canvas.width, canvas.height);
                else end();
            } catch (e) { spoiled = true; end(); return; }
            next();
        };
        const next = () => { if (!waiting && !spoiled) waiting = video.requestVideoFrameCallback(picture); };
        for (const name of ["playing", "seeked", "loadeddata"])
            video.addEventListener(name, next);
        for (const name of ["emptied", "ended", "enterpictureinpicture", "encrypted"])
            video.addEventListener(name, end);
        for (const name of ["pointerdown", "pointermove", "pointerup"])
            video.addEventListener(name, () => { if (video.controls) { touched = performance.now(); end(); } }, true);
        video.addEventListener("fullscreenchange", () => { if (video.matches(":fullscreen")) end(); });
        video.addEventListener("pause", () => setTimeout(() => { if (video.paused) end(); }, 50));
        if (!video.paused)
            next();
    }
    // "playing" doesn't bubble, but it can be caught on its way down.
    addEventListener("playing", e => { if (e.target instanceof HTMLVideoElement) serve(e.target); }, true);
})();
