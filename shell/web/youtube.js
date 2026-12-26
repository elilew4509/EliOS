// SPDX-License-Identifier: GPL-2.0-or-later
// The iPad Air has no video decoder that Linux can use, so its processor does it. H.264 costs it the least of the formats that
// YouTube has. Say that the others, and pictures larger or faster than it can show, are not supported: then YouTube
// chooses what runs smoothly. Nothing else on the page is changed.
(() => {
    const most = { height: 480, rate: 30 };
    const no = type => {
        const t = String(type).toLowerCase(), n = name => Number((new RegExp(name + "=\"?(\\d+)").exec(t) || [])[1] || 0);
        return /av01|vp0?9|vp0?8|hev1|hvc1/.test(t) || n("height") > most.height || n("framerate") > most.rate;
    };
    if (window.MediaSource) {
        const real = MediaSource.isTypeSupported.bind(MediaSource);
        MediaSource.isTypeSupported = type => !no(type) && real(type);
    }
    const play = HTMLMediaElement.prototype.canPlayType;
    HTMLMediaElement.prototype.canPlayType = function (type) { return no(type) ? "" : play.call(this, type); };
    if (navigator.mediaCapabilities) {
        const info = navigator.mediaCapabilities.decodingInfo.bind(navigator.mediaCapabilities);
        navigator.mediaCapabilities.decodingInfo = async what => {
            const v = what && what.video, answer = await info(what);
            return v && (no(v.contentType) || v.height > most.height || v.framerate > most.rate + 1) ? { supported: false, smooth: false, powerEfficient: false } : answer;
        };
    }
})();
