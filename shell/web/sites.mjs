// SPDX-License-Identifier: GPL-2.0-or-later
// What the browser knows about addresses. Tested in tests/test_units.cpp.

// Sites that open as apps. home: where they start; sites: whose pages belong to them. Elsewhere the address is shown.
// tablet: ask for the site as Android tablets get it. YouTube sends everybody else to its desktop site, which is much heavier.
export const apps = {
    youtube: { title: "YouTube", home: "https://m.youtube.com/", sites: ["youtube.com", "youtu.be", "accounts.google.com"], script: "youtube.js", tablet: true },
    canvas: { title: "Canvas", home: "", sites: ["instructure.com"] },
};

export function hostOf(address) {
    const m = /^https?:\/\/(?:[^\/?#]*@)?(\[[0-9a-fA-F:.]+\]|[^\/?#:]+)/i.exec(address);
    return m ? m[1].toLowerCase().replace(/\.$/, "") : "";
}
export function belongs(address, sites) {
    const host = hostOf(address);
    return host !== "" && sites.some(s => host === s || host.endsWith("." + s));
}
// What somebody typed: an address, or words to look for.
export function meant(text, search) {
    text = text.trim();
    if (!text)
        return "";
    if (/^https?:\/\/[^\s]+$/i.test(text))
        return text;
    const local = /^(localhost|\d{1,3}(\.\d{1,3}){3}|\[[0-9a-f:]+\])(:\d+)?([\/?#]|$)/i.test(text);
    if (!/\s/.test(text) && (local || /^[^\s\/?#:@]+\.[^\s\/?#:@.\d][^\s\/?#:@.]+(:\d+)?([\/?#]|$)/.test(text)))
        return (local ? "http://" : "https://") + text;
    return search.replace("%s", encodeURIComponent(text));
}
// A school's Canvas address from what the user typed or the school search returned.
export function canvasHome(text) {
    const host = hostOf(/^https?:/i.test(text.trim()) ? text.trim() : "https://" + text.trim());
    return /^[a-z0-9-]+(\.[a-z0-9-]+)+$/.test(host) ? "https://" + host + "/" : "";
}
