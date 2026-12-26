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
// The pages that were visited, the last one first. Long addresses are answers to forms, or keys: not for a list.
export function visited(list, address, title) {
    if (!/^https?:/i.test(address) || address.length > 300)
        return list;
    return [{ address: address, title: title || address }].concat(list.filter(v => v.address !== address)).slice(0, 300);
}
// Which of these pages somebody may mean who has typed this much. First those whose address begins so.
export function suggested(kept, visited, text, most) {
    const words = text.toLowerCase().split(/\s+/).filter(w => w), bare = a => a.toLowerCase().replace(/^https?:\/\/(www\.)?/, ""), seen = new Set();
    if (!words.length)
        return [];
    const all = kept.concat(visited).filter(p => {
        const where = bare(p.address), what = where + " " + p.title.toLowerCase();
        return !seen.has(where) && words.every(w => what.includes(w)) && seen.add(where);
    });
    const first = all.filter(p => bare(p.address).startsWith(words[0]));
    return first.concat(all.filter(p => !first.includes(p))).slice(0, most);
}
// What was open, from the settings: addresses that can be opened again, and which of them was in front.
export function open(text) {
    let was = null;
    try { was = JSON.parse(text); } catch (e) { }
    const pages = was && Array.isArray(was.pages) ? was.pages.filter(p => p && /^https?:/i.test(p.address)).slice(0, 8) : [];
    return { pages: pages, current: Math.max(0, Math.min(pages.length - 1, was && Number.isInteger(was.current) ? was.current : 0)), tries: was && was.tries || 0 };
}
